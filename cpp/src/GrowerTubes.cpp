// The twig-cluster cut, the recorders, and the wood as tubes.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"

namespace verdant {

void FitKeys(const std::vector<double>& xs, const std::vector<double>& rs, double* out) {
  constexpr int K = TUBE_KEYS;
  int n = static_cast<int>(xs.size());
  while (n > 2 && js::Abs(rs[n - 2] - rs[n - 1]) <= 1e-4 * rs[n - 1]) n--;
  auto worst = [&](const std::vector<int>& keep, double stop) {
    double e = 0;
    size_t q = 0;
    for (int j = 1; j < n - 1; j++) {
      while (q + 2 < keep.size() && keep[q + 1] <= j) q++;
      const int a = keep[q], b = keep[q + 1];
      if (j == a || j == b) continue;
      const double d = xs[b] - xs[a], r = d > 1e-12 ? rs[a] + (rs[b] - rs[a]) * (xs[j] - xs[a]) / d : rs[b];
      e = js::Max(e, js::Abs(r - rs[j]) / js::Max(rs[j], 1e-6));
      if (e >= stop) return e;
    }
    return e;
  };
  std::vector<int> keep{0, n - 1};
  auto at = [&](double x) {
    size_t q = 0;
    while (q + 2 < keep.size() && xs[keep[q + 1]] <= x) q++;
    const int a = keep[q], b = keep[q + 1];
    const double d = xs[b] - xs[a];
    return d > 1e-12 ? rs[a] + (rs[b] - rs[a]) * (x - xs[a]) / d : rs[b];
  };
  while (static_cast<int>(keep.size()) < K) {
    double we = 0;
    int wj = -1;
    for (int j = 1; j < n - 1; j++) {
      const double e = js::Abs(at(xs[j]) - rs[j]) / js::Max(rs[j], 1e-6);
      if (e > we) {
        we = e;
        wj = j;
      }
    }
    if (wj < 0 || we < 1e-4) break;
    keep.push_back(wj);
    std::sort(keep.begin(), keep.end(), [](int a, int b) { return a < b; });
  }
  if (static_cast<int>(keep.size()) == K) {
    double best = worst(keep, js::POSITIVE_INFINITY);
    for (int round = 0; round < 3 && best > TUBE_KEY_TRY; round++) {
      bool moved = false;
      for (int m = 1; m < K - 1; m++) {
        int bj = keep[m];
        for (int j = keep[m - 1] + 1; j < keep[m + 1]; j++) {
          if (j == bj) continue;
          keep[m] = j;
          const double e = worst(keep, best);
          if (e < best) {
            best = e;
            bj = j;
            moved = true;
          }
        }
        keep[m] = bj;
      }
      if (!moved) break;
    }
  }
  while (static_cast<int>(keep.size()) < K) keep.push_back(n - 1);
  for (int k = 0; k < K; k++) {
    out[k] = xs[keep[k]];
    out[K + k] = rs[keep[k]];
  }
}

FoliageLight Grower::fieldShown(double x) {
  const std::vector<Branch*> live = branches;
  const std::vector<Branch*>& all = hasTubeAxes ? tubeAxes : live;
  std::vector<std::pair<std::vector<Node*>, double>> keepN;
  std::vector<double> keepT;
  keepN.reserve(all.size());
  for (const Branch* br : all) keepN.emplace_back(br->nodes, br->birth);
  const double kb = 1 - x / yearsToMaturity;
  auto blend = [kb](double date, double m) { return std::isfinite(date) ? date - (date - m) * kb : date; };
  branches.clear();
  for (Branch* br : all) {
    branches.push_back(br);
    if (br->hasNodesAll) br->nodes = br->nodesAll;
    for (Node* nd : br->nodes) {
      keepT.push_back(nd->formedAt);
      if (!IsUndef(nd->shownFormedAt)) nd->formedAt = blend(!IsUndef(nd->historyFormedAt) ? nd->historyFormedAt : nd->formedAt, nd->shownFormedAt);
    }
    br->birth = br->nodes[0]->formedAt;
  }
  FoliageLight fl = foliageAt(x);
  size_t q = 0;
  for (size_t k = 0; k < all.size(); k++) {
    Branch* br = all[k];
    for (Node* nd : br->nodes) nd->formedAt = keepT[q++];
    br->nodes = keepN[k].first;
    br->birth = keepN[k].second;
  }
  branches = live;
  return fl;
}

const FoliageLight& Grower::fieldAtK(int k) {
  if (k >= 8) return foliage;
  auto& field = shownFields[k];
  if (!field) field = fieldShown(ageYears * k / 8);
  return *field;
}

// twig clusters: the cut
std::vector<Branch*> Grower::cutClusters() {
  const std::set<const Branch*> live(branches.begin(), branches.end());
  auto arc = [](const Branch& br) {
    double a = 0;
    for (size_t i = 1; i < br.nodes.size(); i++) a += vector3::Len(vector3::Sub(br.nodes[i]->pos, br.nodes[i - 1]->pos));
    return a;
  };
  auto kids = [&](const Branch& br) {
    std::vector<Branch*> k;
    for (const Child& ch : br.children)
      if (live.contains(ch.branch)) k.push_back(ch.branch);
    return k;
  };
  std::map<const Branch*, double> size;
  auto sizeOf = [&](auto& self, const Branch& br) -> double {
    auto it = size.find(&br);
    if (it != size.end()) return it->second;
    double a = arc(br);
    for (const Branch* b : kids(br)) a += self(self, *b);
    size[&br] = a;
    return a;
  };
  std::vector<Branch*> trunks;
  for (Branch* b : branches)
    if (!b->parentBr) trunks.push_back(b);
  double maxArc = 1e-6;
  for (const Branch* t : trunks) maxArc = js::Max(maxArc, arc(*t));
  const double thr = cfg.clusterSizeRatio * maxArc;
  std::vector<Branch*> roots;
  auto walk = [&](auto& self, Branch& br) -> void {
    if (br.order >= 1 && br.nodes.size() >= 2 && sizeOf(sizeOf, br) <= thr) {
      roots.push_back(&br);
      return;
    }
    for (Branch* b : kids(br)) self(self, *b);
  };
  for (Branch* t : trunks) walk(walk, *t);
  const Vec3 side0 = vector3::Norm(vector3::Cross(upAxis, {0, 0, 1}));
  for (Branch* br : roots) {
    std::vector<Branch*> sub;
    auto collect = [&](auto& self, Branch& b) -> void {
      b.inCluster = true;
      b.clusterRoot = br;
      sub.push_back(&b);
      for (Branch* k : kids(b)) self(self, *k);
    };
    collect(collect, *br);
    const Vec3 p0 = br->nodes[0]->pos;
    Vec3 c{0, 0, 0};
    double n = 0, light = 0;
    for (const Branch* b : sub)
      for (const Node* nd : b->nodes) {
        c = vector3::Add(c, nd->pos);
        light += nd->occlusion;
        n++;
      }
    c = vector3::Sub(vector3::Scale(c, 1 / n), p0);
    const double along = vector3::Dot(c, upAxis);
    const Vec3 horiz = vector3::Sub(c, vector3::Scale(upAxis, along));
    const double hl = vector3::Len(horiz);
    const Vec3 heading = hl > 1e-9 ? vector3::Scale(horiz, 1 / hl) : side0;
    const Vec3 right = vector3::Norm(vector3::Cross(upAxis, heading));
    br->cluster = ClusterDesc{sub, sizeOf(sizeOf, *br), br->nodes[0]->radius, p0, right, upAxis, heading, js::Atan2(along, hl) / (js::PI / 2),
                              Clamp((ageYears - br->birth) / js::Max(1, yearsToMaturity), 0, 1), light / n, br->nodes[0]->dir, br->nodes[0]->wind, br->order};
  }
  return roots;
}

RecMark Grower::recMark(bool wood) const {
  RecMark m;
  if (wood) {
    m.vertexCount = this->wood.count;
    m.indexCount = this->wood.idx.size();
  } else {
    m.vertexCount = leaves->count;
    m.indexCount = leaves->idx.size();
    m.leafSetSizes = leafSetCounts();
  }
  return m;
}
void Grower::record(Recorder& r, Branch* br) const {
  if (!recOn) return;
  const RecMark now = recMark(r.wood);
  if (r.cur) (r.wood ? r.cur->recW : r.cur->recF).push_back({r.startMark, now});
  r.cur = br;
  if (br) r.startMark = now;
}

void Grower::clustersAndTubes() {
  if (clusterCtx) {
    hasClusterRoots = true;
    clusterRoots = cutClusters();
  }
  recOn = (clusterCtx != nullptr) && clusterCtx->record;
  if (recOn) {
    tubes = TubeSet{};
    tubes.years = yearsToMaturity;
    tubes.age = ageYears;
  } else
    tubes = collectTubes();
}

// tubes: the wood as curves (PlantOutput.tubes)
TubeSet Grower::collectTubes() {
  auto shownAt = [&](double date, double s) {
    const double den = yearsToMaturity - date + s;
    return js::Max(0, den > 1e-9 ? s * yearsToMaturity / den : date);
  };
  auto appear = [&](const Node& nd) {
    const double date = !IsUndef(nd.historyFormedAt) ? nd.historyFormedAt : nd.formedAt;
    return shownAt(date, !IsUndef(nd.shownFormedAt) ? nd.shownFormedAt : date);
  };
  std::map<const Branch*, size_t> idx;
  std::vector<double> tubeRecords, pointRecords;
  constexpr int CAP_GRID = 64;
  struct CapGrid {
    double x0{}, x1{};
    std::vector<double> v;
  };
  std::map<const Branch*, CapGrid> capGrid;
  auto nodesOf = [](const Branch& br) -> const std::vector<Node*>& { return br.hasNodesAll ? br.nodesAll : br.nodes; };
  auto rAt = [&](const Branch& br, int i, double x, const WoodRule& w) {
    const double r = woodRAt(w, x);
    auto it = capGrid.find(&br);
    if (it == capGrid.end()) return r;
    const CapGrid& g = it->second;
    const double u = Clamp((x - g.x0) / js::Max(1e-12, g.x1 - g.x0), 0, 1) * CAP_GRID, m = js::Min(CAP_GRID - 1, js::Floor(u));
    (void)i;
    return js::Min(r, Mix(g.v[static_cast<size_t>(m)], g.v[static_cast<size_t>(m) + 1], u - m));
  };
  auto makeCap = [&](const Branch& br, double x0, double x1) {
    if (br.order == 0 || !br.parentBr) return;
    const double k = orderSettings(settingsOrder(br)).junctionCap;
    std::vector<double> v(CAP_GRID + 1);
    const WoodRule w = woodRule(*br.parentBr, *nodesOf(*br.parentBr)[br.parentIdx]);
    for (int m = 0; m <= CAP_GRID; m++) v[m] = rAt(*br.parentBr, br.parentIdx, x0 + (x1 - x0) * m / CAP_GRID, w) * k;
    capGrid[&br] = {x0, x1, std::move(v)};
  };
  constexpr int S = TUBE_KEY_SAMPLES, LA_TIMES = 20;
  std::vector<double> xs, rs;
  const Vec3 barkCol = HexRgb(cfg.barkColor.view());
  auto tintOf = [&](const Branch& br, const Node& nd) -> double {
    if (br.isAerial) return br.isEpiphyte ? 1 : 1.0 / 3;
    const bool dead = cfg.dieback > 0.02 && br.order >= effMaxOrd - 1 && nd.axisFraction > (1 - cfg.dieback * 0.85);
    return dead ? 0 : (1 + orderSettings(settingsOrder(br)).stemChlorophyll * Clamp(0.35 + nd.axisFraction * 0.65 + br.order * 0.25, 0, 1)) / 3;
  };
  auto point = [&](Node* nd, const double* keys, double tint, double ao) {
    tubePointNode.push_back(nd);
    pointRecords.insert(pointRecords.end(), {nd->pos[0], nd->pos[1], nd->pos[2], nd->normal[0], nd->normal[1], nd->normal[2]});
    pointRecords.insert(pointRecords.end(), keys, keys + 2 * TUBE_KEYS);
    pointRecords.insert(pointRecords.end(), {ao, tint, nd->wind[0], nd->wind[1], nd->wind[2]});
  };
  const std::set<const Branch*> live(branches.begin(), branches.end());
  const std::vector<Branch*> list = hasTubeAxes ? tubeAxes : branches;
  for (Branch* brp : list) {
    Branch& br = *brp;
    if (skipCluster(br)) continue;
    if (br.parentBr) {
      auto it = idx.find(br.parentBr);
      if (!(it != idx.end() && br.parentIdx < tubeRecords[it->second * TUBE_STRIDE + 1])) continue;
    }
    const std::vector<Node*>& nodes = nodesOf(br);
    if (appear(*nodes[0]) > ageYears + 1e-9) continue;
    const double deathTime = !IsUndef(br.death0) ? br.death0 : br.death;
    double death = std::isfinite(deathTime) ? shownAt(deathTime, br.hasTsMap ? br.tsMap(deathTime) : deathTime) : js::POSITIVE_INFINITY;
    if (br.parentBr) death = js::Min(death, tubeRecords[idx[br.parentBr] * TUBE_STRIDE + 4]);
    const auto first = static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE;
    std::optional<double> aoIn;
    if (static_cast<unsigned int>(live.contains(&br)) == 0u)
      aoIn = br.parentBr ? pointRecords[(static_cast<size_t>(tubeRecords[idx[br.parentBr] * TUBE_STRIDE]) + br.parentIdx) * TUBE_POINT_STRIDE + 6 + 2 * TUBE_KEYS] : 1;
    const double xEnd = js::Max(appear(*nodes[0]), js::Min(ageYears, death));
    makeCap(br, appear(*nodes[0]), xEnd);
    size_t nLive = 0;
    if (!aoIn)
      while (nLive < br.nodes.size() && br.nodes[nLive] == nodes[nLive]) nLive++;
    double a = 0;
    for (size_t i = 0; i < nodes.size(); i++) {
      Node* nd = nodes[i];
      a = js::Max(a, appear(*nd));
      double keys[2 * TUBE_KEYS];
      const WoodRule w = woodRule(br, *nd);
      if (a > xEnd) {
        const double r = rAt(br, static_cast<int>(i), xEnd, w);
        for (int k = 0; k < TUBE_KEYS; k++) {
          keys[k] = a;
          keys[TUBE_KEYS + k] = r;
        }
      } else {
        xs.clear();
        for (int q = 0; q <= S; q++) {
          const double u = static_cast<double>(q) / S;
          xs.push_back(a + (xEnd - a) * u * u);
        }
        for (int m = 1; m < LA_TIMES; m++) {
          const double x = yearsToMaturity * m / LA_TIMES;
          if (x > a && x < xEnd) xs.push_back(x);
        }
        if (xEnd > a)
          for (double& x : xs) x = a + js::Round((x - a) / (xEnd - a) * 255) / 255 * (xEnd - a);
        std::sort(xs.begin(), xs.end(), [](double p, double q) { return p < q; });
        rs.resize(xs.size());
        for (size_t q = 0; q < xs.size(); q++) rs[q] = rAt(br, static_cast<int>(i), xs[q], w);
        FitKeys(xs, rs, keys);
      }
      point(nd, keys, tintOf(br, *nd), aoIn ? *aoIn : nodes[std::min(i, nLive > 0 ? nLive - 1 : 0)]->occlusion);
      if (a > xEnd) break;
    }
    idx[&br] = tubeRecords.size() / TUBE_STRIDE;
    br.tubeI = static_cast<int>(tubeRecords.size() / TUBE_STRIDE);
    tubeRecords.insert(tubeRecords.end(), {first, static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE - first, br.parentBr ? static_cast<double>(idx[br.parentBr]) : -1,
                                           br.parentBr ? static_cast<double>(br.parentIdx) : 0, death, static_cast<double>(br.order), TUBE_CAP_NONE, TUBE_CAP_ROUND});
  }
  for (Branch* ar : aerialRoots) {
    const RootPlan* par = ar->parPlan >= 0 ? &rootPlan[ar->parPlan] : nullptr;
    double parT = -1;
    if (par) {
      auto it = idx.find(par->branch);
      if (it == idx.end() || par->nodeIndex >= tubeRecords[it->second * TUBE_STRIDE + 1]) continue;
      parT = static_cast<double>(it->second);
    }
    const auto first = static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE;
    auto thick = [&](double x) { return Mix(0.4, 1, Clamp((x - ar->rootStart) / js::Max(1e-6, yearsToMaturity - ar->rootStart), 0, 1)); };
    for (Node* nd : ar->nodes) {
      const double a = js::Min(ageYears, nd->tApp), k = 1 / ar->thickA, un = nd->rUn * k, pil = nd->radius * k;
      const double tn = ageYears > a ? a + js::Round((js::Max(a, ar->tAnchor) - a) / (ageYears - a) * 255) / 255 * (ageYears - a) : a;
      std::vector<std::array<double, 2>> ks;
      if (tn < ageYears)
        ks = {{a, (tn > a ? un : pil) * thick(a)}, {tn, un * thick(tn)}, {tn, pil * thick(tn)}, {ageYears, nd->radius}};
      else
        ks = {{a, un * thick(a)}, {ageYears, nd->radius}};
      while (ks.size() < TUBE_KEYS) ks.push_back(ks.back());
      double keys[2 * TUBE_KEYS];
      for (int q = 0; q < TUBE_KEYS; q++) {
        keys[q] = ks[q][0];
        keys[TUBE_KEYS + q] = ks[q][1];
      }
      point(nd, keys, tintOf(*ar, *nd), nd->occlusion);
    }
    tubeRecords.insert(tubeRecords.end(), {first, static_cast<double>(ar->nodes.size()), par ? parT : -1, par ? static_cast<double>(par->nodeIndex) : 0,
                                           par ? tubeRecords[static_cast<size_t>(parT) * TUBE_STRIDE + 4] : js::POSITIVE_INFINITY, static_cast<double>(ar->order), TUBE_CAP_NONE,
                                           TUBE_CAP_ROUND});
  }
  TubeSet out;
  if (hasFoliageAt && ageYears > 0) {
    const size_t np = pointRecords.size() / TUBE_POINT_STRIDE;
    out.hasAoK = true;
    out.aoK.assign(np * 4, 0.0f);
    for (int q = 0; q < 4; q++) {
      const FoliageLight& fl = fieldAtK(TUBE_AO_K[q]);
      for (size_t j = 0; j < np; j++) {
        const size_t o = j * TUBE_POINT_STRIDE;
        out.aoK[j * 4 + q] = static_cast<float>(Clamp(lightIn(fl, {pointRecords[o], pointRecords[o + 1], pointRecords[o + 2]}), 0.15, 1.0));
      }
    }
  }
  out.tubes.assign(tubeRecords.begin(), tubeRecords.end());
  out.points.assign(pointRecords.begin(), pointRecords.end());
  out.years = yearsToMaturity;
  out.age = ageYears;
  out.tintColors = {HexRgb(cfg.deadBarkColor.view()), barkCol, HexRgb(cfg.stemGreenColor.view()), HexRgb(cfg.velamenColor.view())};
  return out;
}

} // namespace verdant
