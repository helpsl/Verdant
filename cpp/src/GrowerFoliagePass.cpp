// PASS 4: foliar organs. Rosettes (basal, with head leaves, and apical crowns, as
// parametric organs), then the leaves on the axes: needles, juvenile stand-ins, spurs, node
// sheaths, tendrils, with growth playback's years.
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
#include "FnRef.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"

namespace verdant {

namespace {
inline double JsMod(double a, double b) { return std::fmod(a, b); }
constexpr int NEEDLE_LOD_STEPS[5] = {1, 2, 4, 8, 16};
inline uint32_t Nz(uint32_t h) { return h ? h : 1; }
} // namespace

void Grower::foliarOrgans() {
  pass("foliage", 0.77);
  leafSrc = DrawSource::live(leafRNG);
  playbackOn = !clusterRecord;
  axisOrgans = playbackOn;
  useLeafCfg(&orderSettings(0));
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
        o.lightKeys.clear();
      }
    }
    for (int k = 0; k <= 16; k++) {
      std::optional<FoliageLight> own;
      if (k != 16) own = foliageAt(ts[static_cast<size_t>(k)] * yearsToMaturity);
      const FoliageLight& fl = own ? *own : foliage;
      for (OrganSet* os : keyedSets)
        for (Organ& o : os->organs) o.lightKeys.push_back(lightIn(fl, os->kind == OrganKind::Tendril ? o.pos : o.base[0]));
    }
  }
  record(recFoliageR, nullptr);
  setCar(-1);
}

namespace {
std::unique_ptr<OrganSet> LeafSetOf(const Grower& g, OrganKind kind, bool stipe) {
  auto os = std::make_unique<OrganSet>();
  os->kind = kind;
  os->years = g.yearsToMaturity;
  os->age = g.age;
  os->blade = *g.leafSettings;
  os->derived.peakPow = g.peakPow;
  os->derived.vFoldRad = g.vFoldRad;
  os->derived.varCol = g.varCol;
  os->derived.abaxCol = g.abaxCol;
  if (stipe) os->derived.stipeCol = HexRgb(g.leafSettings->stipeColor.view());
  os->scene.gravityScale = g.gravityScale;
  os->scene.gravDir = g.gravDir;
  os->scene.upAxis = g.upAxis;
  os->scene.waterY = g.waterY;
  os->scene.floor = Grower::LEAF_FLOOR;
  return os;
}
} // namespace

