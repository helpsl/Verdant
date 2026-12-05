// PASS 6, the crop's weight, and finish(). Every hanging fruit at full size pulls down with
// m g at its place; each segment bends by its moment over the beam's stiffness and every
// point beyond turns with it. The set past crops left is built into the shape; the further
// move under the full crop is kept (lo) for the live bend.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"

namespace verdant {

namespace {

constexpr double CROP_SET_MAX = 0.5, CROP_SET_YEARS = 3;
constexpr int LEAF_INST_STRIDE = 22;

// motion after a turn d (axis times angle, radians) about x
Rigid TurnAbout(const Rigid& motion, const Vec3& d, const Vec3& x) {
  const double a = vector3::Len(d);
  if (a < 1e-12) return motion;
  const Vec3 k = vector3::Scale(d, 1 / a);
  const double c = js::Cos(a), sn = js::Sin(a), v = 1 - c;
  const Mat3 turnRotation = {c + k[0] * k[0] * v, k[0] * k[1] * v - k[2] * sn, k[0] * k[2] * v + k[1] * sn,
                             k[1] * k[0] * v + k[2] * sn, c + k[1] * k[1] * v, k[1] * k[2] * v - k[0] * sn,
                             k[2] * k[0] * v - k[1] * sn, k[2] * k[1] * v + k[0] * sn, c + k[2] * k[2] * v};
  const Mat3& rotation = motion.rotation;
  Rigid out;
  for (int r = 0; r < 3; r++)
    for (int q = 0; q < 3; q++)
      out.rotation[size_t(r * 3 + q)] = rotation[size_t(r * 3)] * turnRotation[size_t(q)] + rotation[size_t(r * 3 + 1)] * turnRotation[size_t(3 + q)] + rotation[size_t(r * 3 + 2)] * turnRotation[size_t(6 + q)];
  const Vec3 xr = vector3::Sub(x, MulR(turnRotation, x));
  out.translation = vector3::Add(MulR(rotation, xr), motion.translation);
  return out;
}

// where a point lies along a branch: its segment's two nodes and the share between
struct Seg {
  const Node* a = nullptr;
  const Node* b = nullptr;
  double u = 0;
  int j = -1; // -1: none
  bool edge = false;
};

} // namespace

void Grower::cropBend() {
  if (loads.empty() || !(cfg.gravity > 0)) return;
  // the fruit's force and moment about the origin at each node
  struct Q {
    Vec3 moment{}, force{};
  };
  std::map<const void*, Q> at;
  for (const Load& load : loads) {
    const Car& c = cars[size_t(load.car)];
    const Vec3 force = vector3::Scale(gravDir, load.mass * cfg.gravity);
    const void* key = c.hasAt ? static_cast<const void*>(c.node) : c.node ? static_cast<const void*>(c.node)
                                                                          : static_cast<const void*>(c.branch);
    Q& q = at[key];
    q.moment = vector3::Add(q.moment, vector3::Cross(load.position, force));
    q.force = vector3::Add(q.force, force);
  }
  // each axis's sums from each node out (the fruit beyond it, on it and on its axes)
  struct Sums {
    std::vector<Vec3> moments, forces;
  };
  std::map<const Branch*, Sums> sums;
  const std::set<const Branch*> live(branches.begin(), branches.end());
  for (size_t bi = branches.size(); bi-- > 0;) {
    const Branch* br = branches[bi];
    const int n = static_cast<int>(br->nodes.size());
    Sums axisSums{std::vector<Vec3>(size_t(n)), std::vector<Vec3>(size_t(n))};
    std::map<int, Q> kids;
    for (const Child& ch : br->children) {
      if (!live.contains(ch.branch)) continue;
      auto it = sums.find(ch.branch);
      if (it == sums.end()) continue;
      const int i = static_cast<int>(js::Min(n - 1, ch.nodeIdx));
      Q& q = kids[i];
      q.moment = vector3::Add(q.moment, it->second.moments[0]);
      q.force = vector3::Add(q.force, it->second.forces[0]);
    }
    Vec3 sA{}, sB{};
    for (int i = n - 1; i >= 0; i--) {
      auto qi = at.find(br->nodes[size_t(i)]);
      auto ki = kids.find(i);
      if (qi != at.end()) {
        sA = vector3::Add(sA, qi->second.moment);
        sB = vector3::Add(sB, qi->second.force);
      }
      if (ki != kids.end()) {
        sA = vector3::Add(sA, ki->second.moment);
        sB = vector3::Add(sB, ki->second.force);
      }
      axisSums.moments[size_t(i)] = sA;
      axisSums.forces[size_t(i)] = sB;
    }
    sums[br] = std::move(axisSums);
  }
  // the share of each segment's turn the past crops set in its wood
  auto setShare = [&](const Node* nd) {
    const double n = js::Max(0, ageYears - js::Max(js::OrElse(nd->formedAt, 0), 0.45 * yearsToMaturity));
    return CROP_SET_MAX * (1 - js::Exp(-n / CROP_SET_YEARS));
  };
  const Rigid identity;
  double maxTurn = 0;
  for (Branch* br : branches) {
    const Params& c = orderSettings(settingsOrder(*br));
    const double elasticModulus = js::Max(1e6, c.stemModulusGPa * 1e9 * gmE);
    const Sums& axisSums = sums[br];
    Vec3 summedTurn{};
    Rigid fullMotion = identity, permanentMotion = identity;
    if (br->parentBr && br->parentBr->nodes[size_t(br->parentIdx)]->hasLb) {
      const Node* pn = br->parentBr->nodes[size_t(br->parentIdx)];
      summedTurn = pn->lbOm;
      fullMotion = pn->fullCropMotion;
      permanentMotion = pn->setCropMotion;
    }
    for (size_t i = 0; i < br->nodes.size(); i++) {
      Node* nd = br->nodes[i];
      if (nd->supported) {
        summedTurn = {0, 0, 0};
        fullMotion = identity;
        permanentMotion = identity;
      }
      nd->hasLb = true;
      nd->fullCropMotion = fullMotion;
      nd->setCropMotion = permanentMotion;
      nd->lbOm = summedTurn;
      if (i + 1 >= br->nodes.size()) break;
      // the segment to the next node carries everything from that node on
      const Vec3 x = nd->pos, moment = vector3::Sub(axisSums.moments[i + 1], vector3::Cross(x, axisSums.forces[i + 1]));
      const Vec3 bendingMoment = vector3::Sub(moment, vector3::Scale(nd->dir, vector3::Dot(moment, nd->dir))); // twist left out
      const double r = js::Max(1e-4, nd->radius), segL = vector3::Len(vector3::Sub(br->nodes[i + 1]->pos, x));
      Vec3 d = vector3::Scale(bendingMoment, segL / (elasticModulus * js::PI * r * r * r * r / 4));
      const double now = vector3::Len(summedTurn), dl = vector3::Len(d);
      if (now + dl > 0.6) d = vector3::Scale(d, js::Max(0, 0.6 - now) / js::Max(1e-12, dl));
      summedTurn = vector3::Add(summedTurn, d);
      const double sh = setShare(nd);
      permanentMotion = TurnAbout(permanentMotion, vector3::Scale(d, sh), x);
      fullMotion = TurnAbout(fullMotion, vector3::Scale(d, 1 + sh), x);
      maxTurn = js::Max(maxTurn, vector3::Len(summedTurn));
    }
  }
  hasLoadBend = true;
  cropMaxTurn = maxTurn;

  // A point along a branch moves as the wood there does: between its segment's two
  // nodes' moves by where it lies along it. A carrier node stands for its branch near it.
  struct At {
    const Branch* br;
    int i;
  };
  std::map<const Node*, At> nodeAt;
  for (const Branch* br : branches)
    for (size_t i = 0; i < br->nodes.size(); i++) nodeAt[br->nodes[i]] = {br, static_cast<int>(i)};
  auto alongBranch = [&](const Branch* br, int i0, int i1, const Vec3& p) -> std::optional<Seg> {
    const std::vector<Node*>& nodes = br->nodes;
    const int nN = static_cast<int>(nodes.size());
    if (nN < 2) return Seg{nodes[0], nodes[0], 0, -1, false};
    std::optional<Seg> best;
    double bd = js::POSITIVE_INFINITY;
    int bj = -1;
    const int j0 = static_cast<int>(js::Max(0, i0)), j1 = static_cast<int>(js::Min(nN - 1, i1));
    for (int j = j0; j < j1; j++) {
      const Vec3& x = nodes[size_t(j)]->pos;
      const Vec3& y = nodes[size_t(j + 1)]->pos;
      const double e0 = y[0] - x[0], e1 = y[1] - x[1], e2 = y[2] - x[2];
      const double ee = e0 * e0 + e1 * e1 + e2 * e2, q0 = p[0] - x[0], q1 = p[1] - x[1], q2 = p[2] - x[2];
      const double u = ee > 0 ? Clamp((q0 * e0 + q1 * e1 + q2 * e2) / ee, 0, 1) : 0;
      const double r0 = q0 - e0 * u, r1 = q1 - e1 * u, r2 = q2 - e2 * u, dd = r0 * r0 + r1 * r1 + r2 * r2;
      if (dd < bd) {
        bd = dd;
        bj = j;
        best = Seg{nodes[size_t(j)], nodes[size_t(j + 1)], u, -1, false};
      }
    }
    if (best) {
      best->j = bj;
      best->edge = (bj == j0 && best->u == 0 && j0 > 0) || (bj == j1 - 1 && best->u == 1 && j1 < nN - 1);
    }
    return best;
  };
  // foliage on a branch: looked for first near the last one's segment, and along the whole
  // branch when that lands on the window's edge
  std::map<const Branch*, int> lastSeg;
  auto onBranch = [&](const Branch* br, const Vec3& p) -> std::optional<Seg> {
    auto h = lastSeg.find(br);
    std::optional<Seg> seg;
    if (h != lastSeg.end()) seg = alongBranch(br, h->second - 2, h->second + 3, p);
    if (!seg || seg->edge) seg = alongBranch(br, 0, static_cast<int>(br->nodes.size()), p);
    if (seg) {
      if (seg->j >= 0)
        lastSeg[br] = seg->j;
      else
        lastSeg.erase(br);
    }
    return seg;
  };
  // stops where its path meets the ground, or the floor
  auto held = [&](const Vec3& p, const Vec3& to, double floor) -> Vec3 {
    const double hp = heightOf(p), ht = heightOf(to);
    return ht < floor && hp >= floor ? vector3::Add(p, vector3::Scale(vector3::Sub(to, p), (hp - floor) / (hp - ht))) : to;
  };
  struct Bend {
    Vec3 s, lo;
  };
  auto bendOf = [&](int32_t carId, const Vec3& p, double floor) -> std::optional<Bend> {
    if (carId < 0) return std::nullopt;
    const Car& car = cars[size_t(carId)];
    std::optional<Seg> seg;
    if (car.hasAt) {
      if (car.node->hasLb) seg = Seg{car.node, car.node, 0, -1, false};
    } else if (car.branch)
      seg = onBranch(car.branch, p);
    else {
      auto w = nodeAt.find(car.node);
      if (w != nodeAt.end()) seg = alongBranch(w->second.br, w->second.i - 1, w->second.i + 1, p);
    }
    if (!seg || !seg->a->hasLb) return std::nullopt;
    const Vec3 q = car.hasAt ? car.basePoint : p;
    const double q0 = q[0], q1 = q[1], q2 = q[2], u = seg->u, v = 1 - u;
    auto moved = [&](const Rigid& startMotion, const Rigid& endMotion) -> Vec3 {
      const Mat3 &startRotation = startMotion.rotation, &endRotation = endMotion.rotation;
      const Vec3 &tA = startMotion.translation, &tB = endMotion.translation;
      return {p[0] + v * (startRotation[0] * q0 + startRotation[1] * q1 + startRotation[2] * q2 + tA[0]) + u * (endRotation[0] * q0 + endRotation[1] * q1 + endRotation[2] * q2 + tB[0]) - q0,
              p[1] + v * (startRotation[3] * q0 + startRotation[4] * q1 + startRotation[5] * q2 + tA[1]) + u * (endRotation[3] * q0 + endRotation[4] * q1 + endRotation[5] * q2 + tB[1]) - q1,
              p[2] + v * (startRotation[6] * q0 + startRotation[7] * q1 + startRotation[8] * q2 + tA[2]) + u * (endRotation[6] * q0 + endRotation[7] * q1 + endRotation[8] * q2 + tB[2]) - q2};
    };
    const Vec3 s = held(p, moved(seg->a->setCropMotion, seg->b->setCropMotion), floor), f = held(p, moved(seg->a->fullCropMotion, seg->b->fullCropMotion), floor);
    return Bend{s, {f[0] - s[0], f[1] - s[1], f[2] - s[2]}};
  };
  auto sl3 = [](const std::vector<double>& a, uint32_t v) { return Vec3{a[v * 3], a[v * 3 + 1], a[v * 3 + 2]}; };

  // the meshes: every vertex by its carrier (a growth origin by its own place)
  for (MeshBuf* b : {&wood, leaves, repro}) {
    const std::vector<MeshBuf::CarRun>& runs = b->carRuns;
    std::vector<double> lo(size_t(b->count) * 3, 0.0);
    for (size_t r = 0; r < runs.size(); r++) {
      const uint32_t end = r + 1 < runs.size() ? runs[r + 1].firstVertex : b->count;
      if (runs[r].car < 0) continue;
      for (uint32_t v = runs[r].firstVertex; v < end; v++) {
        const auto m = bendOf(runs[r].car, sl3(b->pos, v), 0);
        const auto mO = b->hasOrg ? bendOf(runs[r].car, sl3(b->org, v), 0) : std::nullopt;
        if (m)
          for (int a = 0; a < 3; a++) {
            b->pos[v * 3 + a] = m->s[size_t(a)];
            lo[v * 3 + a] = m->lo[size_t(a)];
          }
        if (mO)
          for (int a = 0; a < 3; a++) b->org[v * 3 + a] = mO->s[size_t(a)];
      }
    }
    b->cropOffsets = std::move(lo);
    b->hasLo = true;
  }
  // the tubes: a point moves as its node
  {
    std::vector<float>& points = tubes.points;
    std::vector<float> lo(tubePointNode.size() * 3, 0.0f);
    bool any = false;
    auto apply = [](const Rigid& motion, const Vec3& p) -> Vec3 {
      return {motion.rotation[0] * p[0] + motion.rotation[1] * p[1] + motion.rotation[2] * p[2] + motion.translation[0], motion.rotation[3] * p[0] + motion.rotation[4] * p[1] + motion.rotation[5] * p[2] + motion.translation[1],
              motion.rotation[6] * p[0] + motion.rotation[7] * p[1] + motion.rotation[8] * p[2] + motion.translation[2]};
    };
    for (size_t j = 0; j < tubePointNode.size(); j++) {
      const Node* nd = tubePointNode[j];
      if (!nd || !nd->hasLb) continue;
      const size_t o = j * TUBE_POINT_STRIDE;
      const Vec3 p{points[o], points[o + 1], points[o + 2]}, n{points[o + 3], points[o + 4], points[o + 5]};
      const Vec3 sp = held(p, apply(nd->setCropMotion, p), 0), fp = held(p, apply(nd->fullCropMotion, p), 0);
      const Mat3& rotation = nd->setCropMotion.rotation;
      const Vec3 rotatedN = vector3::Norm({rotation[0] * n[0] + rotation[1] * n[1] + rotation[2] * n[2], rotation[3] * n[0] + rotation[4] * n[1] + rotation[5] * n[2], rotation[6] * n[0] + rotation[7] * n[1] + rotation[8] * n[2]});
      for (size_t a = 0; a < 3; a++) {
        points[o + a] = static_cast<float>(sp[a]);
        points[o + 3 + a] = static_cast<float>(rotatedN[a]);
        lo[j * 3 + a] = static_cast<float>(fp[a] - sp[a]);
        if (lo[j * 3 + a] != 0) any = true;
      }
    }
    if (any) {
      tubes.cropOffsets = std::move(lo);
      tubes.hasLo = true;
    }
  }
  // the instance sets: an instance only moves, so its origin stops where its lowest point
  // would meet the ground (the corners of its shape's box, through its axes)
  auto bendSet = [&](const MeshBuf* tmpl, int n, std::vector<double>& inst, const std::vector<double>& life,
                     const std::vector<int32_t>& car, std::vector<double>& loOut) {
    loOut.assign(size_t(n) * 3, 0.0);
    const std::vector<double>* tp = tmpl ? &tmpl->pos : nullptr;
    Vec3 lo3{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi3{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    if (tp)
      for (size_t i = 0; i < tp->size(); i += 3)
        for (size_t a = 0; a < 3; a++) {
          lo3[a] = js::Min(lo3[a], (*tp)[i + a]);
          hi3[a] = js::Max(hi3[a], (*tp)[i + a]);
        }
    for (int j = 0; j < n; j++) {
      const size_t o = size_t(j) * LEAF_INST_STRIDE;
      const Vec3 pj{inst[o], inst[o + 1], inst[o + 2]};
      double floor = 0;
      if (tp && !tp->empty()) {
        const double hx = heightOf({inst[o + 3], inst[o + 4], inst[o + 5]}), hy = heightOf({inst[o + 6], inst[o + 7], inst[o + 8]}),
                     hz = heightOf({inst[o + 9], inst[o + 10], inst[o + 11]});
        const double reach = js::Min(hx * lo3[0], hx * hi3[0]) + js::Min(hy * lo3[1], hy * hi3[1]) + js::Min(hz * lo3[2], hz * hi3[2]);
        floor = Clamp(-reach, 0, js::Max(0, heightOf(pj)));
      }
      // one gone by the age isn't bent, nor does it move the carrier search
      if (car.empty() || (!life.empty() && life[size_t(2 * j + 1)] <= ageYears)) continue;
      const auto m = bendOf(car[size_t(j)], pj, floor);
      if (m)
        for (size_t a = 0; a < 3; a++) {
          inst[o + a] = m->s[a];
          loOut[size_t(j) * 3 + a] = m->lo[a];
        }
    }
  };
  for (LeafSet& st : leafSets) {
    bendSet(st.lods.empty() ? nullptr : st.lods.data(), st.instanceCount, st.inst, st.life, st.car, st.cropOffsets);
    st.hasLo = true;
  }
  for (ReproSet& st : reproSets) {
    bendSet(&st.tmpl, st.instanceCount, st.inst, st.life, st.car, st.cropOffsets);
    st.hasLo = true;
  }
  for (ClusterSet& st : clusterSets) { // a cluster template has no pos of its own: no floor
    bendSet(nullptr, st.instanceCount, st.inst, st.life, st.car, st.cropOffsets);
    st.hasLo = true;
  }
  // axis organs (leaves, tendrils; not one gone by the age): their base's segment and its
  // nodes' transforms round it, for BendMesh
  auto nodeBend = [](const Node* nd, std::vector<double>& out) {
    out.insert(out.end(), nd->pos.begin(), nd->pos.end());
    if (nd->hasLb) {
      out.insert(out.end(), nd->setCropMotion.rotation.begin(), nd->setCropMotion.rotation.end());
      out.insert(out.end(), nd->setCropMotion.translation.begin(), nd->setCropMotion.translation.end());
      out.insert(out.end(), nd->fullCropMotion.rotation.begin(), nd->fullCropMotion.rotation.end());
      out.insert(out.end(), nd->fullCropMotion.translation.begin(), nd->fullCropMotion.translation.end());
    } else
      out.insert(out.end(), 24, js::NOT_A_NUMBER);
  };
  for (const auto& osp : bladeOrgans) {
    OrganSet& os = *osp;
    if (!os.axis) continue;
    for (Organ& o : os.organs) {
      if (o.car < 0) continue;
      const Car& car = cars[size_t(o.car)];
      if (!car.branch || car.hasAt || (o.life && (*o.life)[1] <= ageYears)) continue;
      const Vec3 p = os.kind == OrganKind::Tendril ? o.pos : o.hasRk ? OrganBase(os, o, age)
                                                                     : o.base[0];
      const auto seg = onBranch(car.branch, p);
      if (!seg || !seg->a->hasLb) continue;
      const std::vector<Node*>& nodes = car.branch->nodes;
      const int j0 = static_cast<int>(js::Max(0, seg->j - 2)), j1 = static_cast<int>(js::Min(static_cast<int>(nodes.size()) - 1, seg->j + 3));
      o.bend.clear();
      o.hasBend = true;
      for (int j = j0; j <= j1; j++) nodeBend(nodes[size_t(j)], o.bend);
    }
  }
}

} // namespace verdant

namespace verdant {

namespace {
// a fruit's size (0..1) at phase ph of the year, from its timeline
double FruitSize(const Timeline& timeline, double ph) {
  auto ramp = [&](double a, double b) { return b > a ? Clamp((ph - a) / (b - a), 0, 1) : (ph >= a ? 1.0 : 0.0); };
  return ph >= timeline[3] ? 0 : ramp(timeline[0], timeline[1]);
}
} // namespace

void Grower::finish() {
  taproot();
  // a simple trunk or bounding collider
  double maxY = 0.5, maxR = 0.2;
  for (size_t i = 0; i < wood.pos.size(); i += 3) {
    maxY = js::Max(maxY, wood.pos[i + 1]);
    maxR = js::Max(maxR, js::Hypot(wood.pos[i], wood.pos[i + 2]));
  }
  for (const ClusterSet& st : clusterSets) {
    const ClusterTemplate& t = (*clusterCtx->pool)[size_t(st.tmpl)];
    for (int j = 0; j < st.instanceCount; j++) {
      const size_t o = size_t(j) * LEAF_INST_STRIDE;
      const std::vector<double>& instances = st.inst;
      const double sc = js::Hypot(instances[o + 3], instances[o + 4], instances[o + 5]) * t.bound;
      maxY = js::Max(maxY, instances[o + 1] + sc);
      maxR = js::Max(maxR, js::Hypot(instances[o], instances[o + 2]) + sc);
    }
  }
  if (wood.count == 0)
    for (size_t i = 0; i < leaves->pos.size(); i += 3) {
      maxY = js::Max(maxY, leaves->pos[i + 1]);
      maxR = js::Max(maxR, js::Hypot(leaves->pos[i], leaves->pos[i + 2]));
    }
  const bool isTrunkCap = !branches.empty() && cfg.stemCount == 1 && effProst < 0.2;
  collider = isTrunkCap ? Collider{true, js::Max(0.12, effR * 1.15), js::Min(maxY, effH * 0.85)}
                        : Collider{false, js::Max(0.25, maxR * 0.85), maxY};

  // Playback: the instances gone by the age move apart (st.gone), so the set itself is
  // the plant at the age
  for (LeafSet& st : leafSets) {
    const std::vector<double>& lifetimes = st.life;
    if (lifetimes.empty() || !st.instanceCount) continue;
    int goneN = 0;
    for (int j = 0; j < st.instanceCount; j++)
      if (lifetimes[size_t(2 * j + 1)] <= ageYears) goneN++;
    if (!goneN) continue;
    LeafSet::Gone keep, gone;
    std::vector<int32_t> keepCar;
    keep.hasLo = gone.hasLo = st.hasLo;
    for (int j = 0; j < st.instanceCount; j++) {
      const auto instanceIndex = size_t(j);
      LeafSet::Gone& to = lifetimes[2 * instanceIndex + 1] <= ageYears ? gone : keep;
      to.inst.insert(to.inst.end(), st.inst.begin() + long(instanceIndex * LEAF_INST_STRIDE), st.inst.begin() + long((instanceIndex + 1) * LEAF_INST_STRIDE));
      to.timeline.insert(to.timeline.end(), st.timeline.begin() + long(instanceIndex * 4), st.timeline.begin() + long(instanceIndex * 4 + 4));
      to.life.insert(to.life.end(), {lifetimes[2 * instanceIndex], lifetimes[2 * instanceIndex + 1]});
      if (to.hasLo) to.cropOffsets.insert(to.cropOffsets.end(), st.cropOffsets.begin() + long(instanceIndex * 3), st.cropOffsets.begin() + long(instanceIndex * 3 + 3));
      if (&to == &keep && !st.car.empty()) keepCar.push_back(st.car[instanceIndex]);
      to.instanceCount++;
    }
    st.inst = std::move(keep.inst);
    st.timeline = std::move(keep.timeline);
    st.life = std::move(keep.life);
    if (st.hasLo) st.cropOffsets = std::move(keep.cropOffsets);
    st.car = std::move(keepCar);
    st.instanceCount = keep.instanceCount;
    st.gone = std::move(gone);
  }
  outLeafSets.clear();
  goneLeafSets.clear();
  outReproSets.clear();
  for (size_t i = 0; i < leafSets.size(); i++) {
    const LeafSet& st = leafSets[i];
    if (st.instanceCount > 0)
      outLeafSets.push_back(int(i));
    else if (st.gone && st.gone->instanceCount > 0)
      goneLeafSets.push_back(int(i));
  }
  instTris = 0;
  for (const int i : outLeafSets) instTris += (double(leafSets[size_t(i)].lods[0].idx.size()) / 3) * leafSets[size_t(i)].instanceCount;
  for (size_t i = 0; i < reproSets.size(); i++)
    if (reproSets[i].instanceCount > 0 && reproSets[i].tmpl.count > 0) outReproSets.push_back(int(i));
  for (const ClusterSet& st : clusterSets) {
    const ClusterTemplate& t = (*clusterCtx->pool)[size_t(st.tmpl)];
    instTris += (double(t.wood.idx.size() + t.levels[0].idx.size()) / 3) * st.instanceCount;
  }
  for (const int i : outReproSets) instTris += (double(reproSets[size_t(i)].tmpl.idx.size()) / 3) * reproSets[size_t(i)].instanceCount;
  // the crop's weight over the year (64 steps, 0 .. 1 of its full mass): each fruit's mass
  // grows as its size cubed and goes when it falls
  if (hasLoadBend) {
    // kept from the bend; vertices and instances added since don't move
    for (MeshBuf* b : {&wood, leaves, repro}) {
      b->cropOffsets.resize(std::max(b->cropOffsets.size(), size_t(b->count) * 3), 0.0);
      b->hasLo = true;
    }
    for (const int i : outLeafSets) {
      LeafSet& st = leafSets[size_t(i)];
      st.cropOffsets.resize(std::max(st.cropOffsets.size(), size_t(st.instanceCount) * 3), 0.0);
      st.hasLo = true;
    }
    for (ClusterSet& st : clusterSets) {
      st.cropOffsets.resize(std::max(st.cropOffsets.size(), size_t(st.instanceCount) * 3), 0.0);
      st.hasLo = true;
    }
    for (const int i : outReproSets) {
      ReproSet& st = reproSets[size_t(i)];
      st.cropOffsets.resize(std::max(st.cropOffsets.size(), size_t(st.instanceCount) * 3), 0.0);
      st.hasLo = true;
    }
    double total = 0;
    for (const Load& load : loads) total += load.mass;
    cropLoad.clear();
    for (int k = 0; k < 64; k++) {
      const double ph = k / 64.0;
      double w = 0;
      for (const Load& load : loads) {
        const double sz = FruitSize(load.timeline, ph);
        w += load.mass * sz * sz * sz;
      }
      cropLoad.push_back(total > 0 ? w / total : 0);
    }
    hasCropLoad = true;
    cropMassKg = 0;
    for (const Load& load : loads) cropMassKg += load.mass;
  }
  seasonKeys = {0, cfg.leafAutumnTime * (1 / 2.2) / 0.42, cfg.leafAutumnTime, cfg.leafAutumnTime + 0.36};
  double woodAxes = 0;
  for (const Branch* br : branches)
    if (!skipCluster(*br)) woodAxes++;
  for (const Branch* br : aerialRoots)
    if (!skipCluster(*br)) woodAxes++;
  stats = {double(wood.idx.size() + leaves->idx.size() + repro->idx.size()) / 3 + instTris + organTris, double(branches.size()), leafCount, woodAxes};
}

} // namespace verdant
