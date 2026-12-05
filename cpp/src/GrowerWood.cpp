// growPlant's PASS 1B (aerial roots), PASS 2 (wood at the age) and PASS 2B (wind sway)
// (src/verdant-core.js lines 2647-2842), line for line.
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Params.hpp"
#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

// ---- PASS 1B: AERIAL ROOTS (PROP ROOTS AT 1G, FLOATING VELAMEN AT 0G) ----
void Grower::roots() {
  pass("aerial roots", 0.58);
  auto rootT = [&](double u, double tNode) { return js::Max(tNode + 0.05 * Y, Y * (0.35 + 0.35 * u)); };
  rootGrowT = js::Max(js::Min(1, Y), 0.1 * Y);
  if (!(cfg.aerialRootDensity > 0.02)) return;
  struct Origin {
    Vec3 pos;
    std::optional<Vec3> dir;
    double r;
    Vec3 wind;
    const Node* windNode; // (the node whose wind it is: a prop root's)
    double ao;
    bool isEpiphyte;
    double seed, grow, thick, tb;
    int par;
  };
  std::vector<Origin> rootOrigins;
  if (!rootPlan.empty() || !branches.empty()) {
    for (size_t k = 0; k < rootPlan.size(); k++) {
      const RootPlan& o = rootPlan[k];
      const double tb = rootT(o.u, !IsUndef(o.nd->t0) ? o.nd->t0 : o.nd->t);
      if (A <= tb || o.br->death <= A || o.i >= static_cast<int>(o.br->nodes.size()) - 1) continue;
      const Node* nd = o.nd;
      rootOrigins.push_back({nd->pos, std::nullopt, js::Max(0.012, nd->rMat * 0.42), nd->wind, nd, Clamp(lightAt(nd->pos), 0.15, 1), false,
                             static_cast<double>(Hash32(o.br->seed, o.i, 0x72746b)), Clamp((A - tb) / rootGrowT, 0, 1),
                             Clamp((A - tb) / js::Max(1e-6, Y - tb), 0, 1), tb, static_cast<int>(k)});
    }
  } else {
    // Epiphytic basal aerial roots (orchids / bromeliads)
    const double rCnt = js::Round(10 * cfg.aerialRootDensity);
    for (int k = 0; k < rCnt; k++) {
      const double a = (k / js::Max(1, rCnt)) * js::PI * 2 + rng.nextSigned() * 0.3;
      const Vec3 radSub = V3::Add(V3::Scale(sideAxisX, js::Cos(a)), V3::Scale(sideAxisZ, js::Sin(a)));
      const double tb = rootT(Hash32(cfg.seed, k, 0x657069) / 4294967296.0, 0);
      if (A <= tb) continue;
      rootOrigins.push_back({V3::Scale(radSub, cfg.crownRadius * 0.8 + 0.015), V3::Norm(V3::Add(V3::Scale(radSub, 0.85), V3::Scale(upAxis, -0.52))), 0.0045, {0.1, 0.3, a}, nullptr, 0.85, true, static_cast<double>(Hash32(cfg.seed, k, 0x72746b)), Clamp((A - tb) / rootGrowT, 0, 1), Clamp((A - tb) / js::Max(1e-6, Y - tb), 0, 1), tb, -1});
    }
  }
  const size_t maxRoots = std::min<size_t>(28, rootOrigins.size());
  for (size_t rIdx = 0; rIdx < maxRoots; rIdx++) {
    Origin& orig = rootOrigins[rIdx];
    PRNG rng(orig.seed);
    std::vector<Node*> rNodes;
    Vec3 p = orig.pos;
    Vec3 d;
    if (orig.dir)
      d = *orig.dir;
    else {
      const double x = rng.nextSigned() * 0.35, z = rng.nextSigned() * 0.35;
      d = V3::Norm(V3::Add(V3::Scale(gravDir, s_g > 0.05 ? 0.9 : 0.2), {x, -0.35, z}));
    }
    Vec3 n = InitNormal(d);
    const double sg01 = Clamp(s_g, 0, 1), hOrig = heightOf(orig.pos);
    const double maxLen = orig.isEpiphyte ? cfg.leafSize * rng.range(0.55, 1.15) : Mix(Clamp(hOrig * 0.35, 0.4, 1.5), js::Max(1.0, hOrig * 1.25), sg01);
    const int segs = orig.isEpiphyte ? 16 : 12;
    const double ds = maxLen / segs, segsNow = orig.grow * segs;
    orig.r *= Mix(0.4, 1, orig.thick);
    bool anchored = false;
    {
      Node* nd = newNode();
      nd->pos = p;
      nd->dir = d;
      nd->normal = n;
      nd->radius = orig.r;
      nd->u = 0;
      nd->wind = orig.wind;
      nd->windOf = orig.windNode;
      nd->ao = orig.ao;
      nd->tApp = orig.tb;
      rNodes.push_back(nd);
    }
    for (int s = 1; s <= segs; s++) {
      if (s > segsNow + 1) break;
      const double u = static_cast<double>(s) / segs;
      const Vec3 fG = V3::Scale(V3::Perp(gravDir, d), s_gSense * (orig.isEpiphyte ? 0.9 : 3.2) * ds);
      const Vec3 bV = V3::Cross(d, n);
      const double wan = orig.isEpiphyte ? 3.2 : 0.45;
      const double r1 = rng.nextSigned() * wan * ds;
      const double r2 = rng.nextSigned() * wan * ds;
      const Vec3 fN = V3::Add(V3::Scale(n, r1), V3::Scale(bV, r2));
      const Vec3 fAway = V3::Scale(V3::Perp(V3::Scale(lightDir, -1), d), (1 - sg01) * 0.6 * ds);
      const Vec3 fT = V3::Add(V3::Add(fG, fN), fAway);
      const double fm = V3::Len(fT);
      if (fm > 1e-5) {
        const double ang = js::Min(0.45, fm);
        const Vec3 nd = V3::Norm(V3::Add(V3::Scale(d, js::Cos(ang)), V3::Scale(V3::Scale(fT, 1 / fm), js::Sin(ang))));
        n = Transport(d, n, nd);
        d = nd;
      }
      const double part = js::Min(1, segsNow - (s - 1));
      if (part < 1e-3) break;
      p = V3::AddS(p, d, ds * part);
      if (!orig.isEpiphyte && heightOf(p) <= 0.0) {
        p = liftTo(p, 0.0);
        anchored = true;
      }
      if (orig.isEpiphyte && heightOf(p) < orig.r) {
        p = liftTo(p, orig.r);
        const Vec3 nd = alongSubstrate(d, 0);
        n = Transport(d, n, nd);
        d = nd;
      }
      const double windF = 1 - u * (anchored ? 1 : 0.2);
      Node* nd = newNode();
      nd->pos = p;
      nd->dir = d;
      nd->normal = n;
      nd->radius = orig.r * (anchored ? 1.15 : Mix(1.0, 0.55, u));
      nd->u = u;
      nd->wind = {orig.wind[0] * windF, orig.wind[1], orig.wind[2]};
      nd->windSrc = orig.isEpiphyte ? nullptr : orig.windNode;
      nd->windF = windF;
      nd->ao = orig.ao;
      nd->tApp = part < 1 ? A : orig.tb + rootGrowT * s / segs;
      rNodes.push_back(nd);
      if (anchored) break;
    }
    for (Node* rn : rNodes) rn->rUn = orig.r * (rn->u > 0 ? Mix(1.0, 0.55, rn->u) : 1);
    if (anchored)
      for (size_t idx = 0; idx < rNodes.size(); idx++)
        rNodes[idx]->radius = orig.r * Mix(0.85, 1.45, static_cast<double>(idx) / js::Max(1, static_cast<double>(rNodes.size()) - 1));
    Branch* ar = newBranch();
    ar->order = 1;
    ar->cfgOrder = 1;
    ar->nodes = std::move(rNodes);
    ar->isAerial = true;
    ar->isEpiphyte = orig.isEpiphyte;
    ar->tb = orig.tb;
    ar->parPlan = orig.par;
    ar->thickA = Mix(0.4, 1, orig.thick);
    ar->tAnchor = anchored ? ar->nodes.back()->tApp : js::Infinity;
    aerialRoots.push_back(ar);
  }
}

