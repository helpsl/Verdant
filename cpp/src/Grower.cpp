// Grower's setup and PASS 1, the skeleton.
#include "Grower.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "OrganMesh.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Support.hpp"
#include "WoodSpace.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace verdant {

namespace {
// a row-planted stem's stray off the row's line, as a share of the basal ring's offset
constexpr double ROW_STRAY = 0.25;
// a submerged ribbon's ends rounded off (laminaApexShape and laminaBaseShape): about as wide all along
constexpr double SUBMERGED_RIBBON_ENDS = 0.85;
// a dissected submerged leaf's axis a thread too (leaf.rachisRadiusRatio at most this)
constexpr double SUBMERGED_RACHIS_RADIUS = 0.003;
// an oval pad (cladode): where it is widest, how straight its sides run from the joint
// (1 a wedge, 0.5 round), its width at the joint and at the tip as shares of its widest,
// and how far out toward its rim a pad on it is seated
constexpr double PAD_WIDEST_AT = 0.6, PAD_BASE_STRAIGHTNESS = 0.95, PAD_JOINT_SHARE = 0.16, PAD_TIP_SHARE = 0.04, PAD_RIM_SEAT = 0.82;
// a plant failing in its rooting medium: the yellow its greens turn to and how far, before
// they brown; the droop its leaves wilt to as its shoots die back; its roots' reach at vigor 0
constexpr std::string_view CHLOROTIC_COLOR = "#c9bd5a";
constexpr double MAX_TURN_FROM_WOOD = 0.6; // radians a step
constexpr double SPACE_PULL = 5;           // the most space competition bends a tip, as a tropism's weight at weight 1
constexpr double WIRE_END_TURN = 0.15;     // metres: how far short of a wire's end a shoot trained along it turns
constexpr double WIRE_TIE_REACH = 0.6;     // metres: how far from its wire a shoot trained along it is drawn in
constexpr double STEPS_SEEN_AHEAD = 3;     // how far ahead of its tip a growing axis meets wood, in steps
// support.reachM: a held axis starts turning back from this share of the reach, as hard as a climber
// turns to its support at full reach; within this share past it a new axis counts as held
constexpr double REACH_TURN_FROM = 0.6, REACH_TURN = 3.4, REACH_SLACK = 0.02;
// a stiff pad finding room: the pieces its length is tried in, the swings about its parent's axis and the twists about its own it tries, and the steps between them (radians)
constexpr int PAD_PIECES = 10, PAD_SWINGS = 9, PAD_TWISTS = 5;
// (a pad's joint is narrow: the stretch at its base that may touch the wood it grew from is a round stem's, divided by PAD_JOINT_TIGHTNESS)
constexpr double PAD_SWING_STEP = 0.4, PAD_TWIST_STEP = 0.75, PAD_JOINT_TIGHTNESS = 2.5;
constexpr double FLAGGED_TIP_RADIUS = 0.02; // metres: the thickest growing tip the wind trains in full
constexpr double CHLOROSIS_REACH = 0.65, WILTED_LEAF_DROOP_DEG = 150, FAILING_ROOT_EXTENT = 0.4;
// a site's stress (docs/site.md; our judgement throughout). How far inside each limit of its
// tolerance a plant is at full vigor:
constexpr double SUMMER_MARGIN_C = 4, WINTER_MARGIN_C = 6, MOISTURE_MARGIN = 0.15, PH_MARGIN = 0.75;
constexpr double POOR_SOIL_STRESS = 0.6;          // on soil with nothing in it
constexpr double DWARFED_DIES_BELOW_VIGOR = 0.25; // a plant only dwarfed by its site lives down to here
// at its cold limit a tree is krummholz: shorter again, and trained by the wind
constexpr double KRUMMHOLZ_LENGTH = 0.6, KRUMMHOLZ_FLAGGING = 0.5;
// in full drought: smaller and fewer leaves, roots reaching further and steeper down
constexpr double DROUGHT_LEAF = 0.7, DROUGHT_LEAVES_KEPT = 0.6, DROUGHT_ROOT_REACH = 1.4, DROUGHT_ROOT_DIP = 1.6;
constexpr double SHALLOW_ROOT_DIP = 0.2; // on soil of no depth, or sodden: a root plate
// an air-dry leaf (environment.deadForYears): its blade narrower by its lost area (Blonder et al.
// 2012: 22% on average, taken across the blade), folded up along its midrib, curled from its
// upper face and crinkled; a compound leaf's leaflets folded down off the rachis; and, by its
// weight, drooping from its petiole (our judgement of dried crop leaves, but the area)
constexpr double DRIED_LEAF_NARROWING = 0.22, DRIED_LEAF_FOLD_DEG = 70, DRIED_LEAF_CURL = 1.2, DRIED_LEAF_CRINKLE = 0.35;
constexpr double DRIED_LEAFLET_FOLD_DEG = 75, DRIED_LEAF_DROOP_DEG = 50;

// '#rrggbb' turned toward another by share, in sRGB; any other form stays as it is
Str HexToward(const Str& color, std::string_view target, double share) {
  const std::string_view hex = color.view();
  if (color.null || hex.size() != 7 || target.size() != 7 || hex[0] != '#' || target[0] != '#') return color;
  constexpr char DIGITS[] = "0123456789abcdef";
  char mixed[7] = {'#'};
  for (size_t channel = 0; channel < 3; channel++) {
    const double from = detail::ParseHex2(hex.substr(1 + 2 * channel, 2)), toward = detail::ParseHex2(target.substr(1 + 2 * channel, 2));
    if (std::isnan(from) || std::isnan(toward)) return color;
    const auto byte = static_cast<unsigned>(Clamp(js::Round(Mix(from, toward, share)), 0, 255));
    mixed[1 + 2 * channel] = DIGITS[byte >> 4];
    mixed[2 + 2 * channel] = DIGITS[byte & 15];
  }
  return Str(std::string_view(mixed, sizeof mixed));
}
} // namespace

Grower::SiteResponse Grower::siteResponse(const Params& params) {
  SiteResponse response;
  response.medium = params.rootMedium;
  const double tolerance = params.rootMedium == RootMedium::Soil ? params.vigorInSoil : params.rootMedium == RootMedium::WaterCulture ? params.vigorInWaterCulture
                                                                                    : params.rootMedium == RootMedium::Mist           ? params.vigorInMist
                                                                                                                                      : params.vigorBareRooted;
  const double mediumVigor = Clamp(tolerance, 0, 1);
  // the site is the soil's: a plant out of soil answers its medium and the air alone
  SiteStress& stress = response.stress;
  stress = siteStress(params);
  if (params.rootMedium != RootMedium::Soil) stress.drought = stress.waterlogging = stress.thinSoil = stress.poorSoil = stress.acidSoil = stress.limySoil = 0;
  response.vigor = mediumVigor;
  if (mediumVigor < 1) response.limitedBy = SiteLimit::RootMedium;
  auto limit = [&](double stressed, SiteLimit by) {
    if (1 - stressed < response.vigor) {
      response.vigor = 1 - stressed;
      response.limitedBy = by;
    }
  };
  limit(stress.coolSummer, SiteLimit::CoolSummer);
  limit(stress.hotSummer, SiteLimit::HotSummer);
  limit(stress.frost, SiteLimit::Frost);
  limit(stress.mildWinter, SiteLimit::MildWinter);
  limit(stress.drought, SiteLimit::Drought);
  limit(stress.waterlogging, SiteLimit::Waterlogging);
  limit(stress.thinSoil, SiteLimit::ThinSoil);
  limit(stress.poorSoil, SiteLimit::PoorSoil);
  limit(stress.acidSoil, SiteLimit::AcidSoil);
  limit(stress.limySoil, SiteLimit::LimySoil);
  if (!(response.vigor < 1)) return response;
  const double vigor = response.vigor;
  response.stunted = true;
  response.lengthScale = Mix(STUNTED_LENGTH, 1, vigor) * Mix(1, KRUMMHOLZ_LENGTH, stress.coolSummer);
  response.leafScale = Mix(STUNTED_LEAF, 1, vigor) * Mix(1, DROUGHT_LEAF, stress.drought);
  response.girthScale = Mix(STUNTED_GIRTH, 1, vigor);
  response.floweringShare = Clamp((vigor - FLOWERS_FROM_VIGOR) / (1 - FLOWERS_FROM_VIGOR), 0, 1);
  // what kills from the tips (the medium, frost, heat, drought, sodden soil) does so from a
  // higher vigor than what only dwarfs (a cool summer, a mild winter, the soil's depth and kind)
  const double killingVigor = js::Min(js::Min(mediumVigor, 1 - js::Max(stress.frost, stress.hotSummer)), 1 - js::Max(stress.drought, stress.waterlogging));
  response.diebackShare = js::Max(Clamp(1 - killingVigor / DIEBACK_BELOW_VIGOR, 0, 1), Clamp(1 - vigor / DWARFED_DIES_BELOW_VIGOR, 0, 1));
  response.growthShare = Mix(1, SEEDLING_GROWTH_SHARE, response.diebackShare);
  const double storedWater = Clamp(js::OrElse(params.stemWaterStorage, 0), 0, 1);
  response.tipDieback = response.diebackShare * (1 - storedWater);
  if (response.tipDieback < LEAST_TIP_DIEBACK) response.tipDieback = 0;
  const bool wetMedium = params.rootMedium == RootMedium::WaterCulture || params.rootMedium == RootMedium::Mist;
  const double rotting = js::Max(wetMedium ? Clamp(1 - mediumVigor / DIEBACK_BELOW_VIGOR, 0, 1) : 0, Clamp(1 - (1 - stress.waterlogging) / DIEBACK_BELOW_VIGOR, 0, 1));
  response.basalRot = rotting * storedWater * BASAL_ROT_REACH;
  const double parched = js::Max(params.rootMedium == RootMedium::None ? 1 - mediumVigor : 0, stress.drought);
  response.girthScale *= 1 - SHRIVELLED_GIRTH * storedWater * parched;
  // yellowing is the roots failing to feed the leaves; cold and drought brown them instead
  const double feedingVigor = js::Min(js::Min(mediumVigor, 1 - stress.waterlogging), 1 - js::Max(stress.poorSoil, js::Max(stress.acidSoil, stress.limySoil)));
  response.chlorosis = Clamp((1 - feedingVigor) / (1 - FLOWERS_FROM_VIGOR), 0, 1);
  response.browning = response.tipDieback;
  response.rootExtent = Mix(FAILING_ROOT_EXTENT, 1, js::Min(mediumVigor, 1 - js::Max(stress.frost, stress.waterlogging))) * Mix(1, DROUGHT_ROOT_REACH, stress.drought);
  response.rootDipScale = Mix(1, SHALLOW_ROOT_DIP, js::Max(stress.thinSoil, stress.waterlogging)) * Mix(1, DROUGHT_ROOT_DIP, stress.drought);
  response.leafCountScale = Mix(1, DROUGHT_LEAVES_KEPT, stress.drought);
  response.flaggingGain = KRUMMHOLZ_FLAGGING * stress.coolSummer;
  return response;
}

