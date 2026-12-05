// Twig clusters (src/verdant-core.js: clusterDesc ... placeClusters, generatePlant): a
// tree's small twigs and their foliage are cut into clusters; a reference tree of the
// same settings bakes a pool of them into their own frames, and a plant grown with the
// pool draws each of its clusters as an instance of the nearest template.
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
    const Vec3 d = V3::Sub(p, c.p0);
    return {V3::Dot(d, c.R) * inv, V3::Dot(d, c.U) * inv, V3::Dot(d, c.F) * inv};
  }
  Vec3 localN(const Vec3& n) const { return {V3::Dot(n, c.R), V3::Dot(n, c.U), V3::Dot(n, c.F)}; }
};

// One cluster in its frame
ClusterTemplate BakeCluster(const Grower& R, const Branch* root) {
  const ClusterDesc& c = *root->cluster;
  const Frame fr{c, 1 / c.S};
  auto copyRanges = [&](MeshBuf& out, const MeshBuf& src, const std::vector<RecRange>& ranges) {
    for (const RecRange& rg : ranges) {
      const uint32_t base = out.count;
      for (uint32_t v = rg.from.v; v < rg.to.v; v++) {
        if (src.hasTl)
          out.tlNow = Timeline{src.tl[v * 4], src.tl[v * 4 + 1], src.tl[v * 4 + 2], src.tl[v * 4 + 3]};
        else
          out.tlNow.reset();
        out.vert(fr.local(Sl3(src.pos, v)), fr.localN(Sl3(src.norm, v)), src.uv[v * 2], src.uv[v * 2 + 1], ColAt(src, v), Sl3(src.wind, v),
                 src.order[v], src.ao[v]);
        out.tlNow.reset();
      }
      for (size_t i = rg.from.i; i < rg.to.i; i++) out.idx.push_back(base + src.idx[i] - rg.from.v);
    }
  };
  ClusterTemplate t;
  for (const Branch* b : c.sub) copyRanges(t.wood, R.wood, b->recW);
  // the cluster's leaf instances: [set, first, end) per branch and pass
  struct Run {
    const Grower::LeafSet* st;
    size_t a, z;
  };
  std::vector<Run> runs;
  for (const Branch* b : c.sub)
    for (const RecRange& rg : b->recF)
      for (size_t k = 0; k < rg.to.s.size(); k++) {
        const size_t a = (k < rg.from.s.size() ? rg.from.s[k] : 0) / LEAF_INST_STRIDE, z = rg.to.s[k] / LEAF_INST_STRIDE;
        if (z > a) runs.push_back({&R.leafSets[k], a, z});
      }
  double nBlade = 0, nNeedle = 0, sizeSum = 0;
  for (const Run& r : runs) {
    const double n = static_cast<double>(r.z - r.a);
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
  for (int L = 0; L < 5; L++) { // (BLADE_LOD_ROWS, NEEDLE_LOD_STEPS: 5 each)
    MeshBuf m;
    for (const Branch* b : c.sub) copyRanges(m, *R.leaves, b->recF);
    for (const Run& r : runs) {
      const MeshBuf* tm = nullptr;
      for (int l = std::min(L, static_cast<int>(r.st->lods.size()) - 1); l >= 0 && !tm; l--)
        if (!r.st->lods[size_t(l)].idx.empty()) tm = &r.st->lods[size_t(l)];
      if (!tm) tm = &r.st->lods[0];
      for (size_t j = r.a; j < r.z; j++) ExpandLeafInstance(m, *tm, r.st->inst, j * LEAF_INST_STRIDE, &c, &r.st->timeline, j * 4);
    }
    t.levels.push_back(std::move(m));
  }
  for (const MeshBuf* m : {&t.wood, &t.levels[0]})
    for (uint32_t v = 0; v < m->count; v++) t.bound = js::Max(t.bound, js::Hypot(m->pos[v * 3], m->pos[v * 3 + 1], m->pos[v * 3 + 2]));
  // its flower and fruit sites, each with last year's place, in the frame
  auto siteLocal = [&](const Grower::Site& st) {
    ClusterTemplate::SiteL o;
    o.pos = fr.local(st.pos);
    o.dir = fr.localN(st.dir);
    o.wind = st.wind;
    o.order = st.order;
    o.ao = st.ao;
    if (st.stem) o.stem = Grower::Stem{fr.local(st.stem->pos), fr.localN(st.stem->dir), st.stem->r * fr.inv};
    return o;
  };
  for (const Grower::SiteCand& sc : R.siteCands)
    if (sc.root == root) t.sites.push_back({siteLocal(sc.site), siteLocal(sc.ly)});
  t.lodSize = (nBlade + nNeedle) != 0 ? (sizeSum / (nBlade + nNeedle)) * fr.inv : 0;
  t.desc = DescribeCluster(c);
  t.S = c.S;
  t.r0 = c.r0;
  t.dir0 = fr.localN(c.dir0);
  return t;
}

// A frame turned by the least rotation that takes a direction given in it onto a world one
std::array<Vec3, 3> TurnFrame(const Vec3& R, const Vec3& U, const Vec3& F, const Vec3& local, const Vec3& to) {
  const Vec3 from = V3::Norm(V3::Add(V3::Add(V3::Scale(R, local[0]), V3::Scale(U, local[1])), V3::Scale(F, local[2])));
  const Vec3 b = V3::Norm(to), ax = V3::Cross(from, b);
  const double s = V3::Len(ax), co = Clamp(V3::Dot(from, b), -1, 1);
  if (s < 1e-9) return {R, U, F};
  const double ang = js::Atan2(s, co);
  const Vec3 axis = V3::Scale(ax, 1 / s);
  return {V3::RotAxis(R, axis, ang), V3::RotAxis(U, axis, ang), V3::RotAxis(F, axis, ang)};
}
} // namespace