// ---- PASS 2: WOOD AT THE AGE ----
Grower::WoodRule Grower::woodRule(const Branch& br, const Node& nd) const {
  const double end = js::Min(Y, !IsUndef(br.death0) ? br.death0 : br.death);
  const double t = !IsUndef(nd.t0) ? nd.t0 : nd.t;
  const double c0 = leafAreaMax(br, t), c1 = leafAreaMax(br, end);
  return {&br, end, t, c0, c1, js::Min({br.rTipMat, nd.rMat, meristem == MeristemLayout::ApicalRosette ? js::Infinity : freshShootR}), nd.rMat,
          end - t > 1e-9 && c1 - c0 > 1e-12, br.order == 0 && cfg.caudexSwelling > 0.01};
}
double Grower::woodRAt(const WoodRule& w, double x) const {
  const double fTime = x >= w.end ? 1 : Clamp((x - w.t) / js::Max(1e-9, w.end - w.t), 0, 1);
  const double f = w.byLeaves ? Clamp((leafAreaMax(*w.br, x) - w.c0) / (w.c1 - w.c0), 0, 1) : fTime;
  const double r0 = w.r0;
  double r = js::Sqrt(r0 * r0 + (w.rMat * w.rMat - r0 * r0) * f);
  if (w.caudex) r = Mix(r, r0 + (w.rMat - r0) * fTime, Clamp(cfg.caudexSwelling, 0, 1));
  return r * gmR;
}