Grower::SiteStress Grower::siteStress(const Params& params) {
  // 0 inside [least + margin, most - margin], rising to 1 at each limit; a null limit is none
  auto outside = [](double value, double least, double most, double margin, double& below, double& above) {
    if (IsNull(value)) return;
    if (!IsNull(least)) below = Clamp((least + margin - value) / margin, 0, 1);
    if (!IsNull(most)) above = Clamp((value - (most - margin)) / margin, 0, 1);
  };
  SiteStress stress;
  outside(params.warmestMonthC, params.warmestMonthMin, params.warmestMonthMax, SUMMER_MARGIN_C, stress.coolSummer, stress.hotSummer);
  outside(params.coldestMonthC, params.coldestMonthMin, params.coldestMonthMax, WINTER_MARGIN_C, stress.frost, stress.mildWinter);
  outside(params.soilMoisture, params.soilMoistureMin, params.soilMoistureMax, MOISTURE_MARGIN, stress.drought, stress.waterlogging);
  outside(params.soilPH, params.soilPHMin, params.soilPHMax, PH_MARGIN, stress.acidSoil, stress.limySoil);
  if (!IsNull(params.soilDepth) && params.soilDepthNeeded > 0) stress.thinSoil = Clamp(1 - params.soilDepth / params.soilDepthNeeded, 0, 1);
  // poor soil dwarfs and yellows a plant; alone it does not kill it
  if (!IsNull(params.soilFertility) && params.soilFertilityNeeded > 0) stress.poorSoil = POOR_SOIL_STRESS * Clamp(1 - params.soilFertility / params.soilFertilityNeeded, 0, 1);
  return stress;
}

void Grower::stuntBySite(Params& settings) const {
  if (!site.stunted) return;
  settings.ontogenyAge *= site.growthShare;
  settings.trunkHeight *= site.lengthScale;
  if (settings.internodeLength > 0) settings.internodeLength *= site.lengthScale;
  settings.stolonLength *= site.lengthScale;
  settings.trunkRadius *= site.girthScale;
  settings.leafSize *= site.leafScale;
  settings.crownRadius *= site.leafScale;
  settings.tuberLength *= site.leafScale;
  settings.leafDensity *= site.leafCountScale;
  settings.windFlagging = js::Min(1, settings.windFlagging + site.flaggingGain);
  for (Str* green : {&settings.leafSpringColor, &settings.leafSummerColor, &settings.leafAutumnColor, &settings.variegationColor, &settings.abaxialColor, &settings.sheathColor, &settings.midribColor, &settings.stemGreenColor, &settings.juvenileLeafColor,
                     &settings.submergedAlbedo})
    *green = HexToward(HexToward(*green, CHLOROTIC_COLOR, CHLOROSIS_REACH * site.chlorosis), settings.senescentColor.view(), site.browning);
  if (site.diebackShare > 0) {
    // a rosette dies from its oldest leaves in; a leaf on a dying shoot wilts
    settings.rosetteDeadFraction = js::Max(settings.rosetteDeadFraction, site.diebackShare);
    settings.leafDroopDeg = Mix(settings.leafDroopDeg, js::Max(settings.leafDroopDeg, WILTED_LEAF_DROOP_DEG), site.diebackShare);
  }
}

Grower::Drying Grower::dryingOf(const Params& params) {
  Drying dried;
  if (!(params.deadYears > 0)) return dried;
  dried.years = params.deadYears;
  auto dryAfter = [&](double dryingYears) { return IsNull(params.dryness) ? 1 - js::Exp(-dried.years / dryingYears) : Clamp(params.dryness, 0, 1); };
  dried.leaf = dryAfter(LEAF_DRYING_YEARS);
  dried.stem = dryAfter(STEM_DRYING_YEARS);
  dried.fruit = dryAfter(FRUIT_DRYING_YEARS);
  dried.leavesFallen = (1 - DRIED_LEAVES_HELD) * (1 - js::Exp(-dried.years / DRIED_LEAF_HOLD_YEARS));
  dried.fruitFallen = (1 - DRIED_FRUIT_HELD) * (1 - js::Exp(-dried.years / DRIED_FRUIT_HOLD_YEARS));
  return dried;
}

void Grower::dryLeaves(Params& settings) const {
  const double dry = drying.leaf;
  if (!(dry > 0)) return;
  for (Str* green : {&settings.leafSpringColor, &settings.leafSummerColor, &settings.leafAutumnColor, &settings.variegationColor, &settings.abaxialColor, &settings.sheathColor, &settings.midribColor,
                     &settings.petioleColor, &settings.stipeColor, &settings.juvenileLeafColor, &settings.submergedAlbedo, &settings.stalkColor})
    *green = HexToward(*green, settings.senescentColor.view(), dry);
  settings.laminaAspect *= 1 - DRIED_LEAF_NARROWING * dry;
  settings.juvenileLaminaAspect *= 1 - DRIED_LEAF_NARROWING * dry;
  settings.bladeVFold = Mix(settings.bladeVFold, js::Max(settings.bladeVFold, DRIED_LEAF_FOLD_DEG), dry);
  settings.bladeArch += DRIED_LEAF_CURL * dry;
  settings.marginRuffle = Mix(settings.marginRuffle, js::Max(settings.marginRuffle, DRIED_LEAF_CRINKLE), dry);
  settings.pinnaDroopDeg = Mix(settings.pinnaDroopDeg, js::Max(settings.pinnaDroopDeg, DRIED_LEAFLET_FOLD_DEG), dry);
  settings.leafDroopDeg = Mix(settings.leafDroopDeg, js::Max(settings.leafDroopDeg, DRIED_LEAF_DROOP_DEG), dry);
}

bool Grower::driedLeafFell(const Vec3& base, double* fellYearsAgo) const {
  if (!(drying.leavesFallen > 0)) return false;
  // the share of the leaves gone by a time after death rises as leavesFallen does: a leaf's draw
  // under it is the share gone when it fell
  const double draw = Hash32(js::Round(base[0] * 1e5), js::Round(base[1] * 1e5), js::Round(base[2] * 1e5), 0x647279) / 4294967296.0;
  if (!(draw < drying.leavesFallen)) return false;
  if (fellYearsAgo) *fellYearsAgo = drying.years + DRIED_LEAF_HOLD_YEARS * js::Log(1 - draw / (1 - DRIED_LEAVES_HELD));
  return true;
}