std::array<double, 8> DescribeCluster(const ClusterDesc& c) {
  const Vec3 d = {V3::Dot(c.dir0, c.R), V3::Dot(c.dir0, c.U), V3::Dot(c.dir0, c.F)};
  return {js::Log(js::Max(1e-6, c.S)) * 3, (c.r0 / js::Max(1e-6, c.S)) * 20, c.tilt, c.age, c.light, d[0] * 2, d[1] * 2, d[2] * 2};
}

void ExpandLeafInstance(MeshBuf& out, const MeshBuf& t, const std::vector<double>& I, size_t o, const ClusterDesc* frame,
                        const std::vector<double>* T, size_t to) {
  const uint32_t base = out.count;
  const std::optional<Timeline> keepTl = out.tlNow;
  if (T && !T->empty()) out.tlNow = Timeline{(*T)[to], (*T)[to + 1], (*T)[to + 2], (*T)[to + 3]};
  const double bx = I[o + 12], by = I[o + 13], th = I[o + 14], nb = I[o + 15];
  const double frInv = frame ? 1 / frame->S : 0; // the cluster frame's, when there is one
  for (uint32_t v = 0; v < t.count; v++) {
    const auto q = BendLeafVertex(t.pos[v * 3], t.pos[v * 3 + 1], t.pos[v * 3 + 2], t.norm[v * 3], t.norm[v * 3 + 1], t.norm[v * 3 + 2], bx, by, th);
    Vec3 wp, wn0;
    for (size_t a = 0; a < 3; a++) {
      wp[a] = I[o + a] + I[o + 3 + a] * q[0] + I[o + 6 + a] * q[1] + I[o + 9 + a] * q[2];
      wn0[a] = I[o + 3 + a] * q[3] + I[o + 6 + a] * q[4] + I[o + 9 + a] * q[5];
    }
    const Vec3 wn = V3::Norm(V3::Lerp(V3::Norm(wn0), {0, 1, 0}, nb));
    out.vert(frame ? Frame{*frame, frInv}.local(wp) : wp, frame ? Frame{*frame, frInv}.localN(wn) : wn, t.uv[v * 2], t.uv[v * 2 + 1], C3::Scale(ColAt(t, v), I[o + 16]),
             {I[o + 19], Clamp(I[o + 20] + t.wind[v * 3 + 1], 0, 1), I[o + 21]}, I[o + 17], I[o + 18] * t.ao[v]);
  }
  for (const uint32_t i : t.idx) out.idx.push_back(base + i);
  out.tlNow = keepTl;
}

std::vector<ClusterTemplate> BakeClusterPool(const Grower& ref, int count) {
  const std::vector<Branch*>& roots = ref.clusterRoots;
  std::vector<ClusterTemplate> pool;
  if (roots.empty()) return pool;
  std::vector<std::array<double, 8>> D;
  for (const Branch* r : roots) D.push_back(DescribeCluster(*r->cluster));
  std::array<double, 8> mean{};
  for (size_t i = 0; i < 8; i++) {
    double a = 0;
    for (const auto& d : D) a += d[i];
    mean[i] = a / static_cast<double>(D.size());
  }
  size_t first = 0;
  for (size_t i = 1; i < D.size(); i++)
    if (DescDist(D[i], mean) < DescDist(D[first], mean)) first = i;
  std::vector<size_t> picked{first};
  std::vector<double> minD;
  for (const auto& d : D) minD.push_back(DescDist(d, D[first]));
  while (picked.size() < std::min(static_cast<size_t>(count), D.size())) {
    size_t best = 0;
    for (size_t i = 1; i < D.size(); i++)
      if (minD[i] > minD[best]) best = i;
    if (!(minD[best] > 0)) break;
    picked.push_back(best);
    for (size_t i = 0; i < D.size(); i++) minD[i] = js::Min(minD[i], DescDist(D[i], D[best]));
  }
  for (size_t i : picked) pool.push_back(BakeCluster(ref, roots[i]));
  return pool;
}

