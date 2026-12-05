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
inline uint32_t Nz(uint32_t hash) { return hash ? hash : 1; }
} // namespace

void Grower::foliarOrgans() {
  pass("foliage", 0.77);
  leafSrc = DrawSource::live(leafRandom);
  playbackOn = !clusterRecord;
  axisOrgans = playbackOn;
  useLeafSettings(&orderSettings(0));
  if (meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock)
    basalRosette();
  else if (meristem == MeristemLayout::ApicalRosette && !branches.empty())
    apicalRosette();
  else
    axisFoliage();
  // axis organs on a plant whose light field is too fine to keep: each its own light at
  // the field's 17 times, linearly between
  std::vector<OrganSet*> keyedSets;
  for (auto& organSet : bladeOrgans)
    if (organSet->axis && !organSet->light && !organSet->organs.empty()) keyedSets.push_back(organSet.get());
  if (!keyedSets.empty() && hasFoliageAt && age > 0.08 + 1e-9) {
    std::vector<double> keyTimes;
    for (int k = 0; k <= 16; k++) keyTimes.push_back(0.08 + (age - 0.08) * k / 16);
    for (OrganSet* organSet : keyedSets) {
      organSet->hasLightK = true;
      organSet->lightK = keyTimes;
      for (Organ& organ : organSet->organs) {
        organ.hasLightKeys = true;
        organ.lightKeys.clear();
      }
    }
    for (int k = 0; k <= 16; k++) {
      std::optional<FoliageLight> own;
      if (k != 16) own = foliageAt(keyTimes[static_cast<size_t>(k)] * yearsToMaturity);
      const FoliageLight& keyField = own ? *own : foliage;
      for (OrganSet* organSet : keyedSets)
        for (Organ& organ : organSet->organs) organ.lightKeys.push_back(lightIn(keyField, organSet->kind == OrganKind::Tendril ? organ.position : organ.base[0]));
    }
  }
  record(foliageRecorder, nullptr);
  setCar(-1);
}

namespace {
std::unique_ptr<OrganSet> LeafSetOf(const Grower& grower, OrganKind kind, bool stipe) {
  auto organSet = std::make_unique<OrganSet>();
  organSet->kind = kind;
  organSet->years = grower.yearsToMaturity;
  organSet->age = grower.age;
  organSet->blade = *grower.leafSettings;
  organSet->derived.peakPow = grower.peakPow;
  organSet->derived.vFoldAngle = grower.vFoldAngle;
  organSet->derived.variegationColor = grower.variegationColor;
  organSet->derived.abaxialColor = grower.abaxialColor;
  if (stipe) organSet->derived.stipeColor = HexRgb(grower.leafSettings->stipeColor.view());
  organSet->scene.gravityScale = grower.gravityScale;
  organSet->scene.gravityDirection = grower.gravityDirection;
  organSet->scene.upAxis = grower.upAxis;
  organSet->scene.waterY = grower.waterY;
  organSet->scene.floor = Grower::LEAF_FLOOR;
  return organSet;
}
} // namespace

