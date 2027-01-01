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
#include <tuple>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LeafTone.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

namespace {
inline double JsMod(double a, double b) { return std::fmod(a, b); }
constexpr int NEEDLE_LOD_STEPS[5] = {1, 2, 4, 8, 16};
constexpr int NEEDLE_BLADE_STEP = 8; // from this step on a needle is a flat blade: about a pixel wide where the level is picked
// a kept needle widened by its level's step no wider than this share of its length (half
// width): past it a short broad needle (heather's) would be a slab, so the level keeps more
constexpr double NEEDLE_LOD_MAX_HALF_WIDTH = 0.35;
// A needle is a strap as wide as it is for most of its length: seen from every side it shows a
// quarter of its surface (Cauchy), half its width × its length. A spike tapering from its
// four-sided base (half widths 1 and 0.7) shows 0.61 of that, a flat blade (two-sided) 0.5:
// each widened by as much, so the needles cover what they would at every level
constexpr double NEEDLE_SPIKE_COVER = 1 / 0.610, NEEDLE_BLADE_COVER = 2;
// a fascicle's needle off its bundle's axis: a pine's pair 20 degrees apart
constexpr double FASCICLE_SPREAD_RAD = 0.17;
// an armature cone's base radius per unit length, and its sides per LOD
constexpr double ARMATURE_SPINE_BASE = 0.1, ARMATURE_PRICKLE_BASE = 0.35;
// a node sheath's lengths (to its radius) that have a template: powers of this
constexpr double SHEATH_LENGTH_STEP = 1.25;
constexpr int ARMATURE_LOD_SIDES[3] = {6, 4, 3};
// a hooked spine's rings along its curve
constexpr int ARMATURE_HOOK_RINGS = 6;
// a stolon's time to run out (fraction of the time to maturity); its daughter rosette's leaves (share of the
// plant's count, and scale of their size)
constexpr double STOLON_RUN_SPAN = 0.2, DAUGHTER_LEAF_SHARE = 0.35, DAUGHTER_LEAF_SCALE = 0.75;
// a floating leaf's petiole, of the water's depth over its base (it rises at a slant), and its lift
constexpr double FLOATING_PETIOLE_SLACK = 1.3, FLOATING_FORM_BUOYANCY = 1;
// a stipule's azimuth either side of its bud
constexpr double STIPULE_AZIMUTH_OFFSET = 0.7;
// a scale-leaved shoot's levels; how much a flat spray thins it; its scales' relief
// a spur's needle tuft: its template's draws, and how far (× a needle's length) its needles
// leave the spur's tip
constexpr uint32_t NEEDLE_TUFT_SEED = 0x74756674;
constexpr double NEEDLE_TUFT_CROWN = 0.03;
constexpr int SCALE_SHOOT_LOD_SIDES[] = {6, 4, 3};
constexpr double SCALE_SHOOT_THINNING = 0.75, SCALE_SHOOT_RELIEF = 0.12, SCALES_PER_ROW = 4, SCALE_SHOOT_RINGS_MAX = 16;
// a scale-leaved branchlet: its girth (× its shoot's), its tip's (× its base's), its rings at most
constexpr double SCALE_BRANCHLET_GIRTH = 0.8, SCALE_BRANCHLET_TIP = 0.55, SCALE_BRANCHLET_RINGS_MAX = 8;
// a catkin's levels; how far its scales stand in and out of its outline; its lean from the
// shoot's axis at the tip and in an axil (rad); how long it takes to lengthen before it is
// out, and to drop once shed (years)
constexpr int CATKIN_LOD_SIDES[3] = {6, 4, 3}, CATKIN_LOD_RINGS[3] = {12, 4, 2};
// a stalked catkin's or strobilus's stalk radius, in the catkin's radii
constexpr double CATKIN_STALK_RADIUS = 0.35;
constexpr double CATKIN_SCALE_RELIEF = 0.14, CATKIN_TIP_LEAN = 0.6, CATKIN_AXIL_LEAN = 1.0, CATKIN_GROWING_SPAN = 0.06, CATKIN_SHEDDING_SPAN = 0.03;
// a leaf that outlives this much thickening of its wood, in its own sizes, is seated anew (at most so many times)
constexpr double LEAF_SEAT_STEP = 0.3, MAX_LEAF_SEATS = 8;
// knots and burls: sides per LOD
constexpr int LUMP_LOD_SIDES[3] = {14, 8, 5};
constexpr double KNOT_GROWN_OVER = 3; // a knot grown over once the stem has thickened by this × its width
// a knot grown over leaves a low bulge of bark (a branch rose), this share of the knot's width,
// rising this much × its half width
constexpr double KNOT_HEALED_SHARE = 0.7, KNOT_HEALED_HEIGHT = 0.18;
constexpr double KNOT_SEATS = 6; // the pieces a knot shrinks in as it is grown over
// a mark on the bark (a knot, a burl, a scar) seated anew each time the stem's radius grows by
// this share (playback), but not for less thickening than BARK_SEAT_LEAST_M (it floats less
// than a pixel close up), and at most so many times
constexpr double BARK_SEAT_GROWTH = 0.08, BARK_SEAT_LEAST_M = 0.002, MAX_BARK_SEATS = 16;
constexpr double BARK_MARK_LEAST_M = 0.001; // a knot or scar less across is left out (under a pixel even close up)
// branch scars: drawn on a stem of radius 1 (scaled by the stem's), one template for each
// share of the stem's radius the scar's half height takes, the least and the step between;
// raised off the bark by SCAR_LIFT (the chevron a little more, over the eye)
constexpr double SCAR_SHARE_LEAST = 0.03, SCAR_SHARE_STEP = 1.4, SCAR_LIFT = 0.006;
constexpr int SCAR_SHARE_COUNT = 9;
constexpr int SCAR_LOD_SIDES[3] = {16, 10, 6}, SCAR_LOD_RINGS[3] = {4, 3, 2}, SCAR_LOD_ARM_STEPS[3] = {12, 8, 5};
constexpr double SCAR_CHEVRON_GAP = 1.35;                       // the chevron's apex over the eye's middle, × its half height
constexpr double SCAR_CHEVRON_THICKNESS = 0.8;                  // the chevron's width at its apex, × the eye's half height
constexpr double KNOT_DARKENING = 0.2;                          // the stub's end grain, darker than the bark
constexpr double KNOT_MAX_SHARE = 0.45;                         // a knot at most this share of the stem's radius
constexpr double KNOT_HEIGHT = 0.4, BURL_HEIGHT = 0.95;         // a lump's rise over the bark, × its half width
constexpr double KNOT_ALONG_STEM = 1.5, BURL_ALONG_STEM = 1.15; // lumps spread along the grain
constexpr double LUMP_MAX_WIDTH = 0.6;                          // a lump's half width at most this share of the stem's radius
// winter buds and leaf scars: sides per LOD; an axil's bud × a tip's; a scar's rise × its
// half height, its width × its height; years a scar stays legible past its node's leaves
constexpr int BUD_LOD_SIDES[3] = {6, 4, 3}, LEAF_SCAR_LOD_SIDES[3] = {10, 6, 4};
constexpr double AXIL_BUD_SHARE = 0.75, SCAR_RISE = 0.12, SCAR_STRETCH = 1.4, LEAF_SCAR_YEARS = 4;

struct LumpRing {
  double height, radius;
  Color color;
};

// a lump of wood about +z: rings at heights, rippled around and stretched along x (normals
// from the profile's slope)
MeshBuffer LumpMesh(const std::vector<LumpRing>& profile, int sides, double ripple, double stretch) {
  MeshBuffer mesh;
  for (size_t r = 0; r < profile.size(); r++) {
    const LumpRing &before = profile[r > 0 ? r - 1 : r], &after = profile[r + 1 < profile.size() ? r + 1 : r];
    const double slope = (after.radius - before.radius) / js::Max(1e-9, after.height - before.height);
    const double u = static_cast<double>(r) / static_cast<double>(profile.size() - 1);
    for (int j = 0; j <= sides; j++) {
      const double theta = static_cast<double>(j) / sides * js::PI * 2;
      const double radius = profile[r].radius * (1 + ripple * (js::Cos(3 * theta + 0.7) * js::Sin(js::PI * 2 * u + 1.9) * 0.7 + js::Cos(5 * theta + 2.3) * 0.3));
      mesh.addVertex({js::Cos(theta) * radius * stretch, js::Sin(theta) * radius, profile[r].height}, vector3::Norm({js::Cos(theta) / stretch, js::Sin(theta), -slope}), static_cast<double>(j) / sides, u,
                     profile[r].color, {0, 0, 0}, 0, 1);
    }
  }
  const auto stride = static_cast<uint32_t>(sides + 1);
  for (uint32_t r = 0; r + 1 < profile.size(); r++)
    for (uint32_t j = 0; j < static_cast<uint32_t>(sides); j++) {
      const uint32_t lower = r * stride + j, upper = lower + stride;
      mesh.quad(lower, lower + 1, upper, upper + 1);
    }
  return mesh;
}
// a branch scar on a stem of radius 1 about +x, its middle on +z: the eye, of half height
// `halfHeight` and `widthRatio` times as wide, dark in its middle and fading to the bark at
// its rim, its ends pointed round the stem; over it the chevron, its arms each reaching
// `chevronReach` round the stem (rad) and falling at `droop` (rad), dark along their middle
MeshBuffer ScarMesh(double halfHeight, double widthRatio, double chevronReach, double droop, size_t lod, const Color& barkColor, const Color& scarColor) {
  MeshBuffer mesh;
  auto addOnStem = [&](double x, double around, double lift, double u, double v, const Color& color) {
    const Vec3 radial{0, js::Sin(around), js::Cos(around)};
    return mesh.addVertex(vector3::Add({x, 0, 0}, vector3::Scale(radial, 1 + lift)), radial, u, v, color, {0, 0, 0}, 0, 1);
  };
  const int sides = SCAR_LOD_SIDES[lod], rings = SCAR_LOD_RINGS[lod];
  const double halfWidth = js::Min(halfHeight * widthRatio, 1.2);
  for (int ring = 0; ring < rings; ring++) {
    const double out = js::Pow(static_cast<double>(ring) / (rings - 1), 0.8);
    const Color color = color3::Lerp(scarColor, barkColor, js::Pow(Clamp((out - 0.45) / 0.55, 0, 1), 1.5));
    for (int j = 0; j <= sides; j++) {
      const double theta = static_cast<double>(j) / sides * js::PI * 2, rise = js::Sin(theta);
      addOnStem(out * halfHeight * rise * (0.4 + 0.6 * js::Abs(rise)), out * halfWidth * js::Cos(theta), SCAR_LIFT, static_cast<double>(j) / sides, out, color);
    }
  }
  const auto stride = static_cast<uint32_t>(sides + 1);
  for (uint32_t ring = 0; ring + 1 < static_cast<uint32_t>(rings); ring++)
    for (uint32_t j = 0; j < static_cast<uint32_t>(sides); j++) {
      const uint32_t inner = ring * stride + j, outer = inner + stride;
      mesh.quad(inner, inner + 1, outer, outer + 1);
    }
  if (!(chevronReach > 0)) return mesh;
  // the chevron: one strip from tip to tip through its apex, an edge, its middle and an edge across
  const double reach = js::Min(chevronReach, 2.6), apex = halfHeight * SCAR_CHEVRON_GAP, fall = reach * js::Tan(droop);
  const int armSteps = SCAR_LOD_ARM_STEPS[lod];
  const uint32_t first = mesh.count;
  for (int step = -armSteps; step <= armSteps; step++) {
    const double u = static_cast<double>(step) / armSteps, middle = apex - fall * js::Pow(js::Abs(u), 1.4);
    const double halfThickness = 0.5 * SCAR_CHEVRON_THICKNESS * halfHeight * js::Pow(1 - js::Abs(u), 0.8);
    const double v = (u + 1) / 2;
    addOnStem(middle + halfThickness, u * reach, SCAR_LIFT * 1.3, v, 0, barkColor);
    addOnStem(middle, u * reach, SCAR_LIFT * 1.3, v, 0.5, scarColor);
    addOnStem(middle - halfThickness, u * reach, SCAR_LIFT * 1.3, v, 1, barkColor);
  }
  for (uint32_t step = 0; step < static_cast<uint32_t>(2 * armSteps); step++)
    for (uint32_t edge = 0; edge < 2; edge++) {
      const uint32_t corner = first + step * 3 + edge;
      mesh.quad(corner, corner + 1, corner + 3, corner + 4);
    }
  return mesh;
}
inline uint32_t Nz(uint32_t hash) { return hash ? hash : 1; }

// a rosette's individuality (rosette.individuality01) at 1: the plant's leaf count, leaf size and
// pitch spread, each leaf's pitch (radians) and size round them
constexpr double ROSETTE_COUNT_SPREAD = 0.3, ROSETTE_SIZE_SPREAD = 0.2, ROSETTE_PITCH_SPREAD = 0.12;
constexpr double ROSETTE_LEAF_PITCH_SPREAD = 0.12, ROSETTE_LEAF_SIZE_SPREAD = 0.1;
// a leaf base on a rhizome lies this share of its radius out from its axis: the stalk's foot in it
constexpr double RHIZOME_LEAF_SINK = 0.75;
// a draw from -1 to 1 of its own stream, so the leaves' draws stay as they were
double RosetteDraw(double seed, double index, uint32_t stream) { return Hash32(seed, index, stream) / 4294967296.0 * 2 - 1; }
// what the seed makes of one rosette (a crown's: its stem's seed)
struct RosetteSpread {
  double seed = 0, individuality = 0, startAzimuth = 0, countScale = 1, sizeScale = 1, pitchScale = 1;
  RosetteSpread(double rosetteSeed, double individuality01, double startAngleDeg) : seed(rosetteSeed), individuality(Clamp(individuality01, 0, 1)) {
    if (!IsNull(startAngleDeg))
      startAzimuth = DegreesToRadians(startAngleDeg);
    else if (individuality > 0)
      startAzimuth = (RosetteDraw(seed, 0, 0x726f7361) + 1) * js::PI;
    if (!(individuality > 0)) return;
    countScale = 1 + ROSETTE_COUNT_SPREAD * individuality * RosetteDraw(seed, 0, 0x726f7363);
    sizeScale = 1 + ROSETTE_SIZE_SPREAD * individuality * RosetteDraw(seed, 0, 0x726f7373);
    pitchScale = 1 + ROSETTE_PITCH_SPREAD * individuality * RosetteDraw(seed, 0, 0x726f7370);
  }
  // leaf k's pitch (radians from the axis), and its size round the rosette's (sizeScale); as
  // given at individuality 0
  [[nodiscard]] double leafPitch(double pitch, double k) const {
    if (!(individuality > 0)) return pitch;
    return Clamp(pitch * pitchScale + ROSETTE_LEAF_PITCH_SPREAD * individuality * RosetteDraw(seed, k, 0x726f6c70), 0, 1.65);
  }
  [[nodiscard]] double leafSize(double k) const { return individuality > 0 ? 1 + ROSETTE_LEAF_SIZE_SPREAD * individuality * RosetteDraw(seed, k, 0x726f6c73) : 1; }
};
} // namespace

