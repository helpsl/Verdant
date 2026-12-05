// The pipe model, playbackPrep and PASS 1A: dating, the shade checkpoints and shedding,
// the mature wood, the cut back to the age.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Params.hpp"

namespace verdant {

// the pipe model (da Vinci's rule), for the mature plant
void Grower::pipeRadii(FnRef<std::vector<double>(const Branch&)> leafAreasOf) {
  auto pipeEnd = [&](const Branch& br) { return js::Min(br.death, yearsToMaturity); };
  const bool useLeafPipes = cfg.pipeModel == PipeModel::LeafArea;
  const double pipeP = Clamp(cfg.pipeExp, 1.8, 3.0);
  const double tipRBase = cfg.crossSectionMode == CrossSectionMode::Ribbed ? trunkRadius * 0.62 : js::Max(0.008, trunkRadius * 0.085);
  for (size_t bi = branches.size(); bi-- > 0;) {
    Branch& br = *branches[bi];
    const double tipFrac = orderSettings(settingsOrder(br)).tipRadiusFraction;
    const double tipR = !IsNull(tipFrac) ? trunkRadius * tipFrac
                                         : (useLeafPipes ? 0.003
                                                         : (br.order == 0 && meristem == MeristemLayout::ApicalRosette ? br.baseR * 0.58
                                                                                                                       : tipRBase * js::Pow(0.78, br.order)));
    double pipeSum = js::Pow(tipR, pipeP);
    std::vector<double> leafAreas;
    if (useLeafPipes) leafAreas = leafAreasOf(br);
    double leafA = 0;
    for (size_t i = br.nodes.size(); i-- > 0;) {
      for (const Child& ch : br.children)
        if (ch.nodeIdx == static_cast<int>(i)) pipeSum += useLeafPipes ? ch.branch->pipeS0 : js::Pow(ch.branch->nodes[0]->radius, pipeP);
      double r = NAN;
      if (useLeafPipes) {
        leafA += leafAreas[i];
        const double rL = js::Sqrt(cfg.woodAreaPerLeafArea * leafA / js::PI);
        const double pipeTotal = pipeSum + js::Pow(rL, pipeP);
        if (i == 0) br.pipeS0 = pipeTotal;
        const double woodAge = js::Max(0, pipeEnd(br) - js::OrElse(br.nodes[i]->formedAt, 0));
        r = js::Pow(pipeTotal, 1 / pipeP) * js::Sqrt(1 + cfg.disusedPipesPerYear * woodAge);
      } else {
        r = js::Pow(pipeSum, 1 / pipeP);
      }
      if (br.order == 0 && (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) &&
          cfg.crossSectionMode == CrossSectionMode::Circular) {
        const double flareT = js::Pow(js::Max(0, 1 - br.nodes[i]->axisFraction * 4.5), 2);
        r *= 1 + (cfg.flare - 1) * flareT;
        if (cfg.caudexSwelling > 0.01) {
          const double dp = (br.nodes[i]->axisFraction - cfg.caudexPeak) / 0.30;
          r *= 1 + cfg.caudexSwelling * js::Exp(-dp * dp);
        }
      }
      if (i == br.nodes.size() - 1 && br.children.empty() && cfg.crossSectionMode == CrossSectionMode::Circular &&
          meristem != MeristemLayout::ApicalRosette) {
        r *= orderSettings(settingsOrder(br)).tipTaper;
      }
      br.nodes[i]->radius = r;
    }
  }
  if (cfg.radiusSmoothing > 0) {
    for (Branch* br : branches) {
      const size_t nn = br->nodes.size();
      if (nn < 4) continue;
      std::vector<double> sArr{0};
      for (size_t i = 1; i < nn; i++) sArr.push_back(sArr[i - 1] + vector3::Len(vector3::Sub(br->nodes[i]->pos, br->nodes[i - 1]->pos)));
      std::vector<double> r0;
      r0.reserve(br->nodes.size());
      for (const Node* nd : br->nodes) r0.push_back(nd->radius);
      for (size_t i = 1; i < nn - 1; i++) {
        const double sig = js::Max(1e-4, cfg.radiusSmoothing * r0[i]);
        double sw = 0, sr = 0;
        for (size_t j = 0; j < nn; j++) {
          const double x = (sArr[j] - sArr[i]) / sig;
          if (x * x > 16) continue;
          const double w = js::Exp(-0.5 * x * x);
          sw += w;
          sr += w * r0[j];
        }
        br->nodes[i]->radius = sr / sw;
      }
    }
  }
  // Junction cap, top-down once every radius is final
  for (Branch* br : branches) {
    if (br->order == 0 || !br->parentBr) continue;
    const double cap = br->parentBr->nodes[br->parentIdx]->radius * orderSettings(settingsOrder(*br)).junctionCap;
    for (Node* nd : br->nodes) nd->radius = js::Min(nd->radius, cap);
  }
}

void Grower::playbackPrep() {
  for (Branch* br : branches) {
    for (Node* nd : br->nodes) nd->playbackFormedAt = !IsUndef(nd->historyFormedAt) ? nd->historyFormedAt : nd->formedAt;
    const size_t n = br->nodes.size();
    std::vector<bool> has(n, false);
    std::vector<int32_t> ci(n, -1);
    br->kidsAt.clear();
    for (const Child& ch : br->children) {
      has[ch.nodeIdx] = true;
      br->kidsAt[ch.nodeIdx].push_back(ch.branch);
    }
    for (int i = static_cast<int>(n) - 1, f = -1; i >= 0; i--) {
      if (has[i]) f = i;
      ci[i] = f;
    }
    for (int i = 0, b = -1; i < static_cast<int>(n); i++) {
      if (has[i]) b = i;
      if (ci[i] < 0) ci[i] = b;
    }
    br->crownIdx = ci;
    const double deathTime = !IsUndef(br->death0) ? br->death0 : br->death;
    br->deathX = std::isfinite(deathTime) ? shownAtX(deathTime, br->hasTsMap ? br->tsMap(deathTime) : deathTime) : js::POSITIVE_INFINITY;
    if (br->parentBr && !IsUndef(br->parentBr->deathX)) br->deathX = js::Min(br->deathX, br->parentBr->deathX);
  }
  std::vector<Branch*> early;
  for (Branch* br : branches)
    if (br->early) early.push_back(br);
  if (early.empty()) return;
  std::vector<std::vector<double>> keepT;
  std::vector<std::array<double, 3>> keepB;
  for (const Branch* br : branches) {
    std::vector<double> t;
    t.reserve(br->nodes.size());
    for (const Node* nd : br->nodes) t.push_back(nd->formedAt);
    keepT.push_back(std::move(t));
    keepB.push_back({br->birth, br->renewFrom, br->bareFrom});
  }
  for (Branch* br : early) {
    br->hasBfGrid = true;
    br->bfA = ageYears;
    br->bfV.assign(PB_GRID + 1, 0.0);
  }
  for (int g = 0; g <= PB_GRID; g++) {
    const double x = ageYears * g / PB_GRID, keep = 1 - x / yearsToMaturity;
    auto blend = [keep](double date, double m) { return std::isfinite(date) ? date - (date - m) * keep : date; };
    for (Branch* br : branches) {
      for (Node* nd : br->nodes) nd->formedAt = !IsUndef(nd->shownFormedAt) ? blend(nd->playbackFormedAt, nd->shownFormedAt) : nd->playbackFormedAt;
      br->birth = br->nodes[0]->formedAt;
      if (br->early && br->hasTsMap && !IsUndef(br->renewFrom0)) br->renewFrom = blend(br->renewFrom0, br->tsMap(br->renewFrom0));
    }
    earlyBare();
    for (Branch* br : early) br->bfV[g] = br->bareFrom;
  }
  for (size_t k = 0; k < branches.size(); k++) {
    Branch* br = branches[k];
    for (size_t i = 0; i < br->nodes.size(); i++) br->nodes[i]->formedAt = keepT[k][i];
    br->birth = keepB[k][0];
    br->renewFrom = keepB[k][1];
    br->bareFrom = keepB[k][2];
  }
}

void Grower::shownDates(Branch& br) const {
  std::vector<Node*>& nodes = br.nodes;
  if (!br.parentBr) {
    for (Node* nd : nodes) nd->shownFormedAt = nd->formedAt;
    return;
  }
  const std::vector<Node*>& parentNodes = br.parentBr->nodes;
  const double b = js::Min(nodes[0]->formedAt, parentNodes[std::min(static_cast<size_t>(br.parentIdx), parentNodes.size() - 1)]->shownFormedAt), t0 = nodes[0]->formedAt,
               k = yearsToMaturity - t0 > 1e-9 ? (yearsToMaturity - b) / (yearsToMaturity - t0) : 0;
  br.hasTsMap = true;
  br.tsB = b;
  br.tsT0 = t0;
  br.tsK = k;
  br.tsLate = yearsToMaturity - foliageYrs;
  for (Node* nd : nodes) nd->shownFormedAt = br.tsMap(nd->formedAt);
}

void Grower::earlyBare() {
  constexpr int M = 20;
  std::array<double, M + 1> ownLA{};
  {
    auto own = [&](double yearTime) {
      double la = 0;
      for (const Branch* br : branches) {
        if (br->early || !(br->birth <= yearTime)) continue;
        const std::vector<double> a = nodeLeafAreas(*br, yearTime, Mix(0.38, 1.0, yearTime / yearsToMaturity));
        for (const double v : a) la += v;
      }
      return la;
    };
    for (int m = 1; m <= M; m++) ownLA[m] = js::Max(ownLA[m - 1], own((yearsToMaturity * m) / M));
  }
  auto crownT = [&](double q) {
    const double want = q * ownLA[M];
    for (int m = 1; m <= M; m++)
      if (ownLA[m] >= want) return (yearsToMaturity * (m - 1 + (want - ownLA[m - 1]) / js::Max(1e-12, ownLA[m] - ownLA[m - 1]))) / M;
    return yearsToMaturity;
  };
  for (Branch* br : branches) {
    if (!br->early) continue;
    const std::vector<Node*>& parentNodes = br->parentBr->nodes;
    const double d0 = parentNodes[0]->pathDistance, dBud = parentNodes[br->parentIdx]->pathDistance - d0;
    const double thr = orderSettings(settingsOrder(*br->parentBr)).spawnStart * Mix(1.0, 1.3, Hash32(br->seed, 0x6c6966) / 4294967296.0);
    double lift = parentNodes.back()->formedAt;
    for (size_t j = br->parentIdx; j < parentNodes.size(); j++)
      if ((parentNodes[j]->pathDistance - d0) * thr >= dBud) {
        lift = parentNodes[j]->formedAt;
        break;
      }
    br->bareFrom = js::Max({br->birth + foliageYrs, lift, crownT(Mix(0.25, 0.75, Hash32(br->seed, 0x63726e) / 4294967296.0))});
    if (br->parentBr->early) br->bareFrom = js::Min(br->bareFrom, js::Max(br->birth, br->parentBr->bareFrom));
  }
}

void Grower::setCrownT() {
  for (Branch* br : branches) {
    std::vector<Node*>& nodes = br->nodes;
    std::vector<double> sh(nodes.size(), js::POSITIVE_INFINITY);
    for (const Child& ch : br->children) sh[ch.nodeIdx] = js::Min(sh[ch.nodeIdx], ch.branch->birth);
    double f = js::POSITIVE_INFINITY;
    for (size_t i = nodes.size(); i-- > 0;) {
      if (sh[i] < js::POSITIVE_INFINITY) f = sh[i];
      nodes[i]->crownT = f;
    }
    double b = js::POSITIVE_INFINITY;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (sh[i] < js::POSITIVE_INFINITY) b = sh[i];
      if (nodes[i]->crownT == js::POSITIVE_INFINITY) nodes[i]->crownT = b;
    }
  }
}