Grower::Grower(const PlantParams& inputParams, const GrowHooks* inputHooks, const ClusterContext* inputClusterContext)
    : plantParams(inputParams),
      config(inputParams.cfg),
      hooks(inputHooks),
      clusterContext(inputClusterContext),
      clusterRecord((inputClusterContext != nullptr) && inputClusterContext->record),
      random(config.seed),
      leafRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x5A3C91)),
      reproductionRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x91E42B)),
      lightField(1, 24),
      foliage(1, 12) {
  site = siteResponse(config);
  stuntBySite(config);
  drying = dryingOf(config);
  // gravity in Earth gravities, so its effects vanish at 0 g
  gravityScale = Clamp(config.gravity / 9.81, 0, 2);
  const double senseHalfGravity = js::Max(0, js::OrElse(config.gravSenseHalfG, 0));
  sensedGravity = senseHalfGravity > 0 ? gravityScale * (1 + senseHalfGravity) / (gravityScale + senseHalfGravity) : gravityScale;
  const bool earthGravity = gravityScale >= 1;
  gravityCue = Clamp(sensedGravity, 0, 1);
  weightShare = Clamp(gravityScale, 0, 1);
  isWeightless = !(gravityScale > 0);
  nutationGain = earthGravity ? 1 : Mix(NUTATION_GAIN_AT_ZERO_G, 1, gravityCue);
  lateralSpread = earthGravity ? 0 : LATERAL_SPREAD_AT_ZERO_G * (1 - gravityCue);
  unmaskedPhototropism = 1.0 - Clamp(gravityScale / PHOTOTROPISM_MASKED_FROM_G, 0, 1);
  // Gravimorphism
  const double gravimorphStrength = js::Max(0, js::OrElse(config.gravimorphism, 0));
  const double gravimorphScale = js::Max(gravityScale, Clamp(IsNull(config.gravimorphFloorG) ? 0.25 : config.gravimorphFloorG, 0.01, 1));
  gravimorphLength = gravimorphStrength > 0 ? js::Pow(gravimorphScale, -0.12 * gravimorphStrength) : 1;
  gravimorphRadius = gravimorphStrength > 0 ? js::Pow(gravimorphScale, 0.03 * gravimorphStrength) : 1;
  gravimorphStiffness = gravimorphStrength > 0 ? js::Pow(gravimorphScale, 0.2 * gravimorphStrength) : 1;
  gravimorphSag = 1 / (gravimorphRadius * gravimorphRadius * gravimorphStiffness);
  support = BuildSupport(config, plantParams.lists);
  lighting = LightingOf(config);
  windDirection = vector3::Norm({1.0, 0.0, 0.25});
  skyFraction = Clamp(js::OrElse(config.skyLightFraction, 0), 0, 1);
  skyDirections.push_back({0, 1, 0});
  for (int k = 0; k < 6; k++) {
    const double azimuth = (k / 6.0) * js::PI * 2, elevation = DegreesToRadians(40);
    skyDirections.push_back({js::Cos(elevation) * js::Cos(azimuth), js::Sin(elevation), js::Cos(elevation) * js::Sin(azimuth)});
  }
  waterY = js::Max(0, js::OrElse(config.waterLevel, 0));
  substrateTilt = DegreesToRadians(js::OrElse(config.substrateTilt, 0));
  upAxis = {js::Sin(substrateTilt), js::Cos(substrateTilt), 0};
  sideAxisX = {js::Cos(substrateTilt), -js::Sin(substrateTilt), 0};
  soilAxis = upAxis;
  soilSideX = sideAxisX;
  soilSideZ = sideAxisZ;
  const double groundSlope = DegreesToRadians(Clamp(js::OrElse(config.groundSlope, 0), 0, MAX_GROUND_SLOPE_DEG));
  if (groundSlope > 0 && site.inSoil()) {
    const double groundAspect = DegreesToRadians(js::OrElse(config.groundAspect, 0));
    const Vec3 downhill = vector3::Add(vector3::Scale(sideAxisX, js::Cos(groundAspect)), vector3::Scale(sideAxisZ, js::Sin(groundAspect)));
    const Vec3 across = vector3::Add(vector3::Scale(sideAxisX, -js::Sin(groundAspect)), vector3::Scale(sideAxisZ, js::Cos(groundAspect)));
    const Vec3 downSlope = vector3::AddScaled(vector3::Scale(downhill, js::Cos(groundSlope)), upAxis, -js::Sin(groundSlope));
    soilAxis = vector3::AddScaled(vector3::Scale(upAxis, js::Cos(groundSlope)), downhill, js::Sin(groundSlope));
    soilSideX = vector3::AddScaled(vector3::Scale(downSlope, js::Cos(groundAspect)), across, -js::Sin(groundAspect));
    soilSideZ = vector3::AddScaled(vector3::Scale(downSlope, js::Sin(groundAspect)), across, js::Cos(groundAspect));
  }
  photoZeroBoost = 1.0 + 0.65 * unmaskedPhototropism;
  age = Clamp(config.ontogenyAge, 0.08, 1.0);
  yearsToMaturity = js::Max(0.05, config.yearsToMaturity);
  ageYears = age * yearsToMaturity;
  leafAgeScale = Mix(0.38, 1.0, age);
  foliageYears = js::Max(0.05, config.foliageSeasons);
  renewalYears = js::Max(0, config.foliageRenewalYears);
  juvenileYears = js::Max(foliageYears, Clamp(config.juvenileFoliageFraction, 0, 1) * yearsToMaturity);

  meristem = config.meristemLayout;
  maxOrders = static_cast<int>(js::Max(1, js::Round(config.orders)));
  effectiveMaxOrder = maxOrders;
  effectiveProstration = Clamp(config.prostrate, 0, 1) * Clamp(gravityScale, 0, 1);
  meshBladeLod = IsNull(config.bladeLod) ? 0 : static_cast<int>(Clamp(js::Round(config.bladeLod), 0, BLADE_LOD_LEVELS - 1));
  bladeLod = meshBladeLod;
  isGroundRosette = meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock;
  fieldExtent = isGroundRosette ? js::Max(0.4, config.leafSize * 1.7 + config.crownRadius + (config.stolonCount > 0 ? config.stolonLength * 1.3 : 0))
                                : js::Max({0.6, config.trunkHeight * 1.7, config.leafSize * 2.0}) + (config.clonalSpread > 0.01 ? config.clonalSpread : 0);
  lightField = LightField3D(fieldExtent, 24);
  foliageResolution = static_cast<int>(Clamp(js::Round((2 * fieldExtent) / js::Max(1e-3, config.leafSize * 0.8)), 12, 64));
  foliage = FoliageLight(fieldExtent, foliageResolution);
  lightExtinction = js::Max(0, config.lightExtinction);

  maxBranches = static_cast<int>(js::Max(1, js::Round(config.maxBranches)));

  // per-order parameters: AUTO gives a key that neither the preset nor perOrder sets
  for (int k = 0; k <= maxOrders + 1; k++) {
    Params& settings = orderConfigs.emplace_back(); // (in place: a Params is too large for WebAssembly's stack)
    OrderSettings(inputParams, k, settings);
    stuntBySite(settings);
    settings.leafyWhenYoung = settings.bearsLeaves != 0;
    if (IsNull(settings.segsPerM)) settings.segsPerM = k == 0 ? 5.5 : 4.5;
    if (IsNull(settings.nutationWavelength)) settings.nutationWavelength = 0.6;
    // leaves per bud: so many a node whatever the phyllotaxis
    auto autoLeafCluster = [&](Phyllotaxis phyllotaxis) {
      const double buds = phyllotaxis == Phyllotaxis::Whorled ? js::Max(2, js::Round(settings.whorlCount)) : (phyllotaxis == Phyllotaxis::Decussate ? 2 : 1);
      return js::Max(1, js::Round((settings.crossSectionMode == CrossSection::Ribbed ? 3 : 2) * settings.leafDensity / buds));
    };
    const bool autoCluster = IsNull(settings.leafCluster);
    if (autoCluster) settings.leafCluster = autoLeafCluster(settings.phyllo);
    if (IsNull(settings.flexCompliance)) settings.flexCompliance = 0.25 + k * 0.55;
    if (IsNull(settings.nutationDegPerM)) settings.nutationDegPerM = (0.14 + k * 0.06) * (1 - settings.apical * 0.45) * 180 / js::PI;
    if (IsNull(settings.bendLimit)) settings.bendLimit = 0.22 + k * 0.06;
    if (IsNull(settings.windFlagWeight)) settings.windFlagWeight = 0.45 + k * 0.45;
    if (IsNull(settings.spawnStart)) settings.spawnStart = k == 0 ? Mix(0.08, 0.40, settings.acrotony) : 0.16;
    if (IsNull(settings.earlyShootStart)) {
      settings.earlyShootStart = (k < js::Round(config.orders) - 2 && config.meristemLayout == MeristemLayout::BranchingAxes && config.yearsToMaturity >= 3 &&
                                  settings.crossSectionMode != CrossSection::Ribbed && settings.crossSectionMode != CrossSection::CladodeFlat &&
                                  !(settings.stemChlorophyll > 0.5) && settings.climbingMode == ClimbingMode::None && !(support && support->climbed))
                                     ? js::Min(settings.spawnStart, 0.05)
                                     : settings.spawnStart;
    }
    if (IsNull(settings.budBreakProb)) settings.budBreakProb = settings.crossSectionMode == CrossSection::Ribbed ? 0.24 : (0.36 + (1 - settings.apical) * 0.28);
    if (IsNull(settings.orderStemCorners)) settings.orderStemCorners = config.stemCorners;
    if (IsNull(settings.lengthRatio)) settings.lengthRatio = Mix(0.45, 0.72, 1 - settings.apical);
    if (IsNull(settings.forkAngle)) settings.forkAngle = Clamp(settings.insertionAngle * 0.62, 18, 52);
    if (settings.bearsLeaves < 0) settings.bearsLeaves = k >= ((settings.acrotony < 0.35 || settings.stemChlorophyll > 0.5) ? 0 : js::Max(0, effectiveMaxOrder - 2)) ? 1 : 0;
    if (IsNull(settings.foliageStart)) settings.foliageStart = k == 0 && settings.crossSectionMode != CrossSection::Ribbed ? 0.25 : 0;
    Params& juvenile = juvenileConfigs.emplace_back(settings);
    juvenile.phyllo = settings.juvenilePhyllotaxis;
    if (autoCluster) juvenile.leafCluster = autoLeafCluster(juvenile.phyllo);
    juvenile.leafSize *= js::Max(0, settings.juvenileSizeRatio);
    juvenile.laminaFalcate = 0;
    if (!IsNull(settings.juvenileLaminaAspect)) juvenile.laminaAspect = settings.juvenileLaminaAspect;
    if (!IsNull(settings.juvenilePetioleLengthRatio)) juvenile.petioleRatio = settings.juvenilePetioleLengthRatio;
    if (!IsNull(settings.juvenileLaminaBaseRoundness01)) juvenile.laminaBaseShape = settings.juvenileLaminaBaseRoundness01;
    if (!settings.juvenileLeafColor.null && settings.juvenileLeafColor.n > 0) juvenile.leafSpringColor = juvenile.leafSummerColor = settings.juvenileLeafColor;
    // the submerged form (heterophylly): an undivided ribbon about as wide all along, or cut
    // or forked into thread-like segments, without petiole, lobes, teeth or fold, lifted by the water
    Params& submerged = submergedConfigs.emplace_back(settings);
    if (settings.submergedLeafShare01 > 0) {
      const double forks = js::Round(Clamp(settings.submergedForkCount, 0, 6));
      const double segmentPairs = forks > 0 ? 0 : js::Round(Clamp(settings.submergedSegmentPairs, 0, 30));
      submerged.leafSize *= js::Max(0, settings.submergedSizeRatio);
      submerged.leafComplexity = segmentPairs > 0 ? LeafComplexity::Pinnate : LeafComplexity::Simple;
      if (segmentPairs > 0) submerged.pinnaePairs = segmentPairs;
      submerged.capillaryForks = forks;
      submerged.laminaAspect = Clamp(settings.submergedLaminaAspect, 0.005, 1);
      submerged.buoyancy = Clamp(settings.submergedBuoyancy, 0, 1);
      submerged.petioleRatio = submerged.petioleInsertion = submerged.petioleThickness = 0;
      submerged.lobing = Lobing::Pinnate;
      submerged.marginLobes = submerged.marginSerration = submerged.marginRuffle = submerged.basalLobeLengthRatio = 0;
      submerged.laminaRollDeg = submerged.laminaApexNotch01 = submerged.laminaBaseOblique01 = submerged.laminaFalcate = 0;
      submerged.laminaBendDeg = submerged.bladeVFold = submerged.laminaCamber = submerged.laminaThickness = submerged.laminaClosure = 0;
      submerged.midribRadius = submerged.laminaHoles = submerged.laminaTears = submerged.bladeBullate = 0;
      if (segmentPairs == 0) {
        submerged.laminaApexShape = submerged.laminaBaseShape = SUBMERGED_RIBBON_ENDS;
        submerged.laminaPeak = 0.5;
      } else
        submerged.rachisRadiusFrac = js::Min(settings.rachisRadiusFrac, SUBMERGED_RACHIS_RADIUS);
      if (!settings.submergedAlbedo.null && settings.submergedAlbedo.n > 0) submerged.leafSpringColor = submerged.leafSummerColor = settings.submergedAlbedo;
    }
  }

  effectiveHeight = config.trunkHeight * gravimorphLength;
  effectiveRadius = config.trunkRadius * js::Pow(age, 0.72);
  trunkRadius = config.trunkRadius;
  effectiveLeafSize = config.leafSize * Mix(0.38, 1.0, age);
}

double Grower::cladodeScale(double axisFraction) const {
  if (config.crossSectionMode != CrossSection::CladodeFlat || config.cladodeProfile <= 0) return 1;
  // obovate: a wedge from the joint, widest past the middle, a round end
  const double along = Clamp(axisFraction, 0, 1), skew = js::Log(0.5) / js::Log(PAD_WIDEST_AT);
  const double outline = js::Pow(js::Sin(js::PI * js::Pow(along, skew)), Mix(PAD_BASE_STRAIGHTNESS, 0.5, along));
  const double endShare = Mix(PAD_JOINT_SHARE, PAD_TIP_SHARE, along);
  return Mix(1, endShare + (1 - endShare) * outline, Clamp(config.cladodeProfile, 0, 1));
}

Vec3 Grower::padRimSeat(const Node& node, const Vec3& radial, double tipRadiusFraction) const {
  if (config.crossSectionMode != CrossSection::CladodeFlat || config.cladodeProfile <= 0) return node.position;
  const double shootRadius = trunkRadius * (IsNull(tipRadiusFraction) ? 1 : tipRadiusFraction);
  return vector3::AddScaled(node.position, radial, PAD_RIM_SEAT * shootRadius * config.cladodeWidth * cladodeScale(node.axisFraction));
}