void Grower::foliarOrgans() {
  pass("foliage", 0.77);
  leafSource = DrawSource::live(leafRandom);
  playbackOn = !clusterRecord;
  axisOrgans = playbackOn;
  // a dead plant's leaves (and what is drawn after them: stalks) as they have dried
  if (drying.leaf > 0) {
    dryLeaves(config);
    for (std::vector<Params>* configs : {&orderConfigs, &juvenileConfigs, &submergedConfigs})
      for (Params& settings : *configs) dryLeaves(settings);
    leafSettings = nullptr;
  }
  useLeafSettings(&orderSettings(0));
  if (meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock)
    basalRosette();
  else if (meristem == MeristemLayout::ApicalRosette && !branches.empty())
    apicalRosette();
  else
    axisFoliage();
  if (!clusterRecord) keepLeavesApart();
  // axis organs on a plant whose light field is too fine to keep: each its own light at
  // the field's 17 times, linearly between
  std::vector<OrganSet*> keyedSets;
  for (auto& organSet : bladeOrgans)
    if (organSet->axis && !organSet->light && !organSet->organs.empty()) keyedSets.push_back(organSet.get());
  if (!keyedSets.empty() && hasFoliageAt && age > 0.08 + 1e-9) {
    std::vector<double> keyTimes;
    for (int k = 0; k <= 16; k++) keyTimes.push_back(0.08 + (age - 0.08) * k / 16);
    for (OrganSet* organSet : keyedSets) {
      organSet->hasLightKeyTimes = true;
      organSet->lightKeyTimes = keyTimes;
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
  const RosetteSpread spread(config.seed, config.rosetteIndividuality, config.rosetteStartDeg);
  const double count = js::Round((tussock ? 44 : 26) * config.leafDensity * spread.countScale);
  const double divergenceAngle = DegreesToRadians(config.divAngle);
  const double heading = Clamp(config.rosetteHeading, 0, 1);
  const double headLeafFraction = !tussock ? Clamp(config.headLeaves, 0, 0.9) : 0;
  const double headLeafRadius = effectiveLeafSize * 0.27;
  const Vec3 blanchColor = LinRgb(0.88, 0.92, 0.66);
  const double rosetteWindPhase = (Hash32(config.seed, 0x77696e64) / 4294967296.0) * js::PI * 2;
  const bool organsOn = !clusterRecord;
  enum Mode { None,
              Mesh,
              Sets };
  // (a rosette's simple and palmate compound leaves are organs; a palmate one is a recorded organ)
  const bool organLeaf = leafSettings->leafComplexity == LeafComplexity::Simple || leafSettings->leafComplexity == LeafComplexity::Palmate;
  const Mode organMode = organsOn && organLeaf ? (config.organsAsMesh ? Mesh : Sets) : None;
  const bool organGpu = BladeIsFlat(*leafSettings) && !(waterY > 0.02);
  auto frondModeOf = [&](const Params& blade) {
    return organsOn && blade.leafComplexity == LeafComplexity::Pinnate && BladeIsOpen(blade) && !(blade.midribRadius > 0) ? (config.organsAsMesh ? Mesh : Sets) : None;
  };
  const Mode frondMode = frondModeOf(*leafSettings);
  // the submerged form's leaves (leaf.submergedLeafShare01: the rosette's outermost, under water)
  const Params* const rosetteSettings = leafSettings;
  const Params& submergedSettings = submergedConfigs[0];
  const double submergedShare = waterY > 0.02 ? Clamp(rosetteSettings->submergedLeafShare01, 0, 1) : 0;
  // the floating form's (leaf.floatingFormShare01: the next inside, plain blades flat on the
  // water, their petioles run up to it; the petiole's share set leaf by leaf, its girth the
  // aerial leaf's)
  const auto heldFloating = std::make_unique<Params>(*rosetteSettings); // (on the heap: a Params is too large for WebAssembly's stack)
  Params& floatingSettings = *heldFloating;
  const double floatingShare = waterY > 0.02 ? Clamp(rosetteSettings->floatingFormShare01, 0, 1 - submergedShare) : 0;
  const double floatingBladeShare = js::Max(0.05, 1 - rosetteSettings->petioleRatio) * js::Max(0, rosetteSettings->floatingFormSizeRatio);
  if (floatingShare > 0) {
    floatingSettings.basalLobeLengthRatio = floatingSettings.laminaBendDeg = floatingSettings.bladeVFold = floatingSettings.laminaCamber = floatingSettings.laminaRollDeg = 0;
    floatingSettings.capillaryForks = 0;
    floatingSettings.buoyancy = FLOATING_FORM_BUOYANCY;
    if (!IsNull(rosetteSettings->floatingFormLaminaAspect)) floatingSettings.laminaAspect = rosetteSettings->floatingFormLaminaAspect;
    const double typicalDepth = FLOATING_PETIOLE_SLACK * js::Max(0, waterY - taprootShoulder());
    floatingSettings.petioleThickness *= config.leafSize / js::Max(1e-6, typicalDepth + config.leafSize * floatingBladeShare);
  }
  const Mode headMode = organsOn ? (config.organsAsMesh ? Mesh : Sets) : None;
  auto headLeafRadiusAt = [&](double atAge) { return config.leafSize * Mix(0.38, 1.0, atAge) * 0.27; };
  OrganSet* headSet = nullptr;
  const double initialCoil = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
  std::map<std::vector<int>, OrganSet*> organSetsBy;
  const double lightTurn = Clamp(config.rosetteLightTurn, 0, 1);
  // a rosette round centre, born at bornAge (a fraction of the time to maturity), its leaves sizeScale the plant's
  double rosetteSerial = 0;
  auto rosette = [&](const Vec3& centre, double leafCount, double bornAge, double sizeScale) {
    // its frame: the substrate's, turned toward the light by rosette.lightTurn01, its leaves with it
    Vec3 axis = upAxis, axisX = sideAxisX, axisZ = sideAxisZ;
    if (lightTurn > 0) {
      const Vec3 turned = vector3::TurnedToward(upAxis, lightToward(centre), lightTurn), pivot = vector3::Cross(upAxis, turned);
      if (vector3::Len(pivot) > 1e-9) {
        const Vec3 unitPivot = vector3::Norm(pivot);
        const double angle = js::Atan2(vector3::Len(pivot), vector3::Dot(upAxis, turned));
        axis = turned;
        axisX = vector3::Norm(vector3::RotAxis(sideAxisX, unitPivot, angle));
        axisZ = vector3::Norm(vector3::RotAxis(sideAxisZ, unitPivot, angle));
      }
    }
    const double headShare = bornAge > 0 ? 0 : headLeafFraction, firstDraw = rosetteSerial++ * 4096;
    auto ownAge = [&](double atAge) { return (atAge - bornAge) / (1 - bornAge); };
    for (double k = 0; k < leafCount; k++) {
      const double fraction = k / js::Max(1, leafCount - 1);
      const double azimuth = spread.startAzimuth + k * divergenceAngle + leafSource.nextSigned() * 0.12;
      const Vec3 radial = vector3::Add(vector3::Scale(axisX, js::Cos(azimuth)), vector3::Scale(axisZ, js::Sin(azimuth)));
      if (fraction < headShare) {
        const double headFraction = fraction / headShare;
        const Vec3 headBase = vector3::AddScaled(vector3::AddScaled(centre, radial, config.crownRadius * 0.2), axis, 0.01);
        const Color headColor = color3::Lerp(baseLeafColor, blanchColor, Clamp(config.headBlanch, 0, 1) * (1 - 0.6 * headFraction));
        const Vec3 headWind = {0, 0, rosetteWindPhase + 0 * leafSource.next()};
        const double headOcclusion = Clamp(lightAt(headBase), 0.3, 1) * Mix(0.75, 1, headFraction);
        auto head = [&](double headRadius) {
          emitHeadLeaf(headBase, axis, radial, headFraction, headRadius, js::Max(0.3, config.headElongation), DegreesToRadians(config.headWrapDeg), config.headPeel, headColor, headWind, headOcclusion);
        };
        if (headMode == Sets) {
          if (js::Abs(headLeafRadiusAt(age) - headLeafRadius) > 1e-12) Trap(); // head leaf size not linear in age
          MeshBuffer* keepBuffer = leaves;
          MeshBuffer youngMesh, matureMesh;
          leaves = &youngMesh;
          head(headLeafRadiusAt(0));
          leaves = &matureMesh;
          head(headLeafRadiusAt(1));
          leaves = keepBuffer;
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
          head(headLeafRadius);
        continue;
      }
      const Vec3 side = vector3::Norm(vector3::Cross(axis, radial));
      const bool submergedLeaf = submergedShare > 0 && fraction > 1 - submergedShare && centre[1] < waterY;
      const bool floatingLeaf = !submergedLeaf && floatingShare > 0 && fraction > 1 - submergedShare - floatingShare && centre[1] < waterY;
      if (submergedLeaf) useLeafSettings(&submergedSettings);
      if (floatingLeaf) useLeafSettings(&floatingSettings, true);
      double formScale = submergedLeaf ? js::Max(0, rosetteSettings->submergedSizeRatio) : 1;
      const Mode leafFrondMode = submergedLeaf ? frondModeOf(submergedSettings) : floatingLeaf ? None
                                                                                               : frondMode;
      const Mode leafOrganMode = submergedLeaf || floatingLeaf ? (leafFrondMode == None && organsOn ? (config.organsAsMesh ? Mesh : Sets) : None) : organMode;
      auto baseAt = [&](double atAge) {
        // on a rhizome: set into its surface, the youngest at its apex, the older further out
        // over its round tip and back along its side, on its upper side as it leans; evenly
        // over that surface (the tip by the disc it covers), as the leaves of an apical
        // meristem's spiral crowd its tip
        if (const std::optional<Rhizome> frame = bornAge > 0 ? std::nullopt : rhizomeAt(atAge)) {
          Vec3 across = vector3::Add(vector3::Perp(radial, frame->axis), vector3::Perp(upAxis, frame->axis));
          across = vector3::Len(across) > 1e-6 ? vector3::Norm(across) : InitialNormal(frame->axis);
          const double tipArea = js::PI * frame->radius * frame->radius, sideArea = 2 * js::PI * frame->radius * frame->length * Clamp(config.rhizomeLeafSpan01, 0, 1);
          const double area = fraction * (tipArea + sideArea);
          if (area < tipArea) {
            const double out = js::Sqrt(area / tipArea), rise = TUBE_ROUND_CAP_RADII * js::Sqrt(1 - out * out);
            const Vec3 tipCentre = vector3::AddScaled(frame->base, frame->axis, frame->length);
            return vector3::AddScaled(vector3::AddScaled(tipCentre, frame->axis, frame->radius * rise * RHIZOME_LEAF_SINK), across, frame->radius * out * RHIZOME_LEAF_SINK);
          }
          const double along = frame->length - (area - tipArea) / (2 * js::PI * frame->radius);
          return vector3::AddScaled(vector3::AddScaled(frame->base, frame->axis, along), across, frame->radius * RHIZOME_LEAF_SINK);
        }
        const double leafSize = config.leafSize * Mix(0.38, 1.0, ownAge(atAge)) * sizeScale, headRadius = leafSize * 0.27;
        const double crownOffset = config.crownRadius * js::Sqrt(fraction) * (heading > 0.3 ? 0.35 : 1.0) + (headShare > 0 ? headRadius * 0.55 : 0);
        return vector3::AddScaled(vector3::AddScaled(centre, radial, crownOffset), axis, 0.01 + (1 - fraction) * heading * leafSize * 0.12);
      };
      const Vec3 basePoint = baseAt(age);
      if (driedLeafFell(basePoint)) continue;
      double pitch = NAN, archUse = NAN, sizeFactor = NAN, tint = 1.0;
      if (heading > 0.05) {
        const bool isWrapper = fraction > 0.78;
        pitch = isWrapper ? Mix(0.85, 1.25, (fraction - 0.78) / 0.22) : Mix(0.45, 1.08, fraction / 0.78);
        archUse = isWrapper ? Mix(-0.4, config.bladeArch + 0.4, (fraction - 0.78) / 0.22)
                            : Mix(-2.25, -1.35, fraction / 0.78) * heading + config.bladeArch * (1 - heading);
        sizeFactor = Mix(0.58, 1.08, js::Pow(fraction, 0.55));
        tint = Mix(1.22, 0.88, fraction);
      } else if (headShare > 0) {
        const double outerFraction = (fraction - headShare) / (1 - headShare);
        pitch = Mix(!IsNull(config.rosetteInnerDeg) ? DegreesToRadians(config.rosetteInnerDeg) : 1.18,
                    !IsNull(config.rosetteOuterDeg) ? DegreesToRadians(config.rosetteOuterDeg) : 1.5, outerFraction);
        archUse = config.bladeArch * Mix(0.6, 1.2, outerFraction);
        sizeFactor = Mix(0.75, 1.05, outerFraction);
      } else {
        const double innerPitch = !IsNull(config.rosetteInnerDeg) ? DegreesToRadians(config.rosetteInnerDeg) : (tussock ? 0.12 : 0.32);
        const double outerPitch = !IsNull(config.rosetteOuterDeg) ? DegreesToRadians(config.rosetteOuterDeg) : (tussock ? 0.78 : 1.28);
        pitch = Mix(innerPitch, outerPitch, fraction);
        archUse = config.bladeArch * Mix(0.6, 1.15, fraction);
        sizeFactor = Mix(0.55, 1.1, js::Sin(fraction * js::PI * 0.75 + 0.3));
      }
      pitch = spread.leafPitch(pitch, firstDraw + k);
      sizeFactor *= spread.leafSize(firstDraw + k);
      if (floatingLeaf) {
        // its petiole up to the water, its blade the aerial blade's × floatingFormSizeRatio
        const double bladeLength = config.leafSize * sizeScale * sizeFactor * floatingBladeShare;
        const double petioleLength = FLOATING_PETIOLE_SLACK * js::Max(0, waterY - baseAt(1)[1]);
        floatingSettings.petioleRatio = petioleLength / js::Max(1e-6, petioleLength + bladeLength);
        formScale = (petioleLength + bladeLength) / js::Max(1e-6, config.leafSize * sizeScale * sizeFactor);
      }
      const double youngFraction = Clamp(config.rosetteYoungFraction, 0, 0.9), deadFraction = Clamp(config.rosetteDeadFraction, 0, 0.9);
      const double leafAge = youngFraction > 0 && fraction < youngFraction ? fraction / youngFraction : 1;
      const bool isDead = deadFraction > 0 && fraction > 1 - deadFraction;
      auto sizeAt = [&](double atAge) {
        double leafSize = config.leafSize * Mix(0.38, 1.0, ownAge(atAge)) * sizeScale * sizeFactor * formScale;
        if (leafAge < 1) leafSize *= Mix(0.25, 1, leafAge);
        return leafSize;
      };
      const double size = sizeAt(age);
      if (leafAge < 1) {
        pitch *= Mix(0.35, 1, leafAge);
        tint *= 1.1;
      }
      if (isDead) {
        // a dead leaf sinks and arches under its weight
        pitch = js::Min(1.5, pitch * (weightShare >= 1 ? 1.18 : Mix(1, 1.18, weightShare)));
        archUse *= weightShare >= 1 ? 1.6 : Mix(1, 1.6, weightShare);
      }
      const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(radial, js::Sin(pitch)), vector3::Scale(axis, js::Cos(pitch))));
      const Color keepColor = baseLeafColor;
      if (isDead) baseLeafColor = color3::Lerp(baseLeafColor, HexRgb(config.senescentColor.view()), 0.85);
      leafAgeNow = leafAge;
      const Vec3 wind = {0, 0.05, rosetteWindPhase + leafSource.nextSigned() * 0.35};
      auto linearError = [&](const Vec3& startBase, const Vec3& endBase, double startSize, double endSize) {
        double error = 0;
        for (int i = 0; i < 3; i++) error = js::Max(error, js::Abs(startBase[i] + (endBase[i] - startBase[i]) * age - basePoint[i]));
        return js::Max(error, js::Abs(startSize + (endSize - startSize) * age - size));
      };
      if (leafFrondMode != None) {
        std::vector<double> log;
        const DrawSource real = leafSource;
        leafSource.log = &log;
        MeshBuffer* keepBuffer = leaves;
        bladeContext.coilRows = (1 - 0.08) * initialCoil;
        MeshBuffer throwawayMesh;
        if (leafFrondMode == Sets) leaves = &throwawayMesh;
        emitFoliarOrgan(basePoint, direction, side, size, wind, 1, archUse, tint);
        if (leafFrondMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
        leaves = keepBuffer;
        leafSource = real;
        bladeContext.coilRows = 0;
        const Vec3 startBase = baseAt(0), endBase = baseAt(1);
        const double startSize = sizeAt(0), endSize = sizeAt(1);
        Organ organ;
        organ.base = {startBase, vector3::Sub(endBase, startBase)};
        organ.length = {startSize, endSize - startSize};
        organ.direction = direction;
        organ.side = side;
        organ.arch = archUse;
        organ.tint = tint;
        organ.wind = wind;
        organ.leafAge = leafAge;
        organ.color = baseLeafColor;
        organ.light = lightAt(basePoint);
        organ.hasDraws = true;
        organ.draws.assign(log.begin() + 1, log.end());
        organ.timeline = leafLife(log[0]);
        if (bornAge > 0) organ.life = LinearInAge{bornAge * yearsToMaturity, js::POSITIVE_INFINITY};
        if (linearError(startBase, endBase, startSize, endSize) > 1e-9) Trap(); // parametric organ not linear in age
        std::unique_ptr<OrganSet> newSet = LeafSetOf(*this, OrganKind::Frond, true);
        newSet->initialCoil = initialCoil;
        newSet->coilRows = (1 - 0.08) * initialCoil;
        std::vector<std::array<int, 6>> layout;
        std::array<int, 4> currentPinna{};
        auto onPinna = [&](int pinnaPair, int pinnaSide, int subPinna, int subSide) { currentPinna = {pinnaPair, pinnaSide, subPinna, subSide}; };
        auto onBlade = [&](double, int rows, int columns) { layout.push_back({currentPinna[0], currentPinna[1], currentPinna[2], currentPinna[3], rows, columns}); };
        OrganHooks organHooks;
        organHooks.onPinna = onPinna;
        organHooks.onBlade = onBlade;
        MeshBuffer scratch;
        EvalOrgan(*newSet, organ, 1, scratch, &organHooks);
        std::vector<int> key = {submergedLeaf ? 5 : 1};
        for (const auto& row : layout) key.insert(key.end(), row.begin(), row.end());
        OrganSet*& organSet = organSetsBy[key];
        if (!organSet) {
          newSet->layout = layout;
          organSet = newSet.get();
          bladeOrgans.push_back(std::move(newSet));
        }
        organSet->organs.push_back(std::move(organ));
      } else if (leafOrganMode != None) {
        struct Cap {
          double phase;
          int rows, columns;
        };
        std::optional<Cap> cap;
        std::vector<double> log;
        const DrawSource real = leafSource;
        leafSource.log = &log;
        bladeContext.coilRows = (1 - 0.08) * initialCoil;
        auto onBlade = [&](double phase, int rows, int columns) { cap = Cap{phase, rows, columns}; };
        bladeContext.onBlade = onBlade;
        MeshBuffer* keepBuffer = leaves;
        MeshBuffer throwawayMesh;
        if (leafOrganMode == Sets) leaves = &throwawayMesh;
        emitFoliarOrgan(basePoint, direction, side, size, wind, 1, archUse, tint);
        if (leafOrganMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
        leaves = keepBuffer;
        leafSource = real;
        bladeContext.onBlade = {};
        bladeContext.coilRows = 0;
        if (!cap) cap = Cap{0, 0, 0};
        const Vec3 startBase = baseAt(0), endBase = baseAt(1);
        const double startSize = sizeAt(0), endSize = sizeAt(1);
        Organ organ;
        organ.base = {startBase, vector3::Sub(endBase, startBase)};
        organ.length = {startSize, endSize - startSize};
        organ.direction = direction;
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
        organ.light = lightAt(basePoint);
        organ.phase = cap->phase;
        organ.timeline = leafLife(log[0]);
        if (bornAge > 0) organ.life = LinearInAge{bornAge * yearsToMaturity, js::POSITIVE_INFINITY};
        if (!organGpu) {
          organ.hasDraws = true;
          organ.draws.assign(log.begin() + 1, log.end());
        }
        if (linearError(startBase, endBase, startSize, endSize) > 1e-9) Trap();
        const std::vector<int> key = submergedLeaf ? std::vector<int>{3} : floatingLeaf ? std::vector<int>{4}
                                                                       : organGpu       ? std::vector<int>{0, cap->rows, cap->columns}
                                                                                        : std::vector<int>{2};
        OrganSet*& organSet = organSetsBy[key];
        if (!organSet) {
          std::unique_ptr<OrganSet> newSet = LeafSetOf(*this, OrganKind::Blade, false);
          newSet->gpu = organGpu;
          newSet->rows = organGpu ? cap->rows : 0;
          newSet->columns = organGpu ? cap->columns : 0;
          newSet->initialCoil = initialCoil;
          newSet->coilRows = (1 - 0.08) * initialCoil;
          organSet = newSet.get();
          bladeOrgans.push_back(std::move(newSet));
        }
        organSet->organs.push_back(std::move(organ));
      } else
        emitFoliarOrgan(basePoint, direction, side, size, wind, 1, archUse, tint);
      leafAgeNow = 1;
      baseLeafColor = keepColor;
      if (submergedLeaf || floatingLeaf) useLeafSettings(rosetteSettings);
    }
  };
  rosette(vector3::Scale(upAxis, taprootShoulder()), count, 0, spread.sizeScale);
  if (!organsOn || config.stolonCount <= 0) return;
  // stolons: each runs out over STOLON_RUN_SPAN of the time to maturity, then roots a daughter rosette at its tip
  PRNG stolonRandom(Nz(Hash32(config.seed, 0x73746c)));
  const double firstAzimuth = stolonRandom.range(0, js::PI * 2), stolonCount = Clamp(js::Round(config.stolonCount), 0, 12);
  const Color stolonColor = HexRgb(config.stolonColor.view());
  OrganSet* stolonSet = nullptr;
  for (double k = 0; k < stolonCount; k++) {
    const double emergence = js::Max(0, config.stolonEmergence) + k * js::Max(0, config.stolonInterval);
    if (emergence >= age) break;
    const double rooted = emergence + STOLON_RUN_SPAN, azimuth = firstAzimuth + k * 2.39996 + stolonRandom.nextSigned() * 0.3;
    const Vec3 radial = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
    const Vec3 side = vector3::Scale(vector3::Norm(vector3::Cross(upAxis, radial)), stolonRandom.next() < 0.5 ? -1 : 1);
    const double fullRun = js::Max(0.05, config.stolonLength) * stolonRandom.range(0.8, 1.2), runRate = fullRun / STOLON_RUN_SPAN;
    const Vec3 start = vector3::Scale(radial, config.crownRadius * 0.5);
    Organ organ;
    organ.position = start;
    organ.radial = radial;
    organ.side = side;
    organ.length = {-runRate * emergence, runRate};
    organ.fullRun = fullRun;
    organ.radius = js::Max(0.0005, config.stolonRadius);
    organ.color = stolonColor;
    organ.wind = {0, 0, rosetteWindPhase};
    organ.occlusion = Clamp(lightAt(start), 0.3, 1);
    organ.life = LinearInAge{emergence * yearsToMaturity, js::POSITIVE_INFINITY};
    if (!stolonSet) {
      auto newSet = std::make_unique<OrganSet>();
      newSet->kind = OrganKind::Stolon;
      newSet->years = yearsToMaturity;
      newSet->age = age;
      newSet->scene.upAxis = upAxis;
      stolonSet = newSet.get();
      bladeOrgans.push_back(std::move(newSet));
    }
    stolonSet->organs.push_back(organ);
    organTris += STOLON_STEPS * 2.0 * 8;
    if (rooted < age) {
      const Vec3 tip = vector3::AddScaled(vector3::AddScaled(start, radial, fullRun), side, STOLON_VEER * fullRun);
      rosette(tip, js::Max(3, js::Round(count * DAUGHTER_LEAF_SHARE)), rooted, DAUGHTER_LEAF_SCALE * spread.sizeScale);
    }
  }
}

// apical rosettes: each stem's crown (the plant's, its suckers')
// A shoot's catkins (staminate.layout Catkin), into their leaf set; catkinTemplate is reset by
// each foliage pass.
void Grower::emitCatkins(const Branch& onBranch, const std::vector<Node*>& onNodes, bool onShed) {
  // Catkins (staminate.layout Catkin): a spike of scales from 0 to 1 along +Z, its radius
  // staminateRadius of staminateLength; an instance a catkin, out for its weeks of the year.
  // Its colour is keyed as a leaf's is, the same at every key.
  auto catkinSet = [&]() -> LeafSet& {
    if (catkinTemplate < 0) {
      const Vec3 flowerColor = HexRgb(config.staminateColor.view());
      const double radiusRatio = Clamp(config.staminateRadius, 0.0008, 0.2) / Clamp(config.staminateLength, 0.004, 0.8);
      // a stalk under it (staminate.stalkLengthM), in catkin lengths
      const double stalkShare = Clamp(config.staminateStalkLength, 0, 0.3) / Clamp(config.staminateLength, 0.004, 0.8);
      auto keyedIn = [&](const Vec3& albedo, double shade) {
        Color color = Color::sized(9);
        for (int k = 0; k < 9; k++) color[k] = albedo[static_cast<size_t>(k % 3)] * shade;
        return color;
      };
      auto keyed = [&](double shade) { return keyedIn(flowerColor, shade); };
      LeafSet leafSet;
      for (size_t lod = 0; lod < std::size(CATKIN_LOD_SIDES); lod++) {
        const int sides = CATKIN_LOD_SIDES[lod], rings = CATKIN_LOD_RINGS[lod];
        MeshBuffer mesh;
        if (stalkShare > 0) {
          const Color stalkColor = keyedIn(HexRgb(config.stalkColor.view()), 1);
          const double stalkRadius = radiusRatio * CATKIN_STALK_RADIUS;
          for (int ring = 0; ring <= 1; ring++)
            for (int side = 0; side <= sides; side++) {
              const double angle = static_cast<double>(side) / sides * 2 * js::PI, along = ring * stalkShare;
              mesh.addVertex({js::Cos(angle) * stalkRadius, js::Sin(angle) * stalkRadius, along}, {js::Cos(angle), js::Sin(angle), 0}, static_cast<double>(side) / sides, 0, stalkColor,
                             {0, 0.5 * along / (1 + stalkShare), 0}, 0, 1);
            }
          const uint32_t stride = static_cast<uint32_t>(sides) + 1;
          for (uint32_t side = 0; side < static_cast<uint32_t>(sides); side++) {
            mesh.tri(side, side + 1, side + stride);
            mesh.tri(side + 1, side + stride + 1, side + stride);
          }
        }
        const uint32_t catkinStart = mesh.count;
        for (int ring = 0; ring <= rings; ring++) {
          const double along = static_cast<double>(ring) / rings;
          // a blunt spindle; at the full level its rings stand in and out, light and dark, as its scales do
          const bool scaled = lod == 0 && ring > 0 && ring < rings;
          const double radius = radiusRatio * js::Pow(js::Sin(js::PI * (0.05 + 0.9 * along)), 0.6) * (scaled ? (ring % 2 ? 1 + CATKIN_SCALE_RELIEF : 1 - CATKIN_SCALE_RELIEF) : 1);
          const Color color = keyed(scaled ? (ring % 2 ? 1.12 : 0.8) : 1);
          for (int side = 0; side <= sides; side++) {
            const double angle = static_cast<double>(side) / sides * 2 * js::PI;
            mesh.addVertex({js::Cos(angle) * radius, js::Sin(angle) * radius, stalkShare + along}, {js::Cos(angle), js::Sin(angle), 0}, static_cast<double>(side) / sides, along, color,
                           {0, 0.5 * (stalkShare + along) / (1 + stalkShare), 0}, 0, 1);
          }
        }
        const uint32_t stride = static_cast<uint32_t>(sides) + 1;
        for (uint32_t ring = 0; ring < static_cast<uint32_t>(rings); ring++)
          for (uint32_t side = 0; side < static_cast<uint32_t>(sides); side++) {
            const uint32_t corner = catkinStart + ring * stride + side;
            mesh.tri(corner, corner + 1, corner + stride);
            mesh.tri(corner + 1, corner + stride + 1, corner + stride);
          }
        leafSet.lods.push_back(std::move(mesh));
      }
      leafSet.needleWidth = 2 * Clamp(config.staminateRadius, 0.0008, 0.2);
      leafSet.heldOffGround = true;
      catkinTemplate = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
    }
    return leafSets[static_cast<size_t>(catkinTemplate)];
  };
  // A shoot's catkins: at its tip together (Terminal) or one at each of its last nodes
  // (Axillary), on a share of the shoots of a plant old enough to flower, each hanging
  // toward plumb by staminatePendulous.
  auto emit = [&](const Branch& branch, const std::vector<Node*>& nodes, bool shed) {
    if (config.staminateLayout != StaminateLayout::Catkin || branch.isAerial || nodes.size() < 2 || branch.deadFrom <= 1) return;
    if (branch.order == 0 && effectiveMaxOrder > 1) return;
    const double shootDraw = Hash32(branch.seed, 0x63746b) / 4294967296.0, share = Clamp(config.staminateShootShare, 0, 1);
    if (!(shootDraw < share)) return;
    // (the shoots come into flower one by one from 0.45 to 0.7 of the time to maturity, as the flowers do)
    const double floweringFrom = yearsToMaturity * (0.45 + 0.25 * shootDraw / share);
    const int count = static_cast<int>(Clamp(js::Round(config.staminateCount), 1, 24));
    const bool terminal = config.staminatePosition == StaminatePosition::Terminal;
    const double hang = Clamp(config.staminatePendulous, 0, 1) * js::Min(1, gravityScale);
    const double bloom = config.staminateBloomTime, shedTime = js::Max(bloom, config.staminateShedTime);
    const Timeline timeline{bloom - CATKIN_GROWING_SPAN, bloom, shedTime, shedTime + CATKIN_SHEDDING_SPAN};
    size_t nodeIndex = nodes.size() - 1;
    for (int k = 0; k < count; k++) {
      if (!terminal && k > 0) {
        if (nodeIndex < 2) break;
        nodeIndex--;
        while (nodeIndex > 1 && !nodes[nodeIndex]->isNode) nodeIndex--;
      }
      const Node& node = *nodes[nodeIndex];
      const bool now = !shed && node.formedAt <= ageYears && ageYears >= floweringFrom;
      if (playbackOn) {
        instanceSpan = playbackLife(intersectIntervals({js::Max(formedInterval(node)[0], floweringFrom), js::POSITIVE_INFINITY}, axisInterval(branch)), now);
        if (!instanceSpan) continue;
      } else {
        instanceSpan.reset();
        if (!now) continue;
      }
      tagInstances('C', {branch.seed, double(k)});
      const double azimuth = k * 2.39996 + Hash32(branch.seed, k, 0x63617a) / 4294967296.0 * 2 * js::PI;
      const Vec3 radial = vector3::RotAxis(node.normal, node.direction, azimuth);
      const double lean = !terminal ? CATKIN_AXIL_LEAN : IsNull(config.staminateTipLean) ? CATKIN_TIP_LEAN
                                                                                         : DegreesToRadians(Clamp(config.staminateTipLean, 0, 90));
      const Vec3 budDirection = vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(lean)), vector3::Scale(radial, js::Sin(lean))));
      Vec3 direction = vector3::Lerp(budDirection, gravityDirection, hang);
      direction = vector3::Len(direction) > 1e-6 ? vector3::Norm(direction) : budDirection;
      Vec3 frameX = vector3::Cross(direction, radial);
      frameX = vector3::Len(frameX) > 1e-6 ? vector3::Norm(frameX) : InitialNormal(direction);
      const Vec3 frameY = vector3::Cross(direction, frameX);
      const double length = Clamp(config.staminateLength, 0.004, 0.8) * (0.8 + 0.4 * (Hash32(branch.seed, k, 0x636c6e) / 4294967296.0));
      const double radius = instanceSpan ? playbackRadius(branch, node, *instanceSpan) : node.radius;
      // (a terminal one leaning less, the nearer the shoot's axis)
      const Vec3 position = vector3::AddScaled(node.position, radial, radius * 0.8 * (terminal ? js::Min(1, lean / CATKIN_TIP_LEAN) : 1));
      LeafSet& set = catkinSet();
      keepLeafRow(set, {position[0], position[1], position[2], frameX[0] * length, frameX[1] * length, frameX[2] * length, frameY[0] * length, frameY[1] * length, frameY[2] * length, direction[0] * length, direction[1] * length, direction[2] * length, 0, 0, 0, 0, 1, branch.order + 0.5, Clamp(node.occlusion, 0.22, 1.0), node.wind[0], node.wind[1], node.wind[2]}, timeline, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
    }
    instanceSpan.reset();
  };
  emit(onBranch, onNodes, onShed);
}

void Grower::apicalRosette() {
  catkinTemplate = -1;
  std::vector<Branch*> crownStems;
  for (Branch* branch : branches)
    if (branch == branches[0] || (branch->sucker && !branch->parentBranch)) crownStems.push_back(branch);
  LightKeys* crownLightKeys = nullptr;
  auto crownLight = [&]() -> LightKeys* {
    if (crownLightKeys) return crownLightKeys;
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
    keys->sunDirection = lighting.sun;
    keys->samples = lighting.samples;
    keys->sky = skyDirections;
    keys->skyFraction = skyFraction;
    keys->end = age;
    keys->last = static_cast<int>(keys->snaps.size());
    keys->snaps.push_back(foliage.leafAreaDensity);
    crownLightKeys = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return crownLightKeys;
  };
  for (Branch* trunkPointer : crownStems) {
    Branch& trunk = *trunkPointer;
    const std::optional<Sucker>& sucker = trunk.sucker;
    const double ownAge = sucker ? Clamp(age - sucker->emergence, 0, 1) : age, sizeScale = Mix(0.38, 1.0, ownAge);
    const double trunkLeafSize = config.leafSize * sizeScale;
    const Node& tip = *trunk.nodes.back();
    // (a sucker's crown its own: its stem's seed)
    const RosetteSpread spread(sucker ? trunk.seed : config.seed, config.rosetteIndividuality, config.rosetteStartDeg);
    const double count = js::Max(3, js::Round(14 * config.leafDensity * spread.countScale * (sucker ? Mix(0.55, 1, sucker->sizeFraction) : 1)));
    const DrawSource realLeafSource = leafSource;
    PRNG suckerRandom(Nz(Hash32(trunk.seed, 0x63726f)));
    if (sucker) leafSource = DrawSource::live(suckerRandom);
    const double divergenceAngle = DegreesToRadians(config.divAngle);
    const double droopMax = !IsNull(config.crownDroopDeg) ? DegreesToRadians(Clamp(config.crownDroopDeg, 20, 170)) : 1.32;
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
      double error = 0;
      for (int i = 0; i < 3; i++) error = js::Max(error, js::Abs(tipFrame.position[i] - tip.position[i]));
      error = js::Max(error, js::Max(vector3::Len(vector3::Sub(tipFrame.direction, tip.direction)), vector3::Len(vector3::Sub(tipFrame.normal, tip.normal))));
      if (error > 1e-12) Trap(); // crown anchor is not the trunk tip
      anchor = std::move(crownAnchor);
    }
    std::map<int, OrganSet*> crownSetsBy;
    const double crownInitialCoil = leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4;
    for (double k = 0; k < count; k++) {
      const double fraction = k / js::Max(1, count - 1);
      const bool isDead = deadFraction > 0 && fraction > 1 - deadFraction;
      const double azimuth = spread.startAzimuth + k * divergenceAngle;
      const Vec3 radial = vector3::RotAxis(tip.normal, tip.direction, azimuth);
      const Vec3 side = vector3::Norm(vector3::Cross(tip.direction, radial));
      const bool furled = k < js::Round(js::OrElse(config.furledLeaves, 0)) && leafSettings->leafComplexity == LeafComplexity::Simple;
      // a dead leaf hangs by its weight alone
      const double collapse = isDead ? Clamp(js::OrElse(config.deadLeafCollapse, 0), 0, 1) * weightShare : 0;
      const double hangingPitch = weightShare >= 1 ? js::Max(droopMax, 2.75) : Mix(droopMax, js::Max(droopMax, 2.75), weightShare);
      double pitch = isDead ? Mix(droopMax, hangingPitch, (fraction - (1 - deadFraction)) / deadFraction)
                            : Mix(0.28, droopMax, deadFraction > 0 ? fraction / (1 - deadFraction) : fraction);
      if (!isDead) pitch = spread.leafPitch(pitch, k);
      if (furled) pitch = 0.05 + 0.03 * k;
      if (collapse > 0) pitch = Mix(pitch, 2.85, collapse);
      const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(tip.direction, js::Cos(pitch)), vector3::Scale(radial, js::Sin(pitch))));
      struct Sheath {
        double length, radiusScale;
        Color color;
      };
      std::optional<Sheath> sheath;
      if (config.leafSheathLength > 0) {
        const double sheathLength = trunkLeafSize * config.leafSheathLength * Mix(0.6, 1, fraction), radiusScale = Mix(1.04, 1.18, fraction);
        const Color sheathColor = color3::Scale(color3::Lerp(HexRgb(config.sheathColor.view()), baseLeafColor, 0.35), 0.86 + 0.26 * JsMod(k * 0.618034, 1));
        sheath = Sheath{sheathLength, radiusScale, sheathColor};
        if (crownMode == None) SheathMesh(*leaves, frames(trunk.nodes), sheathLength, radiusScale, azimuth, sheathColor);
      }
      const Color keepColor = baseLeafColor;
      if (isDead) baseLeafColor = color3::Lerp(baseLeafColor, HexRgb(config.senescentColor.view()), 0.85);
      const double leafSize = trunkLeafSize * Mix(0.72, 1.05, fraction) * spread.sizeScale * spread.leafSize(k);
      // staggered down the stem, the outer leaves lowest
      const double drop = Clamp(config.crownLeafStagger, 0, 0.6) * fraction;
      const Vec3 leafBase = vector3::AddScaled(vector3::AddScaled(tip.position, radial, tip.radius * 0.5), tip.direction, -drop * leafSize);
      if (driedLeafFell(leafBase)) {
        baseLeafColor = keepColor;
        continue;
      }
      const double leafArch = furled ? 0 : config.bladeArch * Mix(0.65, 1.2, fraction) * (isDead ? 0.3 * (1 - collapse) : 1);
      leafFurl = furled ? 1 : 0;
      leafWilt = collapse;
      if (crownMode != None) {
        std::vector<double> log;
        const DrawSource real = leafSource;
        struct Cap {
          double phase;
          int rows, columns;
        };
        std::optional<Cap> cap;
        leafSource.log = &log;
        bladeContext.coilRows = (1 - 0.08) * crownInitialCoil;
        std::vector<std::array<int, 6>> layout;
        std::optional<std::array<int, 4>> currentPinna;
        auto onPinna = [&](int pinnaPair, int pinnaSide, int subPinna, int subSide) { currentPinna = std::array<int, 4>{pinnaPair, pinnaSide, subPinna, subSide}; };
        auto onBlade = [&](double phase, int rows, int columns) {
          if (!cap) cap = Cap{phase, rows, columns};
          if (currentPinna) layout.push_back({(*currentPinna)[0], (*currentPinna)[1], (*currentPinna)[2], (*currentPinna)[3], rows, columns});
        };
        bladeContext.onPinna = onPinna;
        bladeContext.onBlade = onBlade;
        MeshBuffer* keepBuffer = leaves;
        MeshBuffer throwawayMesh;
        if (crownMode == Sets) leaves = &throwawayMesh;
        if (sheath) SheathMesh(*leaves, frames(trunk.nodes), sheath->length, sheath->radiusScale, azimuth, sheath->color);
        emitFoliarOrgan(leafBase, direction, side, leafSize, tip.wind, 1, leafArch);
        if (crownMode == Sets) organTris += static_cast<double>(leaves->indices.size()) / 3;
        leaves = keepBuffer;
        leafSource = real;
        bladeContext.onBlade = {};
        bladeContext.onPinna = {};
        bladeContext.coilRows = 0;
        const double fullSize = leafSize / sizeScale, emergence = sucker ? sucker->emergence : 0;
        Organ organ;
        organ.crown = Organ::Crown{azimuth, pitch, drop};
        organ.length = {fullSize * (0.38 - 0.62 * emergence), fullSize * 0.62};
        organ.arch = leafArch;
        organ.tint = 1;
        organ.order = 1;
        organ.leafAge = 1;
        organ.color = baseLeafColor;
        organ.light = lightAt(leafBase);
        organ.hasDraws = true;
        organ.draws.assign(log.begin() + 1, log.end());
        organ.timeline = leafLife(log[0]);
        organ.furl = leafFurl;
        organ.wilt = leafWilt;
        if (sheath)
          organ.sheath = OrganSheath{{sheath->length / sizeScale * (0.38 - 0.62 * emergence), sheath->length / sizeScale * 0.62}, sheath->radiusScale, sheath->color};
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
          newSet->initialCoil = crownInitialCoil;
          newSet->coilRows = (1 - 0.08) * crownInitialCoil;
          organSet = newSet.get();
          bladeOrgans.push_back(std::move(newSet));
        }
        organSet->organs.push_back(std::move(organ));
      } else
        emitFoliarOrgan(leafBase, direction, side, leafSize, tip.wind, 1, leafArch);
      leafFurl = 0;
      leafWilt = 0;
      baseLeafColor = keepColor;
    }
    leafSource = realLeafSource;
  }
  // the crown stems' cones (a cycad's)
  for (Branch* stem : crownStems) {
    setCar(carOf(stem));
    if (!skipCluster(*stem)) emitCatkins(*stem, stem->nodes, false);
  }
  setCar(-1);
}