bool Grower::canLeaf(Branch& br) {
  if (br.canLeaf >= 0) return br.canLeaf != 0;
  const Params& c = orderSettings(settingsOrder(br));
  bool v = false;
  if (c.leafyWhenYoung && c.leafComplexity != LeafComplexity::SpineCluster && !(c.stemChlorophyll > 0.5)) {
    const double fs = js::Max(1, js::Floor(br.nMature * c.foliageStart));
    for (auto i = static_cast<size_t>(fs); i < br.nodes.size() && !v; i++)
      if (br.nodes[i]->isNode || c.leafComplexity == LeafComplexity::Needle) v = true;
  }
  for (const Child& ch : br.children)
    if (canLeaf(*ch.branch)) v = true;
  br.canLeaf = v ? 1 : 0;
  return v;
}

void Grower::deposit(FoliageLight& fl, double yearTime, double mul) {
  const double waLA = js::Max(1e-6, cfg.woodAreaPerLeafArea);
  for (Branch* br : branches) {
    br->hasLAt = br->birth <= yearTime && br->death > yearTime;
    if (br->hasLAt)
      br->leafAreasAt = nodeLeafAreas(*br, yearTime, mul);
    else
      br->leafAreasAt.clear();
  }
  for (size_t bi = branches.size(); bi-- > 0;) {
    Branch* br = branches[bi];
    double t = 0;
    if (br->hasLAt) {
      for (const double v : br->leafAreasAt) t += v;
      for (const Child& ch : br->children) t += js::OrElse(ch.branch->carried, 0);
    }
    br->carried = t;
  }
  for (Branch* br : branches) {
    if (!br->hasLAt) continue;
    const double om = Clamp(orderSettings(settingsOrder(*br)).clumpingIndex, 0.05, 1);
    const bool byLeaves = canLeaf(*br);
    const std::vector<Node*>& nodes = br->nodes;
    std::vector<double> beyond(nodes.size(), 0.0), chAt(nodes.size(), 0.0);
    for (const Child& ch : br->children) chAt[ch.nodeIdx] += js::OrElse(ch.branch->carried, 0);
    double acc = 0;
    for (size_t i = nodes.size(); i-- > 0;) {
      acc += br->leafAreasAt[i] + chAt[i];
      beyond[i] = acc;
    }
    for (size_t i = 0; i < nodes.size(); i++) {
      const Node& nd = *nodes[i];
      if (nd.formedAt > yearTime) break;
      if (nd.stemA > 0) {
        if (!byLeaves)
          fl.add(nd.pos, nd.stemA);
        else if (i > 0 && beyond[i] > 0)
          fl.add(nd.pos, 2 * js::Sqrt(beyond[i] * waLA / js::PI) * vector3::Len(vector3::Sub(nd.pos, nodes[i - 1]->pos)));
      }
      if (br->leafAreasAt[i] > 0) fl.add(nd.pos, br->leafAreasAt[i] * om);
    }
  }
}