std::array<double, 2> Grower::padAxes(double radius) {
  if (!minShootRadius) {
    minShootRadius = js::POSITIVE_INFINITY;
    for (const Branch* branch : branches)
      if (!branch->isAerial && branch->children.empty() && !branch->nodes.empty()) minShootRadius = js::Min(*minShootRadius, branch->nodes[0]->radius);
  }
  const double flatRadius = js::Min(radius, *minShootRadius), excessRadius = js::Max(0, radius - *minShootRadius);
  return {flatRadius * config.cladodeWidth + excessRadius, flatRadius * config.cladodeThickness + excessRadius};
}

int Grower::leafState(const Branch& branch, const Node& node, double yearTime) const {
  if (!(node.formedAt <= yearTime) || yearTime >= branch.bareFrom) return 0;
  if (node.formedAt >= branch.renewFrom) return 2;
  const double leafAge = yearTime - node.formedAt;
  return leafAge < foliageYearsOf(branch) ? 2 : (IsUndef(node.spurOff) || yearTime < node.spurOff) ? 1
                                                                                                   : 0;
}

double Grower::lightIn(const FoliageLight& foliageLight, const Vec3& point) const {
  const double sun = LightThrough(foliageLight, point, lighting.sun, lighting.samples, lightExtinction);
  if (skyFraction <= 0) return sun;
  double sky = 0;
  for (const Vec3& skyDirection : skyDirections) sky += js::Exp(-lightExtinction * foliageLight.depth(point, skyDirection));
  return Mix(sun, sky / static_cast<double>(skyDirections.size()), skyFraction);
}

std::vector<double> Grower::nodeLeafAreas(const Branch& branch, double yearTime, double multiplier, bool young) const {
  const Params& settings = orderSettings(settingsOrder(branch));
  const size_t nodeCount = branch.nodes.size();
  std::vector<double> areas(nodeCount, 0.0);
  if (!(IsNull(yearTime) && !young ? settings.bearsLeaves == 1 : settings.leafyWhenYoung) || settings.leafComplexity == LeafComplexity::SpineCluster) return areas;
  const double foliageStartIndex = js::Floor(branch.matureNodeCount * settings.foliageStart), leafSize = settings.leafSize * multiplier;
  // a simple blade's area at the aspect it is drawn with: shade and the pipe model answer to the leaf seen
  const double one = leafSize * leafSize * (settings.leafComplexity == LeafComplexity::Simple ? 0.3 * js::Max(0.01, settings.laminaAspect) * 2 : 0.35);
  const double shortShootFraction = Clamp(settings.shortShootFraction, 0, 1),
               perBud = settings.leafCluster * (1 - shortShootFraction) + shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves));
  for (auto i = static_cast<size_t>(js::Max(1, foliageStartIndex)); i < nodeCount; i++) {
    const int nodeLeafState = IsNull(yearTime) ? 2 : leafState(branch, *branch.nodes[i], yearTime);
    if (nodeLeafState == 0 || (nodeLeafState == 1 && !(shortShootFraction > 0))) continue;
    if (settings.leafComplexity == LeafComplexity::Needle) {
      // (and a spur's tuft, needles.onShortShoots, at a node of any age)
      const double needleArea = leafSize * leafSize * js::Max(0.02, settings.laminaAspect);
      if (settings.needlesOnShortShoots && branch.nodes[i]->isNode)
        areas[i] = shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves)) * needleArea * (branch.nodes[i]->hasBuds ? static_cast<double>(budsOf(*branch.nodes[i]).size()) : 1);
      if (nodeLeafState < 2) continue;
      const double segmentLength = vector3::Len(vector3::Sub(branch.nodes[i]->position, branch.nodes[i - 1]->position));
      areas[i] += settings.needlesPerM * segmentLength * leafSize * leafSize * js::Max(0.02, settings.laminaAspect);
    } else if (branch.nodes[i]->isJuvenile) {
      const Params& juvenile = nodeSettings(settingsOrder(branch), *branch.nodes[i]);
      const double juvenileSize = juvenile.leafSize * multiplier;
      const double juvenileOne = juvenileSize * juvenileSize * (juvenile.leafComplexity == LeafComplexity::Simple ? 0.3 * js::Max(0.01, juvenile.laminaAspect) * 2 : 0.35);
      const double juvenilePerBud = juvenile.leafCluster * (1 - shortShootFraction) + shortShootFraction * js::Max(1, js::Round(juvenile.shortShootLeaves));
      areas[i] = juvenileOne * (nodeLeafState == 2 ? juvenilePerBud : shortShootFraction * js::Max(1, js::Round(juvenile.shortShootLeaves))) *
                 (branch.nodes[i]->hasBuds ? static_cast<double>(budsOf(*branch.nodes[i]).size()) : 1);
    } else if (branch.nodes[i]->isNode) {
      areas[i] = one * (nodeLeafState == 2 ? perBud : shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves))) *
                 (branch.nodes[i]->hasBuds ? static_cast<double>(budsOf(*branch.nodes[i]).size()) : 1);
    }
  }
  return areas;
}

// PASS 1: skeleton topology, tropisms, the light field, thigmotropism
void Grower::queueEarly(Branch* parent, int nodeIndex, const AxisArgs& args) {
  if (static_cast<double>(earlyQueue.size()) < maxBranches * 0.5) earlyQueue.push_back({parent, nodeIndex, args});
}
void Grower::queueAxis(Branch* parent, int nodeIndex, const AxisArgs& args) {
  if (parent && parent->early) {
    queueEarly(parent, nodeIndex, args);
    return;
  }
  if (pendingAxes() >= static_cast<size_t>(maxBranches)) return;
  if (!config.axesThinnedEvenly) {
    growQueue.push_back({parent, nodeIndex, args});
    return;
  }
  // the next order's axes: those of the draws below keepBelow, halved as they pass twice the room
  // left (the room the queue holds at most)
  const QueuedAxis queued{parent, nodeIndex, args};
  if (thinningDraw(queued) >= keepBelow) return;
  growQueue.push_back(queued);
  const size_t from = std::max(generationEnd, growNext), room = static_cast<size_t>(maxBranches) - pendingAxes();
  if (growQueue.size() - from > 2 * room + 64) {
    keepBelow /= 2;
    const auto kept = std::remove_if(growQueue.begin() + static_cast<std::ptrdiff_t>(from), growQueue.end(), [&](const QueuedAxis& axis) { return thinningDraw(axis) >= keepBelow; });
    growQueue.erase(kept, growQueue.end());
  }
}
// keeps keep of the queued axes from `from` on, those of the lowest draws, in their order
void Grower::thinQueued(size_t from, size_t keep) {
  if (growQueue.size() - from <= keep) return;
  std::vector<std::pair<double, size_t>> draws;
  for (size_t i = from; i < growQueue.size(); i++) draws.emplace_back(thinningDraw(growQueue[i]), i);
  std::nth_element(draws.begin(), draws.begin() + static_cast<std::ptrdiff_t>(keep), draws.end());
  std::vector<bool> kept(growQueue.size() - from, false);
  for (size_t k = 0; k < keep; k++) kept[draws[k].second - from] = true;
  size_t to = from;
  for (size_t i = from; i < growQueue.size(); i++)
    if (kept[i - from]) growQueue[to++] = growQueue[i];
  growQueue.resize(to);
}
void Grower::growEarly() {
  growingEarly = true;
  // the young plant's shoots shade each other, not under the mature crown
  FoliageLight matureFoliage = std::move(foliage);
  foliage = FoliageLight(fieldExtent, foliageResolution);
  for (size_t q = 0; q < earlyQueue.size(); q++) { // NOLINT(modernize-loop-convert): growing one queues more
    const QueuedAxis queued = earlyQueue[q];       // a copy, for the same reason
    Branch* child = growBranch(queued.args);
    if (child) {
      earlyCount++;
      queued.parent->children.push_back({child, queued.nodeIndex});
    }
  }
  growingEarly = false;
  foliage = std::move(matureFoliage);
}
void Grower::growQueued() {
  while (growNext < growQueue.size()) {
    if (config.axesThinnedEvenly && growNext >= generationEnd) {
      // an order begins: its axes thinned to the room left
      thinQueued(growNext, static_cast<size_t>(maxBranches) - std::min(branches.size(), static_cast<size_t>(maxBranches)));
      generationEnd = growQueue.size();
      keepBelow = 1;
      if (growNext >= growQueue.size()) break;
    }
    const QueuedAxis queued = growQueue[growNext++];
    Branch* child = growBranch(queued.args);
    if (child && queued.parent) queued.parent->children.push_back({child, queued.nodeIndex});
  }
}