// leaves on the axes
void Grower::axisFoliage() {
  catkinTemplate = -1;
  const bool isRibbed = config.crossSectionMode == CrossSection::Ribbed;
  const bool isCladode = config.crossSectionMode == CrossSection::CladodeFlat;
  const bool isPinnateNow = false;
  (void)isPinnateNow;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  auto inParent = [&](const Branch& branch, const Vec3& point, const std::optional<Span>& life) {
    if (!branch.parentBranch) return false;
    const Branch& parent = *branch.parentBranch;
    const Node& parentNode = *(branch.parentIndex < static_cast<int>(parent.nodes.size()) ? parent.nodes : parent.nodesAll)[static_cast<size_t>(branch.parentIndex)];
    const Vec3 offset = vector3::Sub(point, parentNode.position);
    const Vec3 radial = vector3::Sub(offset, vector3::Scale(parentNode.direction, vector3::Dot(offset, parentNode.direction)));
    const double parentRadius = life ? playbackRadius(parent, parentNode, *life) : parentNode.radius;
    return vector3::Len(radial) < parentRadius * (isRibbed ? 1 + config.ribDepth : 1.02) && js::Abs(vector3::Dot(offset, parentNode.direction)) < parentRadius * 3;
  };
  // a needle from base to tip, flat across widthAxis and depthAxis
  struct Needle {
    Vec3 base, tip, widthAxis, depthAxis;
  };
  // needles drawn at a level: every `every`th kept, each widened as much (but kept no wider
  // than NEEDLE_LOD_MAX_HALF_WIDTH of needleLength), a flat blade from NEEDLE_BLADE_STEP on
  auto needleSpikes = [](const std::vector<Needle>& needles, double needleLength, double halfWidth, const Color& baseColor, const Color& tipColor, int every) {
    MeshBuffer lodMesh;
    const int keepEvery = static_cast<int>(js::Max(1, js::Min(every, js::Floor(NEEDLE_LOD_MAX_HALF_WIDTH * needleLength / halfWidth))));
    const double spikeWidth = halfWidth * keepEvery * (every >= NEEDLE_BLADE_STEP ? NEEDLE_BLADE_COVER : NEEDLE_SPIKE_COVER);
    for (size_t q = 0; q < needles.size(); q += static_cast<size_t>(keepEvery)) {
      const Needle& needle = needles[q];
      if (every >= NEEDLE_BLADE_STEP) {
        // two triangles back to back, each kept needle's a quarter turn from the last's
        const Vec3& across = (q / static_cast<size_t>(keepEvery)) % 2 == 0 ? needle.widthAxis : needle.depthAxis;
        const Vec3 left = vector3::AddScaled(needle.base, across, spikeWidth), right = vector3::AddScaled(needle.base, across, -spikeWidth);
        const Vec3 faceNormal = vector3::Norm(vector3::Cross(vector3::Sub(right, left), vector3::Sub(needle.tip, left)));
        for (const double facing : {1.0, -1.0}) {
          const Vec3 normal = vector3::Scale(faceNormal, facing);
          const uint32_t firstVertex = lodMesh.addVertex(facing > 0 ? left : right, normal, 0, 0, baseColor, {0, 0, 0}, 0, 1);
          lodMesh.addVertex(facing > 0 ? right : left, normal, 1, 0, baseColor, {0, 0, 0}, 0, 1);
          lodMesh.addVertex(needle.tip, normal, 0.5, 1, tipColor, {0, 0.15, 0}, 0, 1);
          lodMesh.tri(firstVertex, firstVertex + 1, firstVertex + 2);
        }
        continue;
      }
      const Vec3 ring[4] = {vector3::AddScaled(needle.base, needle.widthAxis, spikeWidth), vector3::AddScaled(needle.base, needle.depthAxis, spikeWidth * 0.7), vector3::AddScaled(needle.base, needle.widthAxis, -spikeWidth),
                            vector3::AddScaled(needle.base, needle.depthAxis, -spikeWidth * 0.7)};
      // a four-sided spike of five vertices: the ring's normals out from the needle's axis
      const Vec3 ringNormals[4] = {needle.widthAxis, needle.depthAxis, vector3::Scale(needle.widthAxis, -1), vector3::Scale(needle.depthAxis, -1)};
      const uint32_t firstVertex = lodMesh.addVertex(ring[0], ringNormals[0], 0, 0, baseColor, {0, 0, 0}, 0, 1);
      for (int corner = 1; corner < 4; corner++) lodMesh.addVertex(ring[corner], ringNormals[corner], corner % 2, 0, baseColor, {0, 0, 0}, 0, 1);
      const uint32_t tipVertex = lodMesh.addVertex(needle.tip, vector3::Norm(vector3::Sub(needle.tip, needle.base)), 0.5, 1, tipColor, {0, 0.15, 0}, 0, 1);
      for (uint32_t corner = 0; corner < 4; corner++) lodMesh.tri(firstVertex + corner, firstVertex + (corner + 1) % 4, tipVertex);
    }
    return lodMesh;
  };
  // needles
  PRNG needleRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x2545F491));
  std::map<const Params*, std::map<std::pair<int, double>, int>> needleTemplateCache;
  auto needleTemplate = [&](const Params& settings, double segmentLength, int radiusBin, double sizeScale) -> int {
    auto& key = needleTemplateCache[&settings];
    auto found = key.find({radiusBin, sizeScale});
    if (found != key.end()) return found->second;
    if (settings.scaleShootWidth > 0) {
      // scale leaves: the shoot and the scales pressed to it as one cord from 0 to 1 along +Z,
      // wide along X and thinned along Y by the spray's flatness, its rings in and out as
      // the scales overlap
      const double halfWide = 0.5 * settings.scaleShootWidth * sizeScale / segmentLength, halfThin = halfWide * (1 - SCALE_SHOOT_THINNING * Clamp(settings.sprayFlatness, 0, 1));
      const double scaleRows = js::Max(2, js::Round(settings.needlesPerM * segmentLength / SCALES_PER_ROW));
      // the branchlets off it (scaleBranchletDensity): their count, length and rows of scales
      const double branchletCount = js::Max(0, js::Round(settings.scaleBranchletDensity * segmentLength)), branchletLength = settings.scaleBranchletLength * sizeScale / segmentLength;
      const double branchletRows = js::Max(1, js::Round(settings.needlesPerM * settings.scaleBranchletLength * sizeScale / SCALES_PER_ROW));
      const double branchletAngle = DegreesToRadians(settings.scaleBranchletAngle), flatness = Clamp(settings.sprayFlatness, 0, 1);
      LeafSet leafSet;
      for (size_t lod = 0; lod < std::size(NEEDLE_LOD_STEPS); lod++) {
        const int sides = SCALE_SHOOT_LOD_SIDES[std::min(lod, std::size(SCALE_SHOOT_LOD_SIDES) - 1)];
        const int rings = lod == 0 ? static_cast<int>(js::Min(SCALE_SHOOT_RINGS_MAX, 2 * scaleRows)) : (lod == 1 ? 2 : 1);
        MeshBuffer mesh;
        for (int ring = 0; ring <= rings; ring++) {
          const double along = static_cast<double>(ring) / rings;
          const bool relief = lod == 0 && rings > 2;
          const double swell = relief ? (ring % 2 ? 1 + SCALE_SHOOT_RELIEF : 1 - SCALE_SHOOT_RELIEF) : 1;
          const Color color = color3::Scale(baseLeafColor, relief ? (ring % 2 ? 1.08 : 0.8) : 0.94);
          for (int side = 0; side <= sides; side++) {
            const double angle = static_cast<double>(side) / sides * 2 * js::PI;
            mesh.addVertex({js::Cos(angle) * halfWide * swell, js::Sin(angle) * halfThin * swell, along}, vector3::Norm({js::Cos(angle) * halfThin, js::Sin(angle) * halfWide, 0}), static_cast<double>(side) / sides, along,
                           color, {0, 0, 0}, 0, 1);
          }
        }
        const uint32_t stride = static_cast<uint32_t>(sides) + 1;
        for (uint32_t ring = 0; ring < static_cast<uint32_t>(rings); ring++)
          for (uint32_t side = 0; side < static_cast<uint32_t>(sides); side++) {
            const uint32_t corner = ring * stride + side;
            mesh.tri(corner, corner + 1, corner + stride);
            mesh.tri(corner + 1, corner + stride + 1, corner + stride);
          }
        // branchlets alternately either side: in the spray's plane (x) as far as it is flat, else
        // turned round by the golden angle; a cord tapering to its tip, a flat strip from the third
        // level on (so a distant spray keeps its cover)
        for (double branchlet = 0; branchlet < branchletCount; branchlet++) {
          const double turn = branchlet * 2.39996, facing = JsMod(branchlet, 2) < 1 ? 1 : -1;
          const Vec3 round = {js::Cos(turn), js::Sin(turn), 0};
          const Vec3 out = vector3::Norm(vector3::Lerp(round, {facing, 0, 0}, flatness));
          const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale({0, 0, 1}, js::Cos(branchletAngle)), vector3::Scale(out, js::Sin(branchletAngle))));
          const Vec3 thinAxis = vector3::Norm(vector3::Cross(direction, out)), wideAxis = vector3::Cross(thinAxis, direction);
          const Vec3 base = {0, 0, (branchlet + 0.5) / branchletCount};
          const double baseWide = halfWide * SCALE_BRANCHLET_GIRTH, baseThin = halfThin * SCALE_BRANCHLET_GIRTH;
          const uint32_t first = mesh.count;
          if (lod >= 2) {
            const Vec3 tip = vector3::AddScaled(base, direction, branchletLength), normal = thinAxis;
            const Color color = color3::Scale(baseLeafColor, 0.94);
            mesh.addVertex(vector3::AddScaled(base, wideAxis, -baseWide), normal, 0, 0, color, {0, 0, 0}, 0, 1);
            mesh.addVertex(vector3::AddScaled(base, wideAxis, baseWide), normal, 1, 0, color, {0, 0, 0}, 0, 1);
            mesh.addVertex(vector3::AddScaled(tip, wideAxis, -baseWide * SCALE_BRANCHLET_TIP), normal, 0, 1, color, {0, 0, 0}, 0, 1);
            mesh.addVertex(vector3::AddScaled(tip, wideAxis, baseWide * SCALE_BRANCHLET_TIP), normal, 1, 1, color, {0, 0, 0}, 0, 1);
            mesh.tri(first, first + 1, first + 2);
            mesh.tri(first + 1, first + 3, first + 2);
            continue;
          }
          const int branchletRings = lod == 0 ? static_cast<int>(js::Min(SCALE_BRANCHLET_RINGS_MAX, js::Max(2, 2 * branchletRows))) : 1;
          for (int ring = 0; ring <= branchletRings; ring++) {
            const double along = static_cast<double>(ring) / branchletRings;
            const bool relief = lod == 0 && branchletRings > 2;
            const double swell = (relief ? (ring % 2 ? 1 + SCALE_SHOOT_RELIEF : 1 - SCALE_SHOOT_RELIEF) : 1) * Mix(1, SCALE_BRANCHLET_TIP, along);
            const Color color = color3::Scale(baseLeafColor, relief ? (ring % 2 ? 1.08 : 0.8) : 0.94);
            const Vec3 centre = vector3::AddScaled(base, direction, along * branchletLength);
            for (int side = 0; side <= sides; side++) {
              const double angle = static_cast<double>(side) / sides * 2 * js::PI;
              const Vec3 point = vector3::Add(centre, vector3::Add(vector3::Scale(wideAxis, js::Cos(angle) * baseWide * swell), vector3::Scale(thinAxis, js::Sin(angle) * baseThin * swell)));
              const Vec3 normal = vector3::Norm(vector3::Add(vector3::Scale(wideAxis, js::Cos(angle) * baseThin), vector3::Scale(thinAxis, js::Sin(angle) * baseWide)));
              mesh.addVertex(point, normal, static_cast<double>(side) / sides, along, color, {0, 0, 0}, 0, 1);
            }
          }
          for (uint32_t ring = 0; ring < static_cast<uint32_t>(branchletRings); ring++)
            for (uint32_t side = 0; side < static_cast<uint32_t>(sides); side++) {
              const uint32_t corner = first + ring * stride + side;
              mesh.tri(corner, corner + 1, corner + stride);
              mesh.tri(corner + 1, corner + stride + 1, corner + stride);
            }
        }
        leafSet.lods.push_back(std::move(mesh));
      }
      leafSet.needleWidth = settings.scaleShootWidth * sizeScale;
      leafSet.needlesPerInstance = static_cast<int>(scaleRows * SCALES_PER_ROW + branchletCount * branchletRows * SCALES_PER_ROW);
      leafSet.heldOffGround = true;
      const int id = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
      key[{radiusBin, sizeScale}] = id;
      return id;
    }
    const double stemRadius = 0.0015 * js::Pow(2, radiusBin / 2.0) / segmentLength;
    const double needleLength = settings.leafSize * sizeScale / segmentLength, halfWidth = needleLength * js::Max(0.02, settings.laminaAspect) * 0.5;
    const double sites = js::Max(1, js::Round(settings.needlesPerM * segmentLength / js::Max(1, js::Round(settings.fascicleSize))));
    const double fascicleSize = js::Max(1, js::Round(settings.fascicleSize));
    const double needleAngle = DegreesToRadians(settings.needleAngleDeg);
    PRNG templateRandom(js::ToUint32(static_cast<double>(0x2545F491 ^ js::Imul(radiusBin + 64, static_cast<int32_t>(0x9E3779B1u)))));
    const Color baseColor = color3::Scale(baseLeafColor, 0.78), tipColor = color3::Scale(baseLeafColor, 1.08);
    std::vector<Needle> needles;
    for (double k = 0; k < sites; k++) {
      const double z = (k + 0.5) / sites, azimuth = k * 2.39996;
      const Vec3 radial = {js::Cos(azimuth), js::Sin(azimuth), 0}, tangent = {-js::Sin(azimuth), js::Cos(azimuth), 0};
      for (double fascicleIndex = 0; fascicleIndex < fascicleSize; fascicleIndex++) {
        const double tilt = needleAngle + templateRandom.nextSigned() * 0.12;
        Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale({0, 0, 1}, js::Cos(tilt)), vector3::Scale(radial, js::Sin(tilt))));
        if (fascicleSize > 1) {
          // a fascicle: its needles leave one point, each leaning off the bundle's axis, the
          // bundle turned about that axis from one site to the next
          const double turn = k * 1.9 + (fascicleIndex / fascicleSize) * js::PI * 2;
          const Vec3 lean = vector3::Add(vector3::Scale(tangent, js::Cos(turn)), vector3::Scale(vector3::Cross(direction, tangent), js::Sin(turn)));
          direction = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(FASCICLE_SPREAD_RAD)), vector3::Scale(lean, js::Sin(FASCICLE_SPREAD_RAD))));
        }
        const double length = needleLength * (1 + templateRandom.nextSigned() * 0.12);
        const Vec3 base = vector3::AddScaled({0, 0, z}, radial, stemRadius * 0.9), tipPoint = vector3::AddScaled(base, direction, length);
        needles.push_back({base, tipPoint, vector3::Norm(vector3::Cross(direction, radial)), vector3::Norm(vector3::Cross(direction, vector3::Norm(vector3::Cross(direction, radial))))});
      }
    }
    LeafSet leafSet;
    for (const int lodStep : NEEDLE_LOD_STEPS) leafSet.lods.push_back(needleSpikes(needles, needleLength, halfWidth, baseColor, tipColor, lodStep));
    leafSet.needleWidth = 2 * halfWidth * segmentLength;
    leafSet.needlesPerInstance = static_cast<int>(sites * fascicleSize);
    leafSet.heldOffGround = true;
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(leafSet));
    key[{radiusBin, sizeScale}] = id;
    return id;
  };
  auto pushNeedles = [&](const Params& settings, double segmentLength, const Vec3& position, const Vec3& direction, const Vec3& referenceNormal, double radius, const Vec3& wind,
                         double order) {
    const int radiusBin = static_cast<int>(Clamp(js::Round(2 * js::Log2(js::Max(radius, 0.0015) / 0.0015)), 0, 16));
    const double sizeScale = shownNow || !instanceSpan ? leafAgeScale : js::Round(Mix(0.38, 1, Clamp((*instanceSpan)[0] / yearsToMaturity, 0.08, 1)) * 20) / 20;
    LeafSet& set = leafSets[static_cast<size_t>(needleTemplate(settings, segmentLength, radiusBin, sizeScale))];
    // (a flat spray lies level: its wide way square to the shoot and to plumb, as far as its flatness goes)
    const double flatness = settings.scaleShootWidth > 0 ? Clamp(settings.sprayFlatness, 0, 1) : 0;
    const Vec3 level = vector3::Cross(direction, upAxis);
    const Vec3 turnFrom = flatness > 0 && vector3::Len(level) > 1e-3 ? vector3::Norm(level) : vector3::Perp(referenceNormal, direction);
    const Vec3 frameX = vector3::Norm(vector3::RotAxis(turnFrom, direction, needleRandom.range(0, 6.28) * (1 - flatness)));
    const Vec3 frameY = vector3::Cross(direction, frameX);
    const double occlusion = Clamp(instanceLight(position), 0.22, 1.0);
    const double normalBias = leafSettings->normalBias * 0.5, tint = (1 + needleRandom.nextSigned() * 0.08) * LeafTone(config).brightness(position, direction);
    keepLeafRow(set, {position[0], position[1], position[2], frameX[0] * segmentLength, frameX[1] * segmentLength, frameX[2] * segmentLength, frameY[0] * segmentLength, frameY[1] * segmentLength, frameY[2] * segmentLength, direction[0] * segmentLength, direction[1] * segmentLength, direction[2] * segmentLength, 0, 0, 0, normalBias, tint, order, occlusion, wind[0], wind[1], wind[2]}, instanceTimeline, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
    if (shownNow) leafCount += set.needlesPerInstance;
  };
  auto emitNeedles = [&](Branch& branch, const Params& settings, const std::vector<Node*>& nodes, bool shed) {
    const double segmentLength = js::Max(0.005, settings.needleSegmentLength);
    std::vector<double> cumulativeLength = {0};
    for (size_t i = 1; i < nodes.size(); i++) cumulativeLength.push_back(cumulativeLength[i - 1] + vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position)));
    const double total = cumulativeLength.back(), startDistance = branch.length * settings.foliageStart, step = segmentLength;
    const double segmentCount = js::Max(0, js::Floor((total - startDistance) / segmentLength) + 1);
    size_t j = 1;
    for (double segment = 0; segment < segmentCount; segment++) {
      const double sampleDistance = startDistance + segment * step;
      while (j < nodes.size() - 1 && cumulativeLength[j] < sampleDistance) j++;
      const Node& node = *nodes[j];
      const double juvenileFraction = 0.35 + 0.65 * (Hash32(branch.seed, segment, 0x6a756e) / 4294967296.0);
      const bool coarse = branch.internode >= shortestInternode * 1.5;
      bool now = !shed && leafState(branch, node, ageYears) >= 2;
      if (!shed && !now) {
        const double crownTime = node.crownTime;
        now = coarse && ageYears < branch.bareFrom && node.formedAt <= ageYears && crownTime > ageYears && crownTime != js::POSITIVE_INFINITY && ageYears < node.formedAt + js::Min(crownTime - node.formedAt, juvenileYears) * juvenileFraction;
      }
      std::optional<Span> life;
      const double segmentFraction = Clamp((sampleDistance - cumulativeLength[j - 1]) / js::Max(1e-9, cumulativeLength[j] - cumulativeLength[j - 1]), 0, 1);
      if (playbackOn) {
        const Span tip = tipInterval(branch, *nodes[j - 1], node, segmentFraction);
        const Span young = bareCut(branch, coarse ? joinIntervals(tip, beforeKids(branch, static_cast<int>(j), tip)) : tip);
        life = playbackLife(joinIntervals(joinIntervals(young, leafingInterval(branch, node, false)), coarse ? juvenileInterval(branch, static_cast<int>(j), node, juvenileFraction) : NONE), now);
        if (!life) continue;
      } else if (!now)
        continue;
      needleRandom.setState(Nz(Hash32(branch.seed, segment, 0x6e6564)));
      tagInstances('N', {branch.seed, segment});
      const Node &previousNode = *nodes[j - 1], &nextNode = *nodes[j];
      const double t = segmentFraction;
      const Vec3 position = vector3::Lerp(previousNode.position, nextNode.position, t), direction = vector3::Norm(vector3::Lerp(previousNode.direction, nextNode.direction, t));
      const double sampleFraction = sampleDistance / branch.length;
      if (previousNode.inWood && nextNode.inWood) continue;
      if (sampleFraction >= branch.deadFrom ? !keepsDeadLeaves(branch, segment) : diedBack(settings, branch, sampleFraction)) continue;
      const std::optional<Timeline> timeline = leafLife(needleRandom.next());
      instanceTimeline = timeline ? *timeline : ALWAYS;
      instanceSpan = life;
      shownNow = now;
      const double radius = now ? Mix(previousNode.radius, nextNode.radius, t) : Mix(playbackRadius(branch, previousNode, *life), playbackRadius(branch, nextNode, *life), t);
      pushNeedles(settings, segmentLength, position, direction, previousNode.normal, radius, previousNode.wind, branch.order + 0.5);
      instanceSpan.reset();
      shownNow = true;
    }
  };
  // armature on the wood: stipular spines flanking each bud, prickles scattered on the bark
  enum class Armature { StipularSpine,
                        Prickle };
  std::map<std::tuple<const Params*, Armature, double, double>, int> armatureTemplateCache;
  // (a hooked spine: its cone curved over `hook` rad toward the stem's base, -Y in its frame;
  // lengthScale: its instances' longest length over the armature's own)
  auto armatureTemplate = [&](const Params& settings, Armature kind, double hook = 0, double lengthScale = 1) -> int {
    auto found = armatureTemplateCache.find({&settings, kind, hook, lengthScale});
    if (found != armatureTemplateCache.end()) return found->second;
    const double baseRadius = kind == Armature::Prickle ? ARMATURE_PRICKLE_BASE : ARMATURE_SPINE_BASE;
    const Color baseColor = HexRgb(settings.armatureColor.view()), tipColor = color3::Scale(baseColor, 0.72);
    auto cone = [&](int sides) {
      MeshBuffer coneMesh;
      const Vec3 tip = {0, 0, 1};
      for (int side = 0; side < sides; side++) {
        const double startAngle = side * 2 * js::PI / sides, endAngle = (side + 1) * 2 * js::PI / sides;
        const Vec3 edgeStart = {js::Cos(startAngle) * baseRadius, js::Sin(startAngle) * baseRadius, 0}, edgeEnd = {js::Cos(endAngle) * baseRadius, js::Sin(endAngle) * baseRadius, 0};
        const Vec3 normal = vector3::Norm(vector3::Cross(vector3::Sub(edgeEnd, edgeStart), vector3::Sub(tip, edgeStart)));
        const uint32_t firstVertex = coneMesh.addVertex(edgeStart, normal, 0, 0, baseColor, {0, 0, 0}, 0, 1);
        coneMesh.addVertex(edgeEnd, normal, 1, 0, baseColor, {0, 0, 0}, 0, 1);
        coneMesh.addVertex(tip, normal, 0.5, 1, tipColor, {0, 0, 0}, 0, 1);
        coneMesh.tri(firstVertex, firstVertex + 1, firstVertex + 2);
      }
      return coneMesh;
    };
    // a hooked cone: rings along an arc of unit length turning `hook` rad, narrowing to the tip
    auto hookedCone = [&](int sides) {
      MeshBuffer coneMesh;
      const int rings = ARMATURE_HOOK_RINGS;
      auto along = [&](double t) { return Vec3{0, -(1 - js::Cos(hook * t)) / hook, js::Sin(hook * t) / hook}; };
      auto tangent = [&](double t) { return Vec3{0, -js::Sin(hook * t), js::Cos(hook * t)}; };
      for (int ring = 0; ring <= rings; ring++) {
        const double t = static_cast<double>(ring) / rings;
        const Vec3 centre = along(t), forward = tangent(t), upward = {0, forward[2], -forward[1]};
        const Color ringColor = color3::Lerp(baseColor, tipColor, t);
        for (int side = 0; side <= sides; side++) {
          const double angle = side * 2 * js::PI / sides;
          const Vec3 out = vector3::Add(vector3::Scale({1, 0, 0}, js::Cos(angle)), vector3::Scale(upward, js::Sin(angle)));
          // (the cone's flank leaning toward its tip by its taper)
          const Vec3 normal = vector3::Norm(vector3::AddScaled(out, forward, baseRadius));
          coneMesh.addVertex(vector3::AddScaled(centre, out, baseRadius * (1 - t)), normal, side / static_cast<double>(sides), t, ringColor, {0, 0, 0}, 0, 1);
        }
      }
      for (int ring = 0; ring < rings; ring++)
        for (int side = 0; side < sides; side++) {
          const uint32_t first = static_cast<uint32_t>(ring * (sides + 1) + side), next = first + static_cast<uint32_t>(sides + 1);
          coneMesh.tri(first, first + 1, next + 1);
          coneMesh.tri(first, next + 1, next);
        }
      return coneMesh;
    };
    LeafSet leafSet;
    leafSet.isWood = true;
    for (const int sides : ARMATURE_LOD_SIDES) leafSet.lods.push_back(hook > 0 ? hookedCone(sides) : cone(sides));
    leafSet.needleWidth = 2 * baseRadius * (kind == Armature::Prickle ? settings.prickleLength : settings.stipularSpineLength) * lengthScale;
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(leafSet));
    armatureTemplateCache[{&settings, kind, hook, lengthScale}] = id;
    return id;
  };
  auto pushArmature = [&](LeafSet& set, const Vec3& position, const Vec3& direction, const Vec3& radial, double length, const Vec3& wind, double order, double occlusion) {
    const Vec3 frameX = vector3::Norm(vector3::Cross(direction, radial)), frameY = vector3::Cross(direction, frameX);
    keepLeafRow(set, {position[0], position[1], position[2], frameX[0] * length, frameX[1] * length, frameX[2] * length, frameY[0] * length, frameY[1] * length, frameY[2] * length, direction[0] * length, direction[1] * length, direction[2] * length, 0, 0, 0, 0, 1, order, occlusion, wind[0], wind[1], wind[2]}, ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
  };
  // the armature borne from a node's forming until its axis goes; false when it is not shown
  auto armatureLife = [&](const Branch& branch, const Node& node, bool shed) {
    const bool now = !shed && node.formedAt <= ageYears;
    if (playbackOn) {
      instanceSpan = playbackLife(intersectIntervals({formedInterval(node)[0], js::POSITIVE_INFINITY}, axisInterval(branch)), now);
      return instanceSpan.has_value();
    }
    instanceSpan.reset();
    return now;
  };
  auto emitArmature = [&](const Branch& branch, const Params& settings, const std::vector<Node*>& nodes, bool shed) {
    if (settings.stipularSpineLength <= 0 && (settings.prickleDensity <= 0 || settings.prickleLength <= 0)) return;
    const double order = branch.order + 0.5;
    auto barkRadius = [&](const Node& node) { return instanceSpan ? playbackRadius(branch, node, *instanceSpan) : node.radius; };
    auto outward = [](const Vec3& axis, const Vec3& radial, double angle) {
      return vector3::Norm(vector3::Add(vector3::Scale(axis, js::Cos(angle)), vector3::Scale(radial, js::Sin(angle))));
    };
    if (settings.stipularSpineLength > 0) {
      // the pair: the first spine on the bud's one side, the second (secondSpineLengthRatio
      // as long, 0: none) on its other, each its own hook; one template when they curve alike
      const double firstHook = DegreesToRadians(Clamp(settings.stipularSpineHookDeg, 0, 180));
      const double secondRatio = Clamp(settings.secondSpineLength, 0, 2);
      const double secondHook = IsNull(settings.secondSpineHookDeg) ? firstHook : DegreesToRadians(Clamp(settings.secondSpineHookDeg, 0, 180));
      const bool sharedTemplate = secondHook == firstHook;
      const int firstId = armatureTemplate(settings, Armature::StipularSpine, firstHook, sharedTemplate ? js::Max(1, secondRatio) : 1);
      const int secondId = sharedTemplate ? firstId : armatureTemplate(settings, Armature::StipularSpine, secondHook, js::Max(1e-3, secondRatio));
      const double angle = DegreesToRadians(settings.stipularSpineAngleDeg);
      for (size_t i = 1; i < nodes.size(); i++) {
        const Node& node = *nodes[i];
        if (!node.isNode || !armatureLife(branch, node, shed)) continue;
        tagInstances('A', {branch.seed, double(i)});
        const double radius = barkRadius(node);
        const std::vector<double> budAzimuths = budsOf(node).empty() ? std::vector<double>{0} : std::vector<double>(budsOf(node).begin(), budsOf(node).end());
        for (size_t bud = 0; bud < budAzimuths.size(); bud++)
          for (const double side : {-1.0, 1.0}) {
            if (side > 0 && !(secondRatio > 0)) continue;
            const double azimuth = budAzimuths[bud] + side * STIPULE_AZIMUTH_OFFSET;
            double length = settings.stipularSpineLength * (0.85 + 0.3 * (Hash32(branch.seed, i, bud, side, 0x737470) / 4294967296.0));
            if (side > 0 && secondRatio != 1) length *= secondRatio;
            const Vec3 radial = vector3::RotAxis(node.normal, node.direction, azimuth);
            LeafSet& set = leafSets[static_cast<size_t>(side > 0 ? secondId : firstId)];
            pushArmature(set, vector3::AddScaled(node.position, radial, radius * 0.9), outward(node.direction, radial, angle), radial, length, node.wind, order, Clamp(node.occlusion, 0.22, 1.0));
          }
      }
    }
    if (settings.prickleDensity > 0 && settings.prickleLength > 0) {
      LeafSet& set = leafSets[static_cast<size_t>(armatureTemplate(settings, Armature::Prickle))];
      const double angle = DegreesToRadians(settings.prickleAngleDeg);
      for (size_t i = 1; i < nodes.size(); i++) {
        const Node &previousNode = *nodes[i - 1], &node = *nodes[i];
        const double expected = settings.prickleDensity * vector3::Len(vector3::Sub(node.position, previousNode.position));
        const double count = js::Floor(expected + Hash32(branch.seed, i, 0x707263) / 4294967296.0);
        if (count < 1 || !armatureLife(branch, node, shed)) continue;
        tagInstances('A', {branch.seed, double(i), 1});
        for (double k = 0; k < count; k++) {
          const double t = Hash32(branch.seed, i, k, 0x707274) / 4294967296.0, azimuth = Hash32(branch.seed, i, k, 0x70617a) / 4294967296.0 * 2 * js::PI;
          const double length = settings.prickleLength * (0.7 + 0.6 * (Hash32(branch.seed, i, k, 0x706c6e) / 4294967296.0));
          const Vec3 direction = vector3::Norm(vector3::Lerp(previousNode.direction, node.direction, t));
          const Vec3 radial = vector3::RotAxis(vector3::Perp(previousNode.normal, direction), direction, azimuth);
          const double radius = Mix(barkRadius(previousNode), barkRadius(node), t);
          const Vec3 position = vector3::AddScaled(vector3::Lerp(previousNode.position, node.position, t), radial, radius * 0.9);
          pushArmature(set, position, outward(direction, radial, angle), radial, length, node.wind, order, Clamp(node.occlusion, 0.22, 1.0));
        }
      }
    }
    instanceSpan.reset();
  };
  // knots (where a branch was shed, its stub grown over), the bulges they leave once grown
  // over, and burls: lumps of wood on the bark
  enum class WoodLump { Knot,
                        Burl,
                        Healed };
  std::array<int, 3> lumpTemplates{-1, -1, -1};
  std::array<double, 3> lumpSizeSum{0, 0, 0};
  auto lumpSet = [&](WoodLump kind) -> LeafSet& {
    int& id = lumpTemplates[static_cast<size_t>(kind)];
    if (id < 0) {
      const Color barkColor = HexRgb(config.barkColor.view());
      LeafSet leafSet;
      leafSet.isWood = true;
      for (size_t lod = 0; lod < std::size(LUMP_LOD_SIDES); lod++) {
        // a mound of half width 1 rising from the bark with no edge (its rim, at height 0,
        // is sunk where the bark curves away under it), over a wall down into the stem; a
        // knot's middle the dark end grain of the stub it grew over
        const bool knot = kind == WoodLump::Knot, healed = kind == WoodLump::Healed;
        const double rise = knot ? KNOT_HEIGHT : healed ? KNOT_HEALED_HEIGHT
                                                        : BURL_HEIGHT;
        std::vector<LumpRing> profile{{-0.6, 1, barkColor}};
        const std::vector<double> widths = lod == 0 ? std::vector<double>{1, 0.85, 0.68, 0.5, 0.32, 0.16, 0} : std::vector<double>{1, 0.7, 0.4, 0};
        for (const double width : widths)
          profile.push_back({rise * js::Pow(1 - width * width, 2), js::Max(1e-4, width), color3::Scale(barkColor, knot ? 1 - KNOT_DARKENING * Clamp((0.35 - width) / 0.2, 0, 1) : 0.95)});
        leafSet.lods.push_back(LumpMesh(profile, LUMP_LOD_SIDES[lod], knot || healed ? 0.05 : 0.1, knot || healed ? KNOT_ALONG_STEM : BURL_ALONG_STEM));
      }
      id = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
    }
    return leafSets[static_cast<size_t>(id)];
  };
  // a lump of half width `width` on a stem of radius `stemRadius` at `axisPoint`, rising along
  // `radial`, its length along `along`: its rim sunk so it meets the bark across the stem
  auto pushLump = [&](WoodLump kind, const Vec3& axisPoint, const Vec3& radial, const Vec3& along, double width, double stemRadius, const Node& node, double order) {
    const double sag = stemRadius - js::Sqrt(js::Max(0, stemRadius * stemRadius - width * width));
    const Vec3 position = vector3::AddScaled(axisPoint, radial, stemRadius - sag), across = vector3::Cross(radial, along);
    const Vec3 frameX = vector3::Scale(along, width), frameY = vector3::Scale(across, width), frameZ = vector3::Scale(radial, width);
    LeafSet& set = lumpSet(kind);
    keepLeafRow(set, {position[0], position[1], position[2], frameX[0], frameX[1], frameX[2], frameY[0], frameY[1], frameY[2], frameZ[0], frameZ[1], frameZ[2], 0, 0, 0, 0, 1, order, Clamp(node.occlusion, 0.22, 1.0), node.wind[0], node.wind[1], node.wind[2]}, ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
    lumpSizeSum[static_cast<size_t>(kind)] += 2 * vector3::Len(frameX);
    set.needleWidth = lumpSizeSum[static_cast<size_t>(kind)] / set.madeCount();
  };
  // branch scars: a template for each share of the stem's radius (SCAR_SHARE_LEAST ..)
  std::array<int, SCAR_SHARE_COUNT> scarTemplates{};
  scarTemplates.fill(-1);
  auto scarSet = [&](int share) -> LeafSet& {
    int& id = scarTemplates[static_cast<size_t>(share)];
    if (id < 0) {
      const double halfHeight = SCAR_SHARE_LEAST * js::Pow(SCAR_SHARE_STEP, share);
      const double halfWidth = js::Min(halfHeight * config.branchScarWidth, 1.2);
      LeafSet leafSet;
      leafSet.isWood = true;
      leafSet.needleWidth = 2 * halfHeight;
      for (size_t lod = 0; lod < std::size(SCAR_LOD_SIDES); lod++)
        leafSet.lods.push_back(ScarMesh(halfHeight, config.branchScarWidth, config.branchScarChevron * halfWidth, DegreesToRadians(Clamp(config.branchScarChevronDroop, 0, 70)), lod,
                                        HexRgb(config.barkColor.view()), HexRgb(config.branchScarColor.view())));
      id = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
    }
    return leafSets[static_cast<size_t>(id)];
  };
  // the first time in [from, until] the stem's radius at a node is `radius` (until: never)
  auto radiusReached = [&](const Branch& branch, const Node& node, double from, double until, double radius) {
    if (woodRadius(branch, node, until) < radius) return until;
    double low = from, high = until;
    for (int halving = 0; halving < 30; halving++) {
      const double middle = (low + high) / 2;
      (woodRadius(branch, node, middle) < radius ? low : high) = middle;
    }
    return high;
  };
  // a mark on the bark at a node over `interval` (playback; `now`: there at the age), in pieces
  // as the stem thickens under it: its radius growing by at most BARK_SEAT_GROWTH and `step`
  // (m) a piece, neither less than BARK_SEAT_LEAST_M. Each piece's life, its time and the stem's radius at its end (so the mark is
  // never under the bark), the age's for the one there at the age, and the radius at its start.
  struct BarkSeat {
    Span life;
    double at, startRadius, endRadius;
  };
  auto barkSeats = [&](const Branch& branch, const Node& node, const Span& interval, bool now, double step) {
    std::vector<BarkSeat> seats;
    const std::optional<Span> life = playbackLife(interval, now);
    if (!life) return seats;
    const double from = (*life)[0], until = js::Min((*life)[1], ageYears);
    const double startRadius = woodRadius(branch, node, from), endRadius = now ? node.radius : woodRadius(branch, node, until);
    const double growth = startRadius > 1e-12 ? js::Max(1, endRadius / startRadius) : 1;
    const double thickening = js::Max(0, endRadius - startRadius);
    const double pieces = Clamp(js::Ceil(js::Max(js::Min(js::Log(growth) / js::Log(1 + BARK_SEAT_GROWTH), thickening / BARK_SEAT_LEAST_M), thickening / js::Max(step, BARK_SEAT_LEAST_M))), 1, MAX_BARK_SEATS);
    double pieceStart = (*life)[0], pieceRadius = startRadius;
    for (double piece = 1; piece <= pieces; piece++) {
      const bool last = piece == pieces;
      const double radius = last ? endRadius : startRadius * js::Pow(growth, piece / pieces);
      const double pieceEnd = last ? (*life)[1] : radiusReached(branch, node, pieceStart, until, radius);
      if (pieceEnd > pieceStart) seats.push_back({{pieceStart, pieceEnd}, last ? until : pieceEnd, pieceRadius, radius});
      pieceStart = pieceEnd;
      pieceRadius = radius;
    }
    return seats;
  };
  // the branches each axis has shed by the age
  std::map<const Branch*, std::vector<const Branch*>> shedFrom;
  if ((config.knotSize > 0 || config.branchScarSize > 0) && hasTubeAxes && !recording) {
    const std::set<const Branch*> live(branches.begin(), branches.end());
    for (const Branch* axis : tubeAxes) {
      const Branch* parent = axis->parentBranch;
      if (parent && !live.contains(axis) && axis->birth < ageYears && axis->death + axis->deadStandYears <= ageYears && axis->death < parent->death &&
          axis->parentIndex < static_cast<int>((parent->hasNodesAll ? parent->nodesAll : parent->nodes).size()))
        shedFrom[parent].push_back(axis);
    }
  }
  auto emitWoodLumps = [&](const Branch& branch, const std::vector<Node*>& nodes, bool shed) {
    if (recording || branch.isAerial) return;
    const double order = branch.order + 0.5;
    auto found = shedFrom.find(&branch);
    if (found != shedFrom.end()) {
      for (const Branch* shedAxis : found->second) {
        if (static_cast<size_t>(shedAxis->parentIndex) >= nodes.size()) continue;
        const Node& node = *nodes[static_cast<size_t>(shedAxis->parentIndex)];
        if (!playbackOn && shed) continue;
        // (a shed axis's own nodes were let go when it was shed: its first is nodesAll's)
        const Node& shedBase = *(shedAxis->hasNodesAll ? shedAxis->nodesAll : shedAxis->nodes)[0];
        const Vec3 shedDirection = shedBase.direction;
        const Vec3 outward = vector3::Sub(shedDirection, vector3::Scale(node.direction, vector3::Dot(shedDirection, node.direction)));
        if (vector3::Len(outward) < 1e-6) continue;
        const Vec3 radial = vector3::Norm(outward), along = vector3::Norm(vector3::Perp(node.direction, radial)), across = vector3::Cross(radial, along);
        // (a dead axis standing on falls deadStandYears after it died)
        const double shedAt = (!IsUndef(shedAxis->deathX) ? shedAxis->deathX : shedAxis->death) + shedAxis->deadStandYears, branchRadius = shedBase.radius;
        if (config.knotSize > 0 && !playbackOn) {
          instanceSpan.reset();
          const double knotRadius = js::Min(config.knotSize * branchRadius, node.radius * KNOT_MAX_SHARE);
          if (knotRadius >= 1e-4) {
            tagInstances('K', {branch.seed, shedAxis->seed});
            pushLump(WoodLump::Knot, node.position, radial, along, js::Min(knotRadius * 1.2, node.radius * LUMP_MAX_WIDTH), node.radius, node, order);
          }
        }
        // the knot from the shedding on, its width as the branch was shed shrinking as the stem
        // thickens round it till it is grown over, then the bulge of bark it leaves
        const double shedRadius = woodRadius(branch, node, js::Max(0, shedAt));
        const double knotWidth = js::Min(js::Min(config.knotSize * branchRadius, shedRadius * KNOT_MAX_SHARE) * 1.2, shedRadius * LUMP_MAX_WIDTH);
        if (config.knotSize > 0 && playbackOn && 2 * knotWidth >= BARK_MARK_LEAST_M) {
          const double overgrowth = KNOT_GROWN_OVER * knotWidth;
          const Span standing = intersectIntervals({shedAt, js::POSITIVE_INFINITY}, axisInterval(branch));
          const double grownOver = radiusReached(branch, node, js::Max(0, shedAt), js::Min(standing[1], ageYears), shedRadius + overgrowth);
          const bool now = !shed && woodRadius(branch, node, ageYears) < shedRadius + overgrowth;
          tagInstances('K', {branch.seed, shedAxis->seed});
          for (const BarkSeat& seat : barkSeats(branch, node, intersectIntervals(standing, {-js::POSITIVE_INFINITY, now ? js::POSITIVE_INFINITY : grownOver}), now, overgrowth / KNOT_SEATS)) {
            const double width = knotWidth * (1 - (1 - KNOT_HEALED_SHARE) * Clamp(((seat.startRadius + seat.endRadius) / 2 - shedRadius) / overgrowth, 0, 1));
            instanceSpan = seat.life;
            pushLump(WoodLump::Knot, node.position, radial, along, width, seat.endRadius, node, order);
          }
          if (2 * KNOT_HEALED_SHARE * knotWidth >= BARK_MARK_LEAST_M)
            for (const BarkSeat& seat : barkSeats(branch, node, intersectIntervals(standing, {grownOver, js::POSITIVE_INFINITY}), !shed && !now, js::POSITIVE_INFINITY)) {
              instanceSpan = seat.life;
              pushLump(WoodLump::Healed, node.position, radial, along, KNOT_HEALED_SHARE * knotWidth, seat.endRadius, node, order);
            }
        }
        // the scar, on the stem from the shedding on, scaled with its radius as the bark stretches,
        // till the old bark (its own pattern) takes over there
        const bool oldBarkByAge = config.oldBarkFromRadius > 0 && woodRadius(branch, node, ageYears) >= config.oldBarkFromRadius;
        if (config.branchScarSize > 0 && playbackOn && 2 * config.branchScarSize * branchRadius >= BARK_MARK_LEAST_M && !(config.oldBarkFromRadius > 0 && shedRadius >= config.oldBarkFromRadius)) {
          const double scarEnd = oldBarkByAge ? radiusReached(branch, node, js::Max(0, shedAt), ageYears, config.oldBarkFromRadius) : js::POSITIVE_INFINITY;
          const double share = config.branchScarSize * branchRadius / js::Max(1e-9, shedRadius);
          const int shareIndex = static_cast<int>(Clamp(js::Round(js::Log(js::Max(share, 1e-6) / SCAR_SHARE_LEAST) / js::Log(SCAR_SHARE_STEP)), 0, SCAR_SHARE_COUNT - 1));
          tagInstances('S', {branch.seed, shedAxis->seed});
          for (const BarkSeat& seat : barkSeats(branch, node, intersectIntervals({shedAt, scarEnd}, axisInterval(branch)), !shed && !oldBarkByAge, js::POSITIVE_INFINITY)) {
            const Vec3 frameX = vector3::Scale(along, seat.endRadius), frameY = vector3::Scale(across, seat.endRadius), frameZ = vector3::Scale(radial, seat.endRadius);
            keepLeafRow(scarSet(shareIndex), {node.position[0], node.position[1], node.position[2], frameX[0], frameX[1], frameX[2], frameY[0], frameY[1], frameY[2], frameZ[0], frameZ[1], frameZ[2], 0, 0, 0, 0, 1, order, Clamp(node.occlusion, 0.22, 1.0), node.wind[0], node.wind[1], node.wind[2]}, ALWAYS, seat.life);
          }
        }
      }
    }
    if (config.burlDensity > 0 && branch.order <= 1 && nodes.size() > 1) {
      std::vector<double> nodeDistances{0};
      for (size_t i = 1; i < nodes.size(); i++) nodeDistances.push_back(nodeDistances[i - 1] + vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position)));
      const int burlCount = static_cast<int>(js::Floor(config.burlDensity * nodeDistances.back() + Hash32(branch.seed, 0x6275726c) / 4294967296.0));
      for (int burl = 0; burl < burlCount; burl++) {
        const double distance = Hash32(branch.seed, burl, 0x62757231) / 4294967296.0 * nodeDistances.back() * 0.85;
        size_t i = 1;
        while (i + 1 < nodeDistances.size() && nodeDistances[i] < distance) i++;
        const Node &previous = *nodes[i - 1], &node = *nodes[i];
        const bool now = !shed && node.formedAt <= ageYears;
        if (!playbackOn && !now) continue;
        tagInstances('K', {branch.seed, double(burl), 1});
        const double t = Clamp((distance - nodeDistances[i - 1]) / js::Max(1e-9, nodeDistances[i] - nodeDistances[i - 1]), 0, 1);
        const Vec3 stemDirection = vector3::Norm(vector3::Lerp(previous.direction, node.direction, t));
        const Vec3 radial = vector3::RotAxis(vector3::Perp(previous.normal, stemDirection), stemDirection, Hash32(branch.seed, burl, 0x62757232) / 4294967296.0 * js::PI * 2);
        const Vec3 axisPoint = vector3::Lerp(previous.position, node.position, t), along = vector3::Norm(vector3::Perp(stemDirection, radial));
        auto pushBurl = [&](double stemRadius) {
          const double burlRadius = Clamp(config.burlSize, 0.1, 1.2) * stemRadius;
          pushLump(WoodLump::Burl, axisPoint, radial, along, js::Min(burlRadius, stemRadius * LUMP_MAX_WIDTH), stemRadius, node, order);
        };
        if (!playbackOn) {
          instanceSpan.reset();
          pushBurl(Mix(previous.radius, node.radius, t));
          continue;
        }
        // (the burl grows with its stem)
        for (const BarkSeat& seat : barkSeats(branch, node, intersectIntervals({formedInterval(node)[0], js::POSITIVE_INFINITY}, axisInterval(branch)), now, js::POSITIVE_INFINITY)) {
          instanceSpan = seat.life;
          const double previousRadius = seat.at >= ageYears && now ? previous.radius : woodRadius(branch, previous, seat.at);
          pushBurl(Mix(previousRadius, seat.endRadius, t));
        }
      }
    }
    instanceSpan.reset();
  };
  // winter buds in the leaf axils and at the tips, leaf scars under them: unit templates
  // (a bud of length 1 along +z, a scar of half height 1 rising along +z)
  int budTemplate = -1, scarTemplate = -1;
  auto budSet = [&]() -> LeafSet& {
    if (budTemplate < 0) {
      const Color scale = HexRgb(config.budColor.view()), margin = color3::Scale(scale, 0.7);
      const double halfWidth = Clamp(config.budWidth, 0.1, 1.2) / 2;
      LeafSet leafSet;
      leafSet.isWood = true;
      // spindle to ovoid, sunk at its foot into the stem; its scales' margins darker rings
      const std::vector<std::array<double, 2>> rings{{-0.1, 0.75}, {0.05, 0.92}, {0.2, 1}, {0.38, 0.95}, {0.56, 0.8}, {0.72, 0.58}, {0.85, 0.36}, {0.95, 0.14}, {1, 0}};
      for (size_t lod = 0; lod < std::size(BUD_LOD_SIDES); lod++) {
        std::vector<LumpRing> profile;
        for (size_t r = 0; r < rings.size(); r++)
          if (lod == 0 || r % 2 == 0 || r + 1 == rings.size()) profile.push_back({rings[r][0], js::Max(1e-4, rings[r][1] * halfWidth), lod == 0 && r % 2 == 1 ? margin : scale});
        leafSet.lods.push_back(LumpMesh(profile, BUD_LOD_SIDES[lod], 0.03, 1));
      }
      leafSet.needleWidth = 2 * halfWidth * config.budLength;
      budTemplate = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
    }
    return leafSets[static_cast<size_t>(budTemplate)];
  };
  auto leafScarSet = [&]() -> LeafSet& {
    if (scarTemplate < 0) {
      const Color barkColor = HexRgb(config.youngBarkColor.view()), face = HexRgb(config.leafScarColor.view());
      LeafSet leafSet;
      leafSet.isWood = true;
      for (size_t lod = 0; lod < std::size(LEAF_SCAR_LOD_SIDES); lod++) {
        // a raised rim round a flat face, the bundle traces in it a little darker
        std::vector<LumpRing> profile{{-0.6, 1, barkColor}, {SCAR_RISE, 1, face}};
        if (lod == 0) profile.push_back({SCAR_RISE, 0.75, face});
        profile.push_back({SCAR_RISE * 0.7, 0.55, color3::Scale(face, 0.8)});
        profile.push_back({SCAR_RISE * 0.7, 1e-4, color3::Scale(face, 0.9)});
        leafSet.lods.push_back(LumpMesh(profile, LEAF_SCAR_LOD_SIDES[lod], 0.04, SCAR_STRETCH));
      }
      leafSet.needleWidth = 2 * SCAR_STRETCH;
      scarTemplate = static_cast<int>(leafSets.size());
      leafSets.push_back(std::move(leafSet));
    }
    return leafSets[static_cast<size_t>(scarTemplate)];
  };
  auto pushBud = [&](const Vec3& position, const Vec3& direction, const Vec3& radial, double length, const Node& node, double order) {
    const Vec3 frameX = vector3::Norm(vector3::Perp(radial, direction)), frameY = vector3::Cross(direction, frameX);
    keepLeafRow(budSet(), {position[0], position[1], position[2], frameX[0] * length, frameX[1] * length, frameX[2] * length, frameY[0] * length, frameY[1] * length, frameY[2] * length, direction[0] * length, direction[1] * length, direction[2] * length, 0, 0, 0, 0, 1, order, Clamp(node.occlusion, 0.22, 1.0), node.wind[0], node.wind[1], node.wind[2]}, ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
  };
  // a bud's or scar's span over `interval`, cut to its axis; false when it is not shown
  auto budLife = [&](const Branch& branch, Span interval) {
    interval = intersectIntervals(interval, axisInterval(branch));
    const bool now = interval[0] <= ageYears && ageYears < interval[1];
    if (!playbackOn) {
      instanceSpan.reset();
      return now;
    }
    instanceSpan = playbackLife(interval, now);
    return instanceSpan.has_value();
  };
  auto emitBudsAndScars = [&](const Branch& branch, const Params& settings, const std::vector<Node*>& nodes, size_t startIndex) {
    if (branch.isAerial || nodes.size() < 2 || (config.budLength <= 0 && config.leafScar <= 0)) return;
    const double order = branch.order + 0.5, lean = DegreesToRadians(config.budAngleDeg);
    const bool deciduous = settings.abscission > 0;
    for (size_t i = startIndex; i < nodes.size(); i++) {
      const Node& node = *nodes[i];
      if (!node.isNode || node.inWood || budsOf(node).empty()) continue;
      const Span leaves = leafingInterval(branch, node, false);
      if (!(leaves[0] < leaves[1])) continue;
      double broken = js::POSITIVE_INFINITY;
      auto found = branch.kidsAt.find(static_cast<int>(i));
      if (found != branch.kidsAt.end())
        for (const Branch* kid : found->second) broken = js::Min(broken, axisInterval(*kid)[0]);
      for (size_t k = 0; k < budsOf(node).size(); k++) {
        const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budsOf(node)[k]);
        if (config.leafScar > 0 && budLife(branch, {deciduous ? leaves[0] : leaves[1], leaves[1] + LEAF_SCAR_YEARS})) {
          tagInstances('R', {branch.seed, double(i), double(k)});
          const double radius = instanceSpan ? playbackRadius(branch, node, *instanceSpan) : node.radius, height = Clamp(config.leafScar, 0, 1) * radius / SCAR_STRETCH;
          const double sag = radius - js::Sqrt(js::Max(0, radius * radius - js::Pow(height * SCAR_STRETCH, 2)));
          const Vec3 across = vector3::Norm(vector3::Cross(node.direction, radial)), up = vector3::Cross(radial, across);
          const Vec3 position = vector3::AddScaled(vector3::AddScaled(node.position, radial, radius - sag), up, -height);
          keepLeafRow(leafScarSet(), {position[0], position[1], position[2], across[0] * height, across[1] * height, across[2] * height, up[0] * height, up[1] * height, up[2] * height, radial[0] * height, radial[1] * height, radial[2] * height, 0, 0, 0, 0, 1, order, Clamp(node.occlusion, 0.22, 1.0), node.wind[0], node.wind[1], node.wind[2]}, ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
        }
        if (config.budLength > 0 && budLife(branch, {formedInterval(node)[0], js::Min(leaves[1], broken)})) {
          tagInstances('U', {branch.seed, double(i), double(k)});
          const double radius = instanceSpan ? playbackRadius(branch, node, *instanceSpan) : node.radius, length = config.budLength * AXIL_BUD_SHARE * (0.85 + 0.3 * (Hash32(branch.seed, i, k, 0x627564) / 4294967296.0));
          const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(lean)), vector3::Scale(radial, js::Sin(lean))));
          pushBud(vector3::AddScaled(vector3::AddScaled(node.position, radial, radius * 0.8), node.direction, length * Clamp(config.budWidth, 0.1, 1.2) * 0.2), direction, radial, length, node, order);
        }
      }
    }
    // the bud the tip grows on from (at the age: a tip that has stopped, or is to grow on)
    const Node& tip = *nodes.back();
    if (config.budLength > 0 && budLife(branch, {formedInterval(tip)[0], js::POSITIVE_INFINITY})) {
      tagInstances('U', {branch.seed, double(nodes.size())});
      const double radius = instanceSpan ? playbackRadius(branch, tip, *instanceSpan) : tip.radius;
      pushBud(vector3::AddScaled(tip.position, tip.direction, -radius * 0.5), tip.direction, tip.normal, config.budLength * (0.85 + 0.3 * (Hash32(branch.seed, 0x746970) / 4294967296.0)), tip, order);
    }
    instanceSpan.reset();
  };
  // a leaf on an axis: an instance where its template fits, else a mesh or an organ
  struct AxisNode {
    Branch* branch;
    Node* node;
  };
  std::optional<AxisNode> axisNode;
  std::map<const Params*, std::map<std::vector<int>, OrganSet*>> axisSetsBy;
  auto nodeRadiusAt = [&](const Branch& branch, const Node& node, double atAge) {
    double radius = woodRadius(branch, node, atAge * yearsToMaturity);
    if (branch.order != 0 && branch.parentBranch) {
      const Node& parentNode = *nodesOf(*branch.parentBranch)[static_cast<size_t>(branch.parentIndex)];
      radius = js::Min(radius, woodRadius(*branch.parentBranch, parentNode, atAge * yearsToMaturity) * junctionCapOf(branch));
    }
    return radius;
  };
  bool axisLightDone = false;
  LightKeys* axisLightKeys = nullptr;
  auto axisLight = [&]() -> LightKeys* {
    if (axisLightDone) return axisLightKeys;
    axisLightDone = true;
    if (!hasFoliageAt || foliage.cellsPerSide > 32 || age <= 0.08 + 1e-9) return axisLightKeys = nullptr;
    auto keys = std::make_unique<LightKeys>();
    std::vector<double> keyTimes;
    for (int k = 0; k <= 16; k++) keyTimes.push_back(0.08 + (age - 0.08) * k / 16);
    for (int k = 0; k <= 16; k++) keys->snaps.push_back(k == 16 ? foliage.leafAreaDensity : foliageAt(keyTimes[static_cast<size_t>(k)] * yearsToMaturity).leafAreaDensity);
    for (int i = 0; i < 16; i++) keys->intervals.push_back({keyTimes[static_cast<size_t>(i)], keyTimes[static_cast<size_t>(i) + 1], i, i + 1});
    keys->fieldExtent = foliage.fieldExtent;
    keys->cellsPerSide = foliage.cellsPerSide;
    keys->extinction = lightExtinction;
    keys->sunDirection = lighting.sun;
    keys->samples = lighting.samples;
    keys->sky = skyDirections;
    keys->skyFraction = skyFraction;
    keys->end = age;
    keys->last = 16;
    axisLightKeys = keys.get();
    lightKeysOwn.push_back(std::move(keys));
    return axisLightKeys;
  };
  auto addRadiusKeys = [&](Organ& organ, const Branch& branch, const Node& node, const LightKeys& lightKeys) {
    organ.hasRadiusKeys = true;
    for (const auto& interval : lightKeys.intervals) organ.radiusKeys.push_back(nodeRadiusAt(branch, node, interval.startAge));
    organ.radiusKeys.push_back(nodeRadiusAt(branch, node, lightKeys.end));
  };
  bool deadLeafOrgan = false; // (an organ of the dead leaves kept: no autumn of its own)
  auto axisLeafOrgan = [&](const Vec3& basePoint, const Vec3& outDirection, const Vec3& side, double leafSize, const Vec3& wind, double order) {
    if (driedLeafFell(basePoint)) return; // (broken off its dead plant: no litter of organs)
    const Span life = instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY};
    const bool now = shownNow;
    std::vector<double> log;
    const DrawSource real = leafSource;
    PRNG fork = *real.random;
    leafSource = DrawSource::live(now ? *real.random : fork);
    leafSource.log = &log;
    struct Cap {
      double phase;
      int rows, columns;
    };
    std::optional<Cap> cap;
    auto onBlade = [&](double phase, int rows, int columns) {
      if (!cap) cap = Cap{phase, rows, columns};
    };
    bladeContext.onBlade = onBlade;
    bladeContext.coilRows = (1 - 0.08) * 0.4;
    MeshBuffer* keepBuffer = leaves;
    MeshBuffer throwawayMesh;
    // (built from its organ set: with organsAsMesh too, PackPlant evaluates the set)
    leaves = &throwawayMesh;
    const double keepCount = leafCount;
    emitFoliarOrgan(basePoint, outDirection, side, leafSize, wind, order);
    if (now) organTris += static_cast<double>(leaves->indices.size()) / 3;
    leaves = keepBuffer;
    leafSource = real;
    bladeContext.onBlade = {};
    bladeContext.coilRows = 0;
    if (!now) leafCount = keepCount;
    if (!cap) return;
    const double fullSize = leafSize / leafAgeScale;
    Organ organ;
    organ.key = OrganKey{instanceTag, nextPlaceIndex++};
    organ.base = {basePoint, Vec3{0, 0, 0}};
    organ.length = {fullSize * 0.38, fullSize * 0.62};
    organ.direction = outDirection;
    organ.side = side;
    organ.aspect = leafSettings->laminaAspect;
    organ.arch = leafSettings->bladeArch;
    organ.camber = leafSettings->laminaCamber;
    organ.ruffle = leafSettings->marginRuffle;
    organ.petioleRatio = leafSettings->petioleRatio;
    organ.wind = wind;
    organ.order = order;
    organ.tint = 1;
    organ.color = baseLeafColor;
    organ.light = now ? lightAt(basePoint) : instanceLight(basePoint);
    organ.phase = cap->phase;
    organ.timeline = deadLeafOrgan ? std::nullopt : leafLife(log[0]);
    organ.life = LinearInAge{life[0], life[1]};
    LightKeys* lightKeys = axisLight();
    if (axisNode && lightKeys && axisNode->node->radius > 1e-6) {
      const Branch& branch = *axisNode->branch;
      const Node& node = *axisNode->node;
      organ.radialOffset = vector3::Scale(vector3::Sub(basePoint, node.position), 1 / node.radius);
      organ.base = {node.position, Vec3{0, 0, 0}};
      addRadiusKeys(organ, branch, node, *lightKeys);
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
      newSet->initialCoil = 0.4;
      newSet->coilRows = (1 - 0.08) * 0.4;
      organSet = newSet.get();
      bladeOrgans.push_back(std::move(newSet));
    }
    if (carNow >= 0) organ.car = carNow;
    organSet->organs.push_back(std::move(organ));
  };
  auto canInstanceLeaf = [](const Params& settings) {
    if (settings.leafComplexity == LeafComplexity::SpineCluster) return true; // (no lamina to close or thicken)
    const bool kind = settings.leafComplexity == LeafComplexity::Simple
                          ? settings.petioleInsertion <= 0.32
                          : settings.leafComplexity == LeafComplexity::Pinnate || settings.leafComplexity == LeafComplexity::Palmate;
    return kind && js::OrElse(settings.laminaClosure, 0) <= 0.12 && !(js::OrElse(settings.laminaThickness, 0) > 0.002);
  };
  auto placeLeaf = [&](const Params& settings, const Vec3& basePoint, const Vec3& outDirection, const Vec3& side, double leafSize, const Vec3& wind,
                       double order) {
    const double shownSize = shownNow || !instanceSpan
                                 ? leafSize
                                 : leafSize * Mix(0.38, 1, Clamp(((*instanceSpan)[0] + (*instanceSpan)[1]) / 2 / yearsToMaturity, 0.08, 1)) / leafAgeScale;
    const bool clear = heightOf(basePoint) > shownSize * 1.1 + LEAF_FLOOR && !(waterY > 0.02 && basePoint[1] < waterY + shownSize * 1.1);
    // (a simple leaf near the ground is an axis organ, which keeps it above the ground)
    if (canInstanceLeaf(settings) && (clear || settings.leafComplexity != LeafComplexity::Simple)) {
      const std::optional<Timeline> timeline = leafLife(leafSource.next());
      instanceTimeline = timeline ? *timeline : ALWAYS;
      const double phase = leafSource.range(0, js::PI * 2);
      std::optional<double> coil;
      if (!shownNow && instanceSpan) {
        const double k = js::Round((1 - Clamp((*instanceSpan)[0] / yearsToMaturity, 0.08, 1)) * (settings.leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4) * 10) / 10;
        if (js::Abs(k - vernationCoil) > 0.05) coil = k;
      }
      const std::vector<int> ids = leafTemplates(&settings, coil);
      const auto idCount = static_cast<double>(ids.size());
      const auto variant = static_cast<size_t>(js::Min(idCount - 1, js::Floor((phase / (js::PI * 2)) * idCount)));
      addLeafInstance(leafSets[static_cast<size_t>(ids[variant])], basePoint, outDirection, side, leafSize, wind, order);
      if (shownNow && !driedLeafFell(basePoint)) leafCount++;
    } else if (settings.leafComplexity == LeafComplexity::Simple) {
      axisLeafOrgan(basePoint, outDirection, side, leafSize, wind, order);
    } else if (shownNow && !driedLeafFell(basePoint)) {
      emitFoliarOrgan(basePoint, outDirection, side, leafSize, wind, order);
    }
  };
  // leaf.droopDeg: a leaf turned toward gravity, as far as plumb (not on a ribbed stem)
  auto droopedLeaf = [&](const Params& settings, const Vec3& outDirection) -> Vec3 {
    if (!(settings.leafDroopDeg > 0 && gravityScale > 0 && !isRibbed)) return outDirection;
    const Vec3 turnAxis = vector3::Cross(outDirection, {0, -1, 0});
    const double axisLength = vector3::Len(turnAxis);
    if (!(axisLength > 1e-4)) return outDirection;
    return vector3::Norm(vector3::RotAxis(outDirection, vector3::Scale(turnAxis, 1 / axisLength),
                                          js::Min(DegreesToRadians(settings.leafDroopDeg) * js::Min(1, gravityScale), js::Acos(Clamp(-outDirection[1], -1, 1)))));
  };
  // leaf.angleJitterDeg: a leaf pitched up or down by signedDraw() (-1 .. 1) of it
  auto pitchedLeaf = [&](const Params& settings, const Vec3& outDirection, auto&& signedDraw) -> Vec3 {
    if (!(settings.leafAngleJitterDeg > 0)) return outDirection;
    const Vec3 turnAxis = vector3::Cross(outDirection, {0, 1, 0});
    const double axisLength = vector3::Len(turnAxis);
    if (!(axisLength > 1e-4)) return outDirection;
    return vector3::Norm(vector3::RotAxis(outDirection, vector3::Scale(turnAxis, 1 / axisLength), DegreesToRadians(settings.leafAngleJitterDeg) * signedDraw()));
  };
  // a spur's or a stand-in's leaf: its pitch a draw of its own, so its other draws stay
  auto settledLeaf = [&](const Params& settings, const Vec3& outDirection, uint32_t pitchHash) -> Vec3 {
    return pitchedLeaf(settings, droopedLeaf(settings, outDirection), [&] { return pitchHash / 4294967296.0 * 2 - 1; });
  };
  // spurs
  PRNG spurRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x3C6EF372));
  // a spur's tuft of needles (needles.onShortShoots): shortShootLeaves needles from its tip along
  // +Z, the outer the more splayed, to shortShootLeafAngleDeg; each 1 long
  std::map<const Params*, int> needleTuftCache;
  auto needleTuftTemplate = [&](const Params& settings) -> int {
    auto found = needleTuftCache.find(&settings);
    if (found != needleTuftCache.end()) return found->second;
    const double count = js::Max(1, js::Round(settings.shortShootLeaves)), splay = DegreesToRadians(settings.shortShootLeafAngleDeg);
    const double halfWidth = js::Max(0.02, settings.laminaAspect) * 0.5;
    PRNG templateRandom(NEEDLE_TUFT_SEED);
    std::vector<Needle> needles;
    for (double k = 0; k < count; k++) {
      const double share = (k + 0.5) / count, tilt = splay * js::Sqrt(share) + templateRandom.nextSigned() * 0.08, azimuth = k * 2.39996;
      const Vec3 radial = {js::Cos(azimuth), js::Sin(azimuth), 0};
      const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale({0, 0, 1}, js::Cos(tilt)), vector3::Scale(radial, js::Sin(tilt))));
      const double length = 1 + templateRandom.nextSigned() * 0.12;
      // (the inner needles leave the spur's crown, the outer its rim)
      const Vec3 base = vector3::AddScaled({0, 0, NEEDLE_TUFT_CROWN * (1 - share)}, radial, NEEDLE_TUFT_CROWN * share);
      const Vec3 widthAxis = vector3::Norm(vector3::Cross(direction, radial));
      needles.push_back({base, vector3::AddScaled(base, direction, length), widthAxis, vector3::Norm(vector3::Cross(direction, widthAxis))});
    }
    const Color baseColor = color3::Scale(baseLeafColor, 0.78), tipColor = color3::Scale(baseLeafColor, 1.08);
    LeafSet leafSet;
    for (const int lodStep : NEEDLE_LOD_STEPS) leafSet.lods.push_back(needleSpikes(needles, 1, halfWidth, baseColor, tipColor, lodStep));
    leafSet.needleWidth = 2 * halfWidth * settings.leafSize;
    leafSet.needlesPerInstance = static_cast<int>(count);
    leafSet.heldOffGround = true;
    const int id = static_cast<int>(leafSets.size());
    leafSets.push_back(std::move(leafSet));
    needleTuftCache[&settings] = id;
    return id;
  };
  auto emitShortShoot = [&](Branch& branch, const Params& settings, const Node& node, double budAzimuth, double leafSize, uint32_t spurHash) {
    Vec3 shootDirection, shootBase, shootTip;
    double shootLength = 0;
    if (config.spurFlowerShare > 0) {
      // (where its flowers sit too)
      const SpurShape shape = spurShape(settings, node, budAzimuth, spurHash);
      shootDirection = shape.direction;
      shootLength = shape.length;
      shootBase = shape.base;
      shootTip = shape.tip;
    } else {
      const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budAzimuth);
      const double shootAngle = DegreesToRadians(settings.shortShootAngleDeg) + spurRandom.nextSigned() * 0.15;
      shootDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, js::Sin(shootAngle)), vector3::Scale(node.direction, js::Cos(shootAngle))));
      shootLength = leafSize * settings.shortShootLengthFrac * spurRandom.range(0.7, 1.3);
      shootBase = vector3::AddScaled(node.position, radial, node.radius * 0.85);
      shootTip = vector3::AddScaled(shootBase, shootDirection, shootLength);
    }
    const double radius = js::Max(0.0012, js::Min(node.radius * 0.45, shootLength * 0.12));
    // in bounds the shoot is kept inside them, turned about its node, else shortened (what it
    // bears with it)
    if (support && support->bounded) {
      std::vector<Vec3> path = {node.position, shootBase, shootTip};
      if (KeepPathInside(path, radius, upAxis, support)) {
        shootBase = path[1];
        shootTip = path[2];
        shootLength = vector3::Len(vector3::Sub(shootTip, shootBase));
        if (shootLength > 1e-9) shootDirection = vector3::Scale(vector3::Sub(shootTip, shootBase), 1 / shootLength);
      }
    }
    if (shownNow) addShootTube(branch, node, {node.position, shootBase, shootTip}, radius, radius * 0.8, node.occlusion);
    if (config.budLength > 0) pushBud(vector3::AddScaled(shootTip, shootDirection, -radius * 0.4), shootDirection, vector3::RotAxis(node.normal, node.direction, budAzimuth), config.budLength * AXIL_BUD_SHARE, node, branch.order + 0.5);
    if (settings.leafComplexity == LeafComplexity::Needle) {
      LeafSet& set = leafSets[static_cast<size_t>(needleTuftTemplate(settings))];
      const double shownScale = shownNow || !instanceSpan ? 1 : Mix(0.38, 1, Clamp(((*instanceSpan)[0] + (*instanceSpan)[1]) / 2 / yearsToMaturity, 0.08, 1)) / leafAgeScale;
      const double length = leafSize * shownScale * spurRandom.range(0.78, 1.18);
      const Vec3 frameX = vector3::Norm(vector3::RotAxis(InitialNormal(shootDirection), shootDirection, spurRandom.range(0, 6.28))), frameY = vector3::Cross(shootDirection, frameX);
      const double occlusion = Clamp(instanceLight(shootTip), 0.22, 1.0);
      const double tint = (1 + spurRandom.nextSigned() * 0.08) * LeafTone(config).brightness(shootTip, shootDirection);
      const std::optional<Timeline> timeline = leafLife(spurRandom.next());
      keepLeafRow(set, {shootTip[0], shootTip[1], shootTip[2], frameX[0] * length, frameX[1] * length, frameX[2] * length, frameY[0] * length, frameY[1] * length, frameY[2] * length, shootDirection[0] * length, shootDirection[1] * length, shootDirection[2] * length, 0, 0, 0, leafSettings->normalBias * 0.5, tint, branch.order + 0.5, occlusion, node.wind[0], node.wind[1], node.wind[2]},
                  timeline ? *timeline : ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
      if (shownNow) leafCount += set.needlesPerInstance;
      return;
    }
    const double shootLeafCount = js::Max(1, js::Round(settings.shortShootLeaves));
    const double leafAngle = DegreesToRadians(settings.shortShootLeafAngleDeg);
    const Vec3 referenceNormal = InitialNormal(shootDirection);
    const double startAzimuth = spurRandom.range(0, 6.28);
    const DrawSource keep = leafSource;
    leafSource = DrawSource::live(spurRandom);
    for (double leafIndex = 0; leafIndex < shootLeafCount; leafIndex++) {
      const Vec3 leafRadial = vector3::RotAxis(referenceNormal, shootDirection, startAzimuth + leafIndex * 2.39996 + spurRandom.nextSigned() * 0.25);
      const double t = shootLeafCount > 1 ? leafIndex / (shootLeafCount - 1) : 1;
      const Vec3 basePoint = vector3::AddScaled(vector3::AddScaled(shootBase, shootDirection, shootLength * (0.2 + 0.8 * t)), leafRadial, radius);
      const double outAngle = Clamp(leafAngle * Mix(1.35, 0.55, t), 0.1, 2.6);
      const Vec3 outDirection =
          settledLeaf(settings, vector3::Norm(vector3::Add(vector3::Scale(shootDirection, js::Cos(outAngle)), vector3::Scale(leafRadial, js::Sin(outAngle)))), Hash32(spurHash, leafIndex));
      const Vec3 side = vector3::Norm(vector3::Cross(shootDirection, leafRadial));
      const double jitteredLeafSize = leafSize * spurRandom.range(0.78, 1.18);
      placeLeaf(settings, basePoint, outDirection, side, jitteredLeafSize, node.wind, branch.order + 0.5);
    }
    leafSource = keep;
  };
  // node sheaths: sleeves of radius 1 at the base, one template per length (a step of
  // SHEATH_LENGTH_STEP), each instance scaled by its node's radius
  const Vec3 sheathRGB = HexRgb(config.sheathColor.view());
  std::map<int, int> sheathSets;
  for (Branch* branchPointer : branches) {
    Branch& branch = *branchPointer;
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
      if (!armatureLife(branch, node, false)) continue;
      // (its node's radius grown: a sheathed stem, a grass's or a bamboo's, thickens little after forming)
      const double radius = node.radius * 1.06;
      const double length = vector3::Len(vector3::Sub(nodes[nextIndex]->position, node.position)) * settings.nodeSheathLength;
      if (!(radius > 1e-6) || !(length > 1e-6)) continue;
      const int lengthStep = static_cast<int>(js::Round(js::Log(length / radius) / js::Log(SHEATH_LENGTH_STEP)));
      auto found = sheathSets.find(lengthStep);
      if (found == sheathSets.end()) {
        LeafSet leafSet;
        MeshBuffer sleeve;
        SleeveMesh(sleeve, {0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, 1.22 / 1.06, js::Pow(SHEATH_LENGTH_STEP, lengthStep), 0, js::PI * 2, sheathRGB, {0, 0, 0}, 0, 1);
        leafSet.lods.push_back(std::move(sleeve));
        leafSet.needleWidth = 2;
        found = sheathSets.emplace(lengthStep, static_cast<int>(leafSets.size())).first;
        leafSets.push_back(std::move(leafSet));
      }
      tagInstances('S', {branch.seed, double(i)});
      LeafSet& set = leafSets[static_cast<size_t>(found->second)];
      const Vec3 across = vector3::Norm(vector3::Perp(node.normal, node.direction));
      const Vec3 frameX = vector3::Scale(across, radius), frameY = vector3::Scale(vector3::Cross(node.direction, across), radius), frameZ = vector3::Scale(node.direction, radius);
      keepLeafRow(set, {node.position[0], node.position[1], node.position[2], frameX[0], frameX[1], frameX[2], frameY[0], frameY[1], frameY[2], frameZ[0], frameZ[1], frameZ[2], 0, 0, 0, 0, 1, branch.order + 0.3, node.occlusion, node.wind[0], node.wind[1], node.wind[2]}, ALWAYS, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
    }
  }
  instanceSpan.reset();
  // tendrils
  PRNG tendrilRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x7E4D2C11));
  OrganSet* tendrilSet = nullptr;
  auto emitTendril = [&](Branch& branch, const Params& settings, const Node& node, double azimuth, double leafSize, const std::optional<Span>& life,
                         bool now, const InstTag& key) {
    const Vec3 radial = vector3::RotAxis(node.normal, node.direction, azimuth);
    const Vec3 base = vector3::AddScaled(node.position, radial, node.radius * 0.9);
    const double lengthRatio = settings.tendrilLength * tendrilRandom.range(0.8, 1.2), fullLength = leafSize * lengthRatio;
    const Color color = color3::Scale(baseLeafColor, 0.85);
    const TendrilScene scene{&support, gravityScale, gravityDirection, upAxis};
    const double order = branch.order + 0.5;
    auto mesh = [&](MeshBuffer& targetMesh) { TendrilMesh(targetMesh, scene, base, radial, node.direction, fullLength, settings.tendrilCoils, node.radius, color, node.wind, order, node.occlusion); };
    if (!axisOrgans) {
      if (now) mesh(*leaves);
      return;
    }
    if (now) {
      MeshBuffer scratchMesh;
      mesh(scratchMesh);
      organTris += static_cast<double>(scratchMesh.indices.size()) / 3;
    }
    LightKeys* lightKeys = axisLight();
    Organ organ;
    organ.key = OrganKey{key, -1};
    organ.position = node.position;
    organ.radial = radial;
    organ.direction = node.direction;
    organ.length = {settings.leafSize * lengthRatio * 0.38, settings.leafSize * lengthRatio * 0.62};
    organ.coils = settings.tendrilCoils;
    organ.radius = node.radius;
    organ.color = color;
    organ.wind = node.wind;
    organ.order = order;
    organ.occlusion = node.occlusion;
    organ.life = life ? LinearInAge{(*life)[0], (*life)[1]} : LinearInAge{0, js::POSITIVE_INFINITY};
    if (lightKeys && node.radius > 1e-6) addRadiusKeys(organ, branch, node, *lightKeys);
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
  std::optional<JuvenileTwig> juvenileTwig;
  {
    double twigCount = 0, totalLength = 0, totalRadius = 0;
    for (const Branch* branch : matureList) {
      if (branch->order < 1 || branch->isAerial || !branch->matureChildNodes.empty() || branch->matureNodes.size() < 2) continue;
      const std::vector<Node*>& nodes = branch->matureNodes;
      for (size_t i = 1; i < nodes.size(); i++) totalLength += vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
      totalRadius += nodes[0]->radius;
      twigCount++;
    }
    if ((twigCount != 0.0) && totalLength / twigCount >= shortestInternode * 2) juvenileTwig = JuvenileTwig{totalLength / twigCount, totalRadius / twigCount};
  }
  const double juvenileRate = !branches.empty() ? branches[0]->length / yearsToMaturity : 0;
  using SpanAt = FnRef<std::optional<Span>(double)>;
  auto standIn = [&](const Params& settings, Branch& branch, const Vec3& base, const Vec3& direction, const Vec3& referenceNormal, double length, double radius,
                     const Vec3& wind, double seed, double startAzimuth, double whorlSize, double leafSize, double randomDraw, bool isNeedle,
                     SpanAt spanAt) {
    const Vec3 tip = vector3::AddScaled(base, direction, length);
    if (heightOf(tip) < LEAF_FLOOR + radius * 2) return;
    const double arch = length * 0.08, gold = 2.39996;
    auto pointAt = [&](double t) { return vector3::Add(vector3::Lerp(base, tip, t), {0, 2 * t * (1 - t) * arch, 0}); };
    if (isNeedle) {
      const double segmentLength = js::Max(0.005, settings.needleSegmentLength), segmentCount = js::Floor(length / segmentLength);
      for (double q = 0; q < segmentCount; q++) {
        needleRandom.setState(Nz(Hash32(branch.seed, seed + q, 0x6a746e)));
        const std::optional<Timeline> timeline = leafLife(needleRandom.next());
        instanceTimeline = timeline ? *timeline : ALWAYS;
        const double alongTwig = (q + 0.5) / segmentCount;
        if (spanAt) {
          instanceSpan = spanAt(alongTwig);
          if (!instanceSpan) continue;
        }
        const Vec3 segmentDirection = vector3::Norm(vector3::Sub(pointAt(js::Min(1, alongTwig + 0.05)), pointAt(js::Max(0, alongTwig - 0.05))));
        pushNeedles(settings, segmentLength, pointAt(alongTwig), segmentDirection, referenceNormal, radius * 0.7, wind, branch.order + 1.5);
      }
      return;
    }
    const double whorlCount = js::Max(1, js::Round(length / shortestInternode));
    for (double q = 0; q < whorlCount; q++) {
      const Vec3 whorlPoint = pointAt((q + 0.6) / whorlCount);
      if (spanAt) {
        instanceSpan = spanAt((q + 0.6) / whorlCount);
        if (!instanceSpan) continue;
      }
      for (double j = 0; j < whorlSize; j++) {
        const Vec3 radial = vector3::RotAxis(referenceNormal, direction, startAzimuth + q * gold + (j * 2 * js::PI) / whorlSize);
        const Vec3 outward = settledLeaf(settings, vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(direction, 0.55))), Hash32(branch.seed, seed, q * 64 + j, 0x6a706a));
        placeLeaf(settings, vector3::AddScaled(whorlPoint, radial, radius * 0.5), outward, vector3::Norm(vector3::Cross(direction, radial)),
                  leafSize * (0.78 + 0.4 * JsMod(randomDraw * 7919 + q * 0.29 + j * 0.37, 1)), wind, branch.order + 1.5);
      }
    }
  };
  auto emitJuvenile = [&](Branch& branch, const Params& settings, int startIndex, const std::vector<Node*>& nodes, bool shed) {
    if (!(branch.internode >= shortestInternode * 1.5) || (!playbackOn && ageYears >= branch.bareFrom)) return;
    const bool bareNow = shed || ageYears >= branch.bareFrom;
    const double leafSize = settings.leafSize * leafAgeScale, gold = 2.39996;
    const bool isNeedle = settings.leafComplexity == LeafComplexity::Needle;
    if (isNeedle && !juvenileTwig) return;
    const std::optional<JuvenileTwig>& twig = juvenileTwig;
    const double shortShootFraction = Clamp(settings.shortShootFraction, 0, 1);
    const double perBud = js::Max(1, settings.leafCluster * (1 - shortShootFraction) + shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves)));
    const double twigSpacing = twig ? twig->length * 0.8 : shortestInternode;
    double segmentStart = 0, segmentEnd = 0;
    for (auto i = static_cast<size_t>(js::Max(1, startIndex)); i < nodes.size(); i++, segmentStart = segmentEnd) {
      segmentEnd = segmentStart + vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
      Node& node = *nodes[i];
      const Node& previousNode = *nodes[i - 1];
      if (!(node.formedAt <= ageYears)) break;
      const double crownTime = node.crownTime, span = js::Min(crownTime - node.formedAt, juvenileYears);
      const bool segmentLeafyNow = !bareNow && crownTime > ageYears && crownTime != js::POSITIVE_INFINITY && ageYears - node.formedAt < span;
      if (!segmentLeafyNow && !playbackOn) continue;
      const Vec3 segmentVector = vector3::Sub(node.position, previousNode.position);
      const double segmentLength = segmentEnd - segmentStart;
      const double startTwig = js::Ceil(segmentStart / twigSpacing - 0.5), endTwig = js::Ceil(segmentEnd / twigSpacing - 0.5);
      const int nodeIndex = static_cast<int>(i);
      for (double k = startTwig; k < endTwig; k++) {
        const double randomDraw = Hash32(branch.seed, nodeIndex * 4096 + k, 0x6a7576) / 4294967296.0;
        const bool now = segmentLeafyNow && ageYears < node.formedAt + span * (0.35 + 0.65 * randomDraw);
        std::optional<Span> life;
        if (playbackOn) {
          const double chordLength = vector3::Len(vector3::Sub(node.position, previousNode.position));
          const Span tip = bareCut(branch, beforeKids(branch, nodeIndex, tipInterval(branch, previousNode, node, Clamp(((k + 0.5) * twigSpacing - segmentStart) / js::Max(1e-9, chordLength), 0, 1))));
          life = playbackLife(joinIntervals(tip, juvenileInterval(branch, nodeIndex, node, 0.35 + 0.65 * randomDraw)), now);
          if (!life) continue;
        } else if (!now)
          continue;
        const double shownAge = now ? ageYears : ((*life)[0] + (*life)[1]) / 2;
        instanceSpan = life;
        shownNow = now;
        tagInstances('J', {branch.seed, double(nodeIndex), k});
        leafSource.random->setState(Nz(Hash32(branch.seed, nodeIndex * 4096 + k, 0x6a6c66)));
        const double segmentFraction = Clamp(((k + 0.5) * twigSpacing - segmentStart) / js::Max(1e-9, segmentLength), 0, 1);
        const Vec3 point = vector3::Lerp(previousNode.position, node.position, segmentFraction), segmentDirection = vector3::Norm(segmentVector);
        const double azimuth = (nodeIndex * 7 + k) * gold;
        const Vec3 leafRadial = vector3::RotAxis(node.normal, segmentDirection, azimuth);
        const Vec3 basePoint =
            vector3::AddScaled(point, leafRadial, (now ? Mix(previousNode.radius, node.radius, segmentFraction) : Mix(playbackRadius(branch, previousNode, *life), playbackRadius(branch, node, *life), segmentFraction)) * 0.92);
        const Vec3 outDirection = vector3::Norm(vector3::Add(vector3::Scale(leafRadial, 0.78), vector3::Scale(segmentDirection, 0.55)));
        const double whorlSize = js::Floor(perBud) + (JsMod(randomDraw * 104729, 1) < JsMod(perBud, 1) ? 1 : 0);
        if (twig) {
          const double cap = js::Max(twig->length, 0.5 * orderSettings(settingsOrder(branch) + 1).lengthRatio * branch.length);
          const double lengthScale = 0.75 + 0.4 * JsMod(randomDraw * 7919, 1), xEnd = now ? ageYears : (*life)[1];
          auto mainAt = [&](double atAge) {
            return Clamp(twig->length + juvenileRate * (atAge - (now && atAge == ageYears ? node.formedAt : dateAt(node, atAge))) * 0.5, twig->length, cap) * lengthScale;
          };
          const double mainLength = playbackOn ? mainAt(xEnd) : Clamp(twig->length + juvenileRate * (shownAge - (now ? node.formedAt : dateAt(node, shownAge))) * 0.5, twig->length, cap) * lengthScale;
          auto reach = [&](double distance) -> std::optional<double> {
            double low = life ? (*life)[0] : 0, high = xEnd;
            if (mainAt(low) >= distance) return low;
            if (mainAt(high) < distance - 1e-9) return std::nullopt;
            for (int iteration = 0; iteration < 24; iteration++) {
              const double midpoint = (low + high) / 2;
              if (mainAt(midpoint) >= distance)
                high = midpoint;
              else
                low = midpoint;
            }
            return high;
          };
          auto spanFrom = [&](double distance) -> std::optional<Span> {
            if (!playbackOn || !life) return std::nullopt;
            const std::optional<double> reachedAge = reach(distance);
            if (!reachedAge) return std::nullopt;
            if (*reachedAge < (*life)[1]) return Span{js::Max((*life)[0], *reachedAge), (*life)[1]};
            return std::nullopt;
          };
          const std::optional<Span> keepSpan = instanceSpan;
          const double sideCount = js::Floor(mainLength / (twig->length * 0.8)) - 1;
          const double mainRadius = js::Min(twig->radius * js::Sqrt(1 + js::Max(0, sideCount)), (now ? node.radius : playbackRadius(branch, node, *life)) * 0.5);
          const Vec3 referenceNormal = vector3::Norm(vector3::Perp(node.normal, outDirection));
          const double clusterSize = js::Max(1, js::Round(settings.leafCluster));
          auto mainSpan = [&](double alongMain) { return spanFrom(alongMain * mainLength); };
          SpanAt mainSpanAt;
          if (playbackOn) mainSpanAt = mainSpan;
          standIn(settings, branch, basePoint, outDirection, referenceNormal, mainLength, mainRadius, node.wind, (nodeIndex * 4096 + k) * 64, azimuth, clusterSize, leafSize, randomDraw, isNeedle, mainSpanAt);
          for (double q = 0; q < sideCount; q++) {
            const double alongMain = (q + 1) / (sideCount + 1);
            const Vec3 sideBase = vector3::AddScaled(basePoint, outDirection, mainLength * alongMain);
            const double sideAzimuth = azimuth + (q + 1) * gold * 1.3;
            const Vec3 radial = vector3::RotAxis(referenceNormal, outDirection, sideAzimuth);
            const Vec3 sideDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.75), vector3::Scale(outDirection, 0.65)));
            const std::optional<Span> sideSpan = playbackOn ? spanFrom(js::Min(mainLength, mainLength * alongMain + twig->length * 0.8)) : std::nullopt;
            if (playbackOn && !sideSpan) continue;
            auto sideAt = [&](double) { return sideSpan; };
            SpanAt sideSpanAt;
            if (sideSpan) sideSpanAt = sideAt;
            standIn(settings, branch, sideBase, sideDirection, vector3::Norm(vector3::Perp(referenceNormal, sideDirection)), twig->length * (0.7 + 0.4 * JsMod(randomDraw * 104729 + q * 0.31, 1)), twig->radius,
                    node.wind, (nodeIndex * 4096 + k) * 64 + 8 * (q + 1), sideAzimuth, clusterSize, leafSize * 0.95, randomDraw, isNeedle, sideSpanAt);
          }
          instanceSpan = keepSpan;
          continue;
        }
        for (double j = 0; j < whorlSize; j++) {
          const Vec3 radial = (j != 0.0) ? vector3::RotAxis(node.normal, segmentDirection, azimuth + (j * 2 * js::PI) / whorlSize) : leafRadial;
          const Vec3 outward = (j != 0.0) ? vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(segmentDirection, 0.55))) : outDirection;
          const Vec3 side = vector3::Norm(vector3::Cross(segmentDirection, radial));
          placeLeaf(settings, (j != 0.0) ? vector3::AddScaled(basePoint, outward, leafSize * 0.08) : basePoint, settledLeaf(settings, outward, Hash32(branch.seed, nodeIndex * 4096 + k, j, 0x6a706a)), side,
                    leafSize * (0.78 + 0.4 * JsMod(randomDraw * 7919 + j * 0.37, 1)), node.wind, branch.order + 0.5);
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
  for (Branch* branchPointer : axes) {
    Branch& branch = *branchPointer;
    const bool shed = static_cast<unsigned int>(liveAxes.contains(branchPointer)) == 0u;
    const std::vector<Node*>& nodes = shed ? branch.nodesAll : branch.nodes;
    if (!shed) record(foliageRecorder, &branch);
    setCar(shed ? -1 : carOf(&branch));
    windCarNow = carOf(&branch);
    if (skipCluster(branch)) continue;
    const Params& settings = orderSettings(settingsOrder(branch));
    emitArmature(branch, settings, nodes, shed);
    emitWoodLumps(branch, nodes, shed);
    emitCatkins(branch, nodes, shed);
    if (!settings.leafyWhenYoung) continue;
    useLeafSettings(&settings);
    const bool isNeedle = settings.leafComplexity == LeafComplexity::Needle;
    if (isNeedle) {
      emitNeedles(branch, settings, nodes, shed);
      emitJuvenile(branch, settings, 0, nodes, shed);
      // (on to the nodes for their spurs' tufts)
      if (!(settings.needlesOnShortShoots && settings.shortShootFraction > 0)) continue;
    }
    if (!isNeedle && settings.leafComplexity != LeafComplexity::SpineCluster && !isRibbed)
      emitJuvenile(branch, settings, static_cast<int>(js::Floor(branch.matureNodeCount * settings.foliageStart)), nodes, shed);
    const double divergenceAngle = DegreesToRadians(settings.divAngle);
    const double leafSize = settings.leafSize * leafAgeScale;
    auto apicalScale = [&](const Node& node) {
      return settings.leafSizeApical == 1 ? 1 : Mix(1, js::Max(0.05, settings.leafSizeApical), Clamp(node.axisFraction / js::Max(1e-6, nodes.back()->axisFraction), 0, 1));
    };
    const auto startIndex = static_cast<size_t>(js::Max(1, js::Floor(branch.matureNodeCount * settings.foliageStart)));
    if (!shed && settings.leafComplexity != LeafComplexity::SpineCluster && !isRibbed && !isCladode) emitBudsAndScars(branch, settings, nodes, startIndex);
    // the bare nodes below keep a share of their leaves: green till the axis has grown as far
    // again past them, then dead, hanging dry down the axis
    if (settings.deadLeavesKept > 0 && !shed && settings.leafComplexity == LeafComplexity::Simple && !isRibbed && !isCladode && nodes.size() > 1) {
      const Vec3 dry = HexRgb(config.senescentColor.view());
      Color deadColor = Color::sized(3);
      for (int k = 0; k < 3; k++) deadColor[k] = dry[k];
      const Color liveColor = baseLeafColor;
      for (size_t i = 1; i < std::min(startIndex, nodes.size()); i++) {
        Node& node = *nodes[i];
        if (!node.isNode || node.inWood || budsOf(node).empty()) continue;
        PRNG deadRandom(Nz(Hash32(branch.seed, static_cast<double>(i), 0x64656c)));
        if (!(deadRandom.next() < settings.deadLeavesKept)) continue;
        const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budsOf(node)[0] + deadRandom.range(-0.4, 0.4));
        const Vec3 basePoint = vector3::AddScaled(node.position, radial, node.radius * 0.92);
        const Vec3 side = vector3::Norm(vector3::Cross(node.direction, radial));
        const double size = leafSize * deadRandom.range(0.6, 1) * apicalScale(node);
        const Vec3 hanging = vector3::Norm(vector3::AddScaled(vector3::Scale(radial, deadRandom.range(0.35, 0.8)), gravityDirection, 1));
        const Vec3 live = pitchedLeaf(settings, droopedLeaf(settings, vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(node.direction, 0.55)))), [&] { return deadRandom.nextSigned(); });
        const bool past = i + startIndex < nodes.size();
        const double from = playbackOn ? formedInterval(*nodes[std::min(nodes.size() - 1, i + startIndex)])[0] : 0;
        tagInstances('D', {branch.seed, static_cast<double>(i)});
        auto emit = [&](bool dead, std::optional<Span> span, bool now) {
          leafSource.random->setState(Nz(Hash32(branch.seed, static_cast<double>(i), dead ? 0x646c76 : 0x6c6976)));
          instanceSpan = span;
          shownNow = now;
          baseLeafColor = dead ? deadColor : liveColor;
          deadLeafOrgan = dead;
          axisNode = AxisNode{&branch, &node};
          axisLeafOrgan(basePoint, dead ? hanging : live, side, size, node.wind, branch.order + 0.5);
          axisNode.reset();
        };
        if (!playbackOn)
          emit(past, std::nullopt, true);
        else {
          const double formed = formedInterval(node)[0];
          if (const std::optional<Span> span = playbackLife(intersectIntervals({formed, from}, axisInterval(branch)), formed <= ageYears && ageYears < from)) emit(false, span, !((*span)[1] < js::POSITIVE_INFINITY));
          if (const std::optional<Span> span = playbackLife(intersectIntervals({from, js::POSITIVE_INFINITY}, axisInterval(branch)), from <= ageYears)) emit(true, span, !((*span)[1] < js::POSITIVE_INFINITY));
        }
        deadLeafOrgan = false;
        baseLeafColor = liveColor;
        instanceSpan.reset();
        shownNow = true;
      }
    }
    std::set<int> childAt;
    for (const Child& child : branch.children) childAt.insert(child.nodeIndex);
    // a ribbed stem's ribs fade where a branch joins it (TubeSet.crossSection); what stands on them comes down with them
    struct Borne {
      const Branch* branch;
      Vec3 junction;
      double radius, from;
    };
    std::vector<Borne> borne;
    const bool ribsFade = isRibbed && config.ribDepth > 0 && !branch.isAerial;
    if (ribsFade) {
      auto bear = [&](const Branch& kid, int at) {
        const auto& kidNodes = nodesOf(kid);
        if (kid.isAerial || kidNodes.size() < 2 || at < 0 || at >= static_cast<int>(nodes.size())) return;
        borne.push_back({&kid, nodes[static_cast<size_t>(at)]->position, kidNodes[0]->radius * (1 - config.jointConstriction), playbackOn ? axisInterval(kid)[0] : -js::POSITIVE_INFINITY});
      };
      if (playbackOn)
        for (const auto& [at, kids] : branch.kidsAt)
          for (const Branch* kid : kids) bear(*kid, at);
      else
        for (const Child& child : branch.children) bear(*child.branch, child.nodeIndex);
    }
    // how far the ribs stand (0..1) under a point on the round of `node`, at time `when`
    auto ribsStand = [&](const Node& node, const Vec3& onRound, double when) {
      double stand = 1;
      if (branch.parentBranch && !branch.parentBranch->isAerial && config.branchCollar + JUNCTION_FILLET * config.junctionBlend > 0) {
        const Branch& parent = *branch.parentBranch;
        const auto& parentNodes = branch.parentIndex < static_cast<int>(parent.nodes.size()) ? parent.nodes : parent.nodesAll;
        const Node& parentNode = *parentNodes[static_cast<size_t>(branch.parentIndex)];
        const Vec3 offset = vector3::Sub(node.position, parentNode.position);
        double along = vector3::Dot(offset, parentNode.direction);
        if (&parentNode == parentNodes.back()) along = js::Min(along, 0);
        const double bark = parentNode.radius * (1 - config.ribDepth), baseRadius = nodes[0]->radius * (1 - config.jointConstriction);
        stand = SmoothStep(0, 1, (vector3::Len(vector3::AddScaled(offset, parentNode.direction, -along)) - bark) / js::Max(1e-6, 1.5 * baseRadius));
      }
      const Borne* thickest = nullptr;
      for (const Borne& kid : borne)
        if (kid.from <= when && (thickest == nullptr || kid.radius > thickest->radius) && vector3::Len(vector3::Sub(node.position, kid.junction)) <= RIB_FADE_REACH * kid.radius) thickest = &kid;
      if (thickest != nullptr) {
        const auto& kidNodes = nodesOf(*thickest->branch);
        const Vec3 out = vector3::Norm(vector3::Sub(kidNodes[1]->position, kidNodes[0]->position)), offset = vector3::Sub(onRound, kidNodes[0]->position);
        const double fromRay = vector3::Len(vector3::AddScaled(offset, out, -js::Max(0, vector3::Dot(offset, out))));
        stand *= SmoothStep(1.1 * thickest->radius, 2.2 * thickest->radius, fromRay);
      }
      return stand;
    };
    for (size_t i = startIndex; i < nodes.size(); i++) {
      Node& node = *nodes[i];
      if (!node.isNode) continue;
      const int nodeIndex = static_cast<int>(i);
      // a juvenile node's leaves are the juvenile form's (heteroblasty)
      const Params& leafParams = nodeSettings(settingsOrder(branch), node);
      const double nodeLeafSize = &leafParams == &settings ? leafSize : leafParams.leafSize * leafAgeScale;
      useLeafSettings(&leafParams);
      const int leafStage = shed ? 0 : leafState(branch, node, ageYears);
      const Span leafInterval = playbackOn ? leafingInterval(branch, node, false) : NONE, spurInterval = playbackOn ? leafingInterval(branch, node, true) : NONE;
      Span kidInterval = NONE;
      if (playbackOn) {
        auto found = branch.kidsAt.find(nodeIndex);
        if (found != branch.kidsAt.end())
          for (const Branch* kidBranch : found->second) kidInterval = joinIntervals(kidInterval, axisInterval(*kidBranch));
      }
      struct Piece {
        double start, end;
        bool kid;
      };
      std::vector<Piece> pieces;
      if (!(kidInterval[0] < kidInterval[1]))
        pieces = {{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, false}};
      else
        pieces = {{-js::POSITIVE_INFINITY, kidInterval[0], false}, {kidInterval[0], kidInterval[1], true}, {kidInterval[1], js::POSITIVE_INFINITY, false}};
      // (and a piece from each branch that comes to fade the ribs here)
      for (const Borne& kid : borne) {
        if (!playbackOn || vector3::Len(vector3::Sub(node.position, kid.junction)) > RIB_FADE_REACH * kid.radius) continue;
        for (size_t at = 0; at < pieces.size(); at++)
          if (pieces[at].start < kid.from && kid.from < pieces[at].end) {
            pieces.insert(pieces.begin() + static_cast<std::ptrdiff_t>(at) + 1, {kid.from, pieces[at].end, pieces[at].kid});
            pieces[at].end = kid.from;
            break;
          }
      }
      // (and pieces enough that a long-lived leaf stays on wood thickening under it)
      if (playbackOn) {
        std::vector<Piece> stepped;
        for (const Piece& piece : pieces) {
          const double from = js::Max(piece.start, leafInterval[0]), until = js::Min(js::Min(piece.end, leafInterval[1]), ageYears);
          const double thickening = until > from ? js::Abs(woodRadius(branch, node, until) - woodRadius(branch, node, from)) : 0;
          const double steps = Clamp(js::Ceil(thickening / (LEAF_SEAT_STEP * leafSize)), 1, MAX_LEAF_SEATS);
          for (double step = 0; step < steps; step++)
            stepped.push_back({step == 0 ? piece.start : Mix(from, until, step / steps), step == steps - 1 ? piece.end : Mix(from, until, (step + 1) / steps), piece.kid});
        }
        pieces = std::move(stepped);
      }
      const double radiusNow = node.radius;
      for (const Piece& piece : pieces) {
        const bool here = !shed && ageYears >= piece.start && ageYears < piece.end;
        if (!playbackOn && !here) continue;
        const bool kid = here ? childAt.contains(nodeIndex) : piece.kid, leafNow = here && leafStage == 2, spurNow = here && leafStage >= 1;
        const std::optional<Span> leafSpan = playbackOn ? playbackLife(intersectIntervals(leafInterval, {piece.start, piece.end}), leafNow) : std::nullopt;
        const std::optional<Span> spurSpan = playbackOn ? playbackLife(intersectIntervals(spurInterval, {piece.start, piece.end}), spurNow) : std::nullopt;
        const bool showLeaves = playbackOn ? leafSpan.has_value() : leafNow, showSpurs = playbackOn ? spurSpan.has_value() : spurNow;
        if (!showLeaves && !showSpurs) continue;
        tagInstances('L', {branch.seed, double(nodeIndex)});
        leafSource.random->setState(Nz(Hash32(branch.seed, nodeIndex, 0x6c6561)));
        spurRandom.setState(Nz(Hash32(branch.seed, nodeIndex, 0x737072)));
        tendrilRandom.setState(Nz(Hash32(branch.seed, nodeIndex, 0x74656e)));
        if (node.inWood) continue;
        // wood dead of its medium keeps its spines and a few dead leaves
        if (node.axisFraction >= branch.deadFrom ? !(settings.leafComplexity == LeafComplexity::SpineCluster || keepsDeadLeaves(branch, nodeIndex)) : diedBack(settings, branch, node.axisFraction)) continue;
        const double clusterSize = leafParams.leafCluster;
        const size_t budCount = budsOf(node).size();
        std::vector<bool> spur(budCount, false);
        if (settings.shortShootFraction > 0 && !kid)
          for (size_t bud = 0; bud < budCount; bud++) spur[bud] = spurRandom.next() < settings.shortShootFraction;
        instanceSpan = leafSpan;
        shownNow = leafNow;
        if (!shownNow && leafSpan) node.radius = static_cast<float>(playbackRadius(branch, node, *leafSpan));
        const auto budTotal = static_cast<double>(budCount);
        for (double k = 0; k < budTotal * clusterSize; k++) {
          const auto bud = static_cast<size_t>(js::Floor(k / clusterSize));
          const double clusterSlot = JsMod(k, clusterSize);
          if (spur[bud] || !showLeaves || isNeedle) continue;
          const double spread = budCount == 1 ? divergenceAngle : (js::PI * 2) / (budTotal * clusterSize);
          double azimuth = budsOf(node)[bud] + clusterSlot * spread + leafSource.nextSigned() * 0.2;
          if (isRibbed) {
            const double ribIndex = js::Round((azimuth / (js::PI * 2)) * config.ribCount);
            azimuth = (ribIndex / config.ribCount) * js::PI * 2;
          }
          Vec3 radial = vector3::RotAxis(node.normal, node.direction, azimuth);
          const double ribs = ribsFade ? ribsStand(node, vector3::AddScaled(node.position, radial, node.radius), piece.start) : 1;
          const double off = node.radius * (isRibbed ? 1 + config.ribDepth * 0.95 * ribs : 0.92);
          Vec3 basePoint = vector3::AddScaled(node.position, radial, off);
          if (isCladode && !branch.isAerial) {
            const double padRadius = node.radius * cladodeScale(node.axisFraction / js::Max(1e-6, nodes.back()->axisFraction));
            const Vec3 binormal = vector3::Cross(node.direction, node.normal);
            const double cosAzimuth = js::Cos(azimuth), sinAzimuth = js::Sin(azimuth);
            const std::array<double, 2> padSemiAxes = padAxes(padRadius);
            basePoint = vector3::Add(node.position, vector3::Add(vector3::Scale(node.normal, cosAzimuth * padSemiAxes[0]), vector3::Scale(binormal, sinAzimuth * padSemiAxes[1])));
            radial = vector3::Norm(vector3::Add(vector3::Scale(node.normal, cosAzimuth / padSemiAxes[0]), vector3::Scale(binormal, sinAzimuth / padSemiAxes[1])));
          }
          Vec3 outDirection = isRibbed || isCladode ? radial : vector3::Norm(vector3::Add(vector3::Scale(radial, 0.78), vector3::Scale(node.direction, 0.55)));
          if (effectiveProstration > 0.2) outDirection = vector3::Norm(vector3::Lerp(outDirection, vector3::Norm({radial[0] * 0.45, 1, radial[2] * 0.45}), effectiveProstration * 0.85));
          outDirection = pitchedLeaf(settings, droopedLeaf(settings, outDirection), [&] { return leafSource.nextSigned(); });
          Vec3 side = vector3::Norm(vector3::Cross(effectiveProstration > 0.2 ? Vec3{0, 1, 0} : Vec3(node.direction), radial));
          const double nominalLeafSize = nodeLeafSize;
          const NodeSupport& nodeSupport = supportOf(node);
          if (nodeSupport.normal && nodeSupport.radius < nominalLeafSize) {
            const double into = vector3::Dot(outDirection, *nodeSupport.normal);
            if (into < 0.3) {
              outDirection = vector3::Norm(vector3::AddScaled(outDirection, *nodeSupport.normal, 0.3 - into));
              side = vector3::Norm(vector3::Perp(side, outDirection));
            }
          }
          if (nodeSupport.normal && !isRibbed && !isCladode && !(nodeSupport.radius < nominalLeafSize)) {
            const Vec3 supportNormal = *nodeSupport.normal, tangent = vector3::Perp(radial, supportNormal);
            const double tangentLength = vector3::Len(tangent);
            Vec3 along = vector3::Norm(vector3::Add(tangentLength > 1e-3 ? vector3::Scale(tangent, 0.8 / tangentLength) : vector3::Scale(node.direction, 0.8), vector3::Scale(node.direction, 0.4)));
            const Vec3 downslope = vector3::Perp({0, -1, 0}, supportNormal);
            const double downslopeLength = vector3::Len(downslope);
            if (settings.leafDroopDeg > 0 && gravityScale > 0 && downslopeLength > 1e-3)
              along = vector3::Norm(vector3::Lerp(along, vector3::Scale(downslope, 1 / downslopeLength), Clamp(settings.leafDroopDeg / 180 * js::Min(1, gravityScale), 0, 1)));
            outDirection = vector3::Norm(vector3::AddScaled(along, supportNormal, 0.3));
            side = vector3::Norm(vector3::Cross(supportNormal, outDirection));
            basePoint = vector3::AddScaled(node.position, supportNormal, node.radius * 0.92);
          }
          const double jitteredLeafSize = nodeLeafSize * leafSource.range(0.78, 1.18) * apicalScale(node);
          if (inParent(branch, basePoint, shownNow ? std::nullopt : leafSpan)) continue;
          axisNode = AxisNode{&branch, &node};
          placeLeaf(leafParams, basePoint, outDirection, side, jitteredLeafSize, node.wind, branch.order + 0.5);
          axisNode.reset();
        }
        tagInstances('L', {branch.seed, double(nodeIndex)}, true);
        instanceSpan = spurSpan;
        shownNow = spurNow;
        node.radius = static_cast<float>(!shownNow && spurSpan ? playbackRadius(branch, node, *spurSpan) : radiusNow);
        if (showSpurs)
          for (size_t bud = 0; bud < budCount; bud++)
            if (spur[bud]) emitShortShoot(branch, leafParams, node, budsOf(node)[bud], nodeLeafSize * apicalScale(node), Hash32(branch.seed, nodeIndex, bud, 0x73706a));
        node.radius = static_cast<float>(radiusNow);
        instanceSpan.reset();
        shownNow = true;
        if ((leafNow || (axisOrgans && leafSpan)) && settings.tendrilProb > 0 && budCount > 0 && tendrilRandom.next() < settings.tendrilProb)
          emitTendril(branch, settings, node, budsOf(node)[0] + js::PI, leafSize, leafSpan, leafNow, InstTag{'T', 2, false, {branch.seed, double(nodeIndex), 0}});
      }
    }
  }
}

} // namespace verdant