void Grower::woodAtAge() {
  pass("wood at the age", 0.6);
  for (Branch* br : branches)
    for (Node* nd : br->nodes) {
      nd->radius = woodR(*br, *nd, A);
      nd->ao = Clamp(lightAt(nd->pos), 0.15, 1.0);
    }
  for (Branch* br : branches) {
    if (br->order == 0 || !br->parentBr) continue;
    const double cap = br->parentBr->nodes[br->parentIdx]->radius * OC(SO(*br)).junctionCap;
    for (Node* nd : br->nodes) nd->radius = js::Min(nd->radius, cap);
  }
}

// ---- PASS 2B: WIND SWAY FROM BEAM MECHANICS ----
void Grower::windSway() {
  pass("wind mechanics", 0.62);
  const double q = 0.5 * 1.2 * cfg.windRefSpeed * cfg.windRefSpeed;
  struct Mech {
    double F;
    Vec3 c;
    std::vector<double> M;
  };
  std::map<const Branch*, Mech> mech;
  for (size_t bi = branches.size(); bi-- > 0;) {
    const Branch& br = *branches[bi];
    const size_t nn = br.nodes.size();
    const std::vector<double> LAm = nodeLeafAreas(br, A, leafMulA);
    std::vector<double> F(nn, 0.0);
    std::vector<Vec3> P;
    for (const Node* nd : br.nodes) P.push_back(nd->pos);
    for (size_t i = 1; i < nn; i++) {
      const double segL = V3::Len(V3::Sub(P[i], P[i - 1]));
      F[i] = q * (1.0 * 2 * br.nodes[i]->radius * segL);
      F[i] += q * 0.3 * LAm[i];
    }
    struct Extra {
      size_t idx;
      double F;
      Vec3 pos;
    };
    std::vector<Extra> extra;
    for (const Child& ch : br.children) {
      auto it = mech.find(ch.branch);
      if (it != mech.end()) extra.push_back({static_cast<size_t>(ch.nodeIdx), it->second.F, it->second.c});
    }
    std::vector<double> M(nn, 0.0);
    double Ft = 0, cx = 0, cy = 0, cz = 0;
    for (size_t i = 0; i < nn; i++) {
      double m = 0;
      for (size_t j = i + 1; j < nn; j++) m += F[j] * V3::Len(V3::Sub(P[j], P[i]));
      for (const Extra& e : extra)
        if (e.idx >= i) m += e.F * V3::Len(V3::Sub(e.pos, P[i]));
      M[i] = m;
      Ft += F[i];
      cx += F[i] * P[i][0];
      cy += F[i] * P[i][1];
      cz += F[i] * P[i][2];
    }
    for (const Extra& e : extra) {
      Ft += e.F;
      cx += e.F * e.pos[0];
      cy += e.F * e.pos[1];
      cz += e.F * e.pos[2];
    }
    mech[&br] = {Ft, Ft > 0 ? Vec3{cx / Ft, cy / Ft, cz / Ft} : P[nn - 1], std::move(M)};
  }
  std::map<const Branch*, std::vector<double>> slope;
  for (Branch* br : branches) {
    const Params& c = OC(SO(*br));
    const double E = js::Max(1e6, c.stemModulusGPa * 1e9 * gmE);
    const std::vector<double>& M = mech[br].M;
    double disp = 0, th = 0;
    if (br->parentBr) {
      disp = js::OrElse(br->parentBr->nodes[br->parentIdx]->sway, 0);
      th = slope[br->parentBr][br->parentIdx];
    }
    std::vector<double> thA(br->nodes.size(), 0.0);
    for (size_t i = 0; i < br->nodes.size(); i++) {
      Node& nd = *br->nodes[i];
      if (nd.supported) {
        disp = 0;
        th = 0;
      }
      nd.sway = disp;
      thA[i] = th;
      nd.wind[0] = Clamp(disp / 0.22, 0, 6);
      if (i + 1 < br->nodes.size()) {
        const double segL = V3::Len(V3::Sub(br->nodes[i + 1]->pos, nd.pos)), r = js::Max(1e-4, nd.radius);
        const double ct = js::Cos(th);
        th = js::Min(1.2, th + M[i] / (E * js::PI * r * r * r * r / 4) * segL * ct * ct);
        disp += js::Sin(th) * segL;
      }
    }
    slope[br] = std::move(thA);
  }
  for (Branch* ar : aerialRoots)
    for (Node* rn : ar->nodes) {
      if (rn->windOf) rn->wind = rn->windOf->wind; // (the same array in the JavaScript)
      if (rn->windSrc) rn->wind[0] = rn->windSrc->wind[0] * rn->windF;
    }
}

} // namespace verdant