Branch* Grower::growBranch(const AxisArgs& axisArgs) {
  const int order = axisArgs.order;
  const double length = axisArgs.length, baseRadius = axisArgs.baseRadius, baseWind = axisArgs.baseWind, seed = axisArgs.seed;
  Branch* const parentBranch = axisArgs.parentBranch;
  const int parentIndex = axisArgs.parentIndex;
  if ((!growingEarly && branches.size() >= static_cast<size_t>(maxBranches)) || length < 0.04) return nullptr;
  const int configOrder = axisArgs.settingsOrder ? *axisArgs.settingsOrder : order;
  const Params &settings = orderSettings(configOrder), &childSettings = orderSettings(configOrder + 1);
  PRNG axisRandom(seed); // this axis's own stream
  // the wind trains a shoot while its growing tip is slender: a thick tip (a succulent's) stands against it
  const double growingTipRadius = trunkRadius * js::OrElse(settings.tipRadiusFraction, 0);
  const double windFlagging = settings.windFlagging * (growingTipRadius > FLAGGED_TIP_RADIUS ? js::Pow(FLAGGED_TIP_RADIUS / growingTipRadius, 2) : 1);
  if (!woodSpace) woodSpace.emplace(trunkRadius);
  Branch* branch = newBranch();
  branch->order = order;
  branch->settingsOrder = configOrder;
  branch->parentBranch = parentBranch;
  branch->parentIndex = parentIndex;
  branch->baseRadius = baseRadius;
  branch->seed = seed;
  branch->length = length;
  branch->early = growingEarly;
  branch->carriesAxis = axisArgs.carriesAxis;
  if (site.basalRot > 0 && order == 0 && parentBranch == nullptr) branch->rottedTo = site.basalRot;
  if (site.tipDieback > 0) {
    const bool onDeadWood = parentBranch != nullptr && parentBranch->nodes[static_cast<size_t>(parentIndex)]->axisFraction >= parentBranch->deadFrom;
    branch->deadFrom = onDeadWood ? 0 : 1 - site.tipDieback;
  }
  branches.push_back(branch);

  const double internode = settings.internodeLength > 0 ? js::Max(0.005, settings.internodeLength * gravimorphLength)
                                                        : js::Max({0.01, length / 16, js::Min(order == 0 ? 0.18 : 0.22, length / js::Max(1, settings.minNodesPerAxis))});
  const double stepsPerNode = js::Max(1, js::Round(internode * settings.segsPerM));
  const double stepLength = internode / stepsPerNode;
  const double segmentTotal = js::Max(2, js::Round(length / stepLength));
  const int segmentCount = static_cast<int>(segmentTotal);
  branch->stepLength = stepLength;
  branch->matureNodeCount = segmentCount + 1;
  branch->internode = internode;
  shortestInternode = js::Min(shortestInternode, internode);

  // Nutation: smooth noise in arc length
  PRNG nutationRandom(Hash32(seed, 0x6e6f6973));
  PRNG deflectionRandom(Hash32(seed, 0x64666c));
  std::vector<std::array<double, 2>> lattice;
  auto latticeKnot = [&](size_t k) -> const std::array<double, 2>& {
    while (lattice.size() <= k) {
      const double x = nutationRandom.nextSigned(), y = nutationRandom.nextSigned();
      lattice.push_back({x, y});
    }
    return lattice[k];
  };
  const double wavelength = js::Max(0.05, settings.nutationWavelength);
  auto noiseAt = [&](double arcLength) -> std::array<double, 2> {
    const double wavePosition = arcLength / wavelength, k = js::Floor(wavePosition), fraction = wavePosition - k, t = fraction * fraction * (3 - 2 * fraction);
    const std::array<double, 2> lowerKnot = latticeKnot(static_cast<size_t>(k)), upperKnot = latticeKnot(static_cast<size_t>(k) + 1);
    return {Mix(lowerKnot[0], upperKnot[0], t), Mix(lowerKnot[1], upperKnot[1], t)};
  };

  Vec3 position = axisArgs.startPosition, direction = vector3::Norm(axisArgs.startDirection);
  Vec3 normal = axisArgs.startNormal ? vector3::Norm(vector3::Perp(*axisArgs.startNormal, direction)) : InitialNormal(direction);

  // A flat pad fills its width, and is stiff: it does not bend round wood in its way but
  // sets off where it has room, swung about its parent's axis by the least that clears.
  const bool flatAxis = settings.crossSectionMode == CrossSection::CladodeFlat;
  const double padSpaceRadius = growingTipRadius > 0 ? growingTipRadius : baseRadius;
  auto padSection = [&](const Vec3& across, double fraction) {
    return WoodSpace::Section{across, padSpaceRadius * config.cladodeWidth * cladodeScale(fraction), padSpaceRadius * config.cladodeThickness};
  };
  if (flatAxis && !growingEarly && parentBranch && !parentBranch->nodes.empty()) {
    const Vec3 pivot = parentBranch->nodes[std::min(static_cast<size_t>(std::max(parentIndex, 0)), parentBranch->nodes.size() - 1)]->direction;
    const Vec3 plannedDirection = direction, plannedNormal = normal;
    double leastOverlap = js::POSITIVE_INFINITY;
    for (int trial = 0; trial < PAD_SWINGS * PAD_TWISTS && leastOverlap > 0; trial++) {
      const int swingTrial = trial / PAD_TWISTS, twistTrial = trial % PAD_TWISTS;
      // (each to one side then the other, further each time: 0, 1, -1, 2, -2 steps)
      const int swingSteps = (swingTrial + 1) / 2 * (swingTrial % 2 ? 1 : -1), twistSteps = (twistTrial + 1) / 2 * (twistTrial % 2 ? 1 : -1);
      const double swing = swingSteps * PAD_SWING_STEP, twist = twistSteps * PAD_TWIST_STEP;
      const Vec3 swungDirection = vector3::Norm(vector3::RotAxis(plannedDirection, pivot, swing));
      const Vec3 swungNormal = vector3::RotAxis(vector3::Norm(vector3::Perp(vector3::RotAxis(plannedNormal, pivot, swing), swungDirection)), swungDirection, twist);
      double overlap = 0;
      for (int piece = 0; piece < PAD_PIECES; piece++) {
        const double from = length * piece / PAD_PIECES, until = length * (piece + 1) / PAD_PIECES;
        const std::optional<WoodSpace::Contact> contact = woodSpace->contact(vector3::AddScaled(position, swungDirection, from), vector3::AddScaled(position, swungDirection, until),
                                                                             padSection(swungNormal, (from + until) / (2 * length)), branch, from * PAD_JOINT_TIGHTNESS);
        if (contact) overlap = js::Max(overlap, contact->shortfall);
      }
      if (overlap < leastOverlap) {
        leastOverlap = overlap;
        direction = swungDirection;
        normal = swungNormal;
      }
    }
  }

  // Phyllotaxis: the bud azimuths at node j, about the node's normal
  const double firstBudAzimuth = axisRandom.range(0, js::PI * 2), divergenceAngle = DegreesToRadians(settings.divAngle);
  const double juvenileNodeCount = js::Max(0, js::Round(settings.juvenileNodeCount));
  auto budsAt = [&](int j) -> std::vector<double> {
    const Phyllotaxis phyllotaxis = j < juvenileNodeCount ? settings.juvenilePhyllotaxis : settings.phyllo;
    if (phyllotaxis == Phyllotaxis::Distichous) {
      double rankAzimuth = firstBudAzimuth;
      if (settings.distichousPlane == DistichousPlane::Horizontal) {
        const Vec3 horizontal = vector3::Cross(upAxis, direction);
        if (vector3::Len(horizontal) > 0.05) rankAzimuth = js::Atan2(vector3::Dot(horizontal, vector3::Cross(direction, normal)), vector3::Dot(horizontal, normal));
      }
      return {rankAzimuth + j * js::PI + axisRandom.nextSigned() * DegreesToRadians(settings.rankJitter)};
    }
    if (phyllotaxis == Phyllotaxis::Decussate) {
      // a pair turns as one, by a draw of its own: the axis's stream is as without it
      const double pairJitter = (Hash32(seed, j, 0x726b6a) / 4294967296.0 * 2 - 1) * DegreesToRadians(settings.rankJitter);
      const double pairAzimuth = firstBudAzimuth + j * DegreesToRadians(settings.pairTwist) + pairJitter;
      return {pairAzimuth, pairAzimuth + js::PI};
    }
    if (phyllotaxis == Phyllotaxis::Whorled) {
      // whorlTwist null: successive whorls alternate, each member over a gap of the whorl below
      const double whorlCount = js::Max(2, js::Round(settings.whorlCount));
      const double whorlTwist = IsNull(settings.whorlTwist) ? js::PI / whorlCount : DegreesToRadians(settings.whorlTwist);
      const double whorlAzimuth = firstBudAzimuth + j * whorlTwist;
      std::vector<double> out;
      out.reserve(static_cast<size_t>(whorlCount));
      for (int budIndex = 0; budIndex < whorlCount; budIndex++) out.push_back(whorlAzimuth + (budIndex / whorlCount) * js::PI * 2);
      return out;
    }
    return {firstBudAzimuth + j * divergenceAngle}; // spiral
  };
  int nodeNumber = 0;
  const double flex = settings.flexCompliance;
  const double torsionStep = DegreesToRadians(settings.torsion) * stepLength;

  // Sway phase: an axis moves with its parent where it attaches
  const double ownPhase = axisRandom.range(0, 6.28);
  const double phase = parentBranch ? parentBranch->nodes[parentIndex]->wind[2] : ownPhase, phaseLag = parentBranch ? (ownPhase - 3.14) * 0.06 : 0;
  {
    Node* node = newNode();
    node->position = position;
    node->direction = direction;
    node->normal = normal;
    node->radius = static_cast<float>(baseRadius);
    node->axisFraction = 0;
    node->wind = {baseWind, order * 0.18, phase};
    node->occlusion = 1.0;
    branch->nodes.push_back(node);
  }

  // the wood this axis is expected to make, for those after to keep clear of: the pipe model has
  // yet to run, and leaves a side axis far slenderer than the radius it grows at
  const double tipRadius = js::Min(baseRadius, pipeTipRadius(*branch));
  const double ordersBorne = js::Max(0, effectiveMaxOrder - 1 - order); // (the more orders it will bear, the nearer its growing radius)
  const double expectedRadius = order == 0 ? baseRadius : js::Min(baseRadius, (ordersBorne > 0 ? 1 : 2) * tipRadius * js::Pow(baseRadius / tipRadius, ordersBorne / (ordersBorne + 1)));
  int i = 0;
  double freeFrom = 0;
  // support.reachM: an axis once within reach of the support (held) grows no further from it
  const bool reachLimited = support && std::isfinite(support->reach);
  const double supportReach = reachLimited ? support->reach : js::POSITIVE_INFINITY;
  auto withinReach = [&](const Vec3& at) {
    const std::optional<Surface> nearest = QuerySurface(at, support);
    return nearest && nearest->distance <= supportReach * (1 + REACH_SLACK);
  };
  bool held = reachLimited && withinReach(position);
  for (; i < segmentCount; i++) {
    const double axisFraction = (i + 1) / segmentTotal;
    const double arcLength = i * stepLength;

    // 1. Gravitropism & order-weighted self-weight sag
    const double onsetFraction = settings.gravTropOnset > 0 ? Clamp(arcLength / settings.gravTropOnset, 0, 1) : 1;
    Vec3 gravityPerpendicular = vector3::Perp(gravityDirection, direction);
    if (settings.gravTrop > 0 && vector3::Len(gravityPerpendicular) < 0.2 && vector3::Dot(direction, gravityDirection) < 0) gravityPerpendicular = vector3::AddScaled(gravityPerpendicular, normal, 0.2);
    const Vec3 gravityForce = vector3::Scale(gravityPerpendicular, sensedGravity * settings.gravTrop * 0.85 * stepLength * onsetFraction * onsetFraction * (3 - 2 * onsetFraction));
    const Vec3 sagForce = vector3::Scale(vector3::Perp(gravityDirection, direction), gravityScale * gravimorphSag * settings.sag * flex * (0.25 + axisFraction * 0.95) * stepLength);
    // 2. Phototropism: without gravity the main axis follows the light harder, the laterals no more than on Earth
    const Vec3 lightForce = vector3::Scale(vector3::Perp(lightToward(position), direction), settings.photo * (order == 0 ? photoZeroBoost : 1.0) * 0.85 * stepLength);
    // 3. Autotropism
    const Vec3 autotropismForce = vector3::Scale(vector3::Perp(axisArgs.referenceDirection, direction), settings.autotropism * 1.15 * stepLength);
    // 4. 3D space competition
    // (the pull of emptier space levels off at SPACE_PULL however steep the crowding, so the weight weighs it against the tropisms)
    const Vec3 crowding = growingEarly ? Vec3{0, 0, 0} : lightField.avoidanceGradient(position);
    const Vec3 spaceForce = vector3::Scale(vector3::Perp(crowding, direction), settings.spaceComp * stepLength * SPACE_PULL / (vector3::Len(crowding) + SPACE_PULL / 0.55));
    // 5. Nutation's imprint
    const Vec3 binormal = vector3::Cross(direction, normal);
    const double nutationAmplitude = DegreesToRadians(settings.nutationDegPerM) * stepLength * nutationGain;
    const std::array<double, 2> noise = noiseAt(arcLength);
    const Vec3 nutationForce = vector3::Add(vector3::Scale(normal, noise[0] * nutationAmplitude), vector3::Scale(binormal, noise[1] * nutationAmplitude));

    Vec3 totalForce = vector3::Add(vector3::Add(gravityForce, sagForce), vector3::Add(vector3::Add(lightForce, autotropismForce), vector3::Add(spaceForce, nutationForce)));

    // 5b. Aquatic buoyancy & fluid current
    if (waterY > 0.02 && position[1] < waterY) {
      const Vec3 buoyancyForce = vector3::Scale(vector3::Perp({0, 1, 0}, direction), gravityScale * settings.buoyancy * 1.65 * stepLength);
      const Vec3 currentForce = vector3::Scale(vector3::Perp(windDirection, direction), settings.fluidCurrent * 1.45 * stepLength);
      totalForce = vector3::Add(totalForce, vector3::Add(buoyancyForce, currentForce));
    }
    // 5b'. A buoyant axis can't stand in air: at the surface it lies along it, held up by its floats
    if (waterY > 0.02 && settings.buoyancy > 0.2 && position[1] > waterY - 0.3) {
      const Vec3 desired = vector3::Norm({direction[0], Clamp((waterY - position[1]) * 1.8, -1.2, 0.8), direction[2]});
      totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(desired, direction), settings.buoyancy * 3.8 * stepLength));
    }
    // 5c. Prevailing wind flagging
    if (windFlagging > 0.01) totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(windDirection, direction), windFlagging * settings.windFlagWeight * stepLength));
    // 6. Prostrate ground conformance
    if (effectiveProstration > 0.02) {
      const Vec3 horizontal = vector3::Norm(vector3::AddScaled(direction, upAxis, -vector3::Dot(direction, upAxis)));
      const double targetY = js::Max(0.03, baseRadius * 1.25);
      const Vec3 desired = vector3::Norm(vector3::AddScaled(horizontal, upAxis, Clamp((targetY - heightOf(position)) * 1.8, -1.2, 0.8)));
      totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(desired, direction), effectiveProstration * 3.8 * stepLength));
    }
    // 6b. A climbing stem past its self-supporting length arches over
    const double selfSupportLength = settings.selfSupportLength;
    const double flop = selfSupportLength > 0 && settings.climbingMode != ClimbingMode::None && gravityScale > 0.05 ? Clamp((arcLength - freeFrom - selfSupportLength) / selfSupportLength, 0, 1) : 0;
    if (flop > 0) {
      Vec3 flopPerpendicular = vector3::Perp(gravityDirection, direction);
      if (vector3::Len(flopPerpendicular) < 0.2 && vector3::Dot(direction, gravityDirection) < 0) flopPerpendicular = vector3::AddScaled(flopPerpendicular, normal, 0.2);
      totalForce = vector3::Add(vector3::Scale(totalForce, 1 - flop), vector3::Scale(flopPerpendicular, flop * js::Min(1, gravityScale) * 5 * stepLength));
    }
    // 7. Thigmotropism & obstacle avoidance
    // (a shoot trained along the wires, climbing.alongWires01, is drawn to the nearest wire, not the posts)
    const bool alongWires = settings.climbAlongWires > 0 && Hash32(branch->seed, 0x77697265) / 4294967296.0 < settings.climbAlongWires;
    auto querySupport = [&](const Vec3& at) {
      const std::optional<Surface> wire = alongWires ? QuerySurface(at, support, true) : std::nullopt;
      return wire ? wire : QuerySurface(at, support);
    };
    const std::optional<Surface> surface = querySupport(position);
    const double nutationRadius = settings.circumnutationRadius * nutationGain;
    // (a tendril climber is drawn in from as far as its tendrils reach, and held off by them)
    const bool byTendrils = settings.climbingMode == ClimbingMode::Tendril;
    const double tendrilReach = byTendrils ? settings.leafSize * settings.tendrilLength * 0.7 : 0;
    const double contactGap = byTendrils ? js::Max(settings.climbContactGap, tendrilReach / 3) : settings.climbContactGap;
    const double ownReach = js::Max(tendrilReach, nutationRadius > 0 ? js::Max(baseRadius + contactGap, nutationRadius * Clamp((arcLength - freeFrom) / (3 * nutationRadius), 0.15, 1)) : 1.8);
    // (a trained shoot is tied in to its wire from further)
    const double reach = alongWires ? js::Max(ownReach, WIRE_TIE_REACH) : ownReach;
    // (trained along the wires: at a wire's end turned up to the next, at the top wire's down
    // and back along it, not on past the end or up the post)
    const bool wireEnd = alongWires && surface && surface->distance < reach && surface->toEnd < WIRE_END_TURN && vector3::Dot(direction, surface->endward) > 0;
    if (wireEnd) {
      const Vec3 preferredDirection = gravityScale > 0.05 ? Vec3{0, 1, 0} : lightToward(position);
      const Vec3 turn = surface->topWire ? vector3::Norm(vector3::AddScaled(vector3::Scale(surface->endward, -1), preferredDirection, -0.6)) : vector3::Norm(vector3::AddScaled(preferredDirection, surface->endward, -0.7));
      totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(turn, direction), settings.thigmoWeight * 3.4 * stepLength));
    } else if (surface) {
      if (settings.climbingMode != ClimbingMode::None && settings.thigmoWeight > 0.01 && surface->distance < reach) {
        if (surface->distance > baseRadius + contactGap) {
          const Vec3 toSurface = vector3::Norm(vector3::Sub(surface->closest, position));
          totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(toSurface, direction), settings.thigmoWeight * 2.2 * stepLength));
        } else {
          const Vec3 preferredDirection = gravityScale > 0.05 ? Vec3{0, 1, 0} : lightToward(position);
          Vec3 tangentUp;
          if (surface->axis) {
            const double axisAlignment = vector3::Dot(preferredDirection, *surface->axis);
            tangentUp = vector3::Scale(*surface->axis, js::Abs(axisAlignment) > 0.5 ? js::Sign(axisAlignment) : js::OrElse(js::Sign(vector3::Dot(direction, *surface->axis)), 1));
          } else
            tangentUp = vector3::Norm(vector3::Perp(preferredDirection, surface->normal));
          // (trained along the wires: at a wire's end up to the next, at the top wire's back along it)
          const Vec3 tangentSide = vector3::Norm(vector3::Cross(surface->normal, tangentUp));
          Vec3 climbDirection;
          if (settings.climbingMode == ClimbingMode::Twining)
            climbDirection = vector3::Norm(vector3::Add(vector3::Scale(tangentUp, 0.58), vector3::Scale(tangentSide, 0.82)));
          else if (byTendrils) {
            // up the support on its own line, not round it
            const Vec3 own = vector3::Perp(direction, surface->normal);
            const double ownLength = vector3::Len(own);
            climbDirection = vector3::Norm(vector3::Add(tangentUp, ownLength > 1e-3 ? vector3::Scale(own, 0.4 / ownLength) : Vec3{0, 0, 0}));
          } else if (settings.climbingMode == ClimbingMode::Tied)
            climbDirection = surface->axis && js::Abs(vector3::Dot(preferredDirection, *surface->axis)) < 0.5 && vector3::Dot(direction, preferredDirection) > 0.7 ? direction : tangentUp;
          else {
            const Vec3 own = vector3::Perp(direction, surface->normal);
            const double ownLength = vector3::Len(own);
            climbDirection = vector3::Norm(vector3::AddScaled(vector3::Add(ownLength > 1e-3 ? vector3::Scale(own, 1 / ownLength) : tangentUp, vector3::Scale(tangentUp, 0.45)), surface->normal, -0.25));
          }
          totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(climbDirection, direction), settings.thigmoWeight * 3.4 * stepLength));
        }
      } else if (surface->distance < 0.25 && !(nutationRadius > 0 && settings.climbingMode != ClimbingMode::None)) {
        totalForce = vector3::Add(totalForce, vector3::Scale(vector3::Perp(surface->normal, direction), (0.25 - surface->distance) * 8.0 * stepLength));
      }
    }

    // 7b. Held by the support and nearing its reach: back to it, or hanging where gravity pulls
    if (held) {
      const std::optional<Surface> nearest = QuerySurface(position, support);
      const double past = nearest ? Clamp((nearest->distance - REACH_TURN_FROM * supportReach) / ((1 - REACH_TURN_FROM) * supportReach), 0, 1) : 0;
      if (past > 0) {
        const Vec3 back = vector3::Norm(vector3::Sub(nearest->closest, position));
        const Vec3 turn = vector3::Norm(vector3::AddScaled(back, gravityDirection, Clamp(gravityScale, 0, 1)));
        totalForce = vector3::Add(vector3::Scale(totalForce, 1 - past), vector3::Scale(vector3::Perp(turn, direction), past * REACH_TURN * stepLength));
      }
    }

    const double forceMagnitude = vector3::Len(totalForce);
    // (an axis carried on past a fork leaves in line with it: it turns from its second step)
    if (forceMagnitude > 1e-5 && !(i == 0 && branch->carriesAxis)) {
      const double maxBend = js::Min(0.42, settings.bendLimit * 2.5 * stepLength);
      const double bendAngle = maxBend * js::Tanh(forceMagnitude / maxBend);
      const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(vector3::Scale(totalForce, 1 / forceMagnitude), js::Sin(bendAngle))));
      normal = Transport(direction, normal, nextDirection);
      direction = nextDirection;
    }
    if (js::Abs(torsionStep) > 1e-5) normal = vector3::Norm(vector3::RotAxis(normal, direction, torsionStep));

    // 8. Around wood already grown: the tip turns aside by what the step would overlap
    const double stepRadius = expectedRadius * (1 - 0.55 * axisFraction);
    // (a flat pad: as wide and as thick as it will be drawn there)
    const bool flatStep = flatAxis && !branch->isAerial;
    const WoodSpace::Section stepSection = flatStep ? padSection(normal, axisFraction) : WoodSpace::Section{normal, stepRadius, stepRadius};
    if (!growingEarly && !flatStep) {
      const std::optional<WoodSpace::Contact> contact = woodSpace->contact(position, vector3::AddScaled(position, direction, STEPS_SEEN_AHEAD * stepLength), stepSection, branch, arcLength);
      const Vec3 aside = contact ? vector3::Perp(contact->away, direction) : Vec3{0, 0, 0};
      const double asideLength = vector3::Len(aside);
      if (asideLength > 1e-6) {
        const double turn = js::Min(MAX_TURN_FROM_WOOD, js::Atan2(contact->shortfall, stepLength));
        const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(turn)), vector3::Scale(aside, js::Sin(turn) / asideLength)));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
    }

    const Vec3 stepStart = position;
    position = vector3::AddScaled(position, direction, stepLength);
    // (a buoyant axis's floats hold it at the surface, not above: it runs on along it)
    if (waterY > 0.02 && settings.buoyancy > 0.2 && position[1] > waterY) {
      position[1] = waterY;
      const Vec3 flat = {direction[0], 0, direction[2]};
      if (vector3::Len(flat) > 1e-3) {
        const Vec3 nextDirection = vector3::Norm(flat);
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
    }

    // Ground clamp so weeping/prostrate limbs stay above floor
    const double floorY = effectiveProstration > 0.05 ? js::Max(0.025, baseRadius * 1.1) : 0.08;
    bool supported = false;
    std::optional<Vec3> supportNormal;
    double supportRadius = js::POSITIVE_INFINITY;
    if (heightOf(position) < floorY && (order > 0 || effectiveProstration > 0.05 || flop > 0)) {
      if (growingEarly && effectiveProstration <= 0.05 && i > 2) {
        break;
      }
      position = liftTo(position, floorY);
      supported = gravityScale > 0.05;
      if (vector3::Dot(direction, upAxis) < 0) {
        const Vec3 nextDirection = alongSubstrate(direction, 0.02);
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
    }
    if (effectiveProstration > 0.2 && gravityScale > 0.05 && heightOf(position) < js::Max(0.03, baseRadius * 1.25) * 1.6 + 0.02) supported = true;
    const std::optional<Surface> surfaceNow = surface ? querySupport(position) : std::nullopt;
    // (a tendril climber within its tendrils' reach is held where it stands: they grasp the support)
    if (byTendrils && surfaceNow && surfaceNow->distance < tendrilReach) {
      supported = true;
      freeFrom = arcLength;
    }
    if (surfaceNow && surfaceNow->distance < baseRadius + js::Min(0.02, settings.climbContactGap)) {
      position = vector3::AddScaled(surfaceNow->closest, surfaceNow->normal, baseRadius + js::Min(0.025, settings.climbContactGap));
      supported = true;
      supportNormal = surfaceNow->normal;
      supportRadius = js::OrElse(surfaceNow->radius, js::POSITIVE_INFINITY);
      freeFrom = arcLength;
      const double normalComponent = vector3::Dot(direction, surfaceNow->normal);
      if (normalComponent < 0) {
        const Vec3 nextDirection = vector3::Norm(vector3::AddScaled(direction, surfaceNow->normal, -normalComponent));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
    }
    // held: no further from the support than its reach
    if (held) {
      const std::optional<Surface> nearest = QuerySurface(position, support);
      if (nearest && nearest->distance > supportReach) {
        position = vector3::AddScaled(nearest->closest, nearest->normal, supportReach);
        const double outward = vector3::Dot(direction, nearest->normal);
        if (outward > 0) {
          const Vec3 nextDirection = vector3::Norm(vector3::AddScaled(direction, nearest->normal, -outward));
          normal = Transport(direction, normal, nextDirection);
          direction = nextDirection;
        }
      }
    } else if (reachLimited) {
      held = withinReach(position);
    }
    // the kept shapes (supports, obstacles, bounds): the axis turns aside along the surface, or
    // stops, short of it
    if (support && support->kept) {
      const double clearance = baseRadius * (1 - 0.55 * axisFraction);
      const double contact = FirstContact(stepStart, position, support, clearance);
      if (contact < 1) {
        const Vec3 reached = vector3::Lerp(stepStart, position, contact);
        const std::optional<Surface> obstacle = QuerySurface(reached, support);
        const double inward = obstacle ? vector3::Dot(direction, obstacle->normal) : 0;
        if (inward < 0) {
          const Vec3 along = vector3::AddScaled(direction, obstacle->normal, -inward);
          if (vector3::Len(along) > 1e-6) {
            const Vec3 nextDirection = vector3::Norm(along);
            normal = Transport(direction, normal, nextDirection);
            direction = nextDirection;
          }
        }
        position = reached;
      }
      if (!KeepOut(position, support, clearance)) position = stepStart;
    }

    if (!growingEarly) lightField.add(position, (0.25 + (order > 0 ? 0.18 : 0.1)) * js::Min(1, stepLength / 0.22));
    if (!growingEarly) woodSpace->add(stepStart, position, stepSection, branch);
    const double stemArea = 2 * baseRadius * (1 - 0.55 * axisFraction) * stepLength;
    foliage.add(position, stemArea);
    const double swayAmount = Clamp(baseWind + axisFraction * (0.24 + order * 0.22), 0, 1);
    const bool isNode = (i + 1) % static_cast<int>(stepsPerNode) == 0;
    {
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = static_cast<float>(baseRadius * (1 - 0.55 * axisFraction));
      node->axisFraction = static_cast<float>(axisFraction);
      node->wind = {swayAmount, Clamp(order * 0.25 + axisFraction * 0.35, 0, 1), phase + phaseLag * axisFraction};
      node->occlusion = 1;
      node->stemArea = static_cast<float>(stemArea);
      node->isNode = isNode;
      if (isNode) {
        node->hasBuds = true;
        node->isJuvenile = nodeNumber < juvenileNodeCount;
        keepBuds(*node, budsAt(nodeNumber++));
      }
      if (supported || supportNormal) {
        extraOf(*node)[0] = int32_t(nodeSupports.size());
        nodeSupports.push_back({supported, supportNormal, supportRadius});
      }
      branch->nodes.push_back(node);
    }

    // Sympodial / dichotomous early apical termination: the apex of this axis forks at a node
    if (isNode && order < effectiveMaxOrder - 1 && settings.habit != BranchingHabit::Monopodial && axisFraction > 0.55 && axisRandom.next() < Clamp(settings.forkProb, 0, 1)) {
      const double forks = settings.forkCount > 0 ? js::Max(1, js::Round(settings.forkCount)) : settings.habit == BranchingHabit::Dichotomous ? 2
                                                                                                                                              : (axisRandom.next() < 0.65 ? 2 : 3);
      const double forkAngle = DegreesToRadians(settings.forkAngle);
      const double baseAzimuth = axisRandom.range(0, js::PI * 2);
      const bool isPad = settings.crossSectionMode == CrossSection::CladodeFlat;
      for (int forkIndex = 0; forkIndex < forks; forkIndex++) {
        const double jit = axisRandom.nextSigned() * 0.25;
        const double forkAzimuth = isPad ? (forkIndex == 2 ? 0 : forkIndex * js::PI) + jit * 0.3 : baseAzimuth + (forkIndex / forks) * js::PI * 2 + jit;
        const Vec3 radial = vector3::RotAxis(normal, direction, forkAzimuth);
        const double forkTilt = isPad && forkIndex == 2 ? forkAngle * 0.15 : forkAngle;
        const Vec3 childDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(forkTilt)), vector3::Scale(radial, js::Sin(forkTilt))));
        std::optional<Vec3> childNormal;
        if (isPad) childNormal = vector3::RotAxis(Transport(direction, normal, childDirection), childDirection, (Hash32(seed, i + 1, 200 + forkIndex) / 4294967296.0 - 0.5) * 0.7);
        const double childLength = length * axisRandom.range(settings.forkLengthMin, settings.forkLengthMax);
        // (a fork's one shoot carries the axis on: it leaves along it, and turns to its own way as it grows)
        const bool carriesAxis = forks == 1;
        const AxisArgs args{order + 1, position, carriesAxis ? direction : childDirection, childDirection, childLength, baseRadius * 0.68, branch, i + 1, swayAmount, static_cast<double>(Hash32(seed, i + 1, 100 + forkIndex)), childNormal,
                            settings.forkContinuesAxis ? std::optional<int>(configOrder) : std::nullopt, carriesAxis};
        queueAxis(branch, i + 1, args);
      }
      break; // the apex is spent
    }

    // Node deflection
    if (isNode && settings.nodeDeflectionDeg > 0) {
      const BudAzimuths buds = budsOf(*branch->nodes.back());
      double budSumX = 0, budSumY = 0;
      for (const double budAzimuth : buds) {
        budSumX += js::Cos(budAzimuth);
        budSumY += js::Sin(budAzimuth);
      }
      const double k = js::Hypot(budSumX, budSumY) / static_cast<double>(buds.size());
      if (k > 1e-6) {
        const Vec3 away = vector3::RotAxis(normal, direction, js::Atan2(budSumY, budSumX) + js::PI);
        const double deflectionAngle = DegreesToRadians(settings.nodeDeflectionDeg) * k * (1 + 0.25 * deflectionRandom.nextSigned());
        const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(deflectionAngle)), vector3::Scale(away, js::Sin(deflectionAngle))));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
    }
  }

  // this axis's mature leaves now shade what grows after it
  const std::vector<double> leafAreas = nodeLeafAreas(*branch);
  const double clumping = Clamp(settings.clumpingIndex, 0.05, 1);
  for (size_t k = 0; k < branch->nodes.size(); k++)
    if (leafAreas[k] > 0) foliage.add(branch->nodes[k]->position, leafAreas[k] * clumping);

  // buds on nodes inside the parent's wood break at the first node past its bark
  const double buriedReach = parentBranch ? parentBranch->nodes[static_cast<size_t>(parentIndex)]->radius * BURIED_BUD_RADII : 0;
  size_t firstClear = 1;
  while (firstClear + 1 < branch->nodes.size() && vector3::Len(vector3::Sub(branch->nodes[firstClear]->position, branch->nodes[0]->position)) < buriedReach) firstClear++;
  // a procumbent plant's shoots break along the ground, as its stems leave the crown: the
  // rise of a bud's direction lost in proportion to the habit
  auto procumbent = [&](const Vec3& budDirection) {
    const double rise = vector3::Dot(budDirection, upAxis);
    if (!(effectiveProstration > 0.02 && rise > 0)) return budDirection;
    const Vec3 flattened = vector3::AddScaled(budDirection, upAxis, -rise * effectiveProstration);
    return vector3::Len(flattened) > 1e-3 ? vector3::Norm(flattened) : budDirection;
  };
  if (order < effectiveMaxOrder - 1 && pendingAxes() < static_cast<size_t>(maxBranches)) {
    int shootsAt = -1;
    for (size_t k = 1; k < branch->nodes.size(); k++) {
      const Node& node = *branch->nodes[std::max(k, firstClear)];
      const int nodeIndex = static_cast<int>(std::max(k, firstClear));
      if (!branch->nodes[k]->isNode || node.axisFraction < settings.spawnStart) continue;
      if (order > 0 && settings.shadeTol < 1 && lightAt(node.position) < (1 - settings.shadeTol) * 0.32) continue;
      if (axisRandom.next() > settings.budBreakProb) continue;
      if (nodeIndex == shootsAt) continue; // (a node's buds break once)
      shootsAt = nodeIndex;
      for (size_t budIndex = 0; budIndex < budsOf(node).size(); budIndex++) {
        if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
        const double budAzimuth = settings.crossSectionMode == CrossSection::CladodeFlat ? (js::Cos(budsOf(node)[budIndex]) >= 0 ? 0 : js::PI) : budsOf(node)[budIndex];
        const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budAzimuth + axisRandom.nextSigned() * DegreesToRadians(settings.azimuthJitter));
        const double insertionAngle = lowGravityInsertion(DegreesToRadians(childSettings.insertionAngle + axisRandom.nextSigned() * childSettings.insertionJitter));
        const Vec3 childDirection = procumbent(vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(insertionAngle)), vector3::Scale(radial, js::Sin(insertionAngle)))));
        if (windFlagging > 0.05 && vector3::Dot(childDirection, windDirection) < -0.15 && axisRandom.next() < windFlagging * 0.85) continue;
        const double lengthWeight = Mix(js::Max(0.03, 1.05 - node.axisFraction * settings.lateralLengthTaper), 0.45 + js::Sin(node.axisFraction * js::PI) * 0.65, settings.acrotony);
        const double childLength = length * childSettings.lengthRatio * lengthWeight * axisRandom.range(childSettings.lateralLengthMin, childSettings.lateralLengthMax);
        const double complementCount = js::Max(1, js::Round(settings.branchComplement));
        for (int j = 0; j < complementCount; j++) {
          if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
          const double off = complementCount > 1 ? (j - (complementCount - 1) / 2) / ((complementCount - 1) / 2) : 0;
          const Vec3 complementDirection = complementCount > 1 ? vector3::Norm(vector3::RotAxis(childDirection, node.direction, off * DegreesToRadians(settings.complementSpreadDeg) * 0.5)) : childDirection;
          const double complementLength = childLength * (1 - 0.35 * js::Abs(off));
          std::optional<Vec3> childNormal;
          if (settings.crossSectionMode == CrossSection::CladodeFlat)
            childNormal = vector3::RotAxis(Transport(node.direction, node.normal, complementDirection), complementDirection, (Hash32(seed, nodeIndex, 300 + static_cast<double>(budIndex)) / 4294967296.0 - 0.5) * 0.7);
          const double childSeed = j == 0 ? Hash32(seed, nodeIndex, static_cast<double>(budIndex)) : Hash32(seed, nodeIndex, static_cast<double>(budIndex) * 31 + j);
          queueAxis(branch, nodeIndex, {order + 1, padRimSeat(node, radial, settings.tipRadiusFraction), complementDirection, complementDirection, complementLength, node.radius * (complementCount > 1 ? 0.5 : 0.65), branch, nodeIndex, node.wind[0], childSeed, childNormal, std::nullopt});
        }
      }
    }
  }
  // Early shoots below spawnStart (earlyShootStart)
  if (order < effectiveMaxOrder - 1 && settings.earlyShootStart < settings.spawnStart) {
    int shootsAt = -1;
    for (size_t k = 1; k < branch->nodes.size(); k++) {
      const Node& node = *branch->nodes[std::max(k, firstClear)];
      const int nodeIndex = static_cast<int>(std::max(k, firstClear));
      if (!branch->nodes[k]->isNode || node.axisFraction < settings.earlyShootStart || node.axisFraction >= settings.spawnStart) continue;
      if (nodeIndex == shootsAt) continue;
      shootsAt = nodeIndex;
      auto hashFraction = [&](double budSlot, double salt) { return Hash32(seed, nodeIndex * 64 + budSlot, salt) / 4294967296.0; };
      if (hashFraction(0, 0x657262) > settings.budBreakProb) continue;
      // the parent was this share of its length when the crown's base rose past the shoot and shed it
      const double youngShare = js::Min(1, node.axisFraction / settings.spawnStart);
      for (size_t budIndex = 0; budIndex < budsOf(node).size(); budIndex++) {
        const auto budSlot = static_cast<double>(budIndex);
        const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budsOf(node)[budIndex] + (hashFraction(budSlot, 0x65617a) * 2 - 1) * DegreesToRadians(settings.azimuthJitter));
        const double insertionAngle = lowGravityInsertion(DegreesToRadians(childSettings.insertionAngle + (hashFraction(budSlot, 0x65696e) * 2 - 1) * childSettings.insertionJitter));
        const Vec3 childDirection = procumbent(vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(insertionAngle)), vector3::Scale(radial, js::Sin(insertionAngle)))));
        const double lengthWeight = Mix(js::Max(0.03, 1.05 - node.axisFraction * settings.lateralLengthTaper), 0.45 + js::Sin(node.axisFraction * js::PI) * 0.65, settings.acrotony);
        const double childLength = js::Min(length * youngShare * childSettings.lengthRatio * lengthWeight * Mix(childSettings.lateralLengthMin, childSettings.lateralLengthMax, hashFraction(budSlot, 0x656c6e)),
                                           js::Max(0.3, 1.2 * heightOf(node.position)));
        queueEarly(branch, nodeIndex, {order + 1, node.position, childDirection, childDirection, childLength, node.radius * 0.65, branch, nodeIndex, node.wind[0], static_cast<double>(Hash32(seed, nodeIndex, budSlot, 0x656172)), std::nullopt, std::nullopt});
      }
    }
  }
  return branch;
}

