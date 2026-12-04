// growPlant's PASS 4: generalized foliar organs. Rosettes (basal, with head leaves, and
// apical crowns, as parametric organs), then the leaves on the axes: needles, juvenile
// stand-ins, spurs, node sheaths, tendrils, with growth playback's years
// (src/verdant-core.js lines 3570-4449), line for line.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "LightField.hpp"
#include "FnRef.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"

namespace verdant {

namespace {
inline double jsMod(double a, double b) { return std::fmod(a, b); }
constexpr int NEEDLE_LOD_STEPS[5] = {1, 2, 4, 8, 16};
inline uint32_t nz(uint32_t h) { return h ? h : 1; }
} // namespace

void Grower::foliarOrgans() {
  pass("foliage", 0.77);
  leafSrc = DrawSource::live(leafRNG);
  PB_ON = !clusterRecord;
  axisOrgans = PB_ON;
  useLeafCfg(&OC(0));
  if (meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock)
    basalRosette();
  else if (meristem == MeristemLayout::ApicalRosette && !branches.empty())
    apicalRosette();
  else
    axisFoliage();
  // axis organs on a plant whose light field is too fine to keep: each its own light at
  // the field's 17 times, linearly between
  std::vector<OrganSet*> keyedSets;
  for (auto& os : bladeOrgans)
    if (os->axis && !os->light && !os->organs.empty()) keyedSets.push_back(os.get());
  if (!keyedSets.empty() && hasFoliageAt && age > 0.08 + 1e-9) {
    std::vector<double> ts;
    for (int k = 0; k <= 16; k++) ts.push_back(0.08 + (age - 0.08) * k / 16);
    for (OrganSet* os : keyedSets) {
      os->hasLightK = true;
      os->lightK = ts;
      for (Organ& o : os->organs) {
        o.hasLk = true;
        o.lk.clear();
      }
    }
    for (int k = 0; k <= 16; k++) {
      std::optional<FoliageLight> own;
      if (k != 16) own = foliageAt(ts[static_cast<size_t>(k)] * Y);
      const FoliageLight& fl = k == 16 ? foliage : *own;
      for (OrganSet* os : keyedSets)
        for (Organ& o : os->organs) o.lk.push_back(lightIn(fl, os->kind == OrganKind::tendril ? o.pos : o.base[0]));
    }
  }
  record(recFoliageR, nullptr);
  setCar(-1);
}

static std::unique_ptr<OrganSet> leafSetOf(const Grower& g, OrganKind kind, bool stipe) {
  auto os = std::make_unique<OrganSet>();
  os->kind = kind;
  os->years = g.Y;
  os->x = g.age;
  os->blade = *g.L;
  os->derived.peakPow = g.peakPow;
  os->derived.vFoldRad = g.vFoldRad;
  os->derived.varCol = g.varCol;
  os->derived.abaxCol = g.abaxCol;
  if (stipe) os->derived.stipeCol = hexRgb(g.L->stipeColor.view());
  os->scene.s_g = g.s_g;
  os->scene.gravDir = g.gravDir;
  os->scene.upAxis = g.upAxis;
  os->scene.waterY = g.waterY;
  os->scene.floor = Grower::LEAF_FLOOR;
  return os;
}

// ---- basal rosettes and tussocks (with head leaves) ----
void Grower::basalRosette() {
  const bool tussock = meristem == MeristemLayout::CaespitoseTussock;
  const double count = js::round((tussock ? 44 : 26) * cfg.leafDensity);
  const double divR = deg2rad(cfg.divAngle);
  const double heading = clamp(cfg.rosetteHeading, 0, 1);
  const double headF = !tussock ? clamp(cfg.headLeaves, 0, 0.9) : 0;
  const double headR = effLeafSz * 0.27;
  const Vec3 blanchC = linRgb(0.88, 0.92, 0.66);
  const double rosetteWindPh = (hash32(cfg.seed, 0x77696e64) / 4294967296.0) * js::PI * 2;
  const bool organsOn = !clusterRecord;
  enum Mode { none,
              mesh,
              sets };
  const Mode organMode = organsOn && L->leafComplexity == LeafComplexity::Simple ? (cfg.organsAsMesh ? mesh : sets) : none;
  const bool organGpu = bladeIsFlat(*L) && !(waterY > 0.02);
  const Mode frondMode = organsOn && L->leafComplexity == LeafComplexity::Pinnate && bladeIsOpen(*L) && !(L->midribRadius > 0)
                             ? (cfg.organsAsMesh ? mesh : sets)
                             : none;
  const Mode headMode = organsOn ? (cfg.organsAsMesh ? mesh : sets) : none;
  auto headRAt = [&](double x) { return cfg.leafSize * mix(0.38, 1.0, x) * 0.27; };
  OrganSet* headSet = nullptr;
  const double coilK = L->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
  std::map<std::vector<int>, OrganSet*> organSetsBy; // (the JavaScript's string keys)
  for (double k = 0; k < count; k++) {
    const double frac = k / js::max(1, count - 1);
    const double a = k * divR + leafSrc.nextSigned() * 0.12;
    const Vec3 rad = V3::add(V3::scale(sideAxisX, js::cos(a)), V3::scale(sideAxisZ, js::sin(a)));
    if (frac < headF) {
      const double t = frac / headF;
      const Vec3 hb = V3::addS(V3::scale(rad, cfg.crownRadius * 0.2), upAxis, 0.01);
      const Col col = C3::lerp(baseLeafCol, blanchC, clamp(cfg.headBlanch, 0, 1) * (1 - 0.6 * t));
      const Vec3 hw = {0, 0, rosetteWindPh + 0 * leafSrc.next()};
      const double hao = clamp(lightAt(hb), 0.3, 1) * mix(0.75, 1, t);
      auto head = [&](double R) {
        emitHeadLeaf(hb, rad, t, R, js::max(0.3, cfg.headElongation), deg2rad(cfg.headWrapDeg), cfg.headPeel, col, hw, hao);
      };
      if (headMode == sets) {
        if (js::abs(headRAt(age) - headR) > 1e-12) trap(); // head leaf size not linear in age
        MeshBuf* keepBuf = leaves;
        MeshBuf m0, m1;
        leaves = &m0;
        head(headRAt(0));
        leaves = &m1;
        head(headRAt(1));
        leaves = keepBuf;
        if (!headSet) {
          auto os = std::make_unique<OrganSet>();
          os->kind = OrganKind::linear;
          os->years = Y;
          os->x = age;
          headSet = os.get();
          bladeOrgans.push_back(std::move(os));
        }
        MeshBuf& H = headSet->mesh;
        const uint32_t b0 = H.count;
        for (uint32_t v = 0; v < m1.count; v++) {
          const Vec3 P = {m1.pos[v * 3], m1.pos[v * 3 + 1], m1.pos[v * 3 + 2]};
          H.vert(P, {m1.norm[v * 3], m1.norm[v * 3 + 1], m1.norm[v * 3 + 2]}, m1.uv[v * 2], m1.uv[v * 2 + 1], colAt(m1, v),
                 {m1.wind[v * 3], m1.wind[v * 3 + 1], m1.wind[v * 3 + 2]}, m1.order[v], m1.ao[v]);
          for (int j = 0; j < 3; j++) headSet->rate.push_back(m1.pos[v * 3 + j] - m0.pos[v * 3 + j]);
        }
        for (uint32_t i : m1.idx) H.idx.push_back(b0 + i);
        organTris += m1.idx.size() / 3;
      } else
        head(headR);
      continue;
    }
    const Vec3 side = V3::norm(V3::cross(upAxis, rad));
    auto baseAt = [&](double x) {
      const double eS = cfg.leafSize * mix(0.38, 1.0, x), hR = eS * 0.27;
      const double rOff = cfg.crownRadius * js::sqrt(frac) * (heading > 0.3 ? 0.35 : 1.0) + (headF > 0 ? hR * 0.55 : 0);
      return V3::addS(V3::scale(rad, rOff), upAxis, 0.01 + (1 - frac) * heading * eS * 0.12);
    };
    const Vec3 baseP = baseAt(age);
    double pitch, archUse, szF, tint = 1.0;
    if (heading > 0.05) {
      const bool isWrapper = frac > 0.78;
      pitch = isWrapper ? mix(0.85, 1.25, (frac - 0.78) / 0.22) : mix(0.45, 1.08, frac / 0.78);
      archUse = isWrapper ? mix(-0.4, cfg.bladeArch + 0.4, (frac - 0.78) / 0.22)
                          : mix(-2.25, -1.35, frac / 0.78) * heading + cfg.bladeArch * (1 - heading);
      szF = mix(0.58, 1.08, js::pow(frac, 0.55));
      tint = mix(1.22, 0.88, frac);
    } else if (headF > 0) {
      const double t2 = (frac - headF) / (1 - headF);
      pitch = mix(!isNull(cfg.rosetteInnerDeg) ? deg2rad(cfg.rosetteInnerDeg) : 1.18,
                  !isNull(cfg.rosetteOuterDeg) ? deg2rad(cfg.rosetteOuterDeg) : 1.5, t2);
      archUse = cfg.bladeArch * mix(0.6, 1.2, t2);
      szF = mix(0.75, 1.05, t2);
    } else {
      const double pIn = !isNull(cfg.rosetteInnerDeg) ? deg2rad(cfg.rosetteInnerDeg) : (tussock ? 0.12 : 0.32);
      const double pOut = !isNull(cfg.rosetteOuterDeg) ? deg2rad(cfg.rosetteOuterDeg) : (tussock ? 0.78 : 1.28);
      pitch = mix(pIn, pOut, frac);
      archUse = cfg.bladeArch * mix(0.6, 1.15, frac);
      szF = mix(0.55, 1.1, js::sin(frac * js::PI * 0.75 + 0.3));
    }
    const double yF = clamp(cfg.rosetteYoungFraction, 0, 0.9), dF = clamp(cfg.rosetteDeadFraction, 0, 0.9);
    const double leafAge = yF > 0 && frac < yF ? frac / yF : 1;
    const bool isDead = dF > 0 && frac > 1 - dF;
    auto szAt = [&](double x) {
      double v = cfg.leafSize * mix(0.38, 1.0, x) * szF;
      if (leafAge < 1) v *= mix(0.25, 1, leafAge);
      return v;
    };
    const double sz = szAt(age);
    if (leafAge < 1) {
      pitch *= mix(0.35, 1, leafAge);
      tint *= 1.1;
    }
    if (isDead) {
      pitch = js::min(1.5, pitch * 1.18);
      archUse *= 1.6;
    }
    const Vec3 dir = V3::norm(V3::add(V3::scale(rad, js::sin(pitch)), V3::scale(upAxis, js::cos(pitch))));
    const Col keepCol = baseLeafCol;
    if (isDead) baseLeafCol = C3::lerp(baseLeafCol, hexRgb(cfg.senescentColor.view()), 0.85);
    leafAgeNow = leafAge;
    const Vec3 wind = {0, 0.05, rosetteWindPh + leafSrc.nextSigned() * 0.35};
    auto linErr = [&](const Vec3& b0, const Vec3& b1, double s0, double s1) {
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::max(err, js::abs(b0[i] + (b1[i] - b0[i]) * age - baseP[i]));
      return js::max(err, js::abs(s0 + (s1 - s0) * age - sz));
    };
    if (frondMode != none) {
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      MeshBuf* keepBuf = leaves;
      bx.coilRows = (1 - 0.08) * coilK;
      MeshBuf tmp;
      if (frondMode == sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, sz, wind, 1, archUse, tint);
      if (frondMode == sets) organTris += leaves->idx.size() / 3;
      leaves = keepBuf;
      leafSrc = real;
      bx.coilRows = 0;
      const Vec3 b0 = baseAt(0), b1 = baseAt(1);
      const double s0 = szAt(0), s1 = szAt(1);
      Organ o;
      o.base = {b0, V3::sub(b1, b0)};
      o.len = {s0, s1 - s0};
      o.dir = dir;
      o.side = side;
      o.arch = archUse;
      o.tint = tint;
      o.wind = wind;
      o.ageF = leafAge;
      o.col = baseLeafCol;
      o.light = lightAt(baseP);
      o.hasDraws = true;
      o.draws.assign(log.begin() + 1, log.end());
      o.tl = leafLife(log[0]);
      if (linErr(b0, b1, s0, s1) > 1e-9) trap(); // parametric organ not linear in age
      std::unique_ptr<OrganSet> osNew = leafSetOf(*this, OrganKind::frond, true);
      osNew->coilK = coilK;
      osNew->coilRows = (1 - 0.08) * coilK;
      std::vector<std::array<int, 6>> layout;
      std::array<int, 4> pin{};
      auto onPinna = [&](int k2, int sg, int sk, int ss) { pin = {k2, sg, sk, ss}; };
      auto onBlade = [&](double, int segs, int cols) { layout.push_back({pin[0], pin[1], pin[2], pin[3], segs, cols}); };
      OrganHooks hk;
      hk.onPinna = onPinna;
      hk.onBlade = onBlade;
      MeshBuf scratch;
      evalOrgan(*osNew, o, 1, scratch, &hk);
      std::vector<int> key = {1};
      for (const auto& r : layout) key.insert(key.end(), r.begin(), r.end());
      OrganSet*& os = organSetsBy[key];
      if (!os) {
        osNew->layout = layout;
        os = osNew.get();
        bladeOrgans.push_back(std::move(osNew));
      }
      os->organs.push_back(std::move(o));
    } else if (organMode != none) {
      struct Cap {
        double phase;
        int segs, cols;
      };
      std::optional<Cap> cap;
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      bx.coilRows = (1 - 0.08) * coilK;
      auto onBlade = [&](double phase, int segs, int cols) { cap = Cap{phase, segs, cols}; };
      bx.onBlade = onBlade;
      MeshBuf* keepBuf = leaves;
      MeshBuf tmp;
      if (organMode == sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, sz, wind, 1, archUse, tint);
      if (organMode == sets) organTris += leaves->idx.size() / 3;
      leaves = keepBuf;
      leafSrc = real;
      bx.onBlade = {};
      bx.coilRows = 0;
      if (!cap) cap = Cap{0, 0, 0};
      const Vec3 b0 = baseAt(0), b1 = baseAt(1);
      const double s0 = szAt(0), s1 = szAt(1);
      Organ o;
      o.base = {b0, V3::sub(b1, b0)};
      o.len = {s0, s1 - s0};
      o.dir = dir;
      o.side = side;
      o.aspect = L->laminaAspect;
      o.arch = archUse;
      o.camber = L->laminaCamber;
      o.ruffle = L->marginRuffle;
      o.pet = L->petioleRatio;
      o.wind = wind;
      o.ord = 1;
      o.tint = tint;
      o.col = baseLeafCol;
      o.light = lightAt(baseP);
      o.phase = cap->phase;
      o.tl = leafLife(log[0]);
      if (!organGpu) {
        o.hasDraws = true;
        o.draws.assign(log.begin() + 1, log.end());
      }
      if (linErr(b0, b1, s0, s1) > 1e-9) trap();
      const std::vector<int> key = organGpu ? std::vector<int>{0, cap->segs, cap->cols} : std::vector<int>{2};
      OrganSet*& os = organSetsBy[key];
      if (!os) {
        std::unique_ptr<OrganSet> n = leafSetOf(*this, OrganKind::blade, false);
        n->gpu = organGpu;
        n->rows = organGpu ? cap->segs : 0;
        n->cols = organGpu ? cap->cols : 0;
        n->coilK = coilK;
        n->coilRows = (1 - 0.08) * coilK;
        os = n.get();
        bladeOrgans.push_back(std::move(n));
      }
      os->organs.push_back(std::move(o));
    } else
      emitFoliarOrgan(baseP, dir, side, sz, wind, 1, archUse, tint);
    leafAgeNow = 1;
    baseLeafCol = keepCol;
  }
}

// ---- apical rosettes: each stem's crown (the plant's, its suckers') ----
void Grower::apicalRosette() {
  std::vector<Branch*> crownStems;
  for (Branch* b : branches)
    if (b == branches[0] || (b->sucker && !b->parentBr)) crownStems.push_back(b);
  LightKeys* crownLightK = nullptr;
  auto crownLight = [&]() -> LightKeys* {
    if (crownLightK) return crownLightK;
    auto at = [&](double t) {
      if (hasFoliageAt && t < age - 1e-12) return foliageAt(t * Y).lad;
      return foliage.lad;
    };
    std::vector<double> ts = {0.08};
    for (Branch* b : crownStems)
      for (Node* n : b->hasNodesAll ? b->nodesAll : b->nodes) {
        const double t = n->t / Y;
        if (t > 0.08 && t < age - 1e-9) ts.push_back(t);
      }
    ts.push_back(age);
    std::sort(ts.begin(), ts.end(), [](double p, double q) { return p < q; });
    ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
    auto K = std::make_unique<LightKeys>();
    for (size_t i = 0; i + 1 < ts.size(); i++) {
      const int ia = static_cast<int>(K->snaps.size());
      K->snaps.push_back(at(ts[i]));
      K->snaps.push_back(at(ts[i + 1] - js::min(1e-7, (ts[i + 1] - ts[i]) * 0.01)));
      K->iv.push_back({ts[i], ts[i + 1], ia, ia + 1});
    }
    K->ext = foliage.ext;
    K->res = foliage.res;
    K->k = kExt;
    K->dir = lightDir;
    K->sky = skyDirs;
    K->skyF = skyF;
    K->end = age;
    K->last = static_cast<int>(K->snaps.size());
    K->snaps.push_back(foliage.lad);
    crownLightK = K.get();
    lightKeysOwn.push_back(std::move(K));
    return crownLightK;
  };
  for (Branch* trunkP : crownStems) {
    Branch& trunk = *trunkP;
    const std::optional<Sucker>& sk = trunk.sucker;
    const double ownAge = sk ? clamp(age - sk->e, 0, 1) : age, mulS = mix(0.38, 1.0, ownAge);
    const double effLeafSz = cfg.leafSize * mulS;
    const Node& tip = *trunk.nodes.back();
    const double count = js::max(3, js::round(14 * cfg.leafDensity * (sk ? mix(0.55, 1, sk->f) : 1)));
    const DrawSource realSrc = leafSrc;
    PRNG skRng(nz(hash32(trunk.seed, 0x63726f)));
    if (sk) leafSrc = DrawSource::live(skRng);
    const double divR = deg2rad(cfg.divAngle);
    const double droopMax = !isNull(cfg.crownDroopDeg) ? deg2rad(clamp(cfg.crownDroopDeg, 20, 170)) : 1.32;
    const double dF = clamp(cfg.rosetteDeadFraction, 0, 0.9);
    const bool crownOn = !clusterRecord && (L->leafComplexity == LeafComplexity::Simple ||
                                            (L->leafComplexity == LeafComplexity::Pinnate && bladeIsOpen(*L)));
    enum Mode { none,
                mesh,
                sets };
    const Mode crownMode = crownOn ? (cfg.organsAsMesh ? mesh : sets) : none;
    const std::vector<Node*>& crownNodes = trunk.hasNodesAll ? trunk.nodesAll : trunk.nodes;
    std::optional<CrownAnchor> anchor;
    if (crownMode != none) {
      CrownAnchor an;
      for (const Node* n : crownNodes) {
        an.t.push_back(n->t / Y);
        an.pos.push_back(n->pos);
        an.dir.push_back(n->dir);
        an.normal.push_back(n->normal);
        an.wind.push_back(n->wind);
        an.radius.push_back(n->radius);
        an.ao.push_back(n->ao);
      }
      an.r = tip.radius;
      an.upTo = age;
      const TipFrame at = crownTip(an, age);
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::max(err, js::abs(at.pos[i] - tip.pos[i]));
      err = js::max(err, js::max(V3::len(V3::sub(at.dir, tip.dir)), V3::len(V3::sub(at.normal, tip.normal))));
      if (err > 1e-12) trap(); // crown anchor is not the trunk tip
      anchor = std::move(an);
    }
    std::map<int, OrganSet*> crownSetsBy;
    const double crownCoilK = L->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
    for (double k = 0; k < count; k++) {
      const double frac = k / js::max(1, count - 1);
      const bool isDead = dF > 0 && frac > 1 - dF;
      const double a = k * divR;
      const Vec3 rad = V3::rotAxis(tip.normal, tip.dir, a);
      const Vec3 side = V3::norm(V3::cross(tip.dir, rad));
      const bool furled = k < js::round(js::orElse(cfg.furledLeaves, 0)) && L->leafComplexity == LeafComplexity::Simple;
      const double collapse = isDead ? clamp(js::orElse(cfg.deadLeafCollapse, 0), 0, 1) : 0;
      double pitch = isDead ? mix(droopMax, js::max(droopMax, 2.75), (frac - (1 - dF)) / dF)
                            : mix(0.28, droopMax, dF > 0 ? frac / (1 - dF) : frac);
      if (furled) pitch = 0.05 + 0.03 * k;
      if (collapse > 0) pitch = mix(pitch, 2.85, collapse);
      const Vec3 dir = V3::norm(V3::add(V3::scale(tip.dir, js::cos(pitch)), V3::scale(rad, js::sin(pitch))));
      struct Sheath {
        double sl, f;
        Col col;
      };
      std::optional<Sheath> sheath;
      if (cfg.leafSheathLength > 0) {
        const double sl = effLeafSz * cfg.leafSheathLength * mix(0.6, 1, frac), f = mix(1.04, 1.18, frac);
        const Col col = C3::scale(C3::lerp(hexRgb(cfg.sheathColor.view()), baseLeafCol, 0.35), 0.86 + 0.26 * jsMod(k * 0.618034, 1));
        sheath = Sheath{sl, f, col};
        if (crownMode == none) sheathMesh(*leaves, frames(trunk.nodes), sl, f, a, col);
      }
      const Col keepCol = baseLeafCol;
      if (isDead) baseLeafCol = C3::lerp(baseLeafCol, hexRgb(cfg.senescentColor.view()), 0.85);
      const Vec3 cBase = V3::addS(tip.pos, rad, tip.radius * 0.5);
      const double cSz = effLeafSz * mix(0.72, 1.05, frac);
      const double cArch = furled ? 0 : cfg.bladeArch * mix(0.65, 1.2, frac) * (isDead ? 0.3 * (1 - collapse) : 1);
      leafFurl = furled ? 1 : 0;
      leafWilt = collapse;
      if (crownMode != none) {
        std::vector<double> log;
        const DrawSource real = leafSrc;
        struct Cap {
          double phase;
          int segs, cols;
        };
        std::optional<Cap> cap;
        leafSrc.log = &log;
        bx.coilRows = (1 - 0.08) * crownCoilK;
        std::vector<std::array<int, 6>> layout;
        std::optional<std::array<int, 4>> pin;
        auto onPinna = [&](int k2, int sg, int sk2, int ss) { pin = std::array<int, 4>{k2, sg, sk2, ss}; };
        auto onBlade = [&](double phase, int segs, int cols) {
          if (!cap) cap = Cap{phase, segs, cols};
          if (pin) layout.push_back({(*pin)[0], (*pin)[1], (*pin)[2], (*pin)[3], segs, cols});
        };
        bx.onPinna = onPinna;
        bx.onBlade = onBlade;
        MeshBuf* keepBuf = leaves;
        MeshBuf tmp;
        if (crownMode == sets) leaves = &tmp;
        if (sheath) sheathMesh(*leaves, frames(trunk.nodes), sheath->sl, sheath->f, a, sheath->col);
        emitFoliarOrgan(cBase, dir, side, cSz, tip.wind, 1, cArch);
        if (crownMode == sets) organTris += leaves->idx.size() / 3;
        leaves = keepBuf;
        leafSrc = real;
        bx.onBlade = {};
        bx.onPinna = {};
        bx.coilRows = 0;
        const double sc0 = cSz / mulS, e0 = sk ? sk->e : 0;
        Organ o;
        o.crown = Organ::Crown{a, pitch};
        o.len = {sc0 * (0.38 - 0.62 * e0), sc0 * 0.62};
        o.arch = cArch;
        o.tint = 1;
        o.ord = 1;
        o.ageF = 1;
        o.col = baseLeafCol;
        o.light = lightAt(cBase);
        o.hasDraws = true;
        o.draws.assign(log.begin() + 1, log.end());
        o.tl = leafLife(log[0]);
        o.furl = leafFurl;
        o.wilt = leafWilt;
        if (sheath)
          o.sheath = Organ::Sheath{{sheath->sl / mulS * (0.38 - 0.62 * e0), sheath->sl / mulS * 0.62}, sheath->f, sheath->col};
        if (sk) o.life = Lin{sk->e * Y, js::Infinity};
        const bool fr = L->leafComplexity == LeafComplexity::Pinnate;
        if (fr)
          o.layout = layout;
        else {
          o.aspect = L->laminaAspect;
          o.camber = L->laminaCamber;
          o.ruffle = L->marginRuffle;
          o.pet = L->petioleRatio;
          o.phase = cap ? cap->phase : 0;
        }
        OrganSet*& os = crownSetsBy[fr ? 1 : 0];
        if (!os) {
          std::unique_ptr<OrganSet> n = leafSetOf(*this, fr ? OrganKind::frond : OrganKind::blade, true);
          n->anchor = anchor;
          n->light = crownLight();
          n->coilK = crownCoilK;
          n->coilRows = (1 - 0.08) * crownCoilK;
          os = n.get();
          bladeOrgans.push_back(std::move(n));
        }
        os->organs.push_back(std::move(o));
      } else
        emitFoliarOrgan(cBase, dir, side, cSz, tip.wind, 1, cArch);
      leafFurl = 0;
      leafWilt = 0;
      baseLeafCol = keepCol;
    }
    leafSrc = realSrc;
  }
}

// ---- leaves on the axes ----
void Grower::axisFoliage() {
  const Vec3 barkCol = hexRgb(cfg.barkColor.view());
  const Vec3 greenStemCol = hexRgb(cfg.stemGreenColor.view());
  const bool isRibbed = cfg.crossSectionMode == CrossSectionMode::Ribbed;
  const bool isCladode = cfg.crossSectionMode == CrossSectionMode::CladodeFlat;
  const bool isPinnateNow = false;
  (void)isPinnateNow;
  auto nodesOf = [](const Branch& b) -> const std::vector<Node*>& { return b.hasNodesAll ? b.nodesAll : b.nodes; };
  auto inParent = [&](const Branch& br, const Vec3& q, const std::optional<Span>& l) {
    if (!br.parentBr) return false;
    const Branch& P = *br.parentBr;
    const Node& pn = *(br.parentIdx < static_cast<int>(P.nodes.size()) ? P.nodes : P.nodesAll)[static_cast<size_t>(br.parentIdx)];
    const Vec3 rel = V3::sub(q, pn.pos);
    const Vec3 radial = V3::sub(rel, V3::scale(pn.dir, V3::dot(rel, pn.dir)));
    const double pr = l ? pbR(P, pn, *l) : pn.radius;
    return V3::len(radial) < pr * (isRibbed ? 1 + cfg.ribDepth : 1.02) && js::abs(V3::dot(rel, pn.dir)) < pr * 3;
  };
  // ---- needles ----
  PRNG needleRNG(js::toUint32(js::toInt32(cfg.seed) ^ 0x2545F491));
  std::map<const Params*, std::map<std::pair<int, double>, int>> needleTmplOf;
  auto needleTemplate = [&](const Params& c, double segLen, int rb, double mul) -> int {
    auto& key = needleTmplOf[&c];
    auto f = key.find({rb, mul});
    if (f != key.end()) return f->second;
    const double r0 = 0.0015 * js::pow(2, rb / 2.0) / segLen;
    const double nLen = c.leafSize * mul / segLen, hw = nLen * js::max(0.02, c.laminaAspect) * 0.5;
    const double sites = js::max(1, js::round(c.needlesPerM * segLen / js::max(1, js::round(c.fascicleSize))));
    const double fas = js::max(1, js::round(c.fascicleSize));
    const double ang = deg2rad(c.needleAngleDeg);
    PRNG rng(js::toUint32(static_cast<double>(0x2545F491 ^ js::imul(rb + 64, static_cast<int32_t>(0x9E3779B1u)))));
    const Col col0 = C3::scale(baseLeafCol, 0.78), col1 = C3::scale(baseLeafCol, 1.08);
    struct Needle {
      Vec3 b, tip, e1, e2;
    };
    std::vector<Needle> needles;
    for (double k = 0; k < sites; k++) {
      const double z = (k + 0.5) / sites, az = k * 2.39996;
      for (double fi = 0; fi < fas; fi++) {
        const double a2 = az + (fas > 1 ? (fi / fas) * js::PI * 2 : 0);
        const Vec3 rad = {js::cos(a2), js::sin(a2), 0};
        const double tilt = ang + (fas > 1 ? 0.12 * js::sin(fi * 2.1) : 0) + rng.nextSigned() * 0.12;
        const Vec3 d = V3::norm(V3::add(V3::scale({0, 0, 1}, js::cos(tilt)), V3::scale(rad, js::sin(tilt))));
        const double len = nLen * (1 + rng.nextSigned() * 0.12);
        const Vec3 b = V3::addS({0, 0, z}, rad, r0 * 0.9), tp = V3::addS(b, d, len);
        needles.push_back({b, tp, V3::norm(V3::cross(d, rad)), V3::norm(V3::cross(d, V3::norm(V3::cross(d, rad))))});
      }
    }
    auto spikes = [&](int every) {
      MeshBuf tm;
      const double w = hw * every;
      for (size_t q = 0; q < needles.size(); q += static_cast<size_t>(every)) {
        const Needle& nd = needles[q];
        const Vec3 ring[4] = {V3::addS(nd.b, nd.e1, w), V3::addS(nd.b, nd.e2, w * 0.7), V3::addS(nd.b, nd.e1, -w),
                              V3::addS(nd.b, nd.e2, -w * 0.7)};
        for (int r = 0; r < 4; r++) {
          const Vec3 p0 = ring[r], p1 = ring[(r + 1) % 4];
          const Vec3 n = V3::norm(V3::cross(V3::sub(p1, p0), V3::sub(nd.tip, p0)));
          const uint32_t v0 = tm.vert(p0, n, 0, 0, col0, {0, 0, 0}, 0, 1);
          tm.vert(p1, n, 1, 0, col0, {0, 0, 0}, 0, 1);
          tm.vert(nd.tip, n, 0.5, 1, col1, {0, 0.15, 0}, 0, 1);
          tm.tri(v0, v0 + 1, v0 + 2);
        }
      }
      return tm;
    };
    LeafSet st;
    for (int e : NEEDLE_LOD_STEPS) st.lods.push_back(spikes(e));
    st.needleW = 2 * hw * segLen;
    st.perInst = static_cast<int>(sites * fas);
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(st));
    key[{rb, mul}] = id;
    return id;
  };
  auto pushNeedles = [&](const Params& c, double seg, const Vec3& pos, const Vec3& d, const Vec3& refN, double r, const Vec3& w,
                         double ord) {
    const int rb = static_cast<int>(clamp(js::round(2 * js::log2(js::max(r, 0.0015) / 0.0015)), 0, 16));
    const double mul = pbNow || !instSpan ? leafMulA : js::round(mix(0.38, 1, clamp((*instSpan)[0] / Y, 0.08, 1)) * 20) / 20;
    LeafSet& set = leafSets[static_cast<size_t>(needleTemplate(c, seg, rb, mul))];
    const Vec3 x = V3::norm(V3::rotAxis(V3::perp(refN, d), d, needleRNG.range(0, 6.28)));
    const Vec3 y = V3::cross(d, x);
    const double ao = clamp(lightInst(pos), 0.22, 1.0);
    const double nb = L->normalBias * 0.5, tn = 1 + needleRNG.nextSigned() * 0.08;
    set.inst.insert(set.inst.end(), {pos[0], pos[1], pos[2], x[0] * seg, x[1] * seg, x[2] * seg, y[0] * seg, y[1] * seg, y[2] * seg,
                                     d[0] * seg, d[1] * seg, d[2] * seg, 0, 0, 0, nb, tn, ord, ao, w[0], w[1], w[2]});
    set.timeline.insert(set.timeline.end(), instLife.begin(), instLife.end());
    const Span life = instSpan ? *instSpan : Span{0, js::Infinity};
    set.life.insert(set.life.end(), life.begin(), life.end());
    set.car.push_back(carNow);
    set.n++;
    if (pbNow) leafCount += set.perInst;
  };
  auto emitNeedles = [&](Branch& br, const Params& c, const std::vector<Node*>& N, bool shed) {
    const double seg = js::max(0.005, c.needleSegmentLength);
    std::vector<double> cum = {0};
    for (size_t i = 1; i < N.size(); i++) cum.push_back(cum[i - 1] + V3::len(V3::sub(N[i]->pos, N[i - 1]->pos)));
    const double total = cum.back(), s0 = br.L * c.foliageStart, step = seg;
    const double n = js::max(0, js::floor((total - s0) / seg) + 1);
    size_t j = 1;
    for (double m = 0; m < n; m++) {
      const double sAt = s0 + m * step;
      while (j < N.size() - 1 && cum[j] < sAt) j++;
      Node& nd = *N[j];
      const double q = 0.35 + 0.65 * (hash32(br.seed, m, 0x6a756e) / 4294967296.0);
      const bool coarse = br.internode >= twigSp * 1.5;
      bool now = !shed && leafState(br, nd, A) >= 2;
      if (!shed && !now) {
        const double ct = nd.crownT;
        now = coarse && A < br.bareFrom && nd.t <= A && ct > A && ct != js::Infinity && A < nd.t + js::min(ct - nd.t, juvYrs) * q;
      }
      std::optional<Span> life;
      const double fs = clamp((sAt - cum[j - 1]) / js::max(1e-9, cum[j] - cum[j - 1]), 0, 1);
      if (PB_ON) {
        const Span tip = tipI(br, *N[j - 1], nd, fs);
        const Span young = bareCut(br, coarse ? joinI(tip, beforeKids(br, static_cast<int>(j), tip)) : tip);
        life = pbLife(joinI(joinI(young, leafI(br, nd, false)), coarse ? juvI(br, static_cast<int>(j), nd, q) : NONE), now);
        if (!life) continue;
      } else if (!now)
        continue;
      needleRNG.setState(nz(hash32(br.seed, m, 0x6e6564)));
      tagInst('N', {double(br.seed), double(m)});
      const Node &a = *N[j - 1], &b = *N[j];
      const double t = fs;
      const Vec3 pos = V3::lerp(a.pos, b.pos, t), d = V3::norm(V3::lerp(a.dir, b.dir, t));
      if (c.dieback > 0.02 && br.order >= effMaxOrd - 1 && sAt / br.L > (1 - c.dieback * 0.85)) continue;
      const std::optional<Timeline> ll = leafLife(needleRNG.next());
      instLife = ll ? *ll : ALWAYS;
      instSpan = life;
      pbNow = now;
      const double r = now ? mix(a.radius, b.radius, t) : mix(pbR(br, a, *life), pbR(br, b, *life), t);
      pushNeedles(c, seg, pos, d, a.normal, r, a.wind, br.order + 0.5);
      instSpan.reset();
      pbNow = true;
    }
  };
  // ---- a leaf on an axis: an instance where its template fits, else a mesh or an organ ----
  struct AxisNd {
    Branch* br;
    Node* nd;
  };
  std::optional<AxisNd> axisNd;
  std::map<const Params*, std::map<std::vector<int>, OrganSet*>> axisSetsBy;
  auto nodeRAt = [&](const Branch& br, const Node& nd, double x) {
    double r = woodR(br, nd, x * Y);
    if (br.order != 0 && br.parentBr) {
      const Node& pn = *nodesOf(*br.parentBr)[static_cast<size_t>(br.parentIdx)];
      r = js::min(r, woodR(*br.parentBr, pn, x * Y) * OC(SO(br)).junctionCap);
    }
    return r;
  };
  bool axisLightDone = false;
  LightKeys* axisLightK = nullptr;
  auto axisLight = [&]() -> LightKeys* {
    if (axisLightDone) return axisLightK;
    axisLightDone = true;
    if (!hasFoliageAt || foliage.res > 32 || age <= 0.08 + 1e-9) return axisLightK = nullptr;
    auto K = std::make_unique<LightKeys>();
    std::vector<double> ts;
    for (int k = 0; k <= 16; k++) ts.push_back(0.08 + (age - 0.08) * k / 16);
    for (int k = 0; k <= 16; k++) K->snaps.push_back(k == 16 ? foliage.lad : foliageAt(ts[static_cast<size_t>(k)] * Y).lad);
    for (int i = 0; i < 16; i++) K->iv.push_back({ts[static_cast<size_t>(i)], ts[static_cast<size_t>(i) + 1], i, i + 1});
    K->ext = foliage.ext;
    K->res = foliage.res;
    K->k = kExt;
    K->dir = lightDir;
    K->sky = skyDirs;
    K->skyF = skyF;
    K->end = age;
    K->last = 16;
    axisLightK = K.get();
    lightKeysOwn.push_back(std::move(K));
    return axisLightK;
  };
  auto keyRk = [&](Organ& o, const Branch& br, const Node& nd, const LightKeys& lt) {
    o.hasRk = true;
    for (const auto& q : lt.iv) o.rk.push_back(nodeRAt(br, nd, q.t0));
    o.rk.push_back(nodeRAt(br, nd, lt.end));
  };
  auto axisLeafOrgan = [&](const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind, double ord) {
    const Span life = instSpan ? *instSpan : Span{0, js::Infinity};
    const bool now = pbNow;
    std::vector<double> log;
    const DrawSource real = leafSrc;
    PRNG fork = *real.rng;
    leafSrc = DrawSource::live(now ? *real.rng : fork);
    leafSrc.log = &log;
    struct Cap {
      double phase;
      int segs, cols;
    };
    std::optional<Cap> cap;
    auto onBlade = [&](double phase, int segs, int cols) {
      if (!cap) cap = Cap{phase, segs, cols};
    };
    bx.onBlade = onBlade;
    bx.coilRows = (1 - 0.08) * 0.4;
    MeshBuf* keepBuf = leaves;
    MeshBuf tmp;
    if (!(now && cfg.organsAsMesh)) leaves = &tmp;
    const double keepCount = leafCount;
    emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    if (now && !cfg.organsAsMesh) organTris += leaves->idx.size() / 3;
    leaves = keepBuf;
    leafSrc = real;
    bx.onBlade = {};
    bx.coilRows = 0;
    if (!now) leafCount = keepCount;
    if (!cap) return;
    const double s1 = lSz / leafMulA;
    Organ o;
    o.key = OrganKey{instTag, placeSeq++};
    o.base = {baseP, Vec3{0, 0, 0}};
    o.len = {s1 * 0.38, s1 * 0.62};
    o.dir = outD;
    o.side = side;
    o.aspect = L->laminaAspect;
    o.arch = L->bladeArch;
    o.camber = L->laminaCamber;
    o.ruffle = L->marginRuffle;
    o.pet = L->petioleRatio;
    o.wind = wind;
    o.ord = ord;
    o.tint = 1;
    o.col = baseLeafCol;
    o.light = now ? lightAt(baseP) : lightInst(baseP);
    o.phase = cap->phase;
    o.tl = leafLife(log[0]);
    o.life = Lin{life[0], life[1]};
    LightKeys* lt = axisLight();
    if (axisNd && lt && axisNd->nd->radius > 1e-6) {
      const Branch& br = *axisNd->br;
      const Node& nd = *axisNd->nd;
      o.rv = V3::scale(V3::sub(baseP, nd.pos), 1 / nd.radius);
      o.base = {nd.pos, Vec3{0, 0, 0}};
      keyRk(o, br, nd, *lt);
    }
    const bool gpu = bladeIsFlat(*L) && !(waterY > 0.02);
    if (!gpu) {
      o.hasDraws = true;
      o.draws.assign(log.begin() + 1, log.end());
    }
    const std::vector<int> k2 = gpu ? std::vector<int>{cap->segs, cap->cols} : std::vector<int>{-1};
    OrganSet*& os = axisSetsBy[L][k2];
    if (!os) {
      std::unique_ptr<OrganSet> n = leafSetOf(*this, OrganKind::blade, false);
      n->gpu = gpu;
      n->axis = true;
      n->rows = gpu ? cap->segs : 0;
      n->cols = gpu ? cap->cols : 0;
      n->light = axisLight();
      n->coilK = 0.4;
      n->coilRows = (1 - 0.08) * 0.4;
      os = n.get();
      bladeOrgans.push_back(std::move(n));
    }
    if (carNow >= 0) o.car = carNow;
    os->organs.push_back(std::move(o));
  };
  auto canInstanceLeaf = [](const Params& c) {
    const bool kind = c.leafComplexity == LeafComplexity::Simple ? c.petioleInsertion <= 0.32
                                                                 : c.leafComplexity == LeafComplexity::Pinnate ||
                                                                       c.leafComplexity == LeafComplexity::Palmate ||
                                                                       c.leafComplexity == LeafComplexity::SpineCluster;
    return kind && js::orElse(c.laminaClosure, 0) <= 0.12 && !(js::orElse(c.laminaThickness, 0) > 0.002);
  };
  auto placeLeaf = [&](const Params& c, const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind,
                       double ord) {
    const double lC = pbNow || !instSpan
                          ? lSz
                          : lSz * mix(0.38, 1, clamp(((*instSpan)[0] + (*instSpan)[1]) / 2 / Y, 0.08, 1)) / leafMulA;
    const bool clear = heightOf(baseP) > lC * 1.1 + LEAF_FLOOR && !(waterY > 0.02 && baseP[1] < waterY + lC * 1.1);
    if (canInstanceLeaf(c) && clear) {
      const std::optional<Timeline> ll = leafLife(leafSrc.next());
      instLife = ll ? *ll : ALWAYS;
      const double ph = leafSrc.range(0, js::PI * 2);
      std::optional<double> coil;
      if (!pbNow && instSpan) {
        const double k = js::round((1 - clamp((*instSpan)[0] / Y, 0.08, 1)) * (c.leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4) * 10) / 10;
        if (js::abs(k - vernCoil) > 0.05) coil = k;
      }
      const std::vector<int> ids = leafTemplates(&c, coil);
      const double nIds = static_cast<double>(ids.size());
      const size_t v = static_cast<size_t>(js::min(nIds - 1, js::floor((ph / (js::PI * 2)) * nIds)));
      addLeafInstance(leafSets[static_cast<size_t>(ids[v])], baseP, outD, side, lSz, wind, ord);
      if (pbNow) leafCount++;
    } else if (axisOrgans && c.leafComplexity == LeafComplexity::Simple) {
      axisLeafOrgan(baseP, outD, side, lSz, wind, ord);
    } else if (pbNow) {
      emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    }
  };
  // ---- spurs ----
  PRNG spurRNG(js::toUint32(js::toInt32(cfg.seed) ^ 0x3C6EF372));
  auto emitShortShoot = [&](Branch& br, const Params& c, const Node& nd, double budAz, double leafSz) {
    const Vec3 rad = V3::rotAxis(nd.normal, nd.dir, budAz);
    const double Aa = deg2rad(c.shortShootAngleDeg) + spurRNG.nextSigned() * 0.15;
    const Vec3 sd = V3::norm(V3::add(V3::scale(rad, js::sin(Aa)), V3::scale(nd.dir, js::cos(Aa))));
    const double len = leafSz * c.shortShootLengthFrac * spurRNG.range(0.7, 1.3);
    const Vec3 p0 = V3::addS(nd.pos, rad, nd.radius * 0.85), p1 = V3::addS(p0, sd, len);
    const double r = js::max(0.0012, js::min(nd.radius * 0.45, len * 0.12));
    MeshBuf gone;
    polyTube(pbNow ? wood : gone, {p0, V3::lerp(p0, p1, 0.5), p1}, r, r * 0.8, barkCol, nd.wind, br.order + 1, nd.ao, false);
    const double n = js::max(1, js::round(c.shortShootLeaves));
    const double B = deg2rad(c.shortShootLeafAngleDeg);
    const Vec3 ref = initNormal(sd);
    const double az0 = spurRNG.range(0, 6.28);
    const DrawSource keep = leafSrc;
    leafSrc = DrawSource::live(spurRNG);
    for (double m = 0; m < n; m++) {
      const Vec3 pr = V3::rotAxis(ref, sd, az0 + m * 2.39996 + spurRNG.nextSigned() * 0.25);
      const double t = n > 1 ? m / (n - 1) : 1;
      const Vec3 baseP = V3::addS(V3::addS(p0, sd, len * (0.2 + 0.8 * t)), pr, r);
      const double Bm = clamp(B * mix(1.35, 0.55, t), 0.1, 2.6);
      const Vec3 outD = V3::norm(V3::add(V3::scale(sd, js::cos(Bm)), V3::scale(pr, js::sin(Bm))));
      const Vec3 side = V3::norm(V3::cross(sd, pr));
      const double lSz = leafSz * spurRNG.range(0.78, 1.18);
      placeLeaf(c, baseP, outD, side, lSz, nd.wind, br.order + 0.5);
    }
    leafSrc = keep;
  };
  // ---- node sheaths ----
  const Vec3 sheathRGB = hexRgb(cfg.sheathColor.view());
  for (Branch* brp : branches) {
    Branch& br = *brp;
    record(recFoliageR, &br);
    setCar(carOf(&br));
    if (skipCluster(br)) continue;
    const Params& c = OC(SO(br));
    if (!(c.nodeSheathLength > 0)) continue;
    const std::vector<Node*>& N = br.nodes;
    for (size_t i = 0; i < N.size(); i++) {
      if (!N[i]->isNode) continue;
      size_t nx = i + 1;
      while (nx < N.size() && !N[nx]->isNode) nx++;
      if (nx >= N.size() || N[i]->u > c.nodeSheathExtent) continue;
      const Node& nd = *N[i];
      const double gap = V3::len(V3::sub(N[nx]->pos, nd.pos));
      sleeveMesh(*leaves, nd.pos, nd.dir, nd.normal, nd.radius * 1.06, nd.radius * 1.22, gap * c.nodeSheathLength, 0, js::PI * 2,
                 sheathRGB, nd.wind, br.order + 0.3, nd.ao);
    }
  }
  // ---- tendrils ----
  PRNG tendrilRNG(js::toUint32(js::toInt32(cfg.seed) ^ 0x7E4D2C11));
  OrganSet* tendrilSet = nullptr;
  auto emitTendril = [&](Branch& br, const Params& c, const Node& nd, double az, double leafSz, const std::optional<Span>& life,
                         bool now, const InstTag& key) {
    const Vec3 rad = V3::rotAxis(nd.normal, nd.dir, az);
    const Vec3 p0 = V3::addS(nd.pos, rad, nd.radius * 0.9);
    const double lr = c.tendrilLength * tendrilRNG.range(0.8, 1.2), L0 = leafSz * lr;
    const Col col = C3::scale(baseLeafCol, 0.85);
    const TendrilScene sc{&SUP, s_g, gravDir, upAxis};
    const double ord = br.order + 0.5;
    auto mesh = [&](MeshBuf& buf) { tendrilMesh(buf, sc, p0, rad, nd.dir, L0, c.tendrilCoils, nd.radius, col, nd.wind, ord, nd.ao); };
    if (!axisOrgans) {
      if (now) mesh(*leaves);
      return;
    }
    if (now && cfg.organsAsMesh)
      mesh(*leaves);
    else if (now) {
      MeshBuf t;
      mesh(t);
      organTris += t.idx.size() / 3;
    }
    LightKeys* lt = axisLight();
    Organ o;
    o.key = OrganKey{key, -1};
    o.pos = nd.pos;
    o.rad = rad;
    o.dir = nd.dir;
    o.len = {c.leafSize * lr * 0.38, c.leafSize * lr * 0.62};
    o.coils = c.tendrilCoils;
    o.r = nd.radius;
    o.col = col;
    o.wind = nd.wind;
    o.ord = ord;
    o.ao = nd.ao;
    o.life = life ? Lin{(*life)[0], (*life)[1]} : Lin{0, js::Infinity};
    if (lt && nd.radius > 1e-6) keyRk(o, br, nd, *lt);
    if (!tendrilSet) {
      auto n = std::make_unique<OrganSet>();
      n->kind = OrganKind::tendril;
      n->axis = true;
      n->gpu = false;
      n->years = Y;
      n->x = age;
      n->light = lt;
      n->scene.s_g = s_g;
      n->scene.gravDir = gravDir;
      n->scene.upAxis = upAxis;
      n->scene.S = SUP;
      tendrilSet = n.get();
      bladeOrgans.push_back(std::move(n));
    }
    if (carNow >= 0) o.car = carNow;
    tendrilSet->organs.push_back(std::move(o));
  };
  // ---- juvenile foliage ----
  twigSp = js::max(0.01, twigSp);
  struct JuvTwig {
    double L, r;
  };
  std::optional<JuvTwig> juvTwig;
  {
    double n = 0, sl = 0, sr = 0;
    for (const Branch* b : matureList) {
      if (b->order < 1 || b->isAerial || !b->childrenM.empty() || b->nodesM.size() < 2) continue;
      const std::vector<Node*>& N = b->nodesM;
      for (size_t i = 1; i < N.size(); i++) sl += V3::len(V3::sub(N[i]->pos, N[i - 1]->pos));
      sr += N[0]->radius;
      n++;
    }
    if (n && sl / n >= twigSp * 2) juvTwig = JuvTwig{sl / n, sr / n};
  }
  const double juvRate = !branches.empty() ? branches[0]->L / Y : 0;
  using SpanAt = FnRef<std::optional<Span>(double)>;
  auto standIn = [&](const Params& c, Branch& br, const Vec3& p0, const Vec3& d, const Vec3& refN, double len, double r,
                     const Vec3& wind, double seed, double a0, double m, double leafSz, double h, bool isNeedle,
                     const Vec3& col, SpanAt spanAt) {
    const Vec3 tip = V3::addS(p0, d, len);
    if (heightOf(tip) < LEAF_FLOOR + r * 2) return;
    const double arch = len * 0.08, gold = 2.39996;
    MeshBuf gone;
    emitStalk(p0, tip, r, r * 0.5, col, wind, br.order + 1, clamp(lightAt(p0), 0.22, 1.0), 0.08, std::nullopt, 4, pbNow ? wood : gone);
    auto at = [&](double t) { return V3::add(V3::lerp(p0, tip, t), {0, 2 * t * (1 - t) * arch, 0}); };
    if (isNeedle) {
      const double sg = js::max(0.005, c.needleSegmentLength), ns = js::floor(len / sg);
      for (double q = 0; q < ns; q++) {
        needleRNG.setState(nz(hash32(br.seed, seed + q, 0x6a746e)));
        const std::optional<Timeline> ll = leafLife(needleRNG.next());
        instLife = ll ? *ll : ALWAYS;
        const double t0 = (q + 0.5) / ns;
        if (spanAt) {
          instSpan = spanAt(t0);
          if (!instSpan) continue;
        }
        const Vec3 d2 = V3::norm(V3::sub(at(js::min(1, t0 + 0.05)), at(js::max(0, t0 - 0.05))));
        pushNeedles(c, sg, at(t0), d2, refN, r * 0.7, wind, br.order + 1.5);
      }
      return;
    }
    const double nn = js::max(1, js::round(len / twigSp));
    for (double q = 0; q < nn; q++) {
      const Vec3 pq = at((q + 0.6) / nn);
      if (spanAt) {
        instSpan = spanAt((q + 0.6) / nn);
        if (!instSpan) continue;
      }
      for (double j = 0; j < m; j++) {
        const Vec3 r2 = V3::rotAxis(refN, d, a0 + q * gold + (j * 2 * js::PI) / m);
        const Vec3 o2 = V3::norm(V3::add(V3::scale(r2, 0.78), V3::scale(d, 0.55)));
        placeLeaf(c, V3::addS(pq, r2, r * 0.5), o2, V3::norm(V3::cross(d, r2)),
                  leafSz * (0.78 + 0.4 * jsMod(h * 7919 + q * 0.29 + j * 0.37, 1)), wind, br.order + 1.5);
      }
    }
  };
  auto emitJuvenile = [&](Branch& br, const Params& c, int startI, const std::vector<Node*>& N, bool shed) {
    if (!(br.internode >= twigSp * 1.5) || (!PB_ON && A >= br.bareFrom)) return;
    const bool bareNow = shed || A >= br.bareFrom;
    const double leafSz = c.leafSize * leafMulA, gold = 2.39996;
    const bool isNeedle = c.leafComplexity == LeafComplexity::Needle;
    if (isNeedle && !juvTwig) return;
    const std::optional<JuvTwig>& jt = juvTwig;
    const Vec3 twigCol = V3::lerp(barkCol, greenStemCol, OC(SO(br) + 1).stemChlorophyll);
    const double ss = clamp(c.shortShootFraction, 0, 1);
    const double perBud = js::max(1, c.leafCluster * (1 - ss) + ss * js::max(1, js::round(c.shortShootLeaves)));
    const double sp = jt ? jt->L * 0.8 : twigSp;
    double s0 = 0, sEnd = 0;
    for (size_t i = static_cast<size_t>(js::max(1, startI)); i < N.size(); i++, s0 = sEnd) {
      sEnd = s0 + V3::len(V3::sub(N[i]->pos, N[i - 1]->pos));
      Node& nd = *N[i];
      Node& pv = *N[i - 1];
      if (!(nd.t <= A)) break;
      const double ct = nd.crownT, span = js::min(ct - nd.t, juvYrs);
      const bool segNow = !bareNow && ct > A && ct != js::Infinity && A - nd.t < span;
      if (!segNow && !PB_ON) continue;
      const Vec3 seg = V3::sub(nd.pos, pv.pos);
      const double sL = sEnd - s0;
      const double k0 = js::ceil(s0 / sp - 0.5), k1 = js::ceil(sEnd / sp - 0.5);
      const int ii = static_cast<int>(i);
      for (double k = k0; k < k1; k++) {
        const double h = hash32(br.seed, ii * 4096 + k, 0x6a7576) / 4294967296.0;
        const bool now = segNow && A < nd.t + span * (0.35 + 0.65 * h);
        std::optional<Span> life;
        if (PB_ON) {
          const double segL = V3::len(V3::sub(nd.pos, pv.pos));
          const Span tip = bareCut(br, beforeKids(br, ii, tipI(br, pv, nd, clamp(((k + 0.5) * sp - s0) / js::max(1e-9, segL), 0, 1))));
          life = pbLife(joinI(tip, juvI(br, ii, nd, 0.35 + 0.65 * h)), now);
          if (!life) continue;
        } else if (!now)
          continue;
        const double xL = now ? A : ((*life)[0] + (*life)[1]) / 2;
        instSpan = life;
        pbNow = now;
        tagInst('J', {double(br.seed), double(ii), double(k)});
        leafSrc.rng->setState(nz(hash32(br.seed, ii * 4096 + k, 0x6a6c66)));
        const double f = clamp(((k + 0.5) * sp - s0) / js::max(1e-9, sL), 0, 1);
        const Vec3 p = V3::lerp(pv.pos, nd.pos, f), dir = V3::norm(seg);
        const double a = (ii * 7 + k) * gold;
        const Vec3 rad = V3::rotAxis(nd.normal, dir, a);
        const Vec3 baseP =
            V3::addS(p, rad, (now ? mix(pv.radius, nd.radius, f) : mix(pbR(br, pv, *life), pbR(br, nd, *life), f)) * 0.92);
        const Vec3 outD = V3::norm(V3::add(V3::scale(rad, 0.78), V3::scale(dir, 0.55)));
        const double m = js::floor(perBud) + (jsMod(h * 104729, 1) < jsMod(perBud, 1) ? 1 : 0);
        if (jt) {
          const double cap = js::max(jt->L, 0.5 * OC(SO(br) + 1).lengthRatio * br.L);
          const double fK = 0.75 + 0.4 * jsMod(h * 7919, 1), xEnd = now ? A : (*life)[1];
          auto mainAt = [&](double x) {
            return clamp(jt->L + juvRate * (x - (now && x == A ? nd.t : dateAt(nd, x))) * 0.5, jt->L, cap) * fK;
          };
          const double mainL = PB_ON ? mainAt(xEnd) : clamp(jt->L + juvRate * (xL - (now ? nd.t : dateAt(nd, xL))) * 0.5, jt->L, cap) * fK;
          auto reach = [&](double dist) -> std::optional<double> {
            double lo = life ? (*life)[0] : 0, hi = xEnd;
            if (mainAt(lo) >= dist) return lo;
            if (mainAt(hi) < dist - 1e-9) return std::nullopt;
            for (int it = 0; it < 24; it++) {
              const double mid = (lo + hi) / 2;
              if (mainAt(mid) >= dist)
                hi = mid;
              else
                lo = mid;
            }
            return hi;
          };
          auto spanFrom = [&](double dist) -> std::optional<Span> {
            if (!PB_ON || !life) return std::nullopt;
            const std::optional<double> a0 = reach(dist);
            if (!a0) return std::nullopt;
            if (*a0 < (*life)[1]) return Span{js::max((*life)[0], *a0), (*life)[1]};
            return std::nullopt;
          };
          const std::optional<Span> keepSpan = instSpan;
          const double nSide = js::floor(mainL / (jt->L * 0.8)) - 1;
          const double rMain = js::min(jt->r * js::sqrt(1 + js::max(0, nSide)), (now ? nd.radius : pbR(br, nd, *life)) * 0.5);
          const Vec3 refN = V3::norm(V3::perp(nd.normal, outD));
          const double mL = js::max(1, js::round(c.leafCluster));
          auto mainSpan = [&](double u) { return spanFrom(u * mainL); };
          SpanAt mainSpanRef;
          if (PB_ON) mainSpanRef = mainSpan;
          standIn(c, br, baseP, outD, refN, mainL, rMain, nd.wind, (ii * 4096 + k) * 64, a, mL, leafSz, h, isNeedle, twigCol, mainSpanRef);
          for (double q = 0; q < nSide; q++) {
            const double t0 = (q + 1) / (nSide + 1);
            const Vec3 pq = V3::addS(baseP, outD, mainL * t0);
            const double sa = a + (q + 1) * gold * 1.3;
            const Vec3 r2 = V3::rotAxis(refN, outD, sa);
            const Vec3 sd = V3::norm(V3::add(V3::scale(r2, 0.75), V3::scale(outD, 0.65)));
            const std::optional<Span> sideSpan = PB_ON ? spanFrom(js::min(mainL, mainL * t0 + jt->L * 0.8)) : std::nullopt;
            if (PB_ON && !sideSpan) continue;
            auto sideAt = [&](double) { return sideSpan; };
            SpanAt sideRef;
            if (sideSpan) sideRef = sideAt;
            standIn(c, br, pq, sd, V3::norm(V3::perp(refN, sd)), jt->L * (0.7 + 0.4 * jsMod(h * 104729 + q * 0.31, 1)), jt->r,
                    nd.wind, (ii * 4096 + k) * 64 + 8 * (q + 1), sa, mL, leafSz * 0.95, h, isNeedle, twigCol, sideRef);
          }
          instSpan = keepSpan;
          continue;
        }
        for (double j = 0; j < m; j++) {
          const Vec3 r2 = j ? V3::rotAxis(nd.normal, dir, a + (j * 2 * js::PI) / m) : rad;
          const Vec3 o2 = j ? V3::norm(V3::add(V3::scale(r2, 0.78), V3::scale(dir, 0.55))) : outD;
          const Vec3 side = V3::norm(V3::cross(dir, r2));
          placeLeaf(c, j ? V3::addS(baseP, o2, leafSz * 0.08) : baseP, o2, side, leafSz * (0.78 + 0.4 * jsMod(h * 7919 + j * 0.37, 1)),
                    nd.wind, br.order + 0.5);
        }
      }
    }
    instSpan.reset();
    pbNow = true;
  };
  record(recFoliageR, nullptr);
  // the axes at the age, then (playback) those shed before it, with all their nodes
  std::set<const Branch*> liveAxes(branches.begin(), branches.end());
  std::vector<Branch*> axes = branches;
  if (PB_ON && hasTubeAxes)
    for (Branch* br : tubeAxes)
      if (!liveAxes.count(br) && !isUndef(br->deathX)) axes.push_back(br);
  for (Branch* brp : axes) {
    Branch& br = *brp;
    const bool shed = !liveAxes.count(brp);
    const std::vector<Node*>& N = shed ? br.nodesAll : br.nodes;
    if (!shed) record(recFoliageR, &br);
    setCar(shed ? -1 : carOf(&br));
    if (skipCluster(br)) continue;
    const Params& c = OC(SO(br));
    if (!c.leafyWhenYoung) continue;
    useLeafCfg(&c);
    if (c.leafComplexity == LeafComplexity::Needle) {
      emitNeedles(br, c, N, shed);
      emitJuvenile(br, c, 0, N, shed);
      continue;
    }
    if (c.leafComplexity != LeafComplexity::SpineCluster && !isRibbed)
      emitJuvenile(br, c, static_cast<int>(js::floor(br.nMature * c.foliageStart)), N, shed);
    const double divR = deg2rad(c.divAngle);
    const double leafSz = c.leafSize * leafMulA;
    auto apicalMul = [&](const Node& nd) {
      return c.leafSizeApical == 1 ? 1 : mix(1, js::max(0.05, c.leafSizeApical), clamp(nd.u / js::max(1e-6, N.back()->u), 0, 1));
    };
    const size_t startI = static_cast<size_t>(js::max(1, js::floor(br.nMature * c.foliageStart)));
    std::set<int> childAt;
    for (const Child& ch : br.children) childAt.insert(ch.nodeIdx);
    for (size_t i = startI; i < N.size(); i++) {
      Node& nd = *N[i];
      if (!nd.isNode) continue;
      const int ii = static_cast<int>(i);
      const int ls = shed ? 0 : leafState(br, nd, A);
      const Span IL = PB_ON ? leafI(br, nd, false) : NONE, IS = PB_ON ? leafI(br, nd, true) : NONE;
      Span kidI = NONE;
      if (PB_ON) {
        auto it = br.kidsAt.find(ii);
        if (it != br.kidsAt.end())
          for (const Branch* kb : it->second) kidI = joinI(kidI, axisI(*kb));
      }
      struct Piece {
        double p0, p1;
        bool kid;
      };
      std::vector<Piece> pieces;
      if (!(kidI[0] < kidI[1]))
        pieces = {{-js::Infinity, js::Infinity, false}};
      else
        pieces = {{-js::Infinity, kidI[0], false}, {kidI[0], kidI[1], true}, {kidI[1], js::Infinity, false}};
      const double rNow = nd.radius;
      for (const Piece& pc : pieces) {
        const bool here = !shed && A >= pc.p0 && A < pc.p1;
        if (!PB_ON && !here) continue;
        const bool kid = here ? childAt.count(ii) > 0 : pc.kid, nowL = here && ls == 2, nowS = here && ls >= 1;
        const std::optional<Span> lifeL = PB_ON ? pbLife(cutI(IL, {pc.p0, pc.p1}), nowL) : std::nullopt;
        const std::optional<Span> lifeS = PB_ON ? pbLife(cutI(IS, {pc.p0, pc.p1}), nowS) : std::nullopt;
        const bool showL = PB_ON ? lifeL.has_value() : nowL, showS = PB_ON ? lifeS.has_value() : nowS;
        if (!showL && !showS) continue;
        tagInst('L', {double(br.seed), double(ii)});
        leafSrc.rng->setState(nz(hash32(br.seed, ii, 0x6c6561)));
        spurRNG.setState(nz(hash32(br.seed, ii, 0x737072)));
        tendrilRNG.setState(nz(hash32(br.seed, ii, 0x74656e)));
        if (c.dieback > 0.02 && br.order >= effMaxOrd - 1 && nd.u > (1 - c.dieback * 0.85)) continue;
        const double cl = c.leafCluster;
        const size_t nb = nd.buds.size();
        std::vector<bool> spur(nb, false);
        if (c.shortShootFraction > 0 && !kid)
          for (size_t b = 0; b < nb; b++) spur[b] = spurRNG.next() < c.shortShootFraction;
        instSpan = lifeL;
        pbNow = nowL;
        if (!pbNow && lifeL) nd.radius = pbR(br, nd, *lifeL);
        const double nbd = static_cast<double>(nb);
        for (double k = 0; k < nbd * cl; k++) {
          const size_t b = static_cast<size_t>(js::floor(k / cl));
          const double m = jsMod(k, cl);
          if (spur[b] || !showL) continue;
          const double spread = nb == 1 ? divR : (js::PI * 2) / (nbd * cl);
          double a = nd.buds[b] + m * spread + leafSrc.nextSigned() * 0.2;
          if (isRibbed) {
            const double ribIdx = js::round((a / (js::PI * 2)) * cfg.ribCount);
            a = (ribIdx / cfg.ribCount) * js::PI * 2;
          }
          Vec3 rad = V3::rotAxis(nd.normal, nd.dir, a);
          const double off = nd.radius * (isRibbed ? 1 + cfg.ribDepth * 0.95 : 0.92);
          Vec3 baseP = V3::addS(nd.pos, rad, off);
          if (isCladode && !br.isAerial) {
            const double kk = nd.radius * cladodeK(nd.u / js::max(1e-6, N.back()->u));
            const Vec3 bV = V3::cross(nd.dir, nd.normal);
            const double ca = js::cos(a), sa = js::sin(a);
            const std::array<double, 2> pa = padAxes(kk);
            baseP = V3::add(nd.pos, V3::add(V3::scale(nd.normal, ca * pa[0]), V3::scale(bV, sa * pa[1])));
            rad = V3::norm(V3::add(V3::scale(nd.normal, ca / pa[0]), V3::scale(bV, sa / pa[1])));
          }
          Vec3 outD = isRibbed || isCladode ? rad : V3::norm(V3::add(V3::scale(rad, 0.78), V3::scale(nd.dir, 0.55)));
          if (effProst > 0.2) outD = V3::norm(V3::lerp(outD, V3::norm({rad[0] * 0.45, 1, rad[2] * 0.45}), effProst * 0.85));
          if (c.leafDroopDeg > 0 && s_g > 0 && !isRibbed) {
            const Vec3 ax = V3::cross(outD, {0, -1, 0});
            const double sn = V3::len(ax);
            if (sn > 1e-4)
              outD = V3::norm(V3::rotAxis(outD, V3::scale(ax, 1 / sn),
                                          js::min(deg2rad(c.leafDroopDeg) * js::min(1, s_g), js::acos(clamp(-outD[1], -1, 1)))));
          }
          if (c.leafAngleJitterDeg > 0) {
            const Vec3 ax = V3::cross(outD, {0, 1, 0});
            const double sn = V3::len(ax);
            if (sn > 1e-4) outD = V3::norm(V3::rotAxis(outD, V3::scale(ax, 1 / sn), deg2rad(c.leafAngleJitterDeg) * leafSrc.nextSigned()));
          }
          Vec3 side = V3::norm(V3::cross(effProst > 0.2 ? Vec3{0, 1, 0} : nd.dir, rad));
          const double lSz0 = leafSz;
          if (nd.supN && nd.supR < lSz0) {
            const double into = V3::dot(outD, *nd.supN);
            if (into < 0.3) {
              outD = V3::norm(V3::addS(outD, *nd.supN, 0.3 - into));
              side = V3::norm(V3::perp(side, outD));
            }
          }
          if (nd.supN && !isRibbed && !isCladode && !(nd.supR < lSz0)) {
            const Vec3 sn = *nd.supN, tg = V3::perp(rad, sn);
            const double tl = V3::len(tg);
            Vec3 along = V3::norm(V3::add(tl > 1e-3 ? V3::scale(tg, 0.8 / tl) : V3::scale(nd.dir, 0.8), V3::scale(nd.dir, 0.4)));
            const Vec3 dn = V3::perp({0, -1, 0}, sn);
            const double dl = V3::len(dn);
            if (c.leafDroopDeg > 0 && s_g > 0 && dl > 1e-3)
              along = V3::norm(V3::lerp(along, V3::scale(dn, 1 / dl), clamp(c.leafDroopDeg / 180 * js::min(1, s_g), 0, 1)));
            outD = V3::norm(V3::addS(along, sn, 0.3));
            side = V3::norm(V3::cross(sn, outD));
            baseP = V3::addS(nd.pos, sn, nd.radius * 0.92);
          }
          const double lSz = leafSz * leafSrc.range(0.78, 1.18) * apicalMul(nd);
          if (inParent(br, baseP, pbNow ? std::nullopt : lifeL)) continue;
          axisNd = AxisNd{&br, &nd};
          placeLeaf(c, baseP, outD, side, lSz, nd.wind, br.order + 0.5);
          axisNd.reset();
        }
        tagInst('L', {double(br.seed), double(ii)}, true);
        instSpan = lifeS;
        pbNow = nowS;
        nd.radius = !pbNow && lifeS ? pbR(br, nd, *lifeS) : rNow;
        if (showS)
          for (size_t b = 0; b < nb; b++)
            if (spur[b]) emitShortShoot(br, c, nd, nd.buds[b], leafSz * apicalMul(nd));
        nd.radius = rNow;
        instSpan.reset();
        pbNow = true;
        if ((nowL || (axisOrgans && lifeL)) && c.tendrilProb > 0 && nb > 0 && tendrilRNG.next() < c.tendrilProb)
          emitTendril(br, c, nd, nd.buds[0] + js::PI, leafSz, lifeL, nowL, InstTag{'T', 2, false, {double(br.seed), double(ii), 0}});
      }
    }
  }
}

} // namespace verdant