// basal rosettes and tussocks (with head leaves)
void Grower::basalRosette() {
  const bool tussock = meristem == MeristemLayout::CaespitoseTussock;
  const double count = js::Round((tussock ? 44 : 26) * cfg.leafDensity);
  const double divR = Deg2rad(cfg.divAngle);
  const double heading = Clamp(cfg.rosetteHeading, 0, 1);
  const double headF = !tussock ? Clamp(cfg.headLeaves, 0, 0.9) : 0;
  const double headR = effLeafSz * 0.27;
  const Vec3 blanchC = LinRgb(0.88, 0.92, 0.66);
  const double rosetteWindPh = (Hash32(cfg.seed, 0x77696e64) / 4294967296.0) * js::PI * 2;
  const bool organsOn = !clusterRecord;
  enum Mode { None,
              Mesh,
              Sets };
  const Mode organMode = organsOn && leafSettings->leafComplexity == LeafComplexity::Simple ? (cfg.organsAsMesh ? Mesh : Sets) : None;
  const bool organGpu = BladeIsFlat(*leafSettings) && !(waterY > 0.02);
  const Mode frondMode = organsOn && leafSettings->leafComplexity == LeafComplexity::Pinnate && BladeIsOpen(*leafSettings) && !(leafSettings->midribRadius > 0)
                             ? (cfg.organsAsMesh ? Mesh : Sets)
                             : None;
  const Mode headMode = organsOn ? (cfg.organsAsMesh ? Mesh : Sets) : None;
  auto headRAt = [&](double x) { return cfg.leafSize * Mix(0.38, 1.0, x) * 0.27; };
  OrganSet* headSet = nullptr;
  const double coilK = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
  std::map<std::vector<int>, OrganSet*> organSetsBy;
  for (double k = 0; k < count; k++) {
    const double frac = k / js::Max(1, count - 1);
    const double a = k * divR + leafSrc.nextSigned() * 0.12;
    const Vec3 rad = vector3::Add(vector3::Scale(sideAxisX, js::Cos(a)), vector3::Scale(sideAxisZ, js::Sin(a)));
    if (frac < headF) {
      const double t = frac / headF;
      const Vec3 hb = vector3::AddS(vector3::Scale(rad, cfg.crownRadius * 0.2), upAxis, 0.01);
      const Col col = color3::Lerp(baseLeafCol, blanchC, Clamp(cfg.headBlanch, 0, 1) * (1 - 0.6 * t));
      const Vec3 hw = {0, 0, rosetteWindPh + 0 * leafSrc.next()};
      const double hao = Clamp(lightAt(hb), 0.3, 1) * Mix(0.75, 1, t);
      auto head = [&](double headRadius) {
        emitHeadLeaf(hb, rad, t, headRadius, js::Max(0.3, cfg.headElongation), Deg2rad(cfg.headWrapDeg), cfg.headPeel, col, hw, hao);
      };
      if (headMode == Sets) {
        if (js::Abs(headRAt(age) - headR) > 1e-12) Trap(); // head leaf size not linear in age
        MeshBuf* keepBuf = leaves;
        MeshBuf m0, m1;
        leaves = &m0;
        head(headRAt(0));
        leaves = &m1;
        head(headRAt(1));
        leaves = keepBuf;
        if (!headSet) {
          auto os = std::make_unique<OrganSet>();
          os->kind = OrganKind::Linear;
          os->years = yearsToMaturity;
          os->age = age;
          headSet = os.get();
          bladeOrgans.push_back(std::move(os));
        }
        MeshBuf& headMesh = headSet->mesh;
        const uint32_t b0 = headMesh.count;
        for (uint32_t v = 0; v < m1.count; v++) {
          const Vec3 position = {m1.pos[v * 3], m1.pos[v * 3 + 1], m1.pos[v * 3 + 2]};
          headMesh.vert(position, {m1.norm[v * 3], m1.norm[v * 3 + 1], m1.norm[v * 3 + 2]}, m1.uv[v * 2], m1.uv[v * 2 + 1], ColAt(m1, v),
                        {m1.wind[v * 3], m1.wind[v * 3 + 1], m1.wind[v * 3 + 2]}, m1.order[v], m1.occlusion[v]);
          for (int j = 0; j < 3; j++) headSet->rate.push_back(m1.pos[v * 3 + j] - m0.pos[v * 3 + j]);
        }
        for (const uint32_t i : m1.idx) headMesh.idx.push_back(b0 + i);
        organTris += static_cast<double>(m1.idx.size()) / 3;
      } else
        head(headR);
      continue;
    }
    const Vec3 side = vector3::Norm(vector3::Cross(upAxis, rad));
    auto baseAt = [&](double x) {
      const double eS = cfg.leafSize * Mix(0.38, 1.0, x), hR = eS * 0.27;
      const double rOff = cfg.crownRadius * js::Sqrt(frac) * (heading > 0.3 ? 0.35 : 1.0) + (headF > 0 ? hR * 0.55 : 0);
      return vector3::AddS(vector3::Scale(rad, rOff), upAxis, 0.01 + (1 - frac) * heading * eS * 0.12);
    };
    const Vec3 baseP = baseAt(age);
    double pitch = NAN, archUse = NAN, szF = NAN, tint = 1.0;
    if (heading > 0.05) {
      const bool isWrapper = frac > 0.78;
      pitch = isWrapper ? Mix(0.85, 1.25, (frac - 0.78) / 0.22) : Mix(0.45, 1.08, frac / 0.78);
      archUse = isWrapper ? Mix(-0.4, cfg.bladeArch + 0.4, (frac - 0.78) / 0.22)
                          : Mix(-2.25, -1.35, frac / 0.78) * heading + cfg.bladeArch * (1 - heading);
      szF = Mix(0.58, 1.08, js::Pow(frac, 0.55));
      tint = Mix(1.22, 0.88, frac);
    } else if (headF > 0) {
      const double t2 = (frac - headF) / (1 - headF);
      pitch = Mix(!IsNull(cfg.rosetteInnerDeg) ? Deg2rad(cfg.rosetteInnerDeg) : 1.18,
                  !IsNull(cfg.rosetteOuterDeg) ? Deg2rad(cfg.rosetteOuterDeg) : 1.5, t2);
      archUse = cfg.bladeArch * Mix(0.6, 1.2, t2);
      szF = Mix(0.75, 1.05, t2);
    } else {
      const double pIn = !IsNull(cfg.rosetteInnerDeg) ? Deg2rad(cfg.rosetteInnerDeg) : (tussock ? 0.12 : 0.32);
      const double pOut = !IsNull(cfg.rosetteOuterDeg) ? Deg2rad(cfg.rosetteOuterDeg) : (tussock ? 0.78 : 1.28);
      pitch = Mix(pIn, pOut, frac);
      archUse = cfg.bladeArch * Mix(0.6, 1.15, frac);
      szF = Mix(0.55, 1.1, js::Sin(frac * js::PI * 0.75 + 0.3));
    }
    const double yF = Clamp(cfg.rosetteYoungFraction, 0, 0.9), dF = Clamp(cfg.rosetteDeadFraction, 0, 0.9);
    const double leafAge = yF > 0 && frac < yF ? frac / yF : 1;
    const bool isDead = dF > 0 && frac > 1 - dF;
    auto szAt = [&](double x) {
      double v = cfg.leafSize * Mix(0.38, 1.0, x) * szF;
      if (leafAge < 1) v *= Mix(0.25, 1, leafAge);
      return v;
    };
    const double sz = szAt(age);
    if (leafAge < 1) {
      pitch *= Mix(0.35, 1, leafAge);
      tint *= 1.1;
    }
    if (isDead) {
      pitch = js::Min(1.5, pitch * 1.18);
      archUse *= 1.6;
    }
    const Vec3 dir = vector3::Norm(vector3::Add(vector3::Scale(rad, js::Sin(pitch)), vector3::Scale(upAxis, js::Cos(pitch))));
    const Col keepCol = baseLeafCol;
    if (isDead) baseLeafCol = color3::Lerp(baseLeafCol, HexRgb(cfg.senescentColor.view()), 0.85);
    leafAgeNow = leafAge;
    const Vec3 wind = {0, 0.05, rosetteWindPh + leafSrc.nextSigned() * 0.35};
    auto linErr = [&](const Vec3& b0, const Vec3& b1, double s0, double s1) {
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::Max(err, js::Abs(b0[i] + (b1[i] - b0[i]) * age - baseP[i]));
      return js::Max(err, js::Abs(s0 + (s1 - s0) * age - sz));
    };
    if (frondMode != None) {
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      MeshBuf* keepBuf = leaves;
      bladeContext.coilRows = (1 - 0.08) * coilK;
      MeshBuf tmp;
      if (frondMode == Sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, sz, wind, 1, archUse, tint);
      if (frondMode == Sets) organTris += static_cast<double>(leaves->idx.size()) / 3;
      leaves = keepBuf;
      leafSrc = real;
      bladeContext.coilRows = 0;
      const Vec3 b0 = baseAt(0), b1 = baseAt(1);
      const double s0 = szAt(0), s1 = szAt(1);
      Organ o;
      o.base = {b0, vector3::Sub(b1, b0)};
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
      o.timeline = leafLife(log[0]);
      if (linErr(b0, b1, s0, s1) > 1e-9) Trap(); // parametric organ not linear in age
      std::unique_ptr<OrganSet> osNew = LeafSetOf(*this, OrganKind::Frond, true);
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
      EvalOrgan(*osNew, o, 1, scratch, &hk);
      std::vector<int> key = {1};
      for (const auto& r : layout) key.insert(key.end(), r.begin(), r.end());
      OrganSet*& os = organSetsBy[key];
      if (!os) {
        osNew->layout = layout;
        os = osNew.get();
        bladeOrgans.push_back(std::move(osNew));
      }
      os->organs.push_back(std::move(o));
    } else if (organMode != None) {
      struct Cap {
        double phase;
        int segs, cols;
      };
      std::optional<Cap> cap;
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      bladeContext.coilRows = (1 - 0.08) * coilK;
      auto onBlade = [&](double phase, int segs, int cols) { cap = Cap{phase, segs, cols}; };
      bladeContext.onBlade = onBlade;
      MeshBuf* keepBuf = leaves;
      MeshBuf tmp;
      if (organMode == Sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, sz, wind, 1, archUse, tint);
      if (organMode == Sets) organTris += static_cast<double>(leaves->idx.size()) / 3;
      leaves = keepBuf;
      leafSrc = real;
      bladeContext.onBlade = {};
      bladeContext.coilRows = 0;
      if (!cap) cap = Cap{0, 0, 0};
      const Vec3 b0 = baseAt(0), b1 = baseAt(1);
      const double s0 = szAt(0), s1 = szAt(1);
      Organ o;
      o.base = {b0, vector3::Sub(b1, b0)};
      o.len = {s0, s1 - s0};
      o.dir = dir;
      o.side = side;
      o.aspect = leafSettings->laminaAspect;
      o.arch = archUse;
      o.camber = leafSettings->laminaCamber;
      o.ruffle = leafSettings->marginRuffle;
      o.pet = leafSettings->petioleRatio;
      o.wind = wind;
      o.ord = 1;
      o.tint = tint;
      o.col = baseLeafCol;
      o.light = lightAt(baseP);
      o.phase = cap->phase;
      o.timeline = leafLife(log[0]);
      if (!organGpu) {
        o.hasDraws = true;
        o.draws.assign(log.begin() + 1, log.end());
      }
      if (linErr(b0, b1, s0, s1) > 1e-9) Trap();
      const std::vector<int> key = organGpu ? std::vector<int>{0, cap->segs, cap->cols} : std::vector<int>{2};
      OrganSet*& os = organSetsBy[key];
      if (!os) {
        std::unique_ptr<OrganSet> n = LeafSetOf(*this, OrganKind::Blade, false);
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

// apical rosettes: each stem's crown (the plant's, its suckers')
void Grower::apicalRosette() {
  std::vector<Branch*> crownStems;
  for (Branch* b : branches)
    if (b == branches[0] || (b->sucker && !b->parentBr)) crownStems.push_back(b);
  LightKeys* crownLightK = nullptr;
  auto crownLight = [&]() -> LightKeys* {
    if (crownLightK) return crownLightK;
    auto at = [&](double t) {
      if (hasFoliageAt && t < age - 1e-12) return foliageAt(t * yearsToMaturity).lad;
      return foliage.lad;
    };
    std::vector<double> ts = {0.08};
    for (Branch* b : crownStems)
      for (Node* n : b->hasNodesAll ? b->nodesAll : b->nodes) {
        const double t = n->formedAt / yearsToMaturity;
        if (t > 0.08 && t < age - 1e-9) ts.push_back(t);
      }
    ts.push_back(age);
    std::sort(ts.begin(), ts.end(), [](double p, double q) { return p < q; });
    ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
    auto keys = std::make_unique<LightKeys>();
    for (size_t i = 0; i + 1 < ts.size(); i++) {
      const int ia = static_cast<int>(keys->snaps.size());
      keys->snaps.push_back(at(ts[i]));
      keys->snaps.push_back(at(ts[i + 1] - js::Min(1e-7, (ts[i + 1] - ts[i]) * 0.01)));
      keys->intervals.push_back({ts[i], ts[i + 1], ia, ia + 1});
    }
    keys->ext = foliage.ext;
    keys->res = foliage.res;
    keys->extinction = kExt;
    keys->dir = lightDir;
    keys->sky = skyDirs;
    keys->skyF = skyF;
    keys->end = age;
    keys->last = static_cast<int>(keys->snaps.size());
    keys->snaps.push_back(foliage.lad);
    crownLightK = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return crownLightK;
  };
  for (Branch* trunkP : crownStems) {
    Branch& trunk = *trunkP;
    const std::optional<Sucker>& sk = trunk.sucker;
    const double ownAge = sk ? Clamp(age - sk->emergence, 0, 1) : age, mulS = Mix(0.38, 1.0, ownAge);
    const double effLeafSz = cfg.leafSize * mulS;
    const Node& tip = *trunk.nodes.back();
    const double count = js::Max(3, js::Round(14 * cfg.leafDensity * (sk ? Mix(0.55, 1, sk->sizeFraction) : 1)));
    const DrawSource realSrc = leafSrc;
    PRNG skRng(Nz(Hash32(trunk.seed, 0x63726f)));
    if (sk) leafSrc = DrawSource::live(skRng);
    const double divR = Deg2rad(cfg.divAngle);
    const double droopMax = !IsNull(cfg.crownDroopDeg) ? Deg2rad(Clamp(cfg.crownDroopDeg, 20, 170)) : 1.32;
    const double dF = Clamp(cfg.rosetteDeadFraction, 0, 0.9);
    const bool crownOn = !clusterRecord && (leafSettings->leafComplexity == LeafComplexity::Simple ||
                                            (leafSettings->leafComplexity == LeafComplexity::Pinnate && BladeIsOpen(*leafSettings)));
    enum Mode { None,
                Mesh,
                Sets };
    const Mode crownMode = crownOn ? (cfg.organsAsMesh ? Mesh : Sets) : None;
    const std::vector<Node*>& crownNodes = trunk.hasNodesAll ? trunk.nodesAll : trunk.nodes;
    std::optional<CrownAnchor> anchor;
    if (crownMode != None) {
      CrownAnchor an;
      for (const Node* n : crownNodes) {
        an.times.push_back(n->formedAt / yearsToMaturity);
        an.pos.push_back(n->pos);
        an.dir.push_back(n->dir);
        an.normal.push_back(n->normal);
        an.wind.push_back(n->wind);
        an.radius.push_back(n->radius);
        an.occlusion.push_back(n->occlusion);
      }
      an.tipRadius = tip.radius;
      an.upTo = age;
      const TipFrame at = CrownTip(an, age);
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::Max(err, js::Abs(at.pos[i] - tip.pos[i]));
      err = js::Max(err, js::Max(vector3::Len(vector3::Sub(at.dir, tip.dir)), vector3::Len(vector3::Sub(at.normal, tip.normal))));
      if (err > 1e-12) Trap(); // crown anchor is not the trunk tip
      anchor = std::move(an);
    }
    std::map<int, OrganSet*> crownSetsBy;
    const double crownCoilK = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
    for (double k = 0; k < count; k++) {
      const double frac = k / js::Max(1, count - 1);
      const bool isDead = dF > 0 && frac > 1 - dF;
      const double a = k * divR;
      const Vec3 rad = vector3::RotAxis(tip.normal, tip.dir, a);
      const Vec3 side = vector3::Norm(vector3::Cross(tip.dir, rad));
      const bool furled = k < js::Round(js::OrElse(cfg.furledLeaves, 0)) && leafSettings->leafComplexity == LeafComplexity::Simple;
      const double collapse = isDead ? Clamp(js::OrElse(cfg.deadLeafCollapse, 0), 0, 1) : 0;
      double pitch = isDead ? Mix(droopMax, js::Max(droopMax, 2.75), (frac - (1 - dF)) / dF)
                            : Mix(0.28, droopMax, dF > 0 ? frac / (1 - dF) : frac);
      if (furled) pitch = 0.05 + 0.03 * k;
      if (collapse > 0) pitch = Mix(pitch, 2.85, collapse);
      const Vec3 dir = vector3::Norm(vector3::Add(vector3::Scale(tip.dir, js::Cos(pitch)), vector3::Scale(rad, js::Sin(pitch))));
      struct Sheath {
        double sl, f;
        Col col;
      };
      std::optional<Sheath> sheath;
      if (cfg.leafSheathLength > 0) {
        const double sl = effLeafSz * cfg.leafSheathLength * Mix(0.6, 1, frac), f = Mix(1.04, 1.18, frac);
        const Col col = color3::Scale(color3::Lerp(HexRgb(cfg.sheathColor.view()), baseLeafCol, 0.35), 0.86 + 0.26 * JsMod(k * 0.618034, 1));
        sheath = Sheath{sl, f, col};
        if (crownMode == None) SheathMesh(*leaves, frames(trunk.nodes), sl, f, a, col);
      }
      const Col keepCol = baseLeafCol;
      if (isDead) baseLeafCol = color3::Lerp(baseLeafCol, HexRgb(cfg.senescentColor.view()), 0.85);
      const Vec3 cBase = vector3::AddS(tip.pos, rad, tip.radius * 0.5);
      const double cSz = effLeafSz * Mix(0.72, 1.05, frac);
      const double cArch = furled ? 0 : cfg.bladeArch * Mix(0.65, 1.2, frac) * (isDead ? 0.3 * (1 - collapse) : 1);
      leafFurl = furled ? 1 : 0;
      leafWilt = collapse;
      if (crownMode != None) {
        std::vector<double> log;
        const DrawSource real = leafSrc;
        struct Cap {
          double phase;
          int segs, cols;
        };
        std::optional<Cap> cap;
        leafSrc.log = &log;
        bladeContext.coilRows = (1 - 0.08) * crownCoilK;
        std::vector<std::array<int, 6>> layout;
        std::optional<std::array<int, 4>> pin;
        auto onPinna = [&](int k2, int sg, int sk2, int ss) { pin = std::array<int, 4>{k2, sg, sk2, ss}; };
        auto onBlade = [&](double phase, int segs, int cols) {
          if (!cap) cap = Cap{phase, segs, cols};
          if (pin) layout.push_back({(*pin)[0], (*pin)[1], (*pin)[2], (*pin)[3], segs, cols});
        };
        bladeContext.onPinna = onPinna;
        bladeContext.onBlade = onBlade;
        MeshBuf* keepBuf = leaves;
        MeshBuf tmp;
        if (crownMode == Sets) leaves = &tmp;
        if (sheath) SheathMesh(*leaves, frames(trunk.nodes), sheath->sl, sheath->f, a, sheath->col);
        emitFoliarOrgan(cBase, dir, side, cSz, tip.wind, 1, cArch);
        if (crownMode == Sets) organTris += static_cast<double>(leaves->idx.size()) / 3;
        leaves = keepBuf;
        leafSrc = real;
        bladeContext.onBlade = {};
        bladeContext.onPinna = {};
        bladeContext.coilRows = 0;
        const double sc0 = cSz / mulS, e0 = sk ? sk->emergence : 0;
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
        o.timeline = leafLife(log[0]);
        o.furl = leafFurl;
        o.wilt = leafWilt;
        if (sheath)
          o.sheath = OrganSheath{{sheath->sl / mulS * (0.38 - 0.62 * e0), sheath->sl / mulS * 0.62}, sheath->f, sheath->col};
        if (sk) o.life = Lin{sk->emergence * yearsToMaturity, js::POSITIVE_INFINITY};
        const bool fr = leafSettings->leafComplexity == LeafComplexity::Pinnate;
        if (fr)
          o.layout = layout;
        else {
          o.aspect = leafSettings->laminaAspect;
          o.camber = leafSettings->laminaCamber;
          o.ruffle = leafSettings->marginRuffle;
          o.pet = leafSettings->petioleRatio;
          o.phase = cap ? cap->phase : 0;
        }
        OrganSet*& os = crownSetsBy[fr ? 1 : 0];
        if (!os) {
          std::unique_ptr<OrganSet> n = LeafSetOf(*this, fr ? OrganKind::Frond : OrganKind::Blade, true);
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

// leaves on the axes
void Grower::axisFoliage() {
  const Vec3 barkCol = HexRgb(cfg.barkColor.view());
  const Vec3 greenStemCol = HexRgb(cfg.stemGreenColor.view());
  const bool isRibbed = cfg.crossSectionMode == CrossSectionMode::Ribbed;
  const bool isCladode = cfg.crossSectionMode == CrossSectionMode::CladodeFlat;
  const bool isPinnateNow = false;
  (void)isPinnateNow;
  auto nodesOf = [](const Branch& b) -> const std::vector<Node*>& { return b.hasNodesAll ? b.nodesAll : b.nodes; };
  auto inParent = [&](const Branch& br, const Vec3& q, const std::optional<Span>& l) {
    if (!br.parentBr) return false;
    const Branch& parent = *br.parentBr;
    const Node& pn = *(br.parentIdx < static_cast<int>(parent.nodes.size()) ? parent.nodes : parent.nodesAll)[static_cast<size_t>(br.parentIdx)];
    const Vec3 rel = vector3::Sub(q, pn.pos);
    const Vec3 radial = vector3::Sub(rel, vector3::Scale(pn.dir, vector3::Dot(rel, pn.dir)));
    const double pr = l ? pbR(parent, pn, *l) : pn.radius;
    return vector3::Len(radial) < pr * (isRibbed ? 1 + cfg.ribDepth : 1.02) && js::Abs(vector3::Dot(rel, pn.dir)) < pr * 3;
  };
  // needles
  PRNG needleRNG(js::ToUint32(js::ToInt32(cfg.seed) ^ 0x2545F491));
  std::map<const Params*, std::map<std::pair<int, double>, int>> needleTmplOf;
  auto needleTemplate = [&](const Params& c, double segLen, int rb, double mul) -> int {
    auto& key = needleTmplOf[&c];
    auto f = key.find({rb, mul});
    if (f != key.end()) return f->second;
    const double r0 = 0.0015 * js::Pow(2, rb / 2.0) / segLen;
    const double nLen = c.leafSize * mul / segLen, hw = nLen * js::Max(0.02, c.laminaAspect) * 0.5;
    const double sites = js::Max(1, js::Round(c.needlesPerM * segLen / js::Max(1, js::Round(c.fascicleSize))));
    const double fas = js::Max(1, js::Round(c.fascicleSize));
    const double ang = Deg2rad(c.needleAngleDeg);
    PRNG rng(js::ToUint32(static_cast<double>(0x2545F491 ^ js::Imul(rb + 64, static_cast<int32_t>(0x9E3779B1u)))));
    const Col col0 = color3::Scale(baseLeafCol, 0.78), col1 = color3::Scale(baseLeafCol, 1.08);
    struct Needle {
      Vec3 b, tip, e1, e2;
    };
    std::vector<Needle> needles;
    for (double k = 0; k < sites; k++) {
      const double z = (k + 0.5) / sites, az = k * 2.39996;
      for (double fi = 0; fi < fas; fi++) {
        const double a2 = az + (fas > 1 ? (fi / fas) * js::PI * 2 : 0);
        const Vec3 rad = {js::Cos(a2), js::Sin(a2), 0};
        const double tilt = ang + (fas > 1 ? 0.12 * js::Sin(fi * 2.1) : 0) + rng.nextSigned() * 0.12;
        const Vec3 d = vector3::Norm(vector3::Add(vector3::Scale({0, 0, 1}, js::Cos(tilt)), vector3::Scale(rad, js::Sin(tilt))));
        const double len = nLen * (1 + rng.nextSigned() * 0.12);
        const Vec3 b = vector3::AddS({0, 0, z}, rad, r0 * 0.9), tp = vector3::AddS(b, d, len);
        needles.push_back({b, tp, vector3::Norm(vector3::Cross(d, rad)), vector3::Norm(vector3::Cross(d, vector3::Norm(vector3::Cross(d, rad))))});
      }
    }
    auto spikes = [&](int every) {
      MeshBuf tm;
      const double w = hw * every;
      for (size_t q = 0; q < needles.size(); q += static_cast<size_t>(every)) {
        const Needle& nd = needles[q];
        const Vec3 ring[4] = {vector3::AddS(nd.b, nd.e1, w), vector3::AddS(nd.b, nd.e2, w * 0.7), vector3::AddS(nd.b, nd.e1, -w),
                              vector3::AddS(nd.b, nd.e2, -w * 0.7)};
        for (int r = 0; r < 4; r++) {
          const Vec3 p0 = ring[r], p1 = ring[(r + 1) % 4];
          const Vec3 n = vector3::Norm(vector3::Cross(vector3::Sub(p1, p0), vector3::Sub(nd.tip, p0)));
          const uint32_t v0 = tm.vert(p0, n, 0, 0, col0, {0, 0, 0}, 0, 1);
          tm.vert(p1, n, 1, 0, col0, {0, 0, 0}, 0, 1);
          tm.vert(nd.tip, n, 0.5, 1, col1, {0, 0.15, 0}, 0, 1);
          tm.tri(v0, v0 + 1, v0 + 2);
        }
      }
      return tm;
    };
    LeafSet st;
    for (const int e : NEEDLE_LOD_STEPS) st.lods.push_back(spikes(e));
    st.needleW = 2 * hw * segLen;
    st.perInst = static_cast<int>(sites * fas);
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(st));
    key[{rb, mul}] = id;
    return id;
  };
  auto pushNeedles = [&](const Params& c, double seg, const Vec3& pos, const Vec3& d, const Vec3& refN, double r, const Vec3& w,
                         double ord) {
    const int rb = static_cast<int>(Clamp(js::Round(2 * js::Log2(js::Max(r, 0.0015) / 0.0015)), 0, 16));
    const double mul = pbNow || !instSpan ? leafMulA : js::Round(Mix(0.38, 1, Clamp((*instSpan)[0] / yearsToMaturity, 0.08, 1)) * 20) / 20;
    LeafSet& set = leafSets[static_cast<size_t>(needleTemplate(c, seg, rb, mul))];
    const Vec3 x = vector3::Norm(vector3::RotAxis(vector3::Perp(refN, d), d, needleRNG.range(0, 6.28)));
    const Vec3 y = vector3::Cross(d, x);
    const double ao = Clamp(lightInst(pos), 0.22, 1.0);
    const double nb = leafSettings->normalBias * 0.5, tn = 1 + needleRNG.nextSigned() * 0.08;
    set.inst.insert(set.inst.end(), {pos[0], pos[1], pos[2], x[0] * seg, x[1] * seg, x[2] * seg, y[0] * seg, y[1] * seg, y[2] * seg,
                                     d[0] * seg, d[1] * seg, d[2] * seg, 0, 0, 0, nb, tn, ord, ao, w[0], w[1], w[2]});
    set.timeline.insert(set.timeline.end(), instLife.begin(), instLife.end());
    const Span life = instSpan ? *instSpan : Span{0, js::POSITIVE_INFINITY};
    set.life.insert(set.life.end(), life.begin(), life.end());
    set.car.push_back(carNow);
    set.instanceCount++;
    if (pbNow) leafCount += set.perInst;
  };
  auto emitNeedles = [&](Branch& br, const Params& c, const std::vector<Node*>& nodes, bool shed) {
    const double seg = js::Max(0.005, c.needleSegmentLength);
    std::vector<double> cum = {0};
    for (size_t i = 1; i < nodes.size(); i++) cum.push_back(cum[i - 1] + vector3::Len(vector3::Sub(nodes[i]->pos, nodes[i - 1]->pos)));
    const double total = cum.back(), s0 = br.length * c.foliageStart, step = seg;
    const double n = js::Max(0, js::Floor((total - s0) / seg) + 1);
    size_t j = 1;
    for (double m = 0; m < n; m++) {
      const double sAt = s0 + m * step;
      while (j < nodes.size() - 1 && cum[j] < sAt) j++;
      const Node& nd = *nodes[j];
      const double q = 0.35 + 0.65 * (Hash32(br.seed, m, 0x6a756e) / 4294967296.0);
      const bool coarse = br.internode >= twigSp * 1.5;
      bool now = !shed && leafState(br, nd, ageYears) >= 2;
      if (!shed && !now) {
        const double ct = nd.crownT;
        now = coarse && ageYears < br.bareFrom && nd.formedAt <= ageYears && ct > ageYears && ct != js::POSITIVE_INFINITY && ageYears < nd.formedAt + js::Min(ct - nd.formedAt, juvYrs) * q;
      }
      std::optional<Span> life;
      const double fs = Clamp((sAt - cum[j - 1]) / js::Max(1e-9, cum[j] - cum[j - 1]), 0, 1);
      if (playbackOn) {
        const Span tip = tipI(br, *nodes[j - 1], nd, fs);
        const Span young = bareCut(br, coarse ? joinI(tip, beforeKids(br, static_cast<int>(j), tip)) : tip);
        life = pbLife(joinI(joinI(young, leafI(br, nd, false)), coarse ? juvI(br, static_cast<int>(j), nd, q) : NONE), now);
        if (!life) continue;
      } else if (!now)
        continue;
      needleRNG.setState(Nz(Hash32(br.seed, m, 0x6e6564)));
      tagInst('N', {br.seed, m});
      const Node &a = *nodes[j - 1], &b = *nodes[j];
      const double t = fs;
      const Vec3 pos = vector3::Lerp(a.pos, b.pos, t), d = vector3::Norm(vector3::Lerp(a.dir, b.dir, t));
      if (c.dieback > 0.02 && br.order >= effMaxOrd - 1 && sAt / br.length > (1 - c.dieback * 0.85)) continue;
      const std::optional<Timeline> ll = leafLife(needleRNG.next());
      instLife = ll ? *ll : ALWAYS;
      instSpan = life;
      pbNow = now;
      const double r = now ? Mix(a.radius, b.radius, t) : Mix(pbR(br, a, *life), pbR(br, b, *life), t);
      pushNeedles(c, seg, pos, d, a.normal, r, a.wind, br.order + 0.5);
      instSpan.reset();
      pbNow = true;
    }
  };
  // a leaf on an axis: an instance where its template fits, else a mesh or an organ
  struct AxisNd {
    Branch* br;
    Node* nd;
  };
  std::optional<AxisNd> axisNd;
  std::map<const Params*, std::map<std::vector<int>, OrganSet*>> axisSetsBy;
  auto nodeRAt = [&](const Branch& br, const Node& nd, double x) {
    double r = woodR(br, nd, x * yearsToMaturity);
    if (br.order != 0 && br.parentBr) {
      const Node& pn = *nodesOf(*br.parentBr)[static_cast<size_t>(br.parentIdx)];
      r = js::Min(r, woodR(*br.parentBr, pn, x * yearsToMaturity) * orderSettings(settingsOrder(br)).junctionCap);
    }
    return r;
  };
  bool axisLightDone = false;
  LightKeys* axisLightK = nullptr;
  auto axisLight = [&]() -> LightKeys* {
    if (axisLightDone) return axisLightK;
    axisLightDone = true;
    if (!hasFoliageAt || foliage.res > 32 || age <= 0.08 + 1e-9) return axisLightK = nullptr;
    auto keys = std::make_unique<LightKeys>();
    std::vector<double> ts;
    for (int k = 0; k <= 16; k++) ts.push_back(0.08 + (age - 0.08) * k / 16);
    for (int k = 0; k <= 16; k++) keys->snaps.push_back(k == 16 ? foliage.lad : foliageAt(ts[static_cast<size_t>(k)] * yearsToMaturity).lad);
    for (int i = 0; i < 16; i++) keys->intervals.push_back({ts[static_cast<size_t>(i)], ts[static_cast<size_t>(i) + 1], i, i + 1});
    keys->ext = foliage.ext;
    keys->res = foliage.res;
    keys->extinction = kExt;
    keys->dir = lightDir;
    keys->sky = skyDirs;
    keys->skyF = skyF;
    keys->end = age;
    keys->last = 16;
    axisLightK = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return axisLightK;
  };
  auto keyRk = [&](Organ& o, const Branch& br, const Node& nd, const LightKeys& lt) {
    o.hasRk = true;
    for (const auto& q : lt.intervals) o.radiusKeys.push_back(nodeRAt(br, nd, q.startAge));
    o.radiusKeys.push_back(nodeRAt(br, nd, lt.end));
  };
  auto axisLeafOrgan = [&](const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind, double ord) {
    const Span life = instSpan ? *instSpan : Span{0, js::POSITIVE_INFINITY};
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
    bladeContext.onBlade = onBlade;
    bladeContext.coilRows = (1 - 0.08) * 0.4;
    MeshBuf* keepBuf = leaves;
    MeshBuf tmp;
    if (!(now && cfg.organsAsMesh)) leaves = &tmp;
    const double keepCount = leafCount;
    emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    if (now && !cfg.organsAsMesh) organTris += static_cast<double>(leaves->idx.size()) / 3;
    leaves = keepBuf;
    leafSrc = real;
    bladeContext.onBlade = {};
    bladeContext.coilRows = 0;
    if (!now) leafCount = keepCount;
    if (!cap) return;
    const double s1 = lSz / leafMulA;
    Organ o;
    o.key = OrganKey{instTag, placeSeq++};
    o.base = {baseP, Vec3{0, 0, 0}};
    o.len = {s1 * 0.38, s1 * 0.62};
    o.dir = outD;
    o.side = side;
    o.aspect = leafSettings->laminaAspect;
    o.arch = leafSettings->bladeArch;
    o.camber = leafSettings->laminaCamber;
    o.ruffle = leafSettings->marginRuffle;
    o.pet = leafSettings->petioleRatio;
    o.wind = wind;
    o.ord = ord;
    o.tint = 1;
    o.col = baseLeafCol;
    o.light = now ? lightAt(baseP) : lightInst(baseP);
    o.phase = cap->phase;
    o.timeline = leafLife(log[0]);
    o.life = Lin{life[0], life[1]};
    LightKeys* lt = axisLight();
    if (axisNd && lt && axisNd->nd->radius > 1e-6) {
      const Branch& br = *axisNd->br;
      const Node& nd = *axisNd->nd;
      o.radialOffset = vector3::Scale(vector3::Sub(baseP, nd.pos), 1 / nd.radius);
      o.base = {nd.pos, Vec3{0, 0, 0}};
      keyRk(o, br, nd, *lt);
    }
    const bool gpu = BladeIsFlat(*leafSettings) && !(waterY > 0.02);
    if (!gpu) {
      o.hasDraws = true;
      o.draws.assign(log.begin() + 1, log.end());
    }
    const std::vector<int> k2 = gpu ? std::vector<int>{cap->segs, cap->cols} : std::vector<int>{-1};
    OrganSet*& os = axisSetsBy[leafSettings][k2];
    if (!os) {
      std::unique_ptr<OrganSet> n = LeafSetOf(*this, OrganKind::Blade, false);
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
    return kind && js::OrElse(c.laminaClosure, 0) <= 0.12 && !(js::OrElse(c.laminaThickness, 0) > 0.002);
  };
  auto placeLeaf = [&](const Params& c, const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind,
                       double ord) {
    const double lC = pbNow || !instSpan
                          ? lSz
                          : lSz * Mix(0.38, 1, Clamp(((*instSpan)[0] + (*instSpan)[1]) / 2 / yearsToMaturity, 0.08, 1)) / leafMulA;
    const bool clear = heightOf(baseP) > lC * 1.1 + LEAF_FLOOR && !(waterY > 0.02 && baseP[1] < waterY + lC * 1.1);
    if (canInstanceLeaf(c) && clear) {
      const std::optional<Timeline> ll = leafLife(leafSrc.next());
      instLife = ll ? *ll : ALWAYS;
      const double ph = leafSrc.range(0, js::PI * 2);
      std::optional<double> coil;
      if (!pbNow && instSpan) {
        const double k = js::Round((1 - Clamp((*instSpan)[0] / yearsToMaturity, 0.08, 1)) * (c.leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4) * 10) / 10;
        if (js::Abs(k - vernCoil) > 0.05) coil = k;
      }
      const std::vector<int> ids = leafTemplates(&c, coil);
      const auto nIds = static_cast<double>(ids.size());
      const auto v = static_cast<size_t>(js::Min(nIds - 1, js::Floor((ph / (js::PI * 2)) * nIds)));
      addLeafInstance(leafSets[static_cast<size_t>(ids[v])], baseP, outD, side, lSz, wind, ord);
      if (pbNow) leafCount++;
    } else if (axisOrgans && c.leafComplexity == LeafComplexity::Simple) {
      axisLeafOrgan(baseP, outD, side, lSz, wind, ord);
    } else if (pbNow) {
      emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    }
  };
  // spurs
  PRNG spurRNG(js::ToUint32(js::ToInt32(cfg.seed) ^ 0x3C6EF372));
  auto emitShortShoot = [&](Branch& br, const Params& c, const Node& nd, double budAz, double leafSz) {
    const Vec3 rad = vector3::RotAxis(nd.normal, nd.dir, budAz);
    const double shootAngle = Deg2rad(c.shortShootAngleDeg) + spurRNG.nextSigned() * 0.15;
    const Vec3 sd = vector3::Norm(vector3::Add(vector3::Scale(rad, js::Sin(shootAngle)), vector3::Scale(nd.dir, js::Cos(shootAngle))));
    const double len = leafSz * c.shortShootLengthFrac * spurRNG.range(0.7, 1.3);
    const Vec3 p0 = vector3::AddS(nd.pos, rad, nd.radius * 0.85), p1 = vector3::AddS(p0, sd, len);
    const double r = js::Max(0.0012, js::Min(nd.radius * 0.45, len * 0.12));
    MeshBuf gone;
    PolyTube(pbNow ? wood : gone, {p0, vector3::Lerp(p0, p1, 0.5), p1}, r, r * 0.8, barkCol, nd.wind, br.order + 1, nd.occlusion, false);
    const double n = js::Max(1, js::Round(c.shortShootLeaves));
    const double leafAngle = Deg2rad(c.shortShootLeafAngleDeg);
    const Vec3 ref = InitNormal(sd);
    const double az0 = spurRNG.range(0, 6.28);
    const DrawSource keep = leafSrc;
    leafSrc = DrawSource::live(spurRNG);
    for (double m = 0; m < n; m++) {
      const Vec3 pr = vector3::RotAxis(ref, sd, az0 + m * 2.39996 + spurRNG.nextSigned() * 0.25);
      const double t = n > 1 ? m / (n - 1) : 1;
      const Vec3 baseP = vector3::AddS(vector3::AddS(p0, sd, len * (0.2 + 0.8 * t)), pr, r);
      const double outAngle = Clamp(leafAngle * Mix(1.35, 0.55, t), 0.1, 2.6);
      const Vec3 outD = vector3::Norm(vector3::Add(vector3::Scale(sd, js::Cos(outAngle)), vector3::Scale(pr, js::Sin(outAngle))));
      const Vec3 side = vector3::Norm(vector3::Cross(sd, pr));
      const double lSz = leafSz * spurRNG.range(0.78, 1.18);
      placeLeaf(c, baseP, outD, side, lSz, nd.wind, br.order + 0.5);
    }
    leafSrc = keep;
  };
  // node sheaths
  const Vec3 sheathRGB = HexRgb(cfg.sheathColor.view());
  for (Branch* brp : branches) {
    Branch& br = *brp;
    record(recFoliageR, &br);
    setCar(carOf(&br));
    if (skipCluster(br)) continue;
    const Params& c = orderSettings(settingsOrder(br));
    if (!(c.nodeSheathLength > 0)) continue;
    const std::vector<Node*>& nodes = br.nodes;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (!nodes[i]->isNode) continue;
      size_t nx = i + 1;
      while (nx < nodes.size() && !nodes[nx]->isNode) nx++;
      if (nx >= nodes.size() || nodes[i]->axisFraction > c.nodeSheathExtent) continue;
      const Node& nd = *nodes[i];
      const double gap = vector3::Len(vector3::Sub(nodes[nx]->pos, nd.pos));
      SleeveMesh(*leaves, nd.pos, nd.dir, nd.normal, nd.radius * 1.06, nd.radius * 1.22, gap * c.nodeSheathLength, 0, js::PI * 2,
                 sheathRGB, nd.wind, br.order + 0.3, nd.occlusion);
    }
  }
  // tendrils
  PRNG tendrilRNG(js::ToUint32(js::ToInt32(cfg.seed) ^ 0x7E4D2C11));
  OrganSet* tendrilSet = nullptr;
  auto emitTendril = [&](Branch& br, const Params& c, const Node& nd, double az, double leafSz, const std::optional<Span>& life,
                         bool now, const InstTag& key) {
    const Vec3 rad = vector3::RotAxis(nd.normal, nd.dir, az);
    const Vec3 p0 = vector3::AddS(nd.pos, rad, nd.radius * 0.9);
    const double lr = c.tendrilLength * tendrilRNG.range(0.8, 1.2), fullLength = leafSz * lr;
    const Col col = color3::Scale(baseLeafCol, 0.85);
    const TendrilScene sc{&support, gravityScale, gravDir, upAxis};
    const double ord = br.order + 0.5;
    auto mesh = [&](MeshBuf& buf) { TendrilMesh(buf, sc, p0, rad, nd.dir, fullLength, c.tendrilCoils, nd.radius, col, nd.wind, ord, nd.occlusion); };
    if (!axisOrgans) {
      if (now) mesh(*leaves);
      return;
    }
    if (now && cfg.organsAsMesh)
      mesh(*leaves);
    else if (now) {
      MeshBuf t;
      mesh(t);
      organTris += static_cast<double>(t.idx.size()) / 3;
    }
    LightKeys* lt = axisLight();
    Organ o;
    o.key = OrganKey{key, -1};
    o.pos = nd.pos;
    o.rad = rad;
    o.dir = nd.dir;
    o.len = {c.leafSize * lr * 0.38, c.leafSize * lr * 0.62};
    o.coils = c.tendrilCoils;
    o.radius = nd.radius;
    o.col = col;
    o.wind = nd.wind;
    o.ord = ord;
    o.occlusion = nd.occlusion;
    o.life = life ? Lin{(*life)[0], (*life)[1]} : Lin{0, js::POSITIVE_INFINITY};
    if (lt && nd.radius > 1e-6) keyRk(o, br, nd, *lt);
    if (!tendrilSet) {
      auto n = std::make_unique<OrganSet>();
      n->kind = OrganKind::Tendril;
      n->axis = true;
      n->gpu = false;
      n->years = yearsToMaturity;
      n->age = age;
      n->light = lt;
      n->scene.gravityScale = gravityScale;
      n->scene.gravDir = gravDir;
      n->scene.upAxis = upAxis;
      n->scene.support = support;
      tendrilSet = n.get();
      bladeOrgans.push_back(std::move(n));
    }
    if (carNow >= 0) o.car = carNow;
    tendrilSet->organs.push_back(std::move(o));
  };
  // juvenile foliage
  twigSp = js::Max(0.01, twigSp);
  struct JuvTwig {
    double length, r;
  };
  std::optional<JuvTwig> juvTwig;
  {
    double n = 0, sl = 0, sr = 0;
    for (const Branch* b : matureList) {
      if (b->order < 1 || b->isAerial || !b->childrenM.empty() || b->nodesM.size() < 2) continue;
      const std::vector<Node*>& nodes = b->nodesM;
      for (size_t i = 1; i < nodes.size(); i++) sl += vector3::Len(vector3::Sub(nodes[i]->pos, nodes[i - 1]->pos));
      sr += nodes[0]->radius;
      n++;
    }
    if ((n != 0.0) && sl / n >= twigSp * 2) juvTwig = JuvTwig{sl / n, sr / n};
  }
  const double juvRate = !branches.empty() ? branches[0]->length / yearsToMaturity : 0;
  using SpanAt = FnRef<std::optional<Span>(double)>;
  auto standIn = [&](const Params& c, Branch& br, const Vec3& p0, const Vec3& d, const Vec3& refN, double len, double r,
                     const Vec3& wind, double seed, double a0, double m, double leafSz, double h, bool isNeedle,
                     const Vec3& col, SpanAt spanAt) {
    const Vec3 tip = vector3::AddS(p0, d, len);
    if (heightOf(tip) < LEAF_FLOOR + r * 2) return;
    const double arch = len * 0.08, gold = 2.39996;
    MeshBuf gone;
    emitStalk(p0, tip, r, r * 0.5, col, wind, br.order + 1, Clamp(lightAt(p0), 0.22, 1.0), 0.08, std::nullopt, 4, pbNow ? wood : gone);
    auto at = [&](double t) { return vector3::Add(vector3::Lerp(p0, tip, t), {0, 2 * t * (1 - t) * arch, 0}); };
    if (isNeedle) {
      const double sg = js::Max(0.005, c.needleSegmentLength), ns = js::Floor(len / sg);
      for (double q = 0; q < ns; q++) {
        needleRNG.setState(Nz(Hash32(br.seed, seed + q, 0x6a746e)));
        const std::optional<Timeline> ll = leafLife(needleRNG.next());
        instLife = ll ? *ll : ALWAYS;
        const double t0 = (q + 0.5) / ns;
        if (spanAt) {
          instSpan = spanAt(t0);
          if (!instSpan) continue;
        }
        const Vec3 d2 = vector3::Norm(vector3::Sub(at(js::Min(1, t0 + 0.05)), at(js::Max(0, t0 - 0.05))));
        pushNeedles(c, sg, at(t0), d2, refN, r * 0.7, wind, br.order + 1.5);
      }
      return;
    }
    const double nn = js::Max(1, js::Round(len / twigSp));
    for (double q = 0; q < nn; q++) {
      const Vec3 pq = at((q + 0.6) / nn);
      if (spanAt) {
        instSpan = spanAt((q + 0.6) / nn);
        if (!instSpan) continue;
      }
      for (double j = 0; j < m; j++) {
        const Vec3 r2 = vector3::RotAxis(refN, d, a0 + q * gold + (j * 2 * js::PI) / m);
        const Vec3 o2 = vector3::Norm(vector3::Add(vector3::Scale(r2, 0.78), vector3::Scale(d, 0.55)));
        placeLeaf(c, vector3::AddS(pq, r2, r * 0.5), o2, vector3::Norm(vector3::Cross(d, r2)),
                  leafSz * (0.78 + 0.4 * JsMod(h * 7919 + q * 0.29 + j * 0.37, 1)), wind, br.order + 1.5);
      }
    }
  };
  auto emitJuvenile = [&](Branch& br, const Params& c, int startI, const std::vector<Node*>& nodes, bool shed) {
    if (!(br.internode >= twigSp * 1.5) || (!playbackOn && ageYears >= br.bareFrom)) return;
    const bool bareNow = shed || ageYears >= br.bareFrom;
    const double leafSz = c.leafSize * leafMulA, gold = 2.39996;
    const bool isNeedle = c.leafComplexity == LeafComplexity::Needle;
    if (isNeedle && !juvTwig) return;
    const std::optional<JuvTwig>& jt = juvTwig;
    const Vec3 twigCol = vector3::Lerp(barkCol, greenStemCol, orderSettings(settingsOrder(br) + 1).stemChlorophyll);
    const double ss = Clamp(c.shortShootFraction, 0, 1);
    const double perBud = js::Max(1, c.leafCluster * (1 - ss) + ss * js::Max(1, js::Round(c.shortShootLeaves)));
    const double sp = jt ? jt->length * 0.8 : twigSp;
    double s0 = 0, sEnd = 0;
    for (auto i = static_cast<size_t>(js::Max(1, startI)); i < nodes.size(); i++, s0 = sEnd) {
      sEnd = s0 + vector3::Len(vector3::Sub(nodes[i]->pos, nodes[i - 1]->pos));
      Node& nd = *nodes[i];
      const Node& pv = *nodes[i - 1];
      if (!(nd.formedAt <= ageYears)) break;
      const double ct = nd.crownT, span = js::Min(ct - nd.formedAt, juvYrs);
      const bool segNow = !bareNow && ct > ageYears && ct != js::POSITIVE_INFINITY && ageYears - nd.formedAt < span;
      if (!segNow && !playbackOn) continue;
      const Vec3 seg = vector3::Sub(nd.pos, pv.pos);
      const double sL = sEnd - s0;
      const double k0 = js::Ceil(s0 / sp - 0.5), k1 = js::Ceil(sEnd / sp - 0.5);
      const int ii = static_cast<int>(i);
      for (double k = k0; k < k1; k++) {
        const double h = Hash32(br.seed, ii * 4096 + k, 0x6a7576) / 4294967296.0;
        const bool now = segNow && ageYears < nd.formedAt + span * (0.35 + 0.65 * h);
        std::optional<Span> life;
        if (playbackOn) {
          const double segL = vector3::Len(vector3::Sub(nd.pos, pv.pos));
          const Span tip = bareCut(br, beforeKids(br, ii, tipI(br, pv, nd, Clamp(((k + 0.5) * sp - s0) / js::Max(1e-9, segL), 0, 1))));
          life = pbLife(joinI(tip, juvI(br, ii, nd, 0.35 + 0.65 * h)), now);
          if (!life) continue;
        } else if (!now)
          continue;
        const double xL = now ? ageYears : ((*life)[0] + (*life)[1]) / 2;
        instSpan = life;
        pbNow = now;
        tagInst('J', {br.seed, double(ii), k});
        leafSrc.rng->setState(Nz(Hash32(br.seed, ii * 4096 + k, 0x6a6c66)));
        const double f = Clamp(((k + 0.5) * sp - s0) / js::Max(1e-9, sL), 0, 1);
        const Vec3 p = vector3::Lerp(pv.pos, nd.pos, f), dir = vector3::Norm(seg);
        const double a = (ii * 7 + k) * gold;
        const Vec3 rad = vector3::RotAxis(nd.normal, dir, a);
        const Vec3 baseP =
            vector3::AddS(p, rad, (now ? Mix(pv.radius, nd.radius, f) : Mix(pbR(br, pv, *life), pbR(br, nd, *life), f)) * 0.92);
        const Vec3 outD = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.78), vector3::Scale(dir, 0.55)));
        const double m = js::Floor(perBud) + (JsMod(h * 104729, 1) < JsMod(perBud, 1) ? 1 : 0);
        if (jt) {
          const double cap = js::Max(jt->length, 0.5 * orderSettings(settingsOrder(br) + 1).lengthRatio * br.length);
          const double fK = 0.75 + 0.4 * JsMod(h * 7919, 1), xEnd = now ? ageYears : (*life)[1];
          auto mainAt = [&](double x) {
            return Clamp(jt->length + juvRate * (x - (now && x == ageYears ? nd.formedAt : dateAt(nd, x))) * 0.5, jt->length, cap) * fK;
          };
          const double mainL = playbackOn ? mainAt(xEnd) : Clamp(jt->length + juvRate * (xL - (now ? nd.formedAt : dateAt(nd, xL))) * 0.5, jt->length, cap) * fK;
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
            if (!playbackOn || !life) return std::nullopt;
            const std::optional<double> a0 = reach(dist);
            if (!a0) return std::nullopt;
            if (*a0 < (*life)[1]) return Span{js::Max((*life)[0], *a0), (*life)[1]};
            return std::nullopt;
          };
          const std::optional<Span> keepSpan = instSpan;
          const double nSide = js::Floor(mainL / (jt->length * 0.8)) - 1;
          const double rMain = js::Min(jt->r * js::Sqrt(1 + js::Max(0, nSide)), (now ? nd.radius : pbR(br, nd, *life)) * 0.5);
          const Vec3 refN = vector3::Norm(vector3::Perp(nd.normal, outD));
          const double mL = js::Max(1, js::Round(c.leafCluster));
          auto mainSpan = [&](double u) { return spanFrom(u * mainL); };
          SpanAt mainSpanRef;
          if (playbackOn) mainSpanRef = mainSpan;
          standIn(c, br, baseP, outD, refN, mainL, rMain, nd.wind, (ii * 4096 + k) * 64, a, mL, leafSz, h, isNeedle, twigCol, mainSpanRef);
          for (double q = 0; q < nSide; q++) {
            const double t0 = (q + 1) / (nSide + 1);
            const Vec3 pq = vector3::AddS(baseP, outD, mainL * t0);
            const double sa = a + (q + 1) * gold * 1.3;
            const Vec3 r2 = vector3::RotAxis(refN, outD, sa);
            const Vec3 sd = vector3::Norm(vector3::Add(vector3::Scale(r2, 0.75), vector3::Scale(outD, 0.65)));
            const std::optional<Span> sideSpan = playbackOn ? spanFrom(js::Min(mainL, mainL * t0 + jt->length * 0.8)) : std::nullopt;
            if (playbackOn && !sideSpan) continue;
            auto sideAt = [&](double) { return sideSpan; };
            SpanAt sideRef;
            if (sideSpan) sideRef = sideAt;
            standIn(c, br, pq, sd, vector3::Norm(vector3::Perp(refN, sd)), jt->length * (0.7 + 0.4 * JsMod(h * 104729 + q * 0.31, 1)), jt->r,
                    nd.wind, (ii * 4096 + k) * 64 + 8 * (q + 1), sa, mL, leafSz * 0.95, h, isNeedle, twigCol, sideRef);
          }
          instSpan = keepSpan;
          continue;
        }
        for (double j = 0; j < m; j++) {
          const Vec3 r2 = (j != 0.0) ? vector3::RotAxis(nd.normal, dir, a + (j * 2 * js::PI) / m) : rad;
          const Vec3 o2 = (j != 0.0) ? vector3::Norm(vector3::Add(vector3::Scale(r2, 0.78), vector3::Scale(dir, 0.55))) : outD;
          const Vec3 side = vector3::Norm(vector3::Cross(dir, r2));
          placeLeaf(c, (j != 0.0) ? vector3::AddS(baseP, o2, leafSz * 0.08) : baseP, o2, side, leafSz * (0.78 + 0.4 * JsMod(h * 7919 + j * 0.37, 1)),
                    nd.wind, br.order + 0.5);
        }
      }
    }
    instSpan.reset();
    pbNow = true;
  };
  record(recFoliageR, nullptr);
  // the axes at the age, then (playback) those shed before it, with all their nodes
  const std::set<const Branch*> liveAxes(branches.begin(), branches.end());
  std::vector<Branch*> axes = branches;
  if (playbackOn && hasTubeAxes)
    for (Branch* br : tubeAxes)
      if (!liveAxes.contains(br) && !IsUndef(br->deathX)) axes.push_back(br);
  for (Branch* brp : axes) {
    Branch& br = *brp;
    const bool shed = static_cast<unsigned int>(liveAxes.contains(brp)) == 0u;
    const std::vector<Node*>& nodes = shed ? br.nodesAll : br.nodes;
    if (!shed) record(recFoliageR, &br);
    setCar(shed ? -1 : carOf(&br));
    if (skipCluster(br)) continue;
    const Params& c = orderSettings(settingsOrder(br));
    if (!c.leafyWhenYoung) continue;
    useLeafCfg(&c);
    if (c.leafComplexity == LeafComplexity::Needle) {
      emitNeedles(br, c, nodes, shed);
      emitJuvenile(br, c, 0, nodes, shed);
      continue;
    }
    if (c.leafComplexity != LeafComplexity::SpineCluster && !isRibbed)
      emitJuvenile(br, c, static_cast<int>(js::Floor(br.nMature * c.foliageStart)), nodes, shed);
    const double divR = Deg2rad(c.divAngle);
    const double leafSz = c.leafSize * leafMulA;
    auto apicalMul = [&](const Node& nd) {
      return c.leafSizeApical == 1 ? 1 : Mix(1, js::Max(0.05, c.leafSizeApical), Clamp(nd.axisFraction / js::Max(1e-6, nodes.back()->axisFraction), 0, 1));
    };
    const auto startI = static_cast<size_t>(js::Max(1, js::Floor(br.nMature * c.foliageStart)));
    std::set<int> childAt;
    for (const Child& ch : br.children) childAt.insert(ch.nodeIdx);
    for (size_t i = startI; i < nodes.size(); i++) {
      Node& nd = *nodes[i];
      if (!nd.isNode) continue;
      const int ii = static_cast<int>(i);
      const int ls = shed ? 0 : leafState(br, nd, ageYears);
      const Span leafInterval = playbackOn ? leafI(br, nd, false) : NONE, spurInterval = playbackOn ? leafI(br, nd, true) : NONE;
      Span kidI = NONE;
      if (playbackOn) {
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
        pieces = {{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, false}};
      else
        pieces = {{-js::POSITIVE_INFINITY, kidI[0], false}, {kidI[0], kidI[1], true}, {kidI[1], js::POSITIVE_INFINITY, false}};
      const double rNow = nd.radius;
      for (const Piece& pc : pieces) {
        const bool here = !shed && ageYears >= pc.p0 && ageYears < pc.p1;
        if (!playbackOn && !here) continue;
        const bool kid = here ? childAt.contains(ii) : pc.kid, nowL = here && ls == 2, nowS = here && ls >= 1;
        const std::optional<Span> lifeL = playbackOn ? pbLife(cutI(leafInterval, {pc.p0, pc.p1}), nowL) : std::nullopt;
        const std::optional<Span> lifeS = playbackOn ? pbLife(cutI(spurInterval, {pc.p0, pc.p1}), nowS) : std::nullopt;
        const bool showL = playbackOn ? lifeL.has_value() : nowL, showS = playbackOn ? lifeS.has_value() : nowS;
        if (!showL && !showS) continue;
        tagInst('L', {br.seed, double(ii)});
        leafSrc.rng->setState(Nz(Hash32(br.seed, ii, 0x6c6561)));
        spurRNG.setState(Nz(Hash32(br.seed, ii, 0x737072)));
        tendrilRNG.setState(Nz(Hash32(br.seed, ii, 0x74656e)));
        if (c.dieback > 0.02 && br.order >= effMaxOrd - 1 && nd.axisFraction > (1 - c.dieback * 0.85)) continue;
        const double cl = c.leafCluster;
        const size_t nb = nd.buds.size();
        std::vector<bool> spur(nb, false);
        if (c.shortShootFraction > 0 && !kid)
          for (size_t b = 0; b < nb; b++) spur[b] = spurRNG.next() < c.shortShootFraction;
        instSpan = lifeL;
        pbNow = nowL;
        if (!pbNow && lifeL) nd.radius = pbR(br, nd, *lifeL);
        const auto nbd = static_cast<double>(nb);
        for (double k = 0; k < nbd * cl; k++) {
          const auto b = static_cast<size_t>(js::Floor(k / cl));
          const double m = JsMod(k, cl);
          if (spur[b] || !showL) continue;
          const double spread = nb == 1 ? divR : (js::PI * 2) / (nbd * cl);
          double a = nd.buds[b] + m * spread + leafSrc.nextSigned() * 0.2;
          if (isRibbed) {
            const double ribIdx = js::Round((a / (js::PI * 2)) * cfg.ribCount);
            a = (ribIdx / cfg.ribCount) * js::PI * 2;
          }
          Vec3 rad = vector3::RotAxis(nd.normal, nd.dir, a);
          const double off = nd.radius * (isRibbed ? 1 + cfg.ribDepth * 0.95 : 0.92);
          Vec3 baseP = vector3::AddS(nd.pos, rad, off);
          if (isCladode && !br.isAerial) {
            const double kk = nd.radius * cladodeK(nd.axisFraction / js::Max(1e-6, nodes.back()->axisFraction));
            const Vec3 bV = vector3::Cross(nd.dir, nd.normal);
            const double ca = js::Cos(a), sa = js::Sin(a);
            const std::array<double, 2> pa = padAxes(kk);
            baseP = vector3::Add(nd.pos, vector3::Add(vector3::Scale(nd.normal, ca * pa[0]), vector3::Scale(bV, sa * pa[1])));
            rad = vector3::Norm(vector3::Add(vector3::Scale(nd.normal, ca / pa[0]), vector3::Scale(bV, sa / pa[1])));
          }
          Vec3 outD = isRibbed || isCladode ? rad : vector3::Norm(vector3::Add(vector3::Scale(rad, 0.78), vector3::Scale(nd.dir, 0.55)));
          if (effProst > 0.2) outD = vector3::Norm(vector3::Lerp(outD, vector3::Norm({rad[0] * 0.45, 1, rad[2] * 0.45}), effProst * 0.85));
          if (c.leafDroopDeg > 0 && gravityScale > 0 && !isRibbed) {
            const Vec3 ax = vector3::Cross(outD, {0, -1, 0});
            const double sn = vector3::Len(ax);
            if (sn > 1e-4)
              outD = vector3::Norm(vector3::RotAxis(outD, vector3::Scale(ax, 1 / sn),
                                                    js::Min(Deg2rad(c.leafDroopDeg) * js::Min(1, gravityScale), js::Acos(Clamp(-outD[1], -1, 1)))));
          }
          if (c.leafAngleJitterDeg > 0) {
            const Vec3 ax = vector3::Cross(outD, {0, 1, 0});
            const double sn = vector3::Len(ax);
            if (sn > 1e-4) outD = vector3::Norm(vector3::RotAxis(outD, vector3::Scale(ax, 1 / sn), Deg2rad(c.leafAngleJitterDeg) * leafSrc.nextSigned()));
          }
          Vec3 side = vector3::Norm(vector3::Cross(effProst > 0.2 ? Vec3{0, 1, 0} : nd.dir, rad));
          const double lSz0 = leafSz;
          if (nd.supN && nd.supR < lSz0) {
            const double into = vector3::Dot(outD, *nd.supN);
            if (into < 0.3) {
              outD = vector3::Norm(vector3::AddS(outD, *nd.supN, 0.3 - into));
              side = vector3::Norm(vector3::Perp(side, outD));
            }
          }
          if (nd.supN && !isRibbed && !isCladode && !(nd.supR < lSz0)) {
            const Vec3 sn = *nd.supN, tg = vector3::Perp(rad, sn);
            const double tl = vector3::Len(tg);
            Vec3 along = vector3::Norm(vector3::Add(tl > 1e-3 ? vector3::Scale(tg, 0.8 / tl) : vector3::Scale(nd.dir, 0.8), vector3::Scale(nd.dir, 0.4)));
            const Vec3 dn = vector3::Perp({0, -1, 0}, sn);
            const double dl = vector3::Len(dn);
            if (c.leafDroopDeg > 0 && gravityScale > 0 && dl > 1e-3)
              along = vector3::Norm(vector3::Lerp(along, vector3::Scale(dn, 1 / dl), Clamp(c.leafDroopDeg / 180 * js::Min(1, gravityScale), 0, 1)));
            outD = vector3::Norm(vector3::AddS(along, sn, 0.3));
            side = vector3::Norm(vector3::Cross(sn, outD));
            baseP = vector3::AddS(nd.pos, sn, nd.radius * 0.92);
          }
          const double lSz = leafSz * leafSrc.range(0.78, 1.18) * apicalMul(nd);
          if (inParent(br, baseP, pbNow ? std::nullopt : lifeL)) continue;
          axisNd = AxisNd{&br, &nd};
          placeLeaf(c, baseP, outD, side, lSz, nd.wind, br.order + 0.5);
          axisNd.reset();
        }
        tagInst('L', {br.seed, double(ii)}, true);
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
          emitTendril(br, c, nd, nd.buds[0] + js::PI, leafSz, lifeL, nowL, InstTag{'T', 2, false, {br.seed, double(ii), 0}});
      }
    }
  }
}

} // namespace verdant