double Grower::leafAreaMax(const Branch& br, double t) const {
  constexpr int M = 20;
  const std::vector<double>& carriedArea = br.carriedMax;
  const double x = Clamp(t / yearsToMaturity, 0, 1) * M, m = js::Min(M - 1, js::Floor(x));
  return Mix(carriedArea[static_cast<size_t>(m)], carriedArea[static_cast<size_t>(m) + 1], x - m);
}

FoliageLight Grower::foliageAt(double yearTime) {
  std::vector<std::pair<std::vector<double>, double>> keep;
  std::vector<bool> keepHas;
  for (const Branch* br : branches) {
    keep.emplace_back(br->leafAreasAt, br->carried);
    keepHas.push_back(br->hasLAt);
  }
  FoliageLight fl(fieldExtent, lightRes);
  deposit(fl, yearTime, Mix(0.38, 1.0, Clamp(yearTime / yearsToMaturity, 0, 1)));
  for (size_t i = 0; i < branches.size(); i++) {
    branches[i]->leafAreasAt = std::move(keep[i].first);
    branches[i]->carried = keep[i].second;
    branches[i]->hasLAt = keepHas[i];
  }
  return fl;
}

// PASS 1A: self-shading shed, then the cut back to the age
void Grower::shed() {
  pass("shading history", 0.18);
  auto ownKidsEmpty = [](const Branch& x) { return std::ranges::all_of(x.children, [](const Child& ch) { return ch.branch->early; }); };
  // Dating: a growth front moves out along every path from the base
  std::map<const Branch*, std::vector<double>> tipDistances;
  for (size_t bi = branches.size(); bi-- > 0;) {
    const Branch& br = *branches[bi];
    const std::vector<Node*>& nodes = br.nodes;
    if (br.early) continue;
    std::vector<double> h(nodes.size(), 0.0);
    std::map<int, double> chH;
    auto isTwig = [&](const Branch& x) {
      return x.order > 0 && ownKidsEmpty(x) && x.parentIdx < static_cast<int>(x.parentBr->nodes.size()) - 1;
    };
    for (const Child& ch : br.children) {
      if (ch.branch->early) continue;
      auto it = tipDistances.find(ch.branch);
      if (it != tipDistances.end() && !isTwig(*ch.branch)) {
        auto c = chH.find(ch.nodeIdx);
        chH[ch.nodeIdx] = js::Max(c != chH.end() ? js::OrElse(c->second, 0) : 0, it->second[0]);
      }
    }
    for (size_t i = nodes.size(); i-- > 0;) {
      const double up = i + 1 < nodes.size() ? h[i + 1] + vector3::Len(vector3::Sub(nodes[i + 1]->pos, nodes[i]->pos)) : 0;
      auto c = chH.find(static_cast<int>(i));
      h[i] = js::Max(up, c != chH.end() ? js::OrElse(c->second, 0) : 0);
    }
    tipDistances[&br] = std::move(h);
  }
  auto dateAxis = [&](auto& self, Branch& br, double d0) -> void {
    std::vector<Node*>& nodes = br.nodes;
    const std::vector<double>& h = tipDistances[&br];
    double d = d0;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (i > 0) d += vector3::Len(vector3::Sub(nodes[i]->pos, nodes[i - 1]->pos));
      nodes[i]->formedAt = d + h[i] > 1e-9 ? yearsToMaturity * ginv(d / (d + h[i])) : 0;
      nodes[i]->pathDistance = d;
    }
    if (br.sucker) {
      const double trunkPathLength = js::Max(1e-9, tipDistances[branches[0]][0]), tS = br.sucker->emergence * yearsToMaturity;
      for (Node* node : nodes) node->formedAt = js::Min(yearsToMaturity, tS + yearsToMaturity * ginv(Clamp(node->pathDistance / trunkPathLength, 0, 1)));
    }
    if (br.order > 0 && ownKidsEmpty(br) && nodes.size() > 1 && br.parentIdx < static_cast<int>(br.parentBr->nodes.size()) - 1) {
      const double b = br.parentBr ? br.parentBr->nodes[br.parentIdx]->formedAt : nodes[0]->formedAt;
      const double growthSpan = js::Min(1, yearsToMaturity - b), axisLength = js::Max(1e-9, nodes.back()->pathDistance - nodes[0]->pathDistance);
      for (size_t i = 0; i < nodes.size(); i++) nodes[i]->formedAt = b + growthSpan * ginv(Clamp((nodes[i]->pathDistance - nodes[0]->pathDistance) / axisLength, 0, 1));
    }
    shownDates(br);
    br.birth = nodes[0]->formedAt;
    for (const Child& ch : br.children)
      if (!ch.branch->early) self(self, *ch.branch, nodes[ch.nodeIdx]->pathDistance);
  };
  {
    const std::vector<Branch*> roots = branches; // dateAxis does not change the list
    for (Branch* br : roots)
      if (!br->parentBr) dateAxis(dateAxis, *br, 0);
  }
  // Early shoots: each grows from its bud as the front would
  {
    double longestPath = 0;
    for (const Branch* br : branches)
      if (!br->parentBr) {
        auto it = tipDistances.find(br);
        if (it != tipDistances.end()) longestPath = js::Max(longestPath, it->second[0]);
      }
    auto gfwd = [](double x) { return js::Pow((1 - js::Exp(-GROWTH_CURVE_RATE * x)) / (1 - js::Exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
    for (Branch* br : branches) {
      if (!br->early) continue;
      std::vector<Node*>& nodes = br->nodes;
      const double b = br->parentBr->nodes[br->parentIdx]->formedAt, u0 = gfwd(Clamp(b / yearsToMaturity, 0, 1));
      double s = 0;
      for (size_t i = 0; i < nodes.size(); i++) {
        if (i > 0) s += vector3::Len(vector3::Sub(nodes[i]->pos, nodes[i - 1]->pos));
        nodes[i]->formedAt = js::Max(b, yearsToMaturity * ginv(Clamp(u0 + s / js::Max(1e-9, longestPath), 0, 1)));
        nodes[i]->pathDistance = br->parentBr->nodes[br->parentIdx]->pathDistance + s;
      }
      br->birth = nodes[0]->formedAt;
      br->renewFrom = br->renewFrom0 = nodes.back()->formedAt - foliageYrs;
      shownDates(*br);
    }
    tipDistances.clear();
    earlyBare();
  }
  setCrownT();

  constexpr int K = 4;
  auto frac = [](const Branch& br, double j) { return Hash32(br.seed, j, 0x736864) / 4294967296.0; };
  auto kill = [](auto& self, Branch& br, double deathTime) -> void {
    if (br.death <= deathTime) return;
    br.death = deathTime;
    for (const Child& ch : br.children) self(self, *ch.branch, deathTime);
  };
  auto shadeOm = [&](const Branch& br) { return Clamp(orderSettings(settingsOrder(br)).clumpingIndex, 0.05, 1); };
  auto sumLA = [](const Branch& br) {
    double t = 0;
    if (br.hasLAt)
      for (const double v : br.leafAreasAt) t += v;
    return t;
  };
  for (int j = 1; j <= K; j++) {
    const double checkTime = (yearsToMaturity * j) / K, lastCheckTime = (yearsToMaturity * (j - 1)) / K;
    foliage = FoliageLight(fieldExtent, lightRes);
    deposit(foliage, checkTime, Mix(0.38, 1.0, static_cast<double>(j) / K));
    for (int ps = 0; ps < 6; ps++) {
      std::vector<Branch*> doomed;
      for (Branch* br : branches) {
        if (!br->hasLAt || br->order == 0) continue;
        const double tol = orderSettings(settingsOrder(*br)).shadeTol;
        if (tol >= 1) continue;
        const double tot = sumLA(*br);
        if (tot <= 0) continue;
        std::vector<size_t> leafy;
        for (size_t i = 0; i < br->nodes.size(); i++)
          if (br->leafAreasAt[i] > 0) leafy.push_back(i);
        const auto stp = static_cast<size_t>(js::Max(1, js::Ceil(static_cast<double>(leafy.size()) / 6)));
        double lit = 0, wt = 0;
        for (size_t q = 0; q < leafy.size(); q += stp) {
          const size_t i = leafy[q];
          lit += br->leafAreasAt[i] * lightAt(br->nodes[i]->pos);
          wt += br->leafAreasAt[i];
        }
        if (lit / wt < (1 - tol) * 0.32) doomed.push_back(br);
      }
      if (doomed.empty()) break;
      for (Branch* br : doomed) {
        for (size_t i = 0; i < br->nodes.size(); i++)
          if (br->leafAreasAt[i] > 0) foliage.add(br->nodes[i]->pos, -br->leafAreasAt[i] * shadeOm(*br));
        std::fill(br->leafAreasAt.begin(), br->leafAreasAt.end(), 0.0);
        br->bareFrom = js::Max(br->birth, Mix(lastCheckTime, checkTime, frac(*br, j)));
        for (Branch* a = br; a; a = a->parentBr) a->lostShoots = true;
      }
    }
    // Spurs on older wood in too deep a shade for their order shed
    for (Branch* br : branches) {
      if (!br->hasLAt) continue;
      const Params& c = orderSettings(settingsOrder(*br));
      if (!(c.shortShootFraction > 0) || c.shadeTol >= 1) continue;
      const double thr = (1 - c.shadeTol) * 0.32;
      for (size_t i = 0; i < br->nodes.size(); i++) {
        Node& nd = *br->nodes[i];
        if (!(br->leafAreasAt[i] > 0) || leafState(*br, nd, checkTime) != 1 || lightAt(nd.pos) >= thr) continue;
        nd.spurOff = js::Max(nd.formedAt + foliageYrs, Mix(lastCheckTime, checkTime, Hash32(br->seed, i, j, 0x7370) / 4294967296.0));
        foliage.add(nd.pos, -br->leafAreasAt[i] * shadeOm(*br));
        br->leafAreasAt[i] = 0;
      }
    }
    auto living = [&](auto& self, Branch& br) -> bool {
      if (!br.hasLAt) return false;
      bool alive = sumLA(br) > 0;
      for (const Child& ch : br.children)
        if (self(self, *ch.branch)) alive = true;
      const bool mayDie = br.order > 0 && (canLeaf(br) || br.lostShoots);
      const Params& c = orderSettings(settingsOrder(br));
      const double last = br.nodes.back()->formedAt;
      double leafEnd = last + foliageYrs;
      if (c.shortShootFraction > 0)
        for (const Node* nd : br.nodes)
          if (nd->isNode) leafEnd = js::Max(leafEnd, IsUndef(nd->spurOff) ? js::POSITIVE_INFINITY : nd->spurOff);
      if (br.early) leafEnd = js::POSITIVE_INFINITY;
      leafEnd = js::Min(br.bareFrom, leafEnd);
      if (!alive && mayDie && leafEnd <= checkTime) {
        kill(kill, br, Clamp(Mix(lastCheckTime, checkTime, frac(br, j + 7)), js::Max(br.birth, leafEnd), checkTime));
        return false;
      }
      if (leafEnd > checkTime && br.order > 0) alive = true;
      return alive || !mayDie;
    };
    for (Branch* br : branches)
      if (br->order == 0) living(living, *br);
  }
  // The leaf area each axis carries through the plant's life, at 20 times, as a running maximum
  {
    constexpr int M = 20;
    for (Branch* br : branches) br->carriedMax.assign(M + 1, 0.0);
    for (int m = 1; m <= M; m++) {
      const double sampleTime = (yearsToMaturity * m) / M;
      for (size_t bi = branches.size(); bi-- > 0;) {
        Branch* br = branches[bi];
        double la = 0;
        if (br->birth <= sampleTime && br->death > sampleTime) {
          const std::vector<double> a = nodeLeafAreas(*br, sampleTime, Mix(0.38, 1.0, static_cast<double>(m) / M));
          for (const double v : a) la += v;
          for (const Child& ch : br->children) la += js::OrElse(ch.branch->carriedAtStep, 0);
        }
        br->carriedAtStep = la;
        br->carriedMax[m] = js::Max(br->carriedMax[m - 1], la);
      }
    }
  }
  // Mature wood: the pipe model on everything ever grown, then on the plant at maturity
  {
    auto la = [&](const Branch& br) { return nodeLeafAreas(br, js::NOT_A_NUMBER, 1, br.early); };
    pipeRadii(la);
  }
  for (Branch* br : branches)
    for (Node* nd : br->nodes) nd->rMat = nd->radius;
  {
    const std::vector<Branch*> all = branches;
    std::vector<Branch*> mature;
    std::vector<std::pair<Branch*, std::vector<Child>>> keep;
    for (Branch* br : all)
      if (br->death > yearsToMaturity) mature.push_back(br);
    for (Branch* br : mature) {
      keep.emplace_back(br, br->children);
      std::vector<Child> kept;
      for (const Child& ch : br->children)
        if (ch.branch->death > yearsToMaturity) kept.push_back(ch);
      br->children = std::move(kept);
    }
    branches = mature;
    auto la = [&](const Branch& br) { return nodeLeafAreas(br, yearsToMaturity, 1); };
    pipeRadii(la);
    for (Branch* br : mature)
      for (Node* nd : br->nodes) nd->rMat = nd->radius;
    branches = all;
    for (auto& [br, ch] : keep) br->children = std::move(ch);
  }
  for (Branch* br : branches) br->rTipMat = br->nodes.back()->rMat;
  {
    std::vector<double> t;
    for (const Branch* br : branches)
      if (!br->isAerial && br->children.empty()) t.push_back(br->rTipMat);
    std::sort(t.begin(), t.end(), [](double a, double b) { return a < b; });
    freshShootR = cfg.crossSectionMode == CrossSectionMode::Ribbed || cfg.crossSectionMode == CrossSectionMode::CladodeFlat || t.empty()
                      ? js::POSITIVE_INFINITY
                      : t[(t.size() - 1) / 2];
  }

  // Aerial root origins, chosen once on the mature plant
  if (cfg.aerialRootDensity > 0.02) {
    for (Branch* br : branches) {
      if (br->death <= yearsToMaturity || (br->order < 1 && effMaxOrd > 1)) continue;
      for (size_t i = 1; i + 1 < br->nodes.size(); i++) {
        Node* nd = br->nodes[i];
        if (heightOf(nd->pos) > 0.45 && Hash32(br->seed, i, 0x726f6f) / 4294967296.0 < cfg.aerialRootDensity * 0.28)
          rootPlan.push_back({br, static_cast<int>(i), nd, Hash32(br->seed, i, 0x72736c) / 4294967296.0});
      }
    }
    if (!IsNull(cfg.aerialRootSpread) && rootPlan.size() > 28) {
      const Vec3 b0 = branches[0]->nodes[0]->pos;
      auto dOf = [&](const Vec3& q) {
        const Vec3 v = vector3::Sub(q, b0);
        return vector3::Len(vector3::Sub(v, vector3::Scale(upAxis, vector3::Dot(v, upAxis))));
      };
      double dMax = 1e-6;
      for (const RootPlan& o : rootPlan) dMax = js::Max(dMax, dOf(o.node->pos));
      const double k = 5 * Clamp(cfg.aerialRootSpread, 0, 1);
      struct Keyed {
        size_t idx;
        double key;
      };
      std::vector<Keyed> keyed;
      for (size_t idx = 0; idx < rootPlan.size(); idx++)
        keyed.push_back({idx, js::Log(js::Max(1e-12, rootPlan[idx].randomDraw)) / js::Exp(k * dOf(rootPlan[idx].node->pos) / dMax)});
      std::sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) { return b.key < a.key || (a.key == b.key && a.idx < b.idx); });
      keyed.resize(28);
      std::sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) { return a.idx < b.idx; });
      std::vector<RootPlan> kept;
      kept.reserve(keyed.size());
      for (const Keyed& e : keyed) kept.push_back(rootPlan[e.idx]);
      rootPlan = std::move(kept);
    }
    if (rootPlan.size() > 28) rootPlan.resize(28);
  }

  for (Branch* br : branches)
    if (br->death > yearsToMaturity) {
      matureList.push_back(br);
      br->hasNodesM = true;
      br->nodesM = br->nodes;
      br->childrenM.clear();
      for (const Child& ch : br->children) br->childrenM.push_back(ch.nodeIdx);
    }

  // A plant younger than mature shows its side shoots by their shown dates
  if (ageYears < yearsToMaturity - 1e-9) {
    const double keep = 1 - ageYears / yearsToMaturity;
    auto blend = [keep](double date, double m) { return std::isfinite(date) ? date - (date - m) * keep : date; };
    for (Branch* br : branches) {
      br->death0 = br->death;
      for (Node* nd : br->nodes) {
        nd->historyFormedAt = nd->formedAt;
        if (!IsUndef(nd->shownFormedAt)) nd->formedAt = blend(nd->formedAt, nd->shownFormedAt);
      }
      br->birth = br->nodes[0]->formedAt;
    }
    for (Branch* br : branches)
      if (br->early && br->hasTsMap) br->renewFrom = blend(br->renewFrom, br->tsMap(br->renewFrom));
    earlyBare();
    for (Branch* br : branches) {
      if (br->hasTsMap) br->death = blend(br->death, br->tsMap(br->death));
      if (br->parentBr) br->death = js::Min(br->death, br->parentBr->death);
    }
    setCrownT();
  }

  for (Branch* br : branches) {
    br->hasNodesAll = true;
    br->nodesAll = br->nodes;
  }
  hasTubeAxes = true;
  tubeAxes = branches;
  if (!clusterRecord) playbackPrep();

  // the plant at the age: axes born and not yet dead, each cut back to what had grown
  auto shown = [&](const Branch& br) { return (ageYears - br.birth > 1e-6 || br.nodes.back()->formedAt <= ageYears) && br.death > ageYears; };
  for (Branch* br : branches) {
    if (!shown(*br)) continue;
    std::vector<Node*>& nodes = br->nodes;
    size_t k = nodes.size();
    while (k > 1 && nodes[k - 1]->formedAt > ageYears) k--;
    if (k < nodes.size()) {
      const Node *n0 = nodes[k - 1], *n1 = nodes[k];
      const double f = Clamp((ageYears - n0->formedAt) / js::Max(1e-9, n1->formedAt - n0->formedAt), 0, 1);
      nodes.resize(k);
      if (f > 1e-3 || k < 2) {
        Node* nd = newNode();
        *nd = *n1;
        nd->pos = vector3::Lerp(n0->pos, n1->pos, js::Max(f, 1e-3));
        nd->isNode = false;
        nd->hasBuds = false;
        nd->buds.clear();
        nd->formedAt = ageYears;
        nodes.push_back(nd);
      }
    }
  }
  for (Branch* br : branches) {
    std::vector<Child> kept;
    for (const Child& ch : br->children)
      if (shown(*ch.branch) && ch.nodeIdx < static_cast<int>(br->nodes.size())) kept.push_back(ch);
    br->children = std::move(kept);
  }
  std::erase_if(branches, [&](const Branch* branch) { return !shown(*branch); });
  foliage = FoliageLight(fieldExtent, lightRes);
  deposit(foliage, ageYears, leafMulA);
  for (Branch* br : branches) {
    br->hasLA = br->hasLAt;
    br->leafAreas = br->leafAreasAt;
  }
  hasFoliageAt = true;
}

} // namespace verdant
