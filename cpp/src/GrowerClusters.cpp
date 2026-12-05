// Twig clusters: a tree's small twigs and their foliage are cut into clusters; a reference
// tree of the same settings bakes a pool of them into their own frames, and a plant grown
// with the pool draws each of its clusters as an instance of the nearest template.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"

namespace verdant {

namespace {
constexpr int LEAF_INST_STRIDE = 22;
constexpr double CLUSTER_SCALE_MIN = 0.8, CLUSTER_SCALE_MAX = 1.25;
constexpr double CLUSTER_REF_SEED = 0x5EEDC1;

Vec3 Sl3(const std::vector<double>& a, uint32_t v) { return {a[v * 3], a[v * 3 + 1], a[v * 3 + 2]}; }

double DescDist(const std::array<double, 8>& a, const std::array<double, 8>& b) {
  double d = 0;
  for (size_t i = 0; i < a.size(); i++) d += (a[i] - b[i]) * (a[i] - b[i]);
  return d;
}

// a point and a direction in a cluster's frame (origin at its base, 1 its size)
struct Frame {
  const ClusterDesc& c;
  double inv;
  Vec3 local(const Vec3& p) const {
    const Vec3 d = vector3::Sub(p, c.base);
    return {vector3::Dot(d, c.right) * inv, vector3::Dot(d, c.upward) * inv, vector3::Dot(d, c.heading) * inv};
  }
  Vec3 localN(const Vec3& n) const { return {vector3::Dot(n, c.right), vector3::Dot(n, c.upward), vector3::Dot(n, c.heading)}; }
};

// One cluster in its frame
ClusterTemplate BakeCluster(const Grower& referenceTree, const Branch* root) {
  const ClusterDesc& c = *root->cluster;
  const Frame fr{c, 1 / c.size};
  auto copyRanges = [&](MeshBuf& out, const MeshBuf& src, const std::vector<RecRange>& ranges) {
    for (const RecRange& rg : ranges) {
      const uint32_t base = out.count;
      for (uint32_t v = rg.from.vertexCount; v < rg.until.vertexCount; v++) {
        if (src.hasTl)
          out.tlNow = Timeline{src.timelines[v * 4], src.timelines[v * 4 + 1], src.timelines[v * 4 + 2], src.timelines[v * 4 + 3]};
        else
          out.tlNow.reset();
        out.vert(fr.local(Sl3(src.pos, v)), fr.localN(Sl3(src.norm, v)), src.uv[v * 2], src.uv[v * 2 + 1], ColAt(src, v), Sl3(src.wind, v),
                 src.order[v], src.occlusion[v]);
        out.tlNow.reset();
      }
      for (size_t i = rg.from.indexCount; i < rg.until.indexCount; i++) out.idx.push_back(base + src.idx[i] - rg.from.vertexCount);
    }
  };
  ClusterTemplate t;
  for (const Branch* b : c.sub) copyRanges(t.wood, referenceTree.wood, b->recW);
  // the cluster's leaf instances: [set, first, end) per branch and pass
  struct Run {
    const Grower::LeafSet* st;
    size_t a, z;
  };
  std::vector<Run> runs;
  for (const Branch* b : c.sub)
    for (const RecRange& rg : b->recF)
      for (size_t k = 0; k < rg.until.leafSetSizes.size(); k++) {
        const size_t a = (k < rg.from.leafSetSizes.size() ? rg.from.leafSetSizes[k] : 0) / LEAF_INST_STRIDE, z = rg.until.leafSetSizes[k] / LEAF_INST_STRIDE;
        if (z > a) runs.push_back({&referenceTree.leafSets[k], a, z});
      }
  double nBlade = 0, nNeedle = 0, sizeSum = 0;
  for (const Run& r : runs) {
    const auto n = static_cast<double>(r.z - r.a);
    if (!IsUndef(r.st->needleW)) {
      nNeedle += n;
      sizeSum += r.st->needleW * n;
    } else {
      nBlade += n;
      for (size_t j = r.a; j < r.z; j++) {
        const size_t o = j * LEAF_INST_STRIDE;
        sizeSum += js::Hypot(r.st->inst[o + 9], r.st->inst[o + 10], r.st->inst[o + 11]) * js::OrElse(r.st->lodSize, 1);
      }
    }
  }
  t.needles = nNeedle > nBlade;
  for (int level = 0; level < 5; level++) { // BLADE_LOD_ROWS, NEEDLE_LOD_STEPS: 5 each
    MeshBuf m;
    for (const Branch* b : c.sub) copyRanges(m, *referenceTree.leaves, b->recF);
    for (const Run& r : runs) {
      const MeshBuf* tm = nullptr;
      for (int l = std::min(level, static_cast<int>(r.st->lods.size()) - 1); l >= 0 && !tm; l--)
        if (!r.st->lods[size_t(l)].idx.empty()) tm = &r.st->lods[size_t(l)];
      if (!tm) tm = r.st->lods.data();
      for (size_t j = r.a; j < r.z; j++) ExpandLeafInstance(m, *tm, r.st->inst, j * LEAF_INST_STRIDE, &c, &r.st->timeline, j * 4);
    }
    t.levels.push_back(std::move(m));
  }
  for (const MeshBuf* m : {&t.wood, t.levels.data()})
    for (uint32_t v = 0; v < m->count; v++) t.bound = js::Max(t.bound, js::Hypot(m->pos[v * 3], m->pos[v * 3 + 1], m->pos[v * 3 + 2]));
  // its flower and fruit sites, each with last year's place, in the frame
  auto siteLocal = [&](const Grower::Site& st) {
    ClusterTemplate::SiteL o;
    o.pos = fr.local(st.pos);
    o.dir = fr.localN(st.dir);
    o.wind = st.wind;
    o.order = st.order;
    o.occlusion = st.occlusion;
    if (st.stem) o.stem = Grower::Stem{fr.local(st.stem->pos), fr.localN(st.stem->dir), st.stem->radius * fr.inv};
    return o;
  };
  for (const Grower::SiteCand& sc : referenceTree.siteCands)
    if (sc.root == root) t.sites.push_back({siteLocal(sc.site), siteLocal(sc.lastYear)});
  t.lodSize = (nBlade + nNeedle) != 0 ? (sizeSum / (nBlade + nNeedle)) * fr.inv : 0;
  t.desc = DescribeCluster(c);
  t.size = c.size;
  t.baseRadius = c.baseRadius;
  t.dir0 = fr.localN(c.dir0);
  return t;
}

// A frame turned by the least rotation that takes a direction given in it onto a world one
std::array<Vec3, 3> TurnFrame(const Vec3& right, const Vec3& up, const Vec3& heading, const Vec3& local, const Vec3& to) {
  const Vec3 from = vector3::Norm(vector3::Add(vector3::Add(vector3::Scale(right, local[0]), vector3::Scale(up, local[1])), vector3::Scale(heading, local[2])));
  const Vec3 b = vector3::Norm(to), ax = vector3::Cross(from, b);
  const double s = vector3::Len(ax), co = Clamp(vector3::Dot(from, b), -1, 1);
  if (s < 1e-9) return {right, up, heading};
  const double ang = js::Atan2(s, co);
  const Vec3 axis = vector3::Scale(ax, 1 / s);
  return {vector3::RotAxis(right, axis, ang), vector3::RotAxis(up, axis, ang), vector3::RotAxis(heading, axis, ang)};
}
} // namespace

std::array<double, 8> DescribeCluster(const ClusterDesc& c) {
  const Vec3 d = {vector3::Dot(c.dir0, c.right), vector3::Dot(c.dir0, c.upward), vector3::Dot(c.dir0, c.heading)};
  return {js::Log(js::Max(1e-6, c.size)) * 3, (c.baseRadius / js::Max(1e-6, c.size)) * 20, c.tilt, c.age, c.light, d[0] * 2, d[1] * 2, d[2] * 2};
}

void ExpandLeafInstance(MeshBuf& out, const MeshBuf& t, const std::vector<double>& instances, size_t o, const ClusterDesc* frame,
                        const std::vector<double>* timelines, size_t to) {
  const uint32_t base = out.count;
  const std::optional<Timeline> keepTl = out.tlNow;
  if (timelines && !timelines->empty()) out.tlNow = Timeline{(*timelines)[to], (*timelines)[to + 1], (*timelines)[to + 2], (*timelines)[to + 3]};
  const double bx = instances[o + 12], by = instances[o + 13], th = instances[o + 14], nb = instances[o + 15];
  const double frInv = frame ? 1 / frame->size : 0;
  for (uint32_t v = 0; v < t.count; v++) {
    const auto q = BendLeafVertex(t.pos[v * 3], t.pos[v * 3 + 1], t.pos[v * 3 + 2], t.norm[v * 3], t.norm[v * 3 + 1], t.norm[v * 3 + 2], bx, by, th);
    Vec3 wp, wn0;
    for (size_t a = 0; a < 3; a++) {
      wp[a] = instances[o + a] + instances[o + 3 + a] * q[0] + instances[o + 6 + a] * q[1] + instances[o + 9 + a] * q[2];
      wn0[a] = instances[o + 3 + a] * q[3] + instances[o + 6 + a] * q[4] + instances[o + 9 + a] * q[5];
    }
    const Vec3 wn = vector3::Norm(vector3::Lerp(vector3::Norm(wn0), {0, 1, 0}, nb));
    out.vert(frame ? Frame{*frame, frInv}.local(wp) : wp, frame ? Frame{*frame, frInv}.localN(wn) : wn, t.uv[v * 2], t.uv[v * 2 + 1], color3::Scale(ColAt(t, v), instances[o + 16]),
             {instances[o + 19], Clamp(instances[o + 20] + t.wind[v * 3 + 1], 0, 1), instances[o + 21]}, instances[o + 17], instances[o + 18] * t.occlusion[v]);
  }
  for (const uint32_t i : t.idx) out.idx.push_back(base + i);
  out.tlNow = keepTl;
}

std::vector<ClusterTemplate> BakeClusterPool(const Grower& ref, int count) {
  const std::vector<Branch*>& roots = ref.clusterRoots;
  std::vector<ClusterTemplate> pool;
  if (roots.empty()) return pool;
  std::vector<std::array<double, 8>> descriptions;
  descriptions.reserve(roots.size());
  for (const Branch* r : roots) descriptions.push_back(DescribeCluster(*r->cluster));
  std::array<double, 8> mean{};
  for (size_t i = 0; i < 8; i++) {
    double a = 0;
    for (const auto& d : descriptions) a += d[i];
    mean[i] = a / static_cast<double>(descriptions.size());
  }
  size_t first = 0;
  for (size_t i = 1; i < descriptions.size(); i++)
    if (DescDist(descriptions[i], mean) < DescDist(descriptions[first], mean)) first = i;
  std::vector<size_t> picked{first};
  std::vector<double> minD;
  minD.reserve(descriptions.size());
  for (const auto& d : descriptions) minD.push_back(DescDist(d, descriptions[first]));
  while (picked.size() < std::min(static_cast<size_t>(count), descriptions.size())) {
    size_t best = 0;
    for (size_t i = 1; i < descriptions.size(); i++)
      if (minD[i] > minD[best]) best = i;
    if (!(minD[best] > 0)) break;
    picked.push_back(best);
    for (size_t i = 0; i < descriptions.size(); i++) minD[i] = js::Min(minD[i], DescDist(descriptions[i], descriptions[best]));
  }
  for (const size_t i : picked) pool.push_back(BakeCluster(ref, roots[i]));
  return pool;
}

Vec3 Grower::ClusterInst::local(const Vec3& p) const {
  const Vec3 d = vector3::Sub(p, base);
  return {vector3::Dot(d, right) / scale, vector3::Dot(d, upward) / scale, vector3::Dot(d, heading) / scale};
}
Vec3 Grower::ClusterInst::dir(const Vec3& q) const {
  return vector3::Add(vector3::Add(vector3::Scale(right, q[0]), vector3::Scale(upward, q[1])), vector3::Scale(heading, q[2]));
}
Vec3 Grower::ClusterInst::world(const Vec3& q) const { return vector3::Add(base, vector3::Scale(dir(q), scale)); }

// Each cluster as an instance of its nearest template (22 floats, as a leaf's: no bend,
// colour 1, its order, AO 1, the wind sway and phase of its base), its size fitted within
// CLUSTER_SCALE_MIN..MAX, turned so its base leaves the parent along the real twig's
void Grower::placeClusters() {
  if (!clusterCtx || !clusterCtx->pool) return;
  const std::vector<ClusterTemplate>& pool = *clusterCtx->pool;
  std::vector<int> setOf(pool.size(), -1);
  std::vector<ClusterSet> sets;
  for (Branch* br : clusterRoots) {
    const ClusterDesc& c = *br->cluster; // NOLINT(bugprone-unchecked-optional-access): every cluster root has its cluster (cutClusters)
    const auto d = DescribeCluster(c);
    size_t best = 0;
    for (size_t i = 1; i < pool.size(); i++)
      if (DescDist(d, pool[i].desc) < DescDist(d, pool[best].desc)) best = i;
    const ClusterTemplate& t = pool[best];
    const double raw = c.size / t.size, k = Clamp(raw, CLUSTER_SCALE_MIN, CLUSTER_SCALE_MAX), sc = t.size * k;
    const auto turnedFrame = TurnFrame(c.right, c.upward, c.heading, t.dir0, c.dir0);
    ClusterInst& ci = clusterInst[br];
    ci.clusterTemplate = &t;
    ci.scale = sc;
    ci.wind0 = c.wind0;
    ci.base = c.base;
    ci.right = turnedFrame[0];
    ci.upward = turnedFrame[1];
    ci.heading = turnedFrame[2];
    if (setOf[best] < 0) {
      setOf[best] = static_cast<int>(sets.size());
      sets.push_back({});
      sets.back().tmpl = static_cast<int>(best);
    }
    ClusterSet& st = sets[size_t(setOf[best])];
    st.roots.push_back(br);
    const Vec3 rightScaled = vector3::Scale(ci.right, sc), upScaled = vector3::Scale(ci.upward, sc), headingScaled = vector3::Scale(ci.heading, sc);
    st.inst.insert(st.inst.end(), {c.base[0], c.base[1], c.base[2], rightScaled[0], rightScaled[1], rightScaled[2], upScaled[0], upScaled[1], upScaled[2], headingScaled[0], headingScaled[1], headingScaled[2], 0, 0, 0, 0, 1,
                                   static_cast<double>(c.order), 1, c.wind0[0], 0, c.wind0[2]});
    st.instanceCount++;
    st.car.push_back(br->parentBr ? carAt(br->parentBr->nodes[size_t(br->parentIdx)], c.base) : -1);
    clusterDiag.count++;
    clusterDiag.scale.push_back(raw);
    clusterDiag.radius.push_back((t.baseRadius * k) / js::Max(1e-9, c.baseRadius));
    const Vec3 dl = {vector3::Dot(c.dir0, ci.right), vector3::Dot(c.dir0, ci.upward), vector3::Dot(c.dir0, ci.heading)};
    clusterDiag.tilt.push_back(js::Acos(Clamp(vector3::Dot(dl, t.dir0), -1, 1)) * 180 / js::PI);
    clusterDiag.lean.push_back(js::Acos(Clamp(vector3::Dot(ci.upward, c.upward), -1, 1)) * 180 / js::PI);
  }
  // in the pool's order
  for (size_t i = 0; i < pool.size(); i++)
    if (setOf[i] >= 0) clusterSets.push_back(std::move(sets[size_t(setOf[i])]));
  hasPlaced = true;
  // growth playback: a cluster shows from its root axis's start until the axis is shed
  for (ClusterSet& st : clusterSets) {
    for (const Branch* br : st.roots) {
      const Span interval = axisI(*br);
      st.life.insert(st.life.end(), {Clamp(interval[0], 0, ageYears), interval[1] > ageYears ? js::POSITIVE_INFINITY : js::Max(interval[1], interval[0])});
    }
    st.roots.clear();
  }
}

void Grower::grow() {
  skeleton();
  shed();
  roots();
  woodAtAge();
  windSway();
  clustersAndTubes();
  woodMesh();
  foliarOrgans();
  flowersAndFruit();
  cropBend();
  finish();
}

Plant::Plant(const PlantParams& pp, const GrowHooks* hooks) : plantParams(pp) {
  const Params& cfg = pp.cfg;
  if (!(cfg.clusterSizeRatio > 0) || cfg.meristemLayout != MeristemLayout::BranchingAxes) {
    grower = std::make_unique<Grower>(this->plantParams, hooks, nullptr);
    return;
  }
  const double step = Clamp(cfg.clusterAgeStep, 0.02, 1);
  const double ageQ = Clamp(js::Round(Clamp(cfg.ontogenyAge, 0, 1) / step) * step, step, 1);
  refPP = pp;
  refPP.cfg.seed = CLUSTER_REF_SEED;
  refPP.cfg.ontogenyAge = ageQ;
  refPP.cfg.season = 0;
  const uint64_t key = ClusterPoolKey(refPP);
  pool = FindClusterPool(key);
  if (!pool) {
    if (hooks && hooks->onPass) hooks->onPass("cluster pool", 0);
    refCtx.record = true;
    std::vector<ClusterTemplate> baked;
    {
      Grower ref(refPP, nullptr, &refCtx);
      ref.grow();
      baked = BakeClusterPool(ref, static_cast<int>(js::Max(1, js::Round(cfg.clusterTemplates))));
    }
    pool = KeepClusterPool(key, std::move(baked));
    if (hooks && hooks->onClusterPool) hooks->onClusterPool(key, *pool);
  }
  // a reference tree too small to cut has no clusters to give: the plant stays whole
  ctx.pool = pool;
  grower = std::make_unique<Grower>(this->plantParams, hooks, pool->empty() ? nullptr : &ctx);
}

} // namespace verdant