Vec3 Grower::ClusterInst::local(const Vec3& p) const {
  const Vec3 d = V3::Sub(p, p0);
  return {V3::Dot(d, R) / sc, V3::Dot(d, U) / sc, V3::Dot(d, F) / sc};
}
Vec3 Grower::ClusterInst::dir(const Vec3& q) const {
  return V3::Add(V3::Add(V3::Scale(R, q[0]), V3::Scale(U, q[1])), V3::Scale(F, q[2]));
}
Vec3 Grower::ClusterInst::world(const Vec3& q) const { return V3::Add(p0, V3::Scale(dir(q), sc)); }

// Each cluster as an instance of its nearest template (22 floats, as a leaf's: no bend,
// colour 1, its order, AO 1, the wind sway and phase of its base), its size fitted within
// CLUSTER_SCALE_MIN..MAX, turned so its base leaves the parent along the real twig's
void Grower::placeClusters() {
  if (!clusterCtx || !clusterCtx->pool) return;
  const std::vector<ClusterTemplate>& pool = *clusterCtx->pool;
  std::vector<int> setOf(pool.size(), -1);
  std::vector<ClusterSet> sets;
  for (Branch* br : clusterRoots) {
    const ClusterDesc& c = *br->cluster;
    const auto d = DescribeCluster(c);
    size_t best = 0;
    for (size_t i = 1; i < pool.size(); i++)
      if (DescDist(d, pool[i].desc) < DescDist(d, pool[best].desc)) best = i;
    const ClusterTemplate& t = pool[best];
    const double raw = c.S / t.S, k = Clamp(raw, CLUSTER_SCALE_MIN, CLUSTER_SCALE_MAX), sc = t.S * k;
    const auto F3 = TurnFrame(c.R, c.U, c.F, t.dir0, c.dir0);
    ClusterInst& ci = clusterInst[br];
    ci.t = &t;
    ci.sc = sc;
    ci.wind0 = c.wind0;
    ci.p0 = c.p0;
    ci.R = F3[0];
    ci.U = F3[1];
    ci.F = F3[2];
    if (setOf[best] < 0) {
      setOf[best] = static_cast<int>(sets.size());
      sets.push_back({});
      sets.back().tmpl = static_cast<int>(best);
    }
    ClusterSet& st = sets[size_t(setOf[best])];
    st.roots.push_back(br);
    const Vec3 Rs = V3::Scale(ci.R, sc), Us = V3::Scale(ci.U, sc), Fs = V3::Scale(ci.F, sc);
    st.inst.insert(st.inst.end(), {c.p0[0], c.p0[1], c.p0[2], Rs[0], Rs[1], Rs[2], Us[0], Us[1], Us[2], Fs[0], Fs[1], Fs[2], 0, 0, 0, 0, 1,
                                   static_cast<double>(c.order), 1, c.wind0[0], 0, c.wind0[2]});
    st.n++;
    st.car.push_back(br->parentBr ? carAt(br->parentBr->nodes[size_t(br->parentIdx)], c.p0) : -1);
    clusterDiag.count++;
    clusterDiag.scale.push_back(raw);
    clusterDiag.radius.push_back((t.r0 * k) / js::Max(1e-9, c.r0));
    const Vec3 dl = {V3::Dot(c.dir0, ci.R), V3::Dot(c.dir0, ci.U), V3::Dot(c.dir0, ci.F)};
    clusterDiag.tilt.push_back(js::Acos(Clamp(V3::Dot(dl, t.dir0), -1, 1)) * 180 / js::PI);
    clusterDiag.lean.push_back(js::Acos(Clamp(V3::Dot(ci.U, c.U), -1, 1)) * 180 / js::PI);
  }
  // (in the pool's order)
  for (size_t i = 0; i < pool.size(); i++)
    if (setOf[i] >= 0) clusterSets.push_back(std::move(sets[size_t(setOf[i])]));
  hasPlaced = true;
  // (growth playback: a cluster shows from its root axis's start until the axis is shed)
  for (ClusterSet& st : clusterSets) {
    for (const Branch* br : st.roots) {
      const Span I = axisI(*br);
      st.life.insert(st.life.end(), {Clamp(I[0], 0, A), I[1] > A ? js::Infinity : js::Max(I[1], I[0])});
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

Plant::Plant(const PlantParams& pp, const GrowHooks* hooks) : pp(pp) {
  const Params& cfg = pp.cfg;
  if (!(cfg.clusterSizeRatio > 0) || cfg.meristemLayout != MeristemLayout::BranchingAxes) {
    g = std::make_unique<Grower>(this->pp, hooks, nullptr);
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
  // (a reference tree too small to cut has no clusters to give: the plant stays whole)
  ctx.pool = pool;
  g = std::make_unique<Grower>(this->pp, hooks, pool->empty() ? nullptr : &ctx);
}

} // namespace verdant