// A main stem's first direction: at low gravity it sets out from the seed toward the light,
// by order 0's tropism.setOutTowardLight01, all of it at 0 g (none from 0.3 g up).
Vec3 Grower::setOutToward(const Vec3& base, const Vec3& direction) const {
  const double share = unmaskedPhototropism * Clamp(orderSettings(0).setOutTowardLight, 0, 1);
  return share > 0 ? vector3::TurnedToward(direction, lightToward(base), share) : direction;
}

void Grower::skeleton() {
  pass("skeleton", 0);
  if (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) {
    const double stems = meristem == MeristemLayout::ApicalRosette ? 1 : js::Max(1, js::Round(config.stemCount));
    const double spreadAngle = DegreesToRadians(config.basalSpread);
    const bool clonal = meristem == MeristemLayout::BranchingAxes && stems > 1 && config.clonalSpread > 0.01;
    PRNG clonalRandom(js::OrElse(Hash32(config.seed, 0x636c6e), 1));
    auto forwardGrowth = [](double fraction) { return js::Pow((1 - js::Exp(-GROWTH_CURVE_RATE * fraction)) / (1 - js::Exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
    // in bounds a planted row is laid along the stretch of its line they hold (shorter)
    const bool rowInBounds = config.stemRowLength > 0 && support && support->bounded;
    const std::optional<std::array<double, 2>> rowSpan = rowInBounds ? BoundsSpan({0, 0, 0}, sideAxisX, config.stemRowLength / 2, trunkRadius, support) : std::nullopt;
    for (int s = 0; s < stems; s++) {
      const double azimuth = (s / stems) * js::PI * 2 + random.nextSigned() * 0.22;
      const double stemOffset = stems > 1 ? config.crownRadius * js::Sqrt(random.range(0.15, 1.0)) : 0;
      const Vec3 substrateRadial = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
      // a planted row: evenly along it, a little off its line
      const double alongRow = rowSpan ? Mix((*rowSpan)[0], (*rowSpan)[1], (s + 0.5) / stems) : ((s + 0.5) / stems - 0.5) * config.stemRowLength;
      const Vec3 rowPlace = vector3::Add(vector3::Scale(sideAxisX, alongRow), vector3::Scale(substrateRadial, stemOffset * ROW_STRAY));
      // a clonal stand: the first stem at its centre, the rest over the patch, younger outward
      const double clonalDistance = clonal && s > 0 ? config.clonalSpread * js::Sqrt(clonalRandom.range(0.02, 1.0)) : 0;
      const double emergence = clonal ? Clamp(config.clonalEdgeEmergence, 0, 0.9) * clonalDistance / config.clonalSpread : 0;
      const double sizeFraction = clonal ? forwardGrowth(1 - emergence) : 1;
      // (each stem standing inside the bounds, its trunk's width included)
      const Vec3 stemBase = keptInBounds(vector3::AddScaled(config.stemRowLength > 0 ? rowPlace : vector3::Scale(substrateRadial, clonal ? clonalDistance : stemOffset), upAxis, effectiveProstration > 0.1 ? trunkRadius * 1.15 : 0), trunkRadius);
      const double tilt = Mix(stems > 1 ? spreadAngle * random.range(0.45, 1.05) : spreadAngle, js::PI * 0.48, effectiveProstration);
      const Vec3 stemDirection = setOutToward(stemBase, vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(tilt)), vector3::Scale(substrateRadial, js::Sin(tilt)))));
      const double stemLength = effectiveHeight * (stems > 1 ? random.range(0.75, 1.15) : 1.0) * sizeFraction;
      const double stemSeed = Hash32(config.seed, 0x73746d, s);
      if (emergence > 0) clonalEmergenceOf[stemSeed] = emergence;
      queueAxis(nullptr, -1, {0, stemBase, stemDirection, stemDirection, stemLength, trunkRadius * js::Pow(sizeFraction, 0.75), nullptr, -1, 0, stemSeed, std::nullopt, std::nullopt});
    }
    if (meristem == MeristemLayout::ApicalRosette) {
      const double suckerCount = Clamp(js::Round(js::OrElse(config.suckerCount, 0)), 0, 6);
      PRNG suckerRandom(js::OrElse(Hash32(config.seed, 0x73636b), 1));
      const double startAzimuth = suckerRandom.range(0, js::PI * 2);
      for (int k = 0; k < suckerCount; k++) {
        const double emergence = js::Max(0, config.suckerEmergence + k * js::Max(0, config.suckerInterval));
        if (emergence > 0.92) break;
        const double sizeFraction = forwardGrowth(1 - emergence), radius = trunkRadius * js::Pow(sizeFraction, 0.75), azimuth = startAzimuth + k * 2.39996 + suckerRandom.nextSigned() * 0.3;
        const Vec3 substrateRadial = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
        const double lean = DegreesToRadians(Clamp(config.suckerLeanDeg, 0, 45));
        const Vec3 suckerBase = keptInBounds(vector3::Scale(substrateRadial, trunkRadius * (1 + js::Max(0, config.suckerSpacing)) + radius), radius);
        const Vec3 stemDirection = setOutToward(suckerBase, vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(lean)), vector3::Scale(substrateRadial, js::Sin(lean)))));
        const double seed = Hash32(config.seed, 0x73636b, k + 1);
        suckerOf[seed] = {emergence, sizeFraction};
        queueAxis(nullptr, -1, {0, suckerBase, stemDirection, stemDirection, effectiveHeight * sizeFraction, radius, nullptr, -1, 0, seed, std::nullopt, std::nullopt});
      }
    }
    growQueued();
    for (Branch* branch : branches)
      if (!branch->parentBranch) {
        auto suckerEntry = suckerOf.find(branch->seed);
        if (suckerEntry != suckerOf.end()) branch->sucker = suckerEntry->second;
        auto clonalEntry = clonalEmergenceOf.find(branch->seed);
        if (clonalEntry != clonalEmergenceOf.end()) branch->clonalEmergence = clonalEntry->second;
      }
    growEarly();
  }
}

} // namespace verdant