// basal rosettes and tussocks (with head leaves)
void Grower::basalRosette() {
  const bool tussock = meristem == MeristemLayout::CaespitoseTussock;
  const double count = js::Round((tussock ? 44 : 26) * config.leafDensity);
  const double divR = Deg2rad(config.divAngle);
  const double heading = Clamp(config.rosetteHeading, 0, 1);
  const double headF = !tussock ? Clamp(config.headLeaves, 0, 0.9) : 0;
  const double headR = effectiveLeafSize * 0.27;
  const Vec3 blanchC = LinRgb(0.88, 0.92, 0.66);
  const double rosetteWindPh = (Hash32(config.seed, 0x77696e64) / 4294967296.0) * js::PI * 2;
  const bool organsOn = !clusterRecord;
  enum Mode { None,
              Mesh,
              Sets };
  const Mode organMode = organsOn && leafSettings->leafComplexity == LeafComplexity::Simple ? (config.organsAsMesh ? Mesh : Sets) : None;
  const bool organGpu = BladeIsFlat(*leafSettings) && !(waterY > 0.02);
  const Mode frondMode = organsOn && leafSettings->leafComplexity == LeafComplexity::Pinnate && BladeIsOpen(*leafSettings) && !(leafSettings->midribRadius > 0)
                             ? (config.organsAsMesh ? Mesh : Sets)
                             : None;
  const Mode headMode = organsOn ? (config.organsAsMesh ? Mesh : Sets) : None;
  auto headRAt = [&](double atAge) { return config.leafSize * Mix(0.38, 1.0, atAge) * 0.27; };
  OrganSet* headSet = nullptr;
  const double coilK = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
  std::map<std::vector<int>, OrganSet*> organSetsBy;
  for (double k = 0; k < count; k++) {
    const double frac = k / js::Max(1, count - 1);
    const double azimuth = k * divR + leafSrc.nextSigned() * 0.12;
    const Vec3 rad = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
    if (frac < headF) {
      const double headFraction = frac / headF;
      const Vec3 headBase = vector3::AddS(vector3::Scale(rad, config.crownRadius * 0.2), upAxis, 0.01);
      const Color col = color3::Lerp(baseLeafColor, blanchC, Clamp(config.headBlanch, 0, 1) * (1 - 0.6 * headFraction));
      const Vec3 headWind = {0, 0, rosetteWindPh + 0 * leafSrc.next()};
      const double hao = Clamp(lightAt(headBase), 0.3, 1) * Mix(0.75, 1, headFraction);
      auto head = [&](double headRadius) {
        emitHeadLeaf(headBase, rad, headFraction, headRadius, js::Max(0.3, config.headElongation), Deg2rad(config.headWrapDeg), config.headPeel, col, headWind, hao);
      };
      if (headMode == Sets) {
        if (js::Abs(headRAt(age) - headR) > 1e-12) Trap(); // head leaf size not linear in age
        MeshBuffer* keepBuf = leaves;
        MeshBuffer youngMesh, matureMesh;
        leaves = &youngMesh;
        head(headRAt(0));
        leaves = &matureMesh;
        head(headRAt(1));
        leaves = keepBuf;
        if (!headSet) {
          auto organSet = std::make_unique<OrganSet>();
          organSet->kind = OrganKind::Linear;
          organSet->years = yearsToMaturity;
          organSet->age = age;
          headSet = organSet.get();
          bladeOrgans.push_back(std::move(organSet));
        }
        MeshBuffer& headMesh = headSet->mesh;
        const uint32_t firstVertex = headMesh.count;
        for (uint32_t vertex = 0; vertex < matureMesh.count; vertex++) {
          const Vec3 position = {matureMesh.positions[vertex * 3], matureMesh.positions[vertex * 3 + 1], matureMesh.positions[vertex * 3 + 2]};
          headMesh.addVertex(position, {matureMesh.normals[vertex * 3], matureMesh.normals[vertex * 3 + 1], matureMesh.normals[vertex * 3 + 2]}, matureMesh.uv[vertex * 2], matureMesh.uv[vertex * 2 + 1], ColAt(matureMesh, vertex),
                             {matureMesh.wind[vertex * 3], matureMesh.wind[vertex * 3 + 1], matureMesh.wind[vertex * 3 + 2]}, matureMesh.order[vertex], matureMesh.occlusion[vertex]);
          for (int j = 0; j < 3; j++) headSet->rate.push_back(matureMesh.positions[vertex * 3 + j] - youngMesh.positions[vertex * 3 + j]);
        }
        for (const uint32_t i : matureMesh.indices) headMesh.indices.push_back(firstVertex + i);
        organTris += static_cast<double>(matureMesh.indices.size()) / 3;
      } else
        head(headR);
      continue;
    }
    const Vec3 side = vector3::Norm(vector3::Cross(upAxis, rad));
    auto baseAt = [&](double atAge) {
      const double leafSize = config.leafSize * Mix(0.38, 1.0, atAge), headRadius = leafSize * 0.27;
      const double rOff = config.crownRadius * js::Sqrt(frac) * (heading > 0.3 ? 0.35 : 1.0) + (headF > 0 ? headRadius * 0.55 : 0);
      return vector3::AddS(vector3::Scale(rad, rOff), upAxis, 0.01 + (1 - frac) * heading * leafSize * 0.12);
    };
    const Vec3 baseP = baseAt(age);
    double pitch = NAN, archUse = NAN, szF = NAN, tint = 1.0;
    if (heading > 0.05) {
      const bool isWrapper = frac > 0.78;
      pitch = isWrapper ? Mix(0.85, 1.25, (frac - 0.78) / 0.22) : Mix(0.45, 1.08, frac / 0.78);
      archUse = isWrapper ? Mix(-0.4, config.bladeArch + 0.4, (frac - 0.78) / 0.22)
                          : Mix(-2.25, -1.35, frac / 0.78) * heading + config.bladeArch * (1 - heading);
      szF = Mix(0.58, 1.08, js::Pow(frac, 0.55));
      tint = Mix(1.22, 0.88, frac);
    } else if (headF > 0) {
      const double outerFraction = (frac - headF) / (1 - headF);
      pitch = Mix(!IsNull(config.rosetteInnerDeg) ? Deg2rad(config.rosetteInnerDeg) : 1.18,
                  !IsNull(config.rosetteOuterDeg) ? Deg2rad(config.rosetteOuterDeg) : 1.5, outerFraction);
      archUse = config.bladeArch * Mix(0.6, 1.2, outerFraction);
      szF = Mix(0.75, 1.05, outerFraction);
    } else {
      const double pIn = !IsNull(config.rosetteInnerDeg) ? Deg2rad(config.rosetteInnerDeg) : (tussock ? 0.12 : 0.32);
      const double pOut = !IsNull(config.rosetteOuterDeg) ? Deg2rad(config.rosetteOuterDeg) : (tussock ? 0.78 : 1.28);
      pitch = Mix(pIn, pOut, frac);
      archUse = config.bladeArch * Mix(0.6, 1.15, frac);
      szF = Mix(0.55, 1.1, js::Sin(frac * js::PI * 0.75 + 0.3));
    }
    const double youngFraction = Clamp(config.rosetteYoungFraction, 0, 0.9), deadFraction = Clamp(config.rosetteDeadFraction, 0, 0.9);
    const double leafAge = youngFraction > 0 && frac < youngFraction ? frac / youngFraction : 1;
    const bool isDead = deadFraction > 0 && frac > 1 - deadFraction;
    auto szAt = [&](double atAge) {
      double leafSize = config.leafSize * Mix(0.38, 1.0, atAge) * szF;
      if (leafAge < 1) leafSize *= Mix(0.25, 1, leafAge);
      return leafSize;
    };
    const double size = szAt(age);
    if (leafAge < 1) {
      pitch *= Mix(0.35, 1, leafAge);
      tint *= 1.1;
    }
    if (isDead) {
      pitch = js::Min(1.5, pitch * 1.18);
      archUse *= 1.6;
    }
    const Vec3 dir = vector3::Norm(vector3::Add(vector3::Scale(rad, js::Sin(pitch)), vector3::Scale(upAxis, js::Cos(pitch))));
    const Color keepCol = baseLeafColor;
    if (isDead) baseLeafColor = color3::Lerp(baseLeafColor, HexRgb(config.senescentColor.view()), 0.85);
    leafAgeNow = leafAge;
    const Vec3 wind = {0, 0.05, rosetteWindPh + leafSrc.nextSigned() * 0.35};
    auto linErr = [&](const Vec3& startBase, const Vec3& endBase, double startSize, double endSize) {
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::Max(err, js::Abs(startBase[i] + (endBase[i] - startBase[i]) * age - baseP[i]));
      return js::Max(err, js::Abs(startSize + (endSize - startSize) * age - size));
    };
    if (frondMode != None) {
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      MeshBuffer* keepBuf = leaves;
      bladeContext.coilRows = (1 - 0.08) * coilK;
      MeshBuffer tmp;
      if (frondMode == Sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, size, wind, 1, archUse, tint);
      if (frondMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
      leaves = keepBuf;
      leafSrc = real;
      bladeContext.coilRows = 0;
      const Vec3 startBase = baseAt(0), endBase = baseAt(1);
      const double startSize = szAt(0), endSize = szAt(1);
      Organ organ;
      organ.base = {startBase, vector3::Sub(endBase, startBase)};
      organ.length = {startSize, endSize - startSize};
      organ.direction = dir;
      organ.side = side;
      organ.arch = archUse;
      organ.tint = tint;
      organ.wind = wind;
      organ.leafAge = leafAge;
      organ.color = baseLeafColor;
      organ.light = lightAt(baseP);
      organ.hasDraws = true;
      organ.draws.assign(log.begin() + 1, log.end());
      organ.timeline = leafLife(log[0]);
      if (linErr(startBase, endBase, startSize, endSize) > 1e-9) Trap(); // parametric organ not linear in age
      std::unique_ptr<OrganSet> osNew = LeafSetOf(*this, OrganKind::Frond, true);
      osNew->coilK = coilK;
      osNew->coilRows = (1 - 0.08) * coilK;
      std::vector<std::array<int, 6>> layout;
      std::array<int, 4> pin{};
      auto onPinna = [&](int pinnaPair, int pinnaSide, int subPinna, int subSide) { pin = {pinnaPair, pinnaSide, subPinna, subSide}; };
      auto onBlade = [&](double, int segs, int cols) { layout.push_back({pin[0], pin[1], pin[2], pin[3], segs, cols}); };
      OrganHooks organHooks;
      organHooks.onPinna = onPinna;
      organHooks.onBlade = onBlade;
      MeshBuffer scratch;
      EvalOrgan(*osNew, organ, 1, scratch, &organHooks);
      std::vector<int> key = {1};
      for (const auto& row : layout) key.insert(key.end(), row.begin(), row.end());
      OrganSet*& organSet = organSetsBy[key];
      if (!organSet) {
        osNew->layout = layout;
        organSet = osNew.get();
        bladeOrgans.push_back(std::move(osNew));
      }
      organSet->organs.push_back(std::move(organ));
    } else if (organMode != None) {
      struct Cap {
        double phase;
        int rows, columns;
      };
      std::optional<Cap> cap;
      std::vector<double> log;
      const DrawSource real = leafSrc;
      leafSrc.log = &log;
      bladeContext.coilRows = (1 - 0.08) * coilK;
      auto onBlade = [&](double phase, int segs, int cols) { cap = Cap{phase, segs, cols}; };
      bladeContext.onBlade = onBlade;
      MeshBuffer* keepBuf = leaves;
      MeshBuffer tmp;
      if (organMode == Sets) leaves = &tmp;
      emitFoliarOrgan(baseP, dir, side, size, wind, 1, archUse, tint);
      if (organMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
      leaves = keepBuf;
      leafSrc = real;
      bladeContext.onBlade = {};
      bladeContext.coilRows = 0;
      if (!cap) cap = Cap{0, 0, 0};
      const Vec3 startBase = baseAt(0), endBase = baseAt(1);
      const double startSize = szAt(0), endSize = szAt(1);
      Organ organ;
      organ.base = {startBase, vector3::Sub(endBase, startBase)};
      organ.length = {startSize, endSize - startSize};
      organ.direction = dir;
      organ.side = side;
      organ.aspect = leafSettings->laminaAspect;
      organ.arch = archUse;
      organ.camber = leafSettings->laminaCamber;
      organ.ruffle = leafSettings->marginRuffle;
      organ.petioleRatio = leafSettings->petioleRatio;
      organ.wind = wind;
      organ.order = 1;
      organ.tint = tint;
      organ.color = baseLeafColor;
      organ.light = lightAt(baseP);
      organ.phase = cap->phase;
      organ.timeline = leafLife(log[0]);
      if (!organGpu) {
        organ.hasDraws = true;
        organ.draws.assign(log.begin() + 1, log.end());
      }
      if (linErr(startBase, endBase, startSize, endSize) > 1e-9) Trap();
      const std::vector<int> key = organGpu ? std::vector<int>{0, cap->rows, cap->columns} : std::vector<int>{2};
      OrganSet*& organSet = organSetsBy[key];
      if (!organSet) {
        std::unique_ptr<OrganSet> newSet = LeafSetOf(*this, OrganKind::Blade, false);
        newSet->gpu = organGpu;
        newSet->rows = organGpu ? cap->rows : 0;
        newSet->columns = organGpu ? cap->columns : 0;
        newSet->coilK = coilK;
        newSet->coilRows = (1 - 0.08) * coilK;
        organSet = newSet.get();
        bladeOrgans.push_back(std::move(newSet));
      }
      organSet->organs.push_back(std::move(organ));
    } else
      emitFoliarOrgan(baseP, dir, side, size, wind, 1, archUse, tint);
    leafAgeNow = 1;
    baseLeafColor = keepCol;
  }
}

// apical rosettes: each stem's crown (the plant's, its suckers')
void Grower::apicalRosette() {
  std::vector<Branch*> crownStems;
  for (Branch* branch : branches)
    if (branch == branches[0] || (branch->sucker && !branch->parentBranch)) crownStems.push_back(branch);
  LightKeys* crownLightK = nullptr;
  auto crownLight = [&]() -> LightKeys* {
    if (crownLightK) return crownLightK;
    auto densityAt = [&](double atAge) {
      if (hasFoliageAt && atAge < age - 1e-12) return foliageAt(atAge * yearsToMaturity).leafAreaDensity;
      return foliage.leafAreaDensity;
    };
    std::vector<double> keyTimes = {0.08};
    for (Branch* crownStem : crownStems)
      for (Node* node : crownStem->hasNodesAll ? crownStem->nodesAll : crownStem->nodes) {
        const double formedAge = node->formedAt / yearsToMaturity;
        if (formedAge > 0.08 && formedAge < age - 1e-9) keyTimes.push_back(formedAge);
      }
    keyTimes.push_back(age);
    std::sort(keyTimes.begin(), keyTimes.end(), [](double a, double b) { return a < b; });
    keyTimes.erase(std::unique(keyTimes.begin(), keyTimes.end()), keyTimes.end());
    auto keys = std::make_unique<LightKeys>();
    for (size_t i = 0; i + 1 < keyTimes.size(); i++) {
      const int snapIndex = static_cast<int>(keys->snaps.size());
      keys->snaps.push_back(densityAt(keyTimes[i]));
      keys->snaps.push_back(densityAt(keyTimes[i + 1] - js::Min(1e-7, (keyTimes[i + 1] - keyTimes[i]) * 0.01)));
      keys->intervals.push_back({keyTimes[i], keyTimes[i + 1], snapIndex, snapIndex + 1});
    }
    keys->fieldExtent = foliage.fieldExtent;
    keys->cellsPerSide = foliage.cellsPerSide;
    keys->extinction = lightExtinction;
    keys->sunDirection = lightDirection;
    keys->sky = skyDirections;
    keys->skyFraction = skyFraction;
    keys->end = age;
    keys->last = static_cast<int>(keys->snaps.size());
    keys->snaps.push_back(foliage.leafAreaDensity);
    crownLightK = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return crownLightK;
  };
  for (Branch* trunkP : crownStems) {
    Branch& trunk = *trunkP;
    const std::optional<Sucker>& sucker = trunk.sucker;
    const double ownAge = sucker ? Clamp(age - sucker->emergence, 0, 1) : age, mulS = Mix(0.38, 1.0, ownAge);
    const double effLeafSz = config.leafSize * mulS;
    const Node& tip = *trunk.nodes.back();
    const double count = js::Max(3, js::Round(14 * config.leafDensity * (sucker ? Mix(0.55, 1, sucker->sizeFraction) : 1)));
    const DrawSource realSrc = leafSrc;
    PRNG skRng(Nz(Hash32(trunk.seed, 0x63726f)));
    if (sucker) leafSrc = DrawSource::live(skRng);
    const double divR = Deg2rad(config.divAngle);
    const double droopMax = !IsNull(config.crownDroopDeg) ? Deg2rad(Clamp(config.crownDroopDeg, 20, 170)) : 1.32;
    const double deadFraction = Clamp(config.rosetteDeadFraction, 0, 0.9);
    const bool crownOn = !clusterRecord && (leafSettings->leafComplexity == LeafComplexity::Simple ||
                                            (leafSettings->leafComplexity == LeafComplexity::Pinnate && BladeIsOpen(*leafSettings)));
    enum Mode { None,
                Mesh,
                Sets };
    const Mode crownMode = crownOn ? (config.organsAsMesh ? Mesh : Sets) : None;
    const std::vector<Node*>& crownNodes = trunk.hasNodesAll ? trunk.nodesAll : trunk.nodes;
    std::optional<CrownAnchor> anchor;
    if (crownMode != None) {
      CrownAnchor crownAnchor;
      for (const Node* node : crownNodes) {
        crownAnchor.times.push_back(node->formedAt / yearsToMaturity);
        crownAnchor.position.push_back(node->position);
        crownAnchor.direction.push_back(node->direction);
        crownAnchor.normal.push_back(node->normal);
        crownAnchor.wind.push_back(node->wind);
        crownAnchor.radius.push_back(node->radius);
        crownAnchor.occlusion.push_back(node->occlusion);
      }
      crownAnchor.tipRadius = tip.radius;
      crownAnchor.upTo = age;
      const TipFrame tipFrame = CrownTip(crownAnchor, age);
      double err = 0;
      for (int i = 0; i < 3; i++) err = js::Max(err, js::Abs(tipFrame.position[i] - tip.position[i]));
      err = js::Max(err, js::Max(vector3::Len(vector3::Sub(tipFrame.direction, tip.direction)), vector3::Len(vector3::Sub(tipFrame.normal, tip.normal))));
      if (err > 1e-12) Trap(); // crown anchor is not the trunk tip
      anchor = std::move(crownAnchor);
    }
    std::map<int, OrganSet*> crownSetsBy;
    const double crownCoilK = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
    for (double k = 0; k < count; k++) {
      const double frac = k / js::Max(1, count - 1);
      const bool isDead = deadFraction > 0 && frac > 1 - deadFraction;
      const double azimuth = k * divR;
      const Vec3 rad = vector3::RotAxis(tip.normal, tip.direction, azimuth);
      const Vec3 side = vector3::Norm(vector3::Cross(tip.direction, rad));
      const bool furled = k < js::Round(js::OrElse(config.furledLeaves, 0)) && leafSettings->leafComplexity == LeafComplexity::Simple;
      const double collapse = isDead ? Clamp(js::OrElse(config.deadLeafCollapse, 0), 0, 1) : 0;
      double pitch = isDead ? Mix(droopMax, js::Max(droopMax, 2.75), (frac - (1 - deadFraction)) / deadFraction)
                            : Mix(0.28, droopMax, deadFraction > 0 ? frac / (1 - deadFraction) : frac);
      if (furled) pitch = 0.05 + 0.03 * k;
      if (collapse > 0) pitch = Mix(pitch, 2.85, collapse);
      const Vec3 dir = vector3::Norm(vector3::Add(vector3::Scale(tip.direction, js::Cos(pitch)), vector3::Scale(rad, js::Sin(pitch))));
      struct Sheath {
        double length, radiusScale;
        Color color;
      };
      std::optional<Sheath> sheath;
      if (config.leafSheathLength > 0) {
        const double sheathLength = effLeafSz * config.leafSheathLength * Mix(0.6, 1, frac), radiusScale = Mix(1.04, 1.18, frac);
        const Color col = color3::Scale(color3::Lerp(HexRgb(config.sheathColor.view()), baseLeafColor, 0.35), 0.86 + 0.26 * JsMod(k * 0.618034, 1));
        sheath = Sheath{sheathLength, radiusScale, col};
        if (crownMode == None) SheathMesh(*leaves, frames(trunk.nodes), sheathLength, radiusScale, azimuth, col);
      }
      const Color keepCol = baseLeafColor;
      if (isDead) baseLeafColor = color3::Lerp(baseLeafColor, HexRgb(config.senescentColor.view()), 0.85);
      const Vec3 cBase = vector3::AddS(tip.position, rad, tip.radius * 0.5);
      const double cSz = effLeafSz * Mix(0.72, 1.05, frac);
      const double cArch = furled ? 0 : config.bladeArch * Mix(0.65, 1.2, frac) * (isDead ? 0.3 * (1 - collapse) : 1);
      leafFurl = furled ? 1 : 0;
      leafWilt = collapse;
      if (crownMode != None) {
        std::vector<double> log;
        const DrawSource real = leafSrc;
        struct Cap {
          double phase;
          int rows, columns;
        };
        std::optional<Cap> cap;
        leafSrc.log = &log;
        bladeContext.coilRows = (1 - 0.08) * crownCoilK;
        std::vector<std::array<int, 6>> layout;
        std::optional<std::array<int, 4>> pin;
        auto onPinna = [&](int pinnaPair, int pinnaSide, int subPinna, int subSide) { pin = std::array<int, 4>{pinnaPair, pinnaSide, subPinna, subSide}; };
        auto onBlade = [&](double phase, int segs, int cols) {
          if (!cap) cap = Cap{phase, segs, cols};
          if (pin) layout.push_back({(*pin)[0], (*pin)[1], (*pin)[2], (*pin)[3], segs, cols});
        };
        bladeContext.onPinna = onPinna;
        bladeContext.onBlade = onBlade;
        MeshBuffer* keepBuf = leaves;
        MeshBuffer tmp;
        if (crownMode == Sets) leaves = &tmp;
        if (sheath) SheathMesh(*leaves, frames(trunk.nodes), sheath->length, sheath->radiusScale, azimuth, sheath->color);
        emitFoliarOrgan(cBase, dir, side, cSz, tip.wind, 1, cArch);
        if (crownMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
        leaves = keepBuf;
        leafSrc = real;
        bladeContext.onBlade = {};
        bladeContext.onPinna = {};
        bladeContext.coilRows = 0;
        const double sc0 = cSz / mulS, emergence = sucker ? sucker->emergence : 0;
        Organ organ;
        organ.crown = Organ::Crown{azimuth, pitch};
        organ.length = {sc0 * (0.38 - 0.62 * emergence), sc0 * 0.62};
        organ.arch = cArch;
        organ.tint = 1;
        organ.order = 1;
        organ.leafAge = 1;
        organ.color = baseLeafColor;
        organ.light = lightAt(cBase);
        organ.hasDraws = true;
        organ.draws.assign(log.begin() + 1, log.end());
        organ.timeline = leafLife(log[0]);
        organ.furl = leafFurl;
        organ.wilt = leafWilt;
        if (sheath)
          organ.sheath = OrganSheath{{sheath->length / mulS * (0.38 - 0.62 * emergence), sheath->length / mulS * 0.62}, sheath->radiusScale, sheath->color};
        if (sucker) organ.life = LinearInAge{sucker->emergence * yearsToMaturity, js::POSITIVE_INFINITY};
        const bool isFrond = leafSettings->leafComplexity == LeafComplexity::Pinnate;
        if (isFrond)
          organ.layout = layout;
        else {
          organ.aspect = leafSettings->laminaAspect;
          organ.camber = leafSettings->laminaCamber;
          organ.ruffle = leafSettings->marginRuffle;
          organ.petioleRatio = leafSettings->petioleRatio;
          organ.phase = cap ? cap->phase : 0;
        }
        OrganSet*& organSet = crownSetsBy[isFrond ? 1 : 0];
        if (!organSet) {
          std::unique_ptr<OrganSet> newSet = LeafSetOf(*this, isFrond ? OrganKind::Frond : OrganKind::Blade, true);
          newSet->anchor = anchor;
          newSet->light = crownLight();
          newSet->coilK = crownCoilK;
          newSet->coilRows = (1 - 0.08) * crownCoilK;
          organSet = newSet.get();
          bladeOrgans.push_back(std::move(newSet));
        }
        organSet->organs.push_back(std::move(organ));
      } else
        emitFoliarOrgan(cBase, dir, side, cSz, tip.wind, 1, cArch);
      leafFurl = 0;
      leafWilt = 0;
      baseLeafColor = keepCol;
    }
    leafSrc = realSrc;
  }
}

// leaves on the axes
void Grower::axisFoliage() {
  const Vec3 barkCol = HexRgb(config.barkColor.view());
  const Vec3 greenStemCol = HexRgb(config.stemGreenColor.view());
  const bool isRibbed = config.crossSectionMode == CrossSectionMode::Ribbed;
  const bool isCladode = config.crossSectionMode == CrossSectionMode::CladodeFlat;
  const bool isPinnateNow = false;
  (void)isPinnateNow;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  auto inParent = [&](const Branch& branch, const Vec3& point, const std::optional<Span>& life) {
    if (!branch.parentBranch) return false;
    const Branch& parent = *branch.parentBranch;
    const Node& parentNode = *(branch.parentIndex < static_cast<int>(parent.nodes.size()) ? parent.nodes : parent.nodesAll)[static_cast<size_t>(branch.parentIndex)];
    const Vec3 rel = vector3::Sub(point, parentNode.position);
    const Vec3 radial = vector3::Sub(rel, vector3::Scale(parentNode.direction, vector3::Dot(rel, parentNode.direction)));
    const double parentRadius = life ? playbackRadius(parent, parentNode, *life) : parentNode.radius;
    return vector3::Len(radial) < parentRadius * (isRibbed ? 1 + config.ribDepth : 1.02) && js::Abs(vector3::Dot(rel, parentNode.direction)) < parentRadius * 3;
  };
  // needles
  PRNG needleRNG(js::ToUint32(js::ToInt32(config.seed) ^ 0x2545F491));
  std::map<const Params*, std::map<std::pair<int, double>, int>> needleTmplOf;
  auto needleTemplate = [&](const Params& settings, double segLen, int radiusBin, double mul) -> int {
    auto& key = needleTmplOf[&settings];
    auto found = key.find({radiusBin, mul});
    if (found != key.end()) return found->second;
    const double stemRadius = 0.0015 * js::Pow(2, radiusBin / 2.0) / segLen;
    const double nLen = settings.leafSize * mul / segLen, halfWidth = nLen * js::Max(0.02, settings.laminaAspect) * 0.5;
    const double sites = js::Max(1, js::Round(settings.needlesPerM * segLen / js::Max(1, js::Round(settings.fascicleSize))));
    const double fas = js::Max(1, js::Round(settings.fascicleSize));
    const double ang = Deg2rad(settings.needleAngleDeg);
    PRNG rng(js::ToUint32(static_cast<double>(0x2545F491 ^ js::Imul(radiusBin + 64, static_cast<int32_t>(0x9E3779B1u)))));
    const Color col0 = color3::Scale(baseLeafColor, 0.78), col1 = color3::Scale(baseLeafColor, 1.08);
    struct Needle {
      Vec3 base, tip, widthAxis, depthAxis;
    };
    std::vector<Needle> needles;
    for (double k = 0; k < sites; k++) {
      const double z = (k + 0.5) / sites, azimuth = k * 2.39996;
      for (double fascicleIndex = 0; fascicleIndex < fas; fascicleIndex++) {
        const double needleAzimuth = azimuth + (fas > 1 ? (fascicleIndex / fas) * js::PI * 2 : 0);
        const Vec3 rad = {js::Cos(needleAzimuth), js::Sin(needleAzimuth), 0};
        const double tilt = ang + (fas > 1 ? 0.12 * js::Sin(fascicleIndex * 2.1) : 0) + rng.nextSigned() * 0.12;
        const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale({0, 0, 1}, js::Cos(tilt)), vector3::Scale(rad, js::Sin(tilt))));
        const double len = nLen * (1 + rng.nextSigned() * 0.12);
        const Vec3 base = vector3::AddS({0, 0, z}, rad, stemRadius * 0.9), tipPoint = vector3::AddS(base, direction, len);
        needles.push_back({base, tipPoint, vector3::Norm(vector3::Cross(direction, rad)), vector3::Norm(vector3::Cross(direction, vector3::Norm(vector3::Cross(direction, rad))))});
      }
    }
    auto spikes = [&](int every) {
      MeshBuffer lodMesh;
      const double spikeWidth = halfWidth * every;
      for (size_t q = 0; q < needles.size(); q += static_cast<size_t>(every)) {
        const Needle& needle = needles[q];
        const Vec3 ring[4] = {vector3::AddS(needle.base, needle.widthAxis, spikeWidth), vector3::AddS(needle.base, needle.depthAxis, spikeWidth * 0.7), vector3::AddS(needle.base, needle.widthAxis, -spikeWidth),
                              vector3::AddS(needle.base, needle.depthAxis, -spikeWidth * 0.7)};
        for (int corner = 0; corner < 4; corner++) {
          const Vec3 edgeStart = ring[corner], edgeEnd = ring[(corner + 1) % 4];
          const Vec3 normal = vector3::Norm(vector3::Cross(vector3::Sub(edgeEnd, edgeStart), vector3::Sub(needle.tip, edgeStart)));
          const uint32_t firstVertex = lodMesh.addVertex(edgeStart, normal, 0, 0, col0, {0, 0, 0}, 0, 1);
          lodMesh.addVertex(edgeEnd, normal, 1, 0, col0, {0, 0, 0}, 0, 1);
          lodMesh.addVertex(needle.tip, normal, 0.5, 1, col1, {0, 0.15, 0}, 0, 1);
          lodMesh.tri(firstVertex, firstVertex + 1, firstVertex + 2);
        }
      }
      return lodMesh;
    };
    LeafSet leafSet;
    for (const int lodStep : NEEDLE_LOD_STEPS) leafSet.lods.push_back(spikes(lodStep));
    leafSet.needleW = 2 * halfWidth * segLen;
    leafSet.needlesPerInstance = static_cast<int>(sites * fas);
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(leafSet));
    key[{radiusBin, mul}] = id;
    return id;
  };
  auto pushNeedles = [&](const Params& settings, double seg, const Vec3& pos, const Vec3& direction, const Vec3& refN, double radius, const Vec3& wind,
                         double ord) {
    const int radiusBin = static_cast<int>(Clamp(js::Round(2 * js::Log2(js::Max(radius, 0.0015) / 0.0015)), 0, 16));
    const double mul = shownNow || !instanceSpan ? leafAgeScale : js::Round(Mix(0.38, 1, Clamp((*instanceSpan)[0] / yearsToMaturity, 0.08, 1)) * 20) / 20;
    LeafSet& set = leafSets[static_cast<size_t>(needleTemplate(settings, seg, radiusBin, mul))];
    const Vec3 frameX = vector3::Norm(vector3::RotAxis(vector3::Perp(refN, direction), direction, needleRNG.range(0, 6.28)));
    const Vec3 frameY = vector3::Cross(direction, frameX);
    const double occlusion = Clamp(instanceLight(pos), 0.22, 1.0);
    const double normalBias = leafSettings->normalBias * 0.5, tint = 1 + needleRNG.nextSigned() * 0.08;
    set.instances.insert(set.instances.end(), {pos[0], pos[1], pos[2], frameX[0] * seg, frameX[1] * seg, frameX[2] * seg, frameY[0] * seg, frameY[1] * seg, frameY[2] * seg,
                                               direction[0] * seg, direction[1] * seg, direction[2] * seg, 0, 0, 0, normalBias, tint, ord, occlusion, wind[0], wind[1], wind[2]});
    set.timeline.insert(set.timeline.end(), instanceTimeline.begin(), instanceTimeline.end());
    const Span life = instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY};
    set.life.insert(set.life.end(), life.begin(), life.end());
    set.car.push_back(carNow);
    set.instanceCount++;
    if (shownNow) leafCount += set.needlesPerInstance;
  };
  auto emitNeedles = [&](Branch& branch, const Params& settings, const std::vector<Node*>& nodes, bool shed) {
    const double seg = js::Max(0.005, settings.needleSegmentLength);
    std::vector<double> cum = {0};
    for (size_t i = 1; i < nodes.size(); i++) cum.push_back(cum[i - 1] + vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position)));
    const double total = cum.back(), startDistance = branch.length * settings.foliageStart, step = seg;
    const double segmentCount = js::Max(0, js::Floor((total - startDistance) / seg) + 1);
    size_t j = 1;
    for (double segment = 0; segment < segmentCount; segment++) {
      const double sAt = startDistance + segment * step;
      while (j < nodes.size() - 1 && cum[j] < sAt) j++;
      const Node& node = *nodes[j];
      const double juvenileFraction = 0.35 + 0.65 * (Hash32(branch.seed, segment, 0x6a756e) / 4294967296.0);
      const bool coarse = branch.internode >= shortestInternode * 1.5;
      bool now = !shed && leafState(branch, node, ageYears) >= 2;
      if (!shed && !now) {
        const double crownTime = node.crownT;
        now = coarse && ageYears < branch.bareFrom && node.formedAt <= ageYears && crownTime > ageYears && crownTime != js::POSITIVE_INFINITY && ageYears < node.formedAt + js::Min(crownTime - node.formedAt, juvenileYears) * juvenileFraction;
      }
      std::optional<Span> life;
      const double segmentFraction = Clamp((sAt - cum[j - 1]) / js::Max(1e-9, cum[j] - cum[j - 1]), 0, 1);
      if (playbackOn) {
        const Span tip = tipI(branch, *nodes[j - 1], node, segmentFraction);
        const Span young = bareCut(branch, coarse ? joinI(tip, beforeKids(branch, static_cast<int>(j), tip)) : tip);
        life = playbackLife(joinI(joinI(young, leafI(branch, node, false)), coarse ? juvenileInterval(branch, static_cast<int>(j), node, juvenileFraction) : NONE), now);
        if (!life) continue;
      } else if (!now)
        continue;
      needleRNG.setState(Nz(Hash32(branch.seed, segment, 0x6e6564)));
      tagInstances('N', {branch.seed, segment});
      const Node &prevNode = *nodes[j - 1], &nextNode = *nodes[j];
      const double t = segmentFraction;
      const Vec3 pos = vector3::Lerp(prevNode.position, nextNode.position, t), direction = vector3::Norm(vector3::Lerp(prevNode.direction, nextNode.direction, t));
      if (settings.dieback > 0.02 && branch.order >= effectiveMaxOrder - 1 && sAt / branch.length > (1 - settings.dieback * 0.85)) continue;
      const std::optional<Timeline> timeline = leafLife(needleRNG.next());
      instanceTimeline = timeline ? *timeline : ALWAYS;
      instanceSpan = life;
      shownNow = now;
      const double radius = now ? Mix(prevNode.radius, nextNode.radius, t) : Mix(playbackRadius(branch, prevNode, *life), playbackRadius(branch, nextNode, *life), t);
      pushNeedles(settings, seg, pos, direction, prevNode.normal, radius, prevNode.wind, branch.order + 0.5);
      instanceSpan.reset();
      shownNow = true;
    }
  };
  // a leaf on an axis: an instance where its template fits, else a mesh or an organ
  struct AxisNode {
    Branch* branch;
    Node* node;
  };
  std::optional<AxisNode> axisNd;
  std::map<const Params*, std::map<std::vector<int>, OrganSet*>> axisSetsBy;
  auto nodeRAt = [&](const Branch& branch, const Node& node, double atAge) {
    double radius = woodR(branch, node, atAge * yearsToMaturity);
    if (branch.order != 0 && branch.parentBranch) {
      const Node& parentNode = *nodesOf(*branch.parentBranch)[static_cast<size_t>(branch.parentIndex)];
      radius = js::Min(radius, woodR(*branch.parentBranch, parentNode, atAge * yearsToMaturity) * orderSettings(settingsOrder(branch)).junctionCap);
    }
    return radius;
  };
  bool axisLightDone = false;
  LightKeys* axisLightK = nullptr;
  auto axisLight = [&]() -> LightKeys* {
    if (axisLightDone) return axisLightK;
    axisLightDone = true;
    if (!hasFoliageAt || foliage.cellsPerSide > 32 || age <= 0.08 + 1e-9) return axisLightK = nullptr;
    auto keys = std::make_unique<LightKeys>();
    std::vector<double> keyTimes;
    for (int k = 0; k <= 16; k++) keyTimes.push_back(0.08 + (age - 0.08) * k / 16);
    for (int k = 0; k <= 16; k++) keys->snaps.push_back(k == 16 ? foliage.leafAreaDensity : foliageAt(keyTimes[static_cast<size_t>(k)] * yearsToMaturity).leafAreaDensity);
    for (int i = 0; i < 16; i++) keys->intervals.push_back({keyTimes[static_cast<size_t>(i)], keyTimes[static_cast<size_t>(i) + 1], i, i + 1});
    keys->fieldExtent = foliage.fieldExtent;
    keys->cellsPerSide = foliage.cellsPerSide;
    keys->extinction = lightExtinction;
    keys->sunDirection = lightDirection;
    keys->sky = skyDirections;
    keys->skyFraction = skyFraction;
    keys->end = age;
    keys->last = 16;
    axisLightK = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return axisLightK;
  };
  auto keyRk = [&](Organ& organ, const Branch& branch, const Node& node, const LightKeys& lightKeys) {
    organ.hasRadiusKeys = true;
    for (const auto& interval : lightKeys.intervals) organ.radiusKeys.push_back(nodeRAt(branch, node, interval.startAge));
    organ.radiusKeys.push_back(nodeRAt(branch, node, lightKeys.end));
  };
  auto axisLeafOrgan = [&](const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind, double ord) {
    const Span life = instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY};
    const bool now = shownNow;
    std::vector<double> log;
    const DrawSource real = leafSrc;
    PRNG fork = *real.random;
    leafSrc = DrawSource::live(now ? *real.random : fork);
    leafSrc.log = &log;
    struct Cap {
      double phase;
      int rows, columns;
    };
    std::optional<Cap> cap;
    auto onBlade = [&](double phase, int segs, int cols) {
      if (!cap) cap = Cap{phase, segs, cols};
    };
    bladeContext.onBlade = onBlade;
    bladeContext.coilRows = (1 - 0.08) * 0.4;
    MeshBuffer* keepBuf = leaves;
    MeshBuffer tmp;
    if (!(now && config.organsAsMesh)) leaves = &tmp;
    const double keepCount = leafCount;
    emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    if (now && !config.organsAsMesh) organTris += static_cast<double>(leaves->indices.size()) / 3;
    leaves = keepBuf;
    leafSrc = real;
    bladeContext.onBlade = {};
    bladeContext.coilRows = 0;
    if (!now) leafCount = keepCount;
    if (!cap) return;
    const double fullSize = lSz / leafAgeScale;
    Organ organ;
    organ.key = OrganKey{instanceTag, nextPlaceIndex++};
    organ.base = {baseP, Vec3{0, 0, 0}};
    organ.length = {fullSize * 0.38, fullSize * 0.62};
    organ.direction = outD;
    organ.side = side;
    organ.aspect = leafSettings->laminaAspect;
    organ.arch = leafSettings->bladeArch;
    organ.camber = leafSettings->laminaCamber;
    organ.ruffle = leafSettings->marginRuffle;
    organ.petioleRatio = leafSettings->petioleRatio;
    organ.wind = wind;
    organ.order = ord;
    organ.tint = 1;
    organ.color = baseLeafColor;
    organ.light = now ? lightAt(baseP) : instanceLight(baseP);
    organ.phase = cap->phase;
    organ.timeline = leafLife(log[0]);
    organ.life = LinearInAge{life[0], life[1]};
    LightKeys* lightKeys = axisLight();
    if (axisNd && lightKeys && axisNd->node->radius > 1e-6) {
      const Branch& branch = *axisNd->branch;
      const Node& node = *axisNd->node;
      organ.radialOffset = vector3::Scale(vector3::Sub(baseP, node.position), 1 / node.radius);
      organ.base = {node.position, Vec3{0, 0, 0}};
      keyRk(organ, branch, node, *lightKeys);
    }
    const bool gpu = BladeIsFlat(*leafSettings) && !(waterY > 0.02);
    if (!gpu) {
      organ.hasDraws = true;
      organ.draws.assign(log.begin() + 1, log.end());
    }
    const std::vector<int> setKey = gpu ? std::vector<int>{cap->rows, cap->columns} : std::vector<int>{-1};
    OrganSet*& organSet = axisSetsBy[leafSettings][setKey];
    if (!organSet) {
      std::unique_ptr<OrganSet> newSet = LeafSetOf(*this, OrganKind::Blade, false);
      newSet->gpu = gpu;
      newSet->axis = true;
      newSet->rows = gpu ? cap->rows : 0;
      newSet->columns = gpu ? cap->columns : 0;
      newSet->light = axisLight();
      newSet->coilK = 0.4;
      newSet->coilRows = (1 - 0.08) * 0.4;
      organSet = newSet.get();
      bladeOrgans.push_back(std::move(newSet));
    }
    if (carNow >= 0) organ.car = carNow;
    organSet->organs.push_back(std::move(organ));
  };
  auto canInstanceLeaf = [](const Params& settings) {
    const bool kind = settings.leafComplexity == LeafComplexity::Simple ? settings.petioleInsertion <= 0.32
                                                                        : settings.leafComplexity == LeafComplexity::Pinnate ||
                                                                              settings.leafComplexity == LeafComplexity::Palmate ||
                                                                              settings.leafComplexity == LeafComplexity::SpineCluster;
    return kind && js::OrElse(settings.laminaClosure, 0) <= 0.12 && !(js::OrElse(settings.laminaThickness, 0) > 0.002);
  };
  auto placeLeaf = [&](const Params& settings, const Vec3& baseP, const Vec3& outD, const Vec3& side, double lSz, const Vec3& wind,
                       double ord) {
    const double shownSize = shownNow || !instanceSpan
                                 ? lSz
                                 : lSz * Mix(0.38, 1, Clamp(((*instanceSpan)[0] + (*instanceSpan)[1]) / 2 / yearsToMaturity, 0.08, 1)) / leafAgeScale;
    const bool clear = heightOf(baseP) > shownSize * 1.1 + LEAF_FLOOR && !(waterY > 0.02 && baseP[1] < waterY + shownSize * 1.1);
    if (canInstanceLeaf(settings) && clear) {
      const std::optional<Timeline> timeline = leafLife(leafSrc.next());
      instanceTimeline = timeline ? *timeline : ALWAYS;
      const double phase = leafSrc.range(0, js::PI * 2);
      std::optional<double> coil;
      if (!shownNow && instanceSpan) {
        const double k = js::Round((1 - Clamp((*instanceSpan)[0] / yearsToMaturity, 0.08, 1)) * (settings.leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4) * 10) / 10;
        if (js::Abs(k - vernationCoil) > 0.05) coil = k;
      }
      const std::vector<int> ids = leafTemplates(&settings, coil);
      const auto nIds = static_cast<double>(ids.size());
      const auto variant = static_cast<size_t>(js::Min(nIds - 1, js::Floor((phase / (js::PI * 2)) * nIds)));
      addLeafInstance(leafSets[static_cast<size_t>(ids[variant])], baseP, outD, side, lSz, wind, ord);
      if (shownNow) leafCount++;
    } else if (axisOrgans && settings.leafComplexity == LeafComplexity::Simple) {
      axisLeafOrgan(baseP, outD, side, lSz, wind, ord);
    } else if (shownNow) {
      emitFoliarOrgan(baseP, outD, side, lSz, wind, ord);
    }
  };
  // spurs
  PRNG spurRNG(js::ToUint32(js::ToInt32(config.seed) ^ 0x3C6EF372));
  auto emitShortShoot = [&](Branch& branch, const Params& settings, const Node& node, double budAz, double leafSz) {
    const Vec3 rad = vector3::RotAxis(node.normal, node.direction, budAz);
    const double shootAngle = Deg2rad(settings.shortShootAngleDeg) + spurRNG.nextSigned() * 0.15;
    const Vec3 shootDirection = vector3::Norm(vector3::Add(vector3::Scale(rad, js::Sin(shootAngle)), vector3::Scale(node.direction, js::Cos(shootAngle))));
    const double len = leafSz * settings.shortShootLengthFrac * spurRNG.range(0.7, 1.3);
    const Vec3 shootBase = vector3::AddS(node.position, rad, node.radius * 0.85), shootTip = vector3::AddS(shootBase, shootDirection, len);
    const double radius = js::Max(0.0012, js::Min(node.radius * 0.45, len * 0.12));
    MeshBuffer gone;
    PolyTube(shownNow ? wood : gone, {shootBase, vector3::Lerp(shootBase, shootTip, 0.5), shootTip}, radius, radius * 0.8, barkCol, node.wind, branch.order + 1, node.occlusion, false);
    const double shootLeafCount = js::Max(1, js::Round(settings.shortShootLeaves));
    const double leafAngle = Deg2rad(settings.shortShootLeafAngleDeg);
    const Vec3 ref = InitNormal(shootDirection);
    const double az0 = spurRNG.range(0, 6.28);
    const DrawSource keep = leafSrc;
    leafSrc = DrawSource::live(spurRNG);
    for (double leafIndex = 0; leafIndex < shootLeafCount; leafIndex++) {
      const Vec3 leafRadial = vector3::RotAxis(ref, shootDirection, az0 + leafIndex * 2.39996 + spurRNG.nextSigned() * 0.25);
      const double t = shootLeafCount > 1 ? leafIndex / (shootLeafCount - 1) : 1;
      const Vec3 baseP = vector3::AddS(vector3::AddS(shootBase, shootDirection, len * (0.2 + 0.8 * t)), leafRadial, radius);
      const double outAngle = Clamp(leafAngle * Mix(1.35, 0.55, t), 0.1, 2.6);
      const Vec3 outD = vector3::Norm(vector3::Add(vector3::Scale(shootDirection, js::Cos(outAngle)), vector3::Scale(leafRadial, js::Sin(outAngle))));
      const Vec3 side = vector3::Norm(vector3::Cross(shootDirection, leafRadial));
      const double lSz = leafSz * spurRNG.range(0.78, 1.18);
      placeLeaf(settings, baseP, outD, side, lSz, node.wind, branch.order + 0.5);
    }
    leafSrc = keep;
  };
  // node sheaths
  const Vec3 sheathRGB = HexRgb(config.sheathColor.view());
  for (Branch* brp : branches) {
    Branch& branch = *brp;
    record(foliageRecorder, &branch);
    setCar(carOf(&branch));
    if (skipCluster(branch)) continue;
    const Params& settings = orderSettings(settingsOrder(branch));
    if (!(settings.nodeSheathLength > 0)) continue;
    const std::vector<Node*>& nodes = branch.nodes;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (!nodes[i]->isNode) continue;
      size_t nextIndex = i + 1;
      while (nextIndex < nodes.size() && !nodes[nextIndex]->isNode) nextIndex++;
      if (nextIndex >= nodes.size() || nodes[i]->axisFraction > settings.nodeSheathExtent) continue;
      const Node& node = *nodes[i];
      const double gap = vector3::Len(vector3::Sub(nodes[nextIndex]->position, node.position));
      SleeveMesh(*leaves, node.position, node.direction, node.normal, node.radius * 1.06, node.radius * 1.22, gap * settings.nodeSheathLength, 0, js::PI * 2,
                 sheathRGB, node.wind, branch.order + 0.3, node.occlusion);
    }
  }
  // tendrils
  PRNG tendrilRNG(js::ToUint32(js::ToInt32(config.seed) ^ 0x7E4D2C11));
  OrganSet* tendrilSet = nullptr;
  auto emitTendril = [&](Branch& branch, const Params& settings, const Node& node, double azimuth, double leafSz, const std::optional<Span>& life,
                         bool now, const InstTag& key) {
    const Vec3 rad = vector3::RotAxis(node.normal, node.direction, azimuth);
    const Vec3 base = vector3::AddS(node.position, rad, node.radius * 0.9);
    const double lengthRatio = settings.tendrilLength * tendrilRNG.range(0.8, 1.2), fullLength = leafSz * lengthRatio;
    const Color col = color3::Scale(baseLeafColor, 0.85);
    const TendrilScene scene{&support, gravityScale, gravityDirection, upAxis};
    const double ord = branch.order + 0.5;
    auto mesh = [&](MeshBuffer& buf) { TendrilMesh(buf, scene, base, rad, node.direction, fullLength, settings.tendrilCoils, node.radius, col, node.wind, ord, node.occlusion); };
    if (!axisOrgans) {
      if (now) mesh(*leaves);
      return;
    }
    if (now && config.organsAsMesh)
      mesh(*leaves);
    else if (now) {
      MeshBuffer scratchMesh;
      mesh(scratchMesh);
      organTris += static_cast<double>(scratchMesh.indices.size()) / 3;
    }
    LightKeys* lightKeys = axisLight();
    Organ organ;
    organ.key = OrganKey{key, -1};
    organ.position = node.position;
    organ.radial = rad;
    organ.direction = node.direction;
    organ.length = {settings.leafSize * lengthRatio * 0.38, settings.leafSize * lengthRatio * 0.62};
    organ.coils = settings.tendrilCoils;
    organ.radius = node.radius;
    organ.color = col;
    organ.wind = node.wind;
    organ.order = ord;
    organ.occlusion = node.occlusion;
    organ.life = life ? LinearInAge{(*life)[0], (*life)[1]} : LinearInAge{0, js::POSITIVE_INFINITY};
    if (lightKeys && node.radius > 1e-6) keyRk(organ, branch, node, *lightKeys);
    if (!tendrilSet) {
      auto newSet = std::make_unique<OrganSet>();
      newSet->kind = OrganKind::Tendril;
      newSet->axis = true;
      newSet->gpu = false;
      newSet->years = yearsToMaturity;
      newSet->age = age;
      newSet->light = lightKeys;
      newSet->scene.gravityScale = gravityScale;
      newSet->scene.gravityDirection = gravityDirection;
      newSet->scene.upAxis = upAxis;
      newSet->scene.support = support;
      tendrilSet = newSet.get();
      bladeOrgans.push_back(std::move(newSet));
    }
    if (carNow >= 0) organ.car = carNow;
    tendrilSet->organs.push_back(std::move(organ));
  };
  // juvenile foliage
  shortestInternode = js::Max(0.01, shortestInternode);
  struct JuvenileTwig {
    double length, radius;
  };
  std::optional<JuvenileTwig> juvTwig;
  {
    double twigCount = 0, totalLength = 0, totalRadius = 0;
    for (const Branch* branch : matureList) {
      if (branch->order < 1 || branch->isAerial || !branch->matureChildNodes.empty() || branch->matureNodes.size() < 2) continue;
      const std::vector<Node*>& nodes = branch->matureNodes;
      for (size_t i = 1; i < nodes.size(); i++) totalLength += vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
      totalRadius += nodes[0]->radius;
      twigCount++;
    }
    if ((twigCount != 0.0) && totalLength / twigCount >= shortestInternode * 2) juvTwig = JuvenileTwig{totalLength / twigCount, totalRadius / twigCount};
  }
  const double juvRate = !branches.empty() ? branches[0]->length / yearsToMaturity : 0;
  using SpanAt = FnRef<std::optional<Span>(double)>;
  auto standIn = [&](const Params& settings, Branch& branch, const Vec3& base, const Vec3& direction, const Vec3& refN, double len, double radius,
                     const Vec3& wind, double seed, double startAzimuth, double whorlSize, double leafSz, double randomDraw, bool isNeedle,
                     const Vec3& col, SpanAt spanAt) {
    const Vec3 tip = vector3::AddS(base, direction, len);
    if (heightOf(tip) < LEAF_FLOOR + radius * 2) return;
    const double arch = len * 0.08, gold = 2.39996;
    MeshBuffer gone;
    emitStalk(base, tip, radius, radius * 0.5, col, wind, branch.order + 1, Clamp(lightAt(base), 0.22, 1.0), 0.08, std::nullopt, 4, shownNow ? wood : gone);
    auto pointAt = [&](double t) { return vector3::Add(vector3::Lerp(base, tip, t), {0, 2 * t * (1 - t) * arch, 0}); };
    if (isNeedle) {
      const double segmentLength = js::Max(0.005, settings.needleSegmentLength), segmentCount = js::Floor(len / segmentLength);
      for (double q = 0; q < segmentCount; q++) {
        needleRNG.setState(Nz(Hash32(branch.seed, seed + q, 0x6a746e)));
        const std::optional<Timeline> timeline = leafLife(needleRNG.next());
        instanceTimeline = timeline ? *timeline : ALWAYS;
        const double alongTwig = (q + 0.5) / segmentCount;
        if (spanAt) {
          instanceSpan = spanAt(alongTwig);
          if (!instanceSpan) continue;
        }
        const Vec3 segmentDirection = vector3::Norm(vector3::Sub(pointAt(js::Min(1, alongTwig + 0.05)), pointAt(js::Max(0, alongTwig - 0.05))));
        pushNeedles(settings, segmentLength, pointAt(alongTwig), segmentDirection, refN, radius * 0.7, wind, branch.order + 1.5);
      }
      return;
    }
    const double whorlCount = js::Max(1, js::Round(len / shortestInternode));
    for (double q = 0; q < whorlCount; q++) {
      const Vec3 whorlPoint = pointAt((q + 0.6) / whorlCount);
      if (spanAt) {
        instanceSpan = spanAt((q + 0.6) / whorlCount);
        if (!instanceSpan) continue;
      }
      for (double j = 0; j < whorlSize; j++) {
        const Vec3 radial = vector3::RotAxis(refN, direction, startAzimuth + q * gold + (j * 2 * js::PI) / whorlSize);
        const Vec3 outward = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(direction, 0.55)));
        placeLeaf(settings, vector3::AddS(whorlPoint, radial, radius * 0.5), outward, vector3::Norm(vector3::Cross(direction, radial)),
                  leafSz * (0.78 + 0.4 * JsMod(randomDraw * 7919 + q * 0.29 + j * 0.37, 1)), wind, branch.order + 1.5);
      }
    }
  };
  auto emitJuvenile = [&](Branch& branch, const Params& settings, int startI, const std::vector<Node*>& nodes, bool shed) {
    if (!(branch.internode >= shortestInternode * 1.5) || (!playbackOn && ageYears >= branch.bareFrom)) return;
    const bool bareNow = shed || ageYears >= branch.bareFrom;
    const double leafSz = settings.leafSize * leafAgeScale, gold = 2.39996;
    const bool isNeedle = settings.leafComplexity == LeafComplexity::Needle;
    if (isNeedle && !juvTwig) return;
    const std::optional<JuvenileTwig>& twig = juvTwig;
    const Vec3 twigCol = vector3::Lerp(barkCol, greenStemCol, orderSettings(settingsOrder(branch) + 1).stemChlorophyll);
    const double shortShootFraction = Clamp(settings.shortShootFraction, 0, 1);
    const double perBud = js::Max(1, settings.leafCluster * (1 - shortShootFraction) + shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves)));
    const double twigSpacing = twig ? twig->length * 0.8 : shortestInternode;
    double segmentStart = 0, segmentEnd = 0;
    for (auto i = static_cast<size_t>(js::Max(1, startI)); i < nodes.size(); i++, segmentStart = segmentEnd) {
      segmentEnd = segmentStart + vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
      Node& node = *nodes[i];
      const Node& prevNode = *nodes[i - 1];
      if (!(node.formedAt <= ageYears)) break;
      const double crownTime = node.crownT, span = js::Min(crownTime - node.formedAt, juvenileYears);
      const bool segNow = !bareNow && crownTime > ageYears && crownTime != js::POSITIVE_INFINITY && ageYears - node.formedAt < span;
      if (!segNow && !playbackOn) continue;
      const Vec3 seg = vector3::Sub(node.position, prevNode.position);
      const double segmentLength = segmentEnd - segmentStart;
      const double startTwig = js::Ceil(segmentStart / twigSpacing - 0.5), endTwig = js::Ceil(segmentEnd / twigSpacing - 0.5);
      const int nodeIndex = static_cast<int>(i);
      for (double k = startTwig; k < endTwig; k++) {
        const double randomDraw = Hash32(branch.seed, nodeIndex * 4096 + k, 0x6a7576) / 4294967296.0;
        const bool now = segNow && ageYears < node.formedAt + span * (0.35 + 0.65 * randomDraw);
        std::optional<Span> life;
        if (playbackOn) {
          const double segL = vector3::Len(vector3::Sub(node.position, prevNode.position));
          const Span tip = bareCut(branch, beforeKids(branch, nodeIndex, tipI(branch, prevNode, node, Clamp(((k + 0.5) * twigSpacing - segmentStart) / js::Max(1e-9, segL), 0, 1))));
          life = playbackLife(joinI(tip, juvenileInterval(branch, nodeIndex, node, 0.35 + 0.65 * randomDraw)), now);
          if (!life) continue;
        } else if (!now)
          continue;
        const double shownAge = now ? ageYears : ((*life)[0] + (*life)[1]) / 2;
        instanceSpan = life;
        shownNow = now;
        tagInstances('J', {branch.seed, double(nodeIndex), k});
        leafSrc.random->setState(Nz(Hash32(branch.seed, nodeIndex * 4096 + k, 0x6a6c66)));
        const double segmentFraction = Clamp(((k + 0.5) * twigSpacing - segmentStart) / js::Max(1e-9, segmentLength), 0, 1);
        const Vec3 point = vector3::Lerp(prevNode.position, node.position, segmentFraction), dir = vector3::Norm(seg);
        const double azimuth = (nodeIndex * 7 + k) * gold;
        const Vec3 rad = vector3::RotAxis(node.normal, dir, azimuth);
        const Vec3 baseP =
            vector3::AddS(point, rad, (now ? Mix(prevNode.radius, node.radius, segmentFraction) : Mix(playbackRadius(branch, prevNode, *life), playbackRadius(branch, node, *life), segmentFraction)) * 0.92);
        const Vec3 outD = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.78), vector3::Scale(dir, 0.55)));
        const double whorlSize = js::Floor(perBud) + (JsMod(randomDraw * 104729, 1) < JsMod(perBud, 1) ? 1 : 0);
        if (twig) {
          const double cap = js::Max(twig->length, 0.5 * orderSettings(settingsOrder(branch) + 1).lengthRatio * branch.length);
          const double lengthScale = 0.75 + 0.4 * JsMod(randomDraw * 7919, 1), xEnd = now ? ageYears : (*life)[1];
          auto mainAt = [&](double atAge) {
            return Clamp(twig->length + juvRate * (atAge - (now && atAge == ageYears ? node.formedAt : dateAt(node, atAge))) * 0.5, twig->length, cap) * lengthScale;
          };
          const double mainL = playbackOn ? mainAt(xEnd) : Clamp(twig->length + juvRate * (shownAge - (now ? node.formedAt : dateAt(node, shownAge))) * 0.5, twig->length, cap) * lengthScale;
          auto reach = [&](double dist) -> std::optional<double> {
            double low = life ? (*life)[0] : 0, high = xEnd;
            if (mainAt(low) >= dist) return low;
            if (mainAt(high) < dist - 1e-9) return std::nullopt;
            for (int iteration = 0; iteration < 24; iteration++) {
              const double mid = (low + high) / 2;
              if (mainAt(mid) >= dist)
                high = mid;
              else
                low = mid;
            }
            return high;
          };
          auto spanFrom = [&](double dist) -> std::optional<Span> {
            if (!playbackOn || !life) return std::nullopt;
            const std::optional<double> reachedAge = reach(dist);
            if (!reachedAge) return std::nullopt;
            if (*reachedAge < (*life)[1]) return Span{js::Max((*life)[0], *reachedAge), (*life)[1]};
            return std::nullopt;
          };
          const std::optional<Span> keepSpan = instanceSpan;
          const double nSide = js::Floor(mainL / (twig->length * 0.8)) - 1;
          const double rMain = js::Min(twig->radius * js::Sqrt(1 + js::Max(0, nSide)), (now ? node.radius : playbackRadius(branch, node, *life)) * 0.5);
          const Vec3 refN = vector3::Norm(vector3::Perp(node.normal, outD));
          const double clusterSize = js::Max(1, js::Round(settings.leafCluster));
          auto mainSpan = [&](double alongMain) { return spanFrom(alongMain * mainL); };
          SpanAt mainSpanRef;
          if (playbackOn) mainSpanRef = mainSpan;
          standIn(settings, branch, baseP, outD, refN, mainL, rMain, node.wind, (nodeIndex * 4096 + k) * 64, azimuth, clusterSize, leafSz, randomDraw, isNeedle, twigCol, mainSpanRef);
          for (double q = 0; q < nSide; q++) {
            const double alongMain = (q + 1) / (nSide + 1);
            const Vec3 sideBase = vector3::AddS(baseP, outD, mainL * alongMain);
            const double sideAzimuth = azimuth + (q + 1) * gold * 1.3;
            const Vec3 radial = vector3::RotAxis(refN, outD, sideAzimuth);
            const Vec3 sideDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.75), vector3::Scale(outD, 0.65)));
            const std::optional<Span> sideSpan = playbackOn ? spanFrom(js::Min(mainL, mainL * alongMain + twig->length * 0.8)) : std::nullopt;
            if (playbackOn && !sideSpan) continue;
            auto sideAt = [&](double) { return sideSpan; };
            SpanAt sideRef;
            if (sideSpan) sideRef = sideAt;
            standIn(settings, branch, sideBase, sideDirection, vector3::Norm(vector3::Perp(refN, sideDirection)), twig->length * (0.7 + 0.4 * JsMod(randomDraw * 104729 + q * 0.31, 1)), twig->radius,
                    node.wind, (nodeIndex * 4096 + k) * 64 + 8 * (q + 1), sideAzimuth, clusterSize, leafSz * 0.95, randomDraw, isNeedle, twigCol, sideRef);
          }
          instanceSpan = keepSpan;
          continue;
        }
        for (double j = 0; j < whorlSize; j++) {
          const Vec3 radial = (j != 0.0) ? vector3::RotAxis(node.normal, dir, azimuth + (j * 2 * js::PI) / whorlSize) : rad;
          const Vec3 outward = (j != 0.0) ? vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(dir, 0.55))) : outD;
          const Vec3 side = vector3::Norm(vector3::Cross(dir, radial));
          placeLeaf(settings, (j != 0.0) ? vector3::AddS(baseP, outward, leafSz * 0.08) : baseP, outward, side, leafSz * (0.78 + 0.4 * JsMod(randomDraw * 7919 + j * 0.37, 1)),
                    node.wind, branch.order + 0.5);
        }
      }
    }
    instanceSpan.reset();
    shownNow = true;
  };
  record(foliageRecorder, nullptr);
  // the axes at the age, then (playback) those shed before it, with all their nodes
  const std::set<const Branch*> liveAxes(branches.begin(), branches.end());
  std::vector<Branch*> axes = branches;
  if (playbackOn && hasTubeAxes)
    for (Branch* branch : tubeAxes)
      if (!liveAxes.contains(branch) && !IsUndef(branch->deathX)) axes.push_back(branch);
  for (Branch* brp : axes) {
    Branch& branch = *brp;
    const bool shed = static_cast<unsigned int>(liveAxes.contains(brp)) == 0u;
    const std::vector<Node*>& nodes = shed ? branch.nodesAll : branch.nodes;
    if (!shed) record(foliageRecorder, &branch);
    setCar(shed ? -1 : carOf(&branch));
    if (skipCluster(branch)) continue;
    const Params& settings = orderSettings(settingsOrder(branch));
    if (!settings.leafyWhenYoung) continue;
    useLeafSettings(&settings);
    if (settings.leafComplexity == LeafComplexity::Needle) {
      emitNeedles(branch, settings, nodes, shed);
      emitJuvenile(branch, settings, 0, nodes, shed);
      continue;
    }
    if (settings.leafComplexity != LeafComplexity::SpineCluster && !isRibbed)
      emitJuvenile(branch, settings, static_cast<int>(js::Floor(branch.matureNodeCount * settings.foliageStart)), nodes, shed);
    const double divR = Deg2rad(settings.divAngle);
    const double leafSz = settings.leafSize * leafAgeScale;
    auto apicalMul = [&](const Node& node) {
      return settings.leafSizeApical == 1 ? 1 : Mix(1, js::Max(0.05, settings.leafSizeApical), Clamp(node.axisFraction / js::Max(1e-6, nodes.back()->axisFraction), 0, 1));
    };
    const auto startI = static_cast<size_t>(js::Max(1, js::Floor(branch.matureNodeCount * settings.foliageStart)));
    std::set<int> childAt;
    for (const Child& child : branch.children) childAt.insert(child.nodeIndex);
    for (size_t i = startI; i < nodes.size(); i++) {
      Node& node = *nodes[i];
      if (!node.isNode) continue;
      const int nodeIndex = static_cast<int>(i);
      const int leafStage = shed ? 0 : leafState(branch, node, ageYears);
      const Span leafInterval = playbackOn ? leafI(branch, node, false) : NONE, spurInterval = playbackOn ? leafI(branch, node, true) : NONE;
      Span kidI = NONE;
      if (playbackOn) {
        auto found = branch.kidsAt.find(nodeIndex);
        if (found != branch.kidsAt.end())
          for (const Branch* kidBranch : found->second) kidI = joinI(kidI, axisI(*kidBranch));
      }
      struct Piece {
        double start, end;
        bool kid;
      };
      std::vector<Piece> pieces;
      if (!(kidI[0] < kidI[1]))
        pieces = {{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, false}};
      else
        pieces = {{-js::POSITIVE_INFINITY, kidI[0], false}, {kidI[0], kidI[1], true}, {kidI[1], js::POSITIVE_INFINITY, false}};
      const double rNow = node.radius;
      for (const Piece& piece : pieces) {
        const bool here = !shed && ageYears >= piece.start && ageYears < piece.end;
        if (!playbackOn && !here) continue;
        const bool kid = here ? childAt.contains(nodeIndex) : piece.kid, nowL = here && leafStage == 2, nowS = here && leafStage >= 1;
        const std::optional<Span> lifeL = playbackOn ? playbackLife(cutI(leafInterval, {piece.start, piece.end}), nowL) : std::nullopt;
        const std::optional<Span> lifeS = playbackOn ? playbackLife(cutI(spurInterval, {piece.start, piece.end}), nowS) : std::nullopt;
        const bool showL = playbackOn ? lifeL.has_value() : nowL, showS = playbackOn ? lifeS.has_value() : nowS;
        if (!showL && !showS) continue;
        tagInstances('L', {branch.seed, double(nodeIndex)});
        leafSrc.random->setState(Nz(Hash32(branch.seed, nodeIndex, 0x6c6561)));
        spurRNG.setState(Nz(Hash32(branch.seed, nodeIndex, 0x737072)));
        tendrilRNG.setState(Nz(Hash32(branch.seed, nodeIndex, 0x74656e)));
        if (settings.dieback > 0.02 && branch.order >= effectiveMaxOrder - 1 && node.axisFraction > (1 - settings.dieback * 0.85)) continue;
        const double clusterSize = settings.leafCluster;
        const size_t budCount = node.buds.size();
        std::vector<bool> spur(budCount, false);
        if (settings.shortShootFraction > 0 && !kid)
          for (size_t bud = 0; bud < budCount; bud++) spur[bud] = spurRNG.next() < settings.shortShootFraction;
        instanceSpan = lifeL;
        shownNow = nowL;
        if (!shownNow && lifeL) node.radius = playbackRadius(branch, node, *lifeL);
        const auto nbd = static_cast<double>(budCount);
        for (double k = 0; k < nbd * clusterSize; k++) {
          const auto bud = static_cast<size_t>(js::Floor(k / clusterSize));
          const double clusterSlot = JsMod(k, clusterSize);
          if (spur[bud] || !showL) continue;
          const double spread = budCount == 1 ? divR : (js::PI * 2) / (nbd * clusterSize);
          double azimuth = node.buds[bud] + clusterSlot * spread + leafSrc.nextSigned() * 0.2;
          if (isRibbed) {
            const double ribIdx = js::Round((azimuth / (js::PI * 2)) * config.ribCount);
            azimuth = (ribIdx / config.ribCount) * js::PI * 2;
          }
          Vec3 rad = vector3::RotAxis(node.normal, node.direction, azimuth);
          const double off = node.radius * (isRibbed ? 1 + config.ribDepth * 0.95 : 0.92);
          Vec3 baseP = vector3::AddS(node.position, rad, off);
          if (isCladode && !branch.isAerial) {
            const double padRadius = node.radius * cladodeK(node.axisFraction / js::Max(1e-6, nodes.back()->axisFraction));
            const Vec3 binormal = vector3::Cross(node.direction, node.normal);
            const double cosAzimuth = js::Cos(azimuth), sinAzimuth = js::Sin(azimuth);
            const std::array<double, 2> padSemiAxes = padAxes(padRadius);
            baseP = vector3::Add(node.position, vector3::Add(vector3::Scale(node.normal, cosAzimuth * padSemiAxes[0]), vector3::Scale(binormal, sinAzimuth * padSemiAxes[1])));
            rad = vector3::Norm(vector3::Add(vector3::Scale(node.normal, cosAzimuth / padSemiAxes[0]), vector3::Scale(binormal, sinAzimuth / padSemiAxes[1])));
          }
          Vec3 outD = isRibbed || isCladode ? rad : vector3::Norm(vector3::Add(vector3::Scale(rad, 0.78), vector3::Scale(node.direction, 0.55)));
          if (effectiveProstration > 0.2) outD = vector3::Norm(vector3::Lerp(outD, vector3::Norm({rad[0] * 0.45, 1, rad[2] * 0.45}), effectiveProstration * 0.85));
          if (settings.leafDroopDeg > 0 && gravityScale > 0 && !isRibbed) {
            const Vec3 turnAxis = vector3::Cross(outD, {0, -1, 0});
            const double axisLength = vector3::Len(turnAxis);
            if (axisLength > 1e-4)
              outD = vector3::Norm(vector3::RotAxis(outD, vector3::Scale(turnAxis, 1 / axisLength),
                                                    js::Min(Deg2rad(settings.leafDroopDeg) * js::Min(1, gravityScale), js::Acos(Clamp(-outD[1], -1, 1)))));
          }
          if (settings.leafAngleJitterDeg > 0) {
            const Vec3 turnAxis = vector3::Cross(outD, {0, 1, 0});
            const double axisLength = vector3::Len(turnAxis);
            if (axisLength > 1e-4) outD = vector3::Norm(vector3::RotAxis(outD, vector3::Scale(turnAxis, 1 / axisLength), Deg2rad(settings.leafAngleJitterDeg) * leafSrc.nextSigned()));
          }
          Vec3 side = vector3::Norm(vector3::Cross(effectiveProstration > 0.2 ? Vec3{0, 1, 0} : node.direction, rad));
          const double lSz0 = leafSz;
          if (node.supportNormal && node.supportRadius < lSz0) {
            const double into = vector3::Dot(outD, *node.supportNormal);
            if (into < 0.3) {
              outD = vector3::Norm(vector3::AddS(outD, *node.supportNormal, 0.3 - into));
              side = vector3::Norm(vector3::Perp(side, outD));
            }
          }
          if (node.supportNormal && !isRibbed && !isCladode && !(node.supportRadius < lSz0)) {
            const Vec3 supportNormal = *node.supportNormal, tangent = vector3::Perp(rad, supportNormal);
            const double tangentLength = vector3::Len(tangent);
            Vec3 along = vector3::Norm(vector3::Add(tangentLength > 1e-3 ? vector3::Scale(tangent, 0.8 / tangentLength) : vector3::Scale(node.direction, 0.8), vector3::Scale(node.direction, 0.4)));
            const Vec3 downslope = vector3::Perp({0, -1, 0}, supportNormal);
            const double downslopeLength = vector3::Len(downslope);
            if (settings.leafDroopDeg > 0 && gravityScale > 0 && downslopeLength > 1e-3)
              along = vector3::Norm(vector3::Lerp(along, vector3::Scale(downslope, 1 / downslopeLength), Clamp(settings.leafDroopDeg / 180 * js::Min(1, gravityScale), 0, 1)));
            outD = vector3::Norm(vector3::AddS(along, supportNormal, 0.3));
            side = vector3::Norm(vector3::Cross(supportNormal, outD));
            baseP = vector3::AddS(node.position, supportNormal, node.radius * 0.92);
          }
          const double lSz = leafSz * leafSrc.range(0.78, 1.18) * apicalMul(node);
          if (inParent(branch, baseP, shownNow ? std::nullopt : lifeL)) continue;
          axisNd = AxisNode{&branch, &node};
          placeLeaf(settings, baseP, outD, side, lSz, node.wind, branch.order + 0.5);
          axisNd.reset();
        }
        tagInstances('L', {branch.seed, double(nodeIndex)}, true);
        instanceSpan = lifeS;
        shownNow = nowS;
        node.radius = !shownNow && lifeS ? playbackRadius(branch, node, *lifeS) : rNow;
        if (showS)
          for (size_t bud = 0; bud < budCount; bud++)
            if (spur[bud]) emitShortShoot(branch, settings, node, node.buds[bud], leafSz * apicalMul(node));
        node.radius = rNow;
        instanceSpan.reset();
        shownNow = true;
        if ((nowL || (axisOrgans && lifeL)) && settings.tendrilProb > 0 && budCount > 0 && tendrilRNG.next() < settings.tendrilProb)
          emitTendril(branch, settings, node, node.buds[0] + js::PI, leafSz, lifeL, nowL, InstTag{'T', 2, false, {branch.seed, double(nodeIndex), 0}});
      }
    }
  }
}

} // namespace verdant
