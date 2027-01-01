// PASS 1B (aerial roots), PASS 2 (wood at the age) and PASS 2B (wind sway).
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "Support.hpp"
#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace verdant {

namespace {
// a lateral root's segments, and its tip's radius as a share of its base's
constexpr int LATERAL_ROOT_SEGMENTS = 18;
constexpr double LATERAL_ROOT_TIP_SHARE = 0.12;
constexpr double LATERAL_ROOT_BURYING_SLOPE = 0.3;                  // the least a root above the soil descends, below 1 g
constexpr double LATERAL_ROOT_LEVELLING = 6, STOLON_LEVELLING = 40; // a stolon's run is centimetres
// a tuber's stolon: its segments, its radius (m), the share of the time to maturity it runs
// for before its tip swells, and its wander as a share of a root's
constexpr int STOLON_SEGMENTS = 10;
// a rhizome's segments, and its length and girth while young (as a rosette's leaves)
constexpr int RHIZOME_SEGMENTS = 6;
constexpr double RHIZOME_YOUNG_SHARE = 0.38;
constexpr double GREEN_WOOD_KG_PER_M3 = 900; // living wood with its water
constexpr double FRESH_LEAF_KG_PER_M2 = 0.2; // a leaf's fresh mass per area of blade
// the wind's dynamic pressure falls as exp(-this x the leaf area crossed upwind): its speed
// halves through about 1.4 m^2 of leaf per m^2, as measured inside canopies
constexpr double WIND_SHELTER_PER_LEAF_AREA = 1.0;
constexpr double STOLON_RADIUS = 0.0015, STOLON_RUN_SHARE = 0.25, STOLON_WANDER_SHARE = 0.6;
constexpr double STOLON_DIVE_SLOPE = 3;       // it reaches its depth this steeply, then runs level
constexpr double TUBER_ARRIVAL_SPREAD = 0.15; // the last stolon's delay, as a share of the time left to maturity
constexpr double TUBER_SOIL_COVER = 0.01;     // (m) the soil kept over a tuber where gravity does not set its depth
constexpr int STOLON_SINKING_SEGMENTS = 4;    // the stolon's end goes down this far back to such a tuber's depth
// Roots out of soil (docs/root-media.md; our judgement): in nutrient solution a dense, fine,
// long tassel; in mist longer, sparser and wandering; with no medium a few short dry stubs
constexpr Grower::BareRootForm WATER_CULTURE_ROOTS{3, 2, 0.8, 62, 0.7, 0.5, Branch::BareRoot::Pale};
constexpr Grower::BareRootForm MIST_ROOTS{1.5, 2.6, 0.8, 55, 1.3, 0.35, Branch::BareRoot::Pale};
constexpr std::string_view HYDROPONIC_ROOT_COLOR = "#e6dfc8";
constexpr Grower::BareRootForm UNSUPPLIED_ROOTS{0.6, 0.3, 0.8, 50, 0.8, 0.3, Branch::BareRoot::Dry};
constexpr double MAX_BARE_ROOTS = 48;
constexpr double HANGING_STOLON_PULL = 0.5; // a stolon's pull plumb as a share of a root's: it arches out before it hangs
} // namespace

// PASS 1B: aerial roots (prop roots at 1 g, floating velamen at 0 g)
void Grower::roots() {
  pass("aerial roots", 0.58);
  auto rootStartTime = [&](double draw, double nodeTime) { return js::Max(nodeTime + 0.05 * yearsToMaturity, yearsToMaturity * (0.35 + 0.35 * draw)); };
  rootGrowTime = js::Max(js::Min(1, yearsToMaturity), 0.1 * yearsToMaturity);
  rhizome();
  lateralRoots();
  stolons();
  if (!(config.aerialRootDensity > 0.02)) return;
  struct Origin {
    Vec3 position;
    std::optional<Vec3> direction;
    double radius;
    Vec3 wind;
    const Node* windNode; // a prop root's: the node whose wind it shares
    double occlusion;
    bool isEpiphyte;
    double seed, grow, thick, startTime;
    int rootPlanIndex;
  };
  std::vector<Origin> rootOrigins;
  if (!rootPlan.empty() || !branches.empty()) {
    for (size_t k = 0; k < rootPlan.size(); k++) {
      const RootPlan& plan = rootPlan[k];
      const double startTime = rootStartTime(plan.randomDraw, !IsUndef(plan.node->historyFormedAt) ? plan.node->historyFormedAt : plan.node->formedAt);
      if (ageYears <= startTime || plan.branch->death <= ageYears || plan.nodeIndex >= static_cast<int>(plan.branch->nodes.size()) - 1) continue;
      const Node* node = plan.node;
      rootOrigins.push_back({node->position, std::nullopt, js::Max(0.012, node->matureRadius * 0.42), node->wind, node, Clamp(lightAt(node->position), 0.15, 1), false,
                             static_cast<double>(Hash32(plan.branch->seed, plan.nodeIndex, 0x72746b)), Clamp((ageYears - startTime) / rootGrowTime, 0, 1),
                             Clamp((ageYears - startTime) / js::Max(1e-6, yearsToMaturity - startTime), 0, 1), startTime, static_cast<int>(k)});
    }
  } else {
    // Epiphytic basal aerial roots (orchids / bromeliads)
    const double rootCount = js::Round(10 * config.aerialRootDensity);
    for (int k = 0; k < rootCount; k++) {
      const double azimuth = (k / js::Max(1, rootCount)) * js::PI * 2 + random.nextSigned() * 0.3;
      const Vec3 substrateRadial = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
      const double startTime = rootStartTime(Hash32(config.seed, k, 0x657069) / 4294967296.0, 0);
      if (ageYears <= startTime) continue;
      rootOrigins.push_back({vector3::Scale(substrateRadial, config.crownRadius * 0.8 + 0.015), vector3::Norm(vector3::Add(vector3::Scale(substrateRadial, 0.85), vector3::Scale(upAxis, -0.52))), 0.0045, {0.1, 0.3, azimuth}, nullptr, 0.85, true, static_cast<double>(Hash32(config.seed, k, 0x72746b)), Clamp((ageYears - startTime) / rootGrowTime, 0, 1), Clamp((ageYears - startTime) / js::Max(1e-6, yearsToMaturity - startTime), 0, 1), startTime, -1});
    }
  }
  const size_t maxRoots = std::min<size_t>(28, rootOrigins.size());
  for (size_t rootIndex = 0; rootIndex < maxRoots; rootIndex++) {
    Origin& origin = rootOrigins[rootIndex];
    PRNG rootRandom(origin.seed);
    std::vector<Node*> rootNodes;
    Vec3 position = origin.position;
    Vec3 direction;
    if (origin.direction)
      direction = *origin.direction;
    else {
      const double x = rootRandom.nextSigned() * 0.35, z = rootRandom.nextSigned() * 0.35;
      // down with gravity; away from the light as it fades
      direction = gravityScale >= 1 ? vector3::Norm(vector3::Add(vector3::Scale(gravityDirection, 0.9), {x, -0.35, z}))
                                    : vector3::Norm(vector3::AddScaled(vector3::Add(vector3::Scale(gravityDirection, 0.9 * gravityCue), {x, 0, z}), vector3::Lerp(vector3::Scale(lightToward(position), -1), {0, -1, 0}, gravityCue), 0.35));
    }
    Vec3 normal = InitialNormal(direction);
    const double clampedGravity = Clamp(gravityScale, 0, 1), originHeight = soilHeightOf(origin.position);
    const double maxLength = origin.isEpiphyte ? config.leafSize * rootRandom.range(0.55, 1.15) : Mix(Clamp(originHeight * 0.35, 0.4, 1.5), js::Max(1.0, originHeight * 1.25), clampedGravity);
    const int segmentCount = origin.isEpiphyte ? 16 : 12;
    const double segmentLength = maxLength / segmentCount, grownSegments = origin.grow * segmentCount;
    origin.radius *= Mix(0.4, 1, origin.thick);
    bool anchored = false;
    {
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = static_cast<float>(origin.radius);
      node->axisFraction = 0;
      node->wind = origin.wind;
      rootOf(*node).sharedWindNode = origin.windNode;
      node->occlusion = static_cast<float>(origin.occlusion);
      rootOf(*node).arrivalTime = origin.startTime;
      rootNodes.push_back(node);
    }
    for (int segment = 1; segment <= segmentCount; segment++) {
      if (segment > grownSegments + 1) break;
      const double fraction = static_cast<double>(segment) / segmentCount;
      const Vec3 gravityForce = vector3::Scale(vector3::Perp(gravityDirection, direction), sensedGravity * (origin.isEpiphyte ? 0.9 : 3.2) * segmentLength);
      const Vec3 binormal = vector3::Cross(direction, normal);
      const double wanderStrength = origin.isEpiphyte ? 3.2 : 0.45;
      const double normalWander = rootRandom.nextSigned() * wanderStrength * segmentLength;
      const double binormalWander = rootRandom.nextSigned() * wanderStrength * segmentLength;
      const Vec3 wanderForce = vector3::Add(vector3::Scale(normal, normalWander), vector3::Scale(binormal, binormalWander));
      const Vec3 awayForce = vector3::Scale(vector3::Perp(vector3::Scale(lightToward(position), -1), direction), unmaskedPhototropism * 0.6 * segmentLength);
      const Vec3 totalForce = vector3::Add(vector3::Add(gravityForce, wanderForce), awayForce);
      const double forceMagnitude = vector3::Len(totalForce);
      if (forceMagnitude > 1e-5) {
        const double bendAngle = js::Min(0.45, forceMagnitude);
        const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(vector3::Scale(totalForce, 1 / forceMagnitude), js::Sin(bendAngle))));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
      const double part = js::Min(1, grownSegments - (segment - 1));
      if (part < 1e-3) break;
      position = vector3::AddScaled(position, direction, segmentLength * part);
      if (!origin.isEpiphyte && soilHeightOf(position) <= 0.0) {
        position = liftToSoil(position, 0.0);
        anchored = true;
      }
      if (origin.isEpiphyte && heightOf(position) < origin.radius) {
        position = liftTo(position, origin.radius);
        const Vec3 nextDirection = alongSubstrate(direction, 0);
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
      const double windShare = 1 - fraction * (anchored ? 1 : 0.2);
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = static_cast<float>(origin.radius * (anchored ? 1.15 : Mix(1.0, 0.55, fraction)));
      node->axisFraction = static_cast<float>(fraction);
      node->wind = {origin.wind[0] * windShare, origin.wind[1], origin.wind[2]};
      RootNode& rootNode = rootOf(*node);
      rootNode.windSource = origin.isEpiphyte ? nullptr : origin.windNode;
      rootNode.windShare = windShare;
      node->occlusion = static_cast<float>(origin.occlusion);
      rootNode.arrivalTime = part < 1 ? ageYears : origin.startTime + rootGrowTime * segment / segmentCount;
      rootNodes.push_back(node);
      if (anchored) break;
    }
    for (Node* rootNode : rootNodes) rootOf(*rootNode).unthickenedRadius = origin.radius * (rootNode->axisFraction > 0 ? Mix(1.0, 0.55, rootNode->axisFraction) : 1);
    if (anchored)
      for (size_t nodeIndex = 0; nodeIndex < rootNodes.size(); nodeIndex++)
        rootNodes[nodeIndex]->radius = static_cast<float>(origin.radius * Mix(0.85, 1.45, static_cast<double>(nodeIndex) / js::Max(1, static_cast<double>(rootNodes.size()) - 1)));
    Branch* aerialRoot = newBranch();
    aerialRoot->order = 1;
    aerialRoot->settingsOrder = 1;
    aerialRoot->nodes = std::move(rootNodes);
    aerialRoot->isAerial = true;
    aerialRoot->isEpiphyte = origin.isEpiphyte;
    aerialRoot->rootStart = origin.startTime;
    aerialRoot->rootPlanIndex = origin.rootPlanIndex;
    aerialRoot->thicknessScale = Mix(0.4, 1, origin.thick);
    aerialRoot->anchoredAt = anchored ? rootOf(*aerialRoot->nodes.back()).arrivalTime : js::POSITIVE_INFINITY;
    aerialRoots.push_back(aerialRoot);
  }
}

// the less gravity is sensed, the shallower roots and stolons run, the more they wander and the
// less they seek their depth (our fits to a surface mat and looping roots in orbit)
Grower::SoilGravitropism Grower::soilGravitropism() const {
  const bool earthGravity = gravityScale >= 1;
  return {earthGravity, earthGravity ? 1 : Mix(0.2, 1, gravityCue), earthGravity ? 0.35 : 0.35 * Mix(2.5, 1, gravityCue), earthGravity ? 1.6 : 1.6 * Mix(0.4, 1, gravityCue), LATERAL_ROOT_LEVELLING, false};
}

Vec3 Grower::paleRootColor() const {
  const bool ownsTheColor = site.inSoil() || std::any_of(aerialRoots.begin(), aerialRoots.end(), [](const Branch* root) { return root->isEpiphyte || root->isStolon; });
  return HexRgb(ownsTheColor ? config.velamenColor.view() : HYDROPONIC_ROOT_COLOR);
}

const Grower::BareRootForm* Grower::bareRootForm() const {
  switch (site.medium) {
  case RootMedium::WaterCulture:
    return &WATER_CULTURE_ROOTS;
  case RootMedium::Mist:
    return &MIST_ROOTS;
  case RootMedium::None:
    return &UNSUPPLIED_ROOTS;
  default:
    return nullptr;
  }
}

// a hanging root keeps what gravity does to a root in soil: with less sensed it leaves the
// collar flatter, wanders more and is pulled plumb less, down to not at all
Grower::SoilGravitropism Grower::bareRootGravitropism(const BareRootForm& form) const {
  const SoilGravitropism inSoil = soilGravitropism();
  return {inSoil.earthGravity, inSoil.dipGain, inSoil.wander * form.wanderShare, form.plumbPull * gravityCue, inSoil.levelling, true};
}

// One segment of a root or stolon in the soil: it turns toward its target height and wanders
// (out of soil: toward plumb)
void Grower::advanceInSoil(SoilAxisTip& tip, double targetHeight, double segmentLength, double radius, const SoilGravitropism& response, PRNG& axisRandom) const {
  Vec3& position = tip.position;
  Vec3& direction = tip.direction;
  Vec3& normal = tip.normal;
  const Vec3 horizontal = vector3::Norm(vector3::AddScaled(direction, soilAxis, -vector3::Dot(direction, soilAxis)));
  const Vec3 desired = vector3::Norm(vector3::AddScaled(horizontal, soilAxis, Clamp((targetHeight - soilHeightOf(position)) * response.levelling, -1, 0.6)));
  const Vec3 binormal = vector3::Cross(direction, normal);
  const double wanderNormal = axisRandom.nextSigned() * response.wander, wanderBinormal = axisRandom.nextSigned() * response.wander; // drawn apart: argument order is unspecified
  const Vec3 force = vector3::Add(vector3::Scale(vector3::Perp(response.outOfSoil ? gravityDirection : desired, direction), response.depthSeeking), vector3::Add(vector3::Scale(normal, wanderNormal), vector3::Scale(binormal, wanderBinormal)));
  const double forceMagnitude = vector3::Len(force);
  if (forceMagnitude > 1e-5) {
    const double bendAngle = js::Min(0.45, forceMagnitude);
    const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(vector3::Scale(force, 1 / forceMagnitude), js::Sin(bendAngle))));
    normal = Transport(direction, normal, nextDirection);
    direction = nextDirection;
  }
  // the wander of low gravity stays under the soil: the axis goes on down from its start
  // till it is buried, and does not come back out
  const double ceiling = js::Max(-radius, soilHeightOf(position) - segmentLength * LATERAL_ROOT_BURYING_SLOPE);
  position = vector3::AddScaled(position, direction, segmentLength);
  // (and at 1 g in soil none rises out of it: its axis runs on at the soil line at most)
  const double rise = response.earthGravity ? 0 : ceiling;
  if (!(response.earthGravity && response.outOfSoil) && soilHeightOf(position) > rise) {
    position = liftToSoil(position, rise);
    const Vec3 buriedDirection = vector3::Norm(vector3::AddScaled(direction, soilAxis, -js::Max(0, vector3::Dot(direction, soilAxis))));
    normal = Transport(direction, normal, buriedDirection);
    direction = buriedDirection;
  }
}

// Roots from each stem's base, or a rosette's: a woody plant's structural laterals, their
// shoulders above the soil (its nebari), then on under it; a herb's or grass's many fibrous
// roots, thinner and steeper; each wandering and forking twice into thinner ones
void Grower::lateralRoots() {
  std::vector<const Branch*> stems;
  double plantHeight = 0;
  for (const Branch* branch : branches) {
    if (!branch->parentBranch && !branch->isAerial && !branch->nodes.empty()) stems.push_back(branch);
    for (const Node* node : branch->nodes) plantHeight = js::Max(plantHeight, heightOf(node->position));
  }
  if (plantHeight <= 0) plantHeight = effectiveLeafSize;
  const bool woody = meristem == MeristemLayout::BranchingAxes && yearsToMaturity >= WOODY_MATURITY_YEARS && config.crossSectionMode == CrossSection::Circular;
  const bool rosette = stems.empty();
  auto orAuto = [](double value, double automatic) { return IsNull(value) || value < 0 ? automatic : value; };
  const BareRootForm* const bare = bareRootForm();
  const double soilCount = Clamp(js::Round(orAuto(config.lateralRootCount, woody ? 6 : (rosette ? 12 : 8))), 0, 24);
  if (soilCount < 1) return;
  const double count = bare ? Clamp(js::Round(soilCount * bare->countScale), 1, MAX_BARE_ROOTS) : soilCount;
  const double soilReach = js::Max(0.02, orAuto(config.lateralRootLength, Clamp(plantHeight * (woody ? 0.45 : 0.35), 0.05, woody ? 12 : 1.5)));
  const double reach = bare || site.stunted ? soilReach * (bare ? bare->reachScale : 1) * site.rootExtent : soilReach;
  const SoilGravitropism response = bare ? bareRootGravitropism(*bare) : soilGravitropism();
  const double dip = DegreesToRadians(bare ? bare->dipDeg : Clamp(orAuto(config.lateralRootDipDeg, woody ? 12 : 45) * site.rootDipScale, 0, 80)) * response.dipGain;
  const double ageShare = Clamp(ageYears / yearsToMaturity, 0, 1);
  PRNG rootRandom(js::OrElse(Hash32(config.seed, 0x6c7274), 1));
  struct Start {
    Vec3 position, direction;
    double radius, length, arrival;
    int rank;
    const Branch* stem; // (a main root's: its stem; none for forks and a rosette's)
    const Branch* collarStem;
  };
  std::vector<Start> starts;
  const size_t stemCount = rosette ? 1 : stems.size();
  const double perStem = js::Max(2, js::Round(count / js::Sqrt(static_cast<double>(stemCount))));
  for (size_t stem = 0; stem < stemCount; stem++) {
    const Vec3 collar = rosette ? Vec3{0, 0, 0} : rootCollar(stems[stem]->nodes[0]->position);
    const double collarRadius = rosette ? Clamp(effectiveLeafSize * 0.02, 0.003, 0.05) : woodRadius(*stems[stem], *stems[stem]->nodes[0], ageYears);
    for (double k = 0; k < perStem; k++) {
      const double azimuth = (k / perStem) * js::PI * 2 + rootRandom.nextSigned() * 0.35;
      const Vec3 radial = vector3::Add(vector3::Scale(soilSideX, js::Cos(azimuth)), vector3::Scale(soilSideZ, js::Sin(azimuth)));
      const double rootReach = reach * rootRandom.range(0.7, 1.2) * Mix(0.3, 1, ageShare);
      if (bare) {
        // from under the collar, a woody plant's roots thicker
        const Vec3 base = vector3::AddScaled(vector3::AddScaled(collar, radial, collarRadius * 0.5), upAxis, -collarRadius * 0.3);
        const double thickness = (woody ? rootRandom.range(0.26, 0.36) : rootRandom.range(0.12, 0.2)) * bare->radiusScale;
        starts.push_back({base, vector3::Norm(vector3::AddScaled(vector3::Scale(radial, js::Cos(dip)), soilAxis, -js::Sin(dip))), collarRadius * thickness, rootReach, 0, 0, rosette ? nullptr : stems[stem], rosette ? nullptr : stems[stem]});
      } else if (woody) {
        lateralRootBearings[stems[stem]].push_back(radial);
        // from the stem's axis at the soil, so it leaves a collar of any age at its surface
        starts.push_back({collar, radial, collarRadius * rootRandom.range(0.26, 0.36), rootReach, 0, 0, stems[stem], stems[stem]});
      } else {
        const Vec3 base = vector3::AddScaled(vector3::AddScaled(collar, radial, collarRadius * 0.5), upAxis, -collarRadius * 0.3);
        starts.push_back({base, vector3::Norm(vector3::AddScaled(vector3::Scale(radial, js::Cos(dip)), soilAxis, -js::Sin(dip))), collarRadius * rootRandom.range(0.12, 0.2), rootReach, 0, 0, rosette ? nullptr : stems[stem], rosette ? nullptr : stems[stem]});
      }
    }
  }
  for (size_t startIndex = 0; startIndex < starts.size(); startIndex++) {
    const Start start = starts[startIndex];
    SoilAxisTip tip{start.position, start.direction, InitialNormal(start.direction)};
    const double segmentLength = start.length / LATERAL_ROOT_SEGMENTS;
    std::vector<Node*> rootNodes;
    for (int segment = 0; segment <= LATERAL_ROOT_SEGMENTS; segment++) {
      const double fraction = static_cast<double>(segment) / LATERAL_ROOT_SEGMENTS;
      const double radius = start.radius * Mix(1, LATERAL_ROOT_TIP_SHARE, js::Pow(fraction, 0.5));
      // run at a depth that grows with the dip along the root, wandering about it
      if (segment > 0) advanceInSoil(tip, -(start.radius * 0.4 + js::Sin(dip) * start.length * fraction), segmentLength, radius, response, rootRandom);
      Node* node = newNode();
      node->position = tip.position;
      node->direction = tip.direction;
      node->normal = tip.normal;
      node->radius = static_cast<float>(radius);
      rootOf(*node).unthickenedRadius = node->radius;
      node->axisFraction = static_cast<float>(fraction);
      node->wind = {0, 0, 0};
      node->occlusion = 0.6;
      rootOf(*node).arrivalTime = Mix(start.arrival, ageYears, fraction);
      rootNodes.push_back(node);
      if (start.rank < 2 && (segment == LATERAL_ROOT_SEGMENTS / 3 || segment == 2 * LATERAL_ROOT_SEGMENTS / 3)) {
        const double side = rootRandom.next() < 0.5 ? -1 : 1, turn = side * rootRandom.range(0.5, 0.9);
        // (a hanging root forks about its own normal: a turn about the plumb line would leave it where it is)
        starts.push_back({tip.position, vector3::Norm(vector3::RotAxis(tip.direction, bare ? tip.normal : soilAxis, turn)), node->radius * 0.6, start.length * (1 - fraction) * 0.75, rootOf(*node).arrivalTime, start.rank + 1, nullptr, start.collarStem});
      }
    }
    Branch* root = newBranch();
    root->order = 1;
    root->settingsOrder = 1;
    root->nodes = std::move(rootNodes);
    root->isAerial = true;
    root->rootStart = 0;
    root->thicknessScale = Mix(0.4, 1, ageShare);
    root->anchoredAt = js::POSITIVE_INFINITY;
    root->rootStem = start.stem;
    root->collarStem = start.collarStem;
    if (bare) root->bareRoot = bare->surface;
    aerialRoots.push_back(root);
  }
}

// Stolons (habit.subterraneanOrgan StolonTubers): slender underground stems a golden angle
// apart round the clump, each from the stem nearest its bearing, diving to its depth and
// running level there (diageotropic); a tuber swells at the tip of one fully run
void Grower::stolons() {
  if (config.subterranean != SubterraneanOrgan::StolonTubers || meristem != MeristemLayout::BranchingAxes) return;
  std::vector<const Branch*> stems;
  for (const Branch* branch : branches)
    if (!branch->parentBranch && !branch->isAerial && !branch->nodes.empty()) stems.push_back(branch);
  if (stems.empty()) return;
  Vec3 clumpCentre{0, 0, 0};
  for (const Branch* stem : stems) clumpCentre = vector3::AddScaled(clumpCentre, stem->nodes[0]->position, 1.0 / static_cast<double>(stems.size()));
  // out of soil a stolon arches out and hangs, its tuber at its end below the collar
  const BareRootForm* const bare = bareRootForm();
  const SoilGravitropism rootResponse = bare ? bareRootGravitropism(*bare) : soilGravitropism();
  const SoilGravitropism response{rootResponse.earthGravity, rootResponse.dipGain, rootResponse.wander * STOLON_WANDER_SHARE, bare ? rootResponse.depthSeeking * HANGING_STOLON_PULL : rootResponse.depthSeeking, STOLON_LEVELLING, rootResponse.outOfSoil};
  const double depth = js::Max(0.02, config.tuberDepth) * response.dipGain, fullRun = js::Max(0.02, config.tuberStolonLength);
  // a plant weak in its medium sets fewer tubers, as it sets fewer flowers
  const int fullCount = static_cast<int>(Clamp(js::Round(config.tuberCount), 1, 40));
  const int count = site.stunted ? static_cast<int>(js::Round(fullCount * site.floweringShare)) : fullCount;
  const double initiation = Clamp(config.tuberInitiation, 0, 0.95);
  PRNG stolonRandom(js::OrElse(Hash32(config.seed, 0x73746f6c), 1));
  for (int rank = 0; rank < count; rank++) {
    const double azimuth = rank * 2.39996 + stolonRandom.nextSigned() * 0.4;
    const Vec3 radial = vector3::Add(vector3::Scale(soilSideX, js::Cos(azimuth)), vector3::Scale(soilSideZ, js::Sin(azimuth)));
    const Branch* stem = stems[0];
    double furthestAlong = -js::POSITIVE_INFINITY;
    for (const Branch* candidate : stems) {
      const double along = vector3::Dot(vector3::Sub(candidate->nodes[0]->position, clumpCentre), radial);
      if (along > furthestAlong) {
        furthestAlong = along;
        stem = candidate;
      }
    }
    const Vec3 collar = rootCollar(stem->nodes[0]->position);
    const double collarRadius = woodRadius(*stem, *stem->nodes[0], ageYears);
    const double run = fullRun * stolonRandom.range(0.7, 1.15);
    const double arrival = yearsToMaturity * (initiation + (1 - initiation) * TUBER_ARRIVAL_SPREAD * (rank == 0 ? 0 : stolonRandom.next()));
    const double emergence = js::Max(0, arrival - STOLON_RUN_SHARE * yearsToMaturity);
    const double grown = arrival > emergence ? Clamp((ageYears - emergence) / (arrival - emergence), 0, 1) : (ageYears >= arrival ? 1.0 : 0.0);
    const double segmentLength = run * grown / STOLON_SEGMENTS;
    const double thickness = Mix(0.4, 1, Clamp((ageYears - emergence) / js::Max(1e-6, yearsToMaturity - emergence), 0, 1));
    const Vec3 dive = vector3::Norm(vector3::AddScaled(radial, soilAxis, -0.6 * response.dipGain));
    SoilAxisTip tip{vector3::AddScaled(vector3::AddScaled(collar, radial, collarRadius * 0.5), upAxis, -collarRadius * 0.3), dive, InitialNormal(dive)};
    std::vector<Node*> stolonNodes;
    for (int segment = 0; segment <= STOLON_SEGMENTS; segment++) {
      const double fraction = static_cast<double>(segment) / STOLON_SEGMENTS;
      // (the draws are taken at every age, so a stolon keeps its course as it runs)
      if (segment > 0) advanceInSoil(tip, -js::Min(depth, STOLON_DIVE_SLOPE * run * grown * fraction), segmentLength, STOLON_RADIUS, response, stolonRandom);
      if (!(grown > 0)) continue;
      Node* node = newNode();
      node->position = tip.position;
      node->direction = tip.direction;
      node->normal = tip.normal;
      node->radius = static_cast<float>(STOLON_RADIUS * thickness);
      rootOf(*node).unthickenedRadius = node->radius;
      node->axisFraction = static_cast<float>(fraction);
      node->wind = {0, 0, 0};
      node->occlusion = 0.6;
      rootOf(*node).arrivalTime = Mix(emergence, js::Min(ageYears, arrival), fraction);
      stolonNodes.push_back(node);
    }
    if (stolonNodes.empty()) continue;
    Vec3 tuberDirection = tip.direction;
    if (grown >= 1 && !response.earthGravity) {
      // a shallow stolon's end goes down as its tuber swells, so the tuber lies level and stays buried
      const double sink = soilHeightOf(tip.position) + tuberLength(rank, arrival) / tuberElongation() * 0.5 + TUBER_SOIL_COVER;
      for (int back = 0; sink > 0 && back < STOLON_SINKING_SEGMENTS; back++) {
        Node& node = *stolonNodes[stolonNodes.size() - 1 - static_cast<size_t>(back)];
        const double share = 1 - static_cast<double>(back) / STOLON_SINKING_SEGMENTS;
        node.position = vector3::AddScaled(node.position, soilAxis, -sink * share * share * (3 - 2 * share));
      }
      for (size_t index = stolonNodes.size() - STOLON_SINKING_SEGMENTS; sink > 0 && index < stolonNodes.size(); index++) {
        Node& node = *stolonNodes[index];
        const Vec3 sunkDirection = vector3::Norm(vector3::Sub(node.position, stolonNodes[index - 1]->position));
        node.normal = Transport(node.direction, node.normal, sunkDirection);
        node.direction = sunkDirection;
      }
      tip.position = stolonNodes.back()->position;
      tuberDirection = vector3::Norm(vector3::AddScaled(tuberDirection, soilAxis, -js::Max(0, vector3::Dot(tuberDirection, soilAxis))));
    }
    Branch* stolon = newBranch();
    stolon->order = 1;
    stolon->settingsOrder = 1;
    stolon->nodes = std::move(stolonNodes);
    stolon->isAerial = true;
    stolon->isStolon = true;
    stolon->rootStart = emergence;
    stolon->thicknessScale = thickness;
    stolon->anchoredAt = js::POSITIVE_INFINITY;
    stolon->rootStem = stem;
    aerialRoots.push_back(stolon);
    if (grown >= 1) tuberSites.push_back({tip.position, tuberDirection, arrival, rank});
  }
}

std::optional<Grower::Rhizome> Grower::rhizomeAt(double ageFraction) const {
  if (!isGroundRosette || !(config.rhizomeLengthM > 0)) return std::nullopt;
  const double grown = Mix(RHIZOME_YOUNG_SHARE, 1, ageFraction), lean = DegreesToRadians(Clamp(config.rhizomeLeanDeg, 0, 90));
  const double azimuth = Hash32(config.seed, 0x72687a) / 4294967296.0 * js::PI * 2;
  const Vec3 radial = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
  Rhizome rhizome;
  rhizome.axis = vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(lean)), vector3::Scale(radial, js::Sin(lean))));
  rhizome.length = Clamp(config.rhizomeLengthM, 0, 1) * grown;
  rhizome.radius = Clamp(config.rhizomeRadiusM, 0.002, 0.2) * grown;
  // (its base a radius under the soil line when erect; creeping, its axis on the line, half sunk)
  rhizome.base = vector3::Scale(upAxis, taprootShoulder() - rhizome.radius * js::Cos(lean));
  return rhizome;
}

void Grower::rhizome() {
  const std::optional<Rhizome> grownRhizome = rhizomeAt(age);
  if (!grownRhizome) return;
  const double grown = Mix(RHIZOME_YOUNG_SHARE, 1, age);
  std::vector<Node*> rhizomeNodes;
  for (int segment = 0; segment <= RHIZOME_SEGMENTS; segment++) {
    const double fraction = static_cast<double>(segment) / RHIZOME_SEGMENTS;
    Node* node = newNode();
    node->position = vector3::AddScaled(grownRhizome->base, grownRhizome->axis, grownRhizome->length * fraction);
    node->direction = grownRhizome->axis;
    node->normal = InitialNormal(grownRhizome->axis);
    node->radius = static_cast<float>(grownRhizome->radius);
    rootOf(*node).unthickenedRadius = Clamp(config.rhizomeRadiusM, 0.002, 0.2);
    node->axisFraction = static_cast<float>(fraction);
    node->wind = {0, 0, 0};
    node->occlusion = static_cast<float>(Clamp(lightAt(node->position), 0.15, 1));
    // (its point at this share of its length reached there when the rhizome grew that long)
    rootOf(*node).arrivalTime = yearsToMaturity * js::Max(0, (fraction * grown - RHIZOME_YOUNG_SHARE) / (1 - RHIZOME_YOUNG_SHARE));
    rhizomeNodes.push_back(node);
  }
  Branch* rhizomeAxis = newBranch();
  rhizomeAxis->nodes = std::move(rhizomeNodes);
  rhizomeAxis->isAerial = true;
  rhizomeAxis->isRhizome = true;
  rhizomeAxis->rootStart = 0;
  rhizomeAxis->thicknessScale = 1;
  rhizomeAxis->anchoredAt = js::POSITIVE_INFINITY;
  aerialRoots.push_back(rhizomeAxis);
}

Grower::RootReach Grower::rootReach() const {
  RootReach reach;
  for (const Branch* root : aerialRoots) {
    if (root->isRhizome) continue; // (a stem, not a root)
    for (const Node* node : root->nodes) {
      const double height = soilHeightOf(node->position);
      reach.spread = js::Max(reach.spread, vector3::Len(vector3::AddScaled(node->position, soilAxis, -height)) + node->radius);
      reach.depth = js::Max(reach.depth, node->radius - height);
    }
  }
  return reach;
}

// PASS 2: wood at the age
Grower::WoodRule Grower::woodRule(const Branch& branch, const Node& node) const {
  const double end = js::Min(yearsToMaturity, !IsUndef(branch.death0) ? branch.death0 : branch.death);
  const double formedTime = !IsUndef(node.historyFormedAt) ? node.historyFormedAt : node.formedAt;
  const double startLeafArea = leafAreaMax(branch, formedTime), endLeafArea = leafAreaMax(branch, end);
  // a pachycaul shoot is stout from its first year
  const double startRadius = js::Max(js::Min({branch.matureTipRadius, node.matureRadius, meristem == MeristemLayout::ApicalRosette ? js::POSITIVE_INFINITY : freshShootRadius}),
                                     js::Min(node.matureRadius, pachycaulRadius(branch)));
  return {&branch, end, formedTime, startLeafArea, endLeafArea, startRadius, node.matureRadius,
          end - formedTime > 1e-9 && endLeafArea - startLeafArea > 1e-12, branch.order == 0 && config.caudexSwelling > 0.01};
}
double Grower::woodRuleRadius(const WoodRule& rule, double atAge) const {
  const double timeFraction = atAge >= rule.end ? 1 : Clamp((atAge - rule.start) / js::Max(1e-9, rule.end - rule.start), 0, 1);
  const double fraction = rule.byLeaves ? Clamp((leafAreaMax(*rule.branch, atAge) - rule.startLeafArea) / (rule.endLeafArea - rule.startLeafArea), 0, 1) : timeFraction;
  const double startRadius = rule.startRadius;
  double radius = js::Sqrt(startRadius * startRadius + (rule.matureRadius * rule.matureRadius - startRadius * startRadius) * fraction);
  if (rule.caudex) radius = Mix(radius, startRadius + (rule.matureRadius - startRadius) * timeFraction, Clamp(config.caudexSwelling, 0, 1));
  return radius * gravimorphRadius;
}

Vec3 Grower::keptInBounds(const Vec3& position, double radius) const {
  const double height = heightOf(position);
  if (!support || !support->bounded || height < 0) return position;
  const Vec3 lifted = height < radius ? liftTo(position, radius) : position;
  Vec3 kept = lifted;
  return KeepInside(kept, support, radius) ? vector3::Add(position, vector3::Sub(kept, lifted)) : position;
}

void Grower::woodAtAge() {
  pass("wood at the age", 0.6);
  for (Branch* branch : branches)
    for (Node* node : branch->nodes) {
      node->radius = static_cast<float>(woodRadius(*branch, *node, ageYears));
      node->occlusion = static_cast<float>(Clamp(lightAt(node->position), 0.15, 1.0));
    }
  for (Branch* branch : branches) {
    if (branch->order == 0 || !branch->parentBranch) continue;
    const double cap = branch->parentBranch->nodes[branch->parentIndex]->radius * junctionCapOf(*branch);
    for (Node* node : branch->nodes) node->radius = static_cast<float>(js::Min(node->radius, cap));
  }
  // the bounds held each axis as it grew, thinner than it is now: its nodes moved in to keep
  // its width inside them too (an axis first moved as the node it leaves from was; a stem on
  // the ground is not out through it), the roots above the ground too
  if (support && support->bounded) {
    // (a node's ring, where nodes bulge, as wide as the tubes draw it)
    const double ringScale = config.nodalRingBulge > 0.01 ? 1.0 + config.nodalRingBulge : 1.0;
    std::map<const Branch*, std::vector<Vec3>> moves;
    for (Branch* branch : branches) {
      Vec3 carried{};
      if (branch->parentBranch) {
        const auto parent = moves.find(branch->parentBranch);
        if (parent != moves.end() && size_t(branch->parentIndex) < parent->second.size()) carried = parent->second[size_t(branch->parentIndex)];
      }
      std::vector<Vec3>& moved = moves[branch];
      moved.reserve(branch->nodes.size());
      for (Node* node : branch->nodes) {
        const Vec3 at = node->position;
        const Vec3 position = keptInBounds(vector3::Add(at, carried), node->radius * ringScale);
        node->position = position;
        moved.push_back(vector3::Sub(position, at));
      }
    }
    // (an aerial root, a prop root, a lateral root at the soil line: first moved as the node it
    // leaves its stem from, or its stem's foot)
    for (Branch* aerialRoot : aerialRoots) {
      const RootPlan* origin = aerialRoot->rootPlanIndex >= 0 ? &rootPlan[size_t(aerialRoot->rootPlanIndex)] : nullptr;
      const Branch* stem = origin ? origin->branch : aerialRoot->rootStem;
      const size_t from = origin ? size_t(origin->nodeIndex) : 0;
      Vec3 carried{};
      const auto found = stem ? moves.find(stem) : moves.end();
      if (found != moves.end() && from < found->second.size()) carried = found->second[from];
      for (Node* node : aerialRoot->nodes) node->position = keptInBounds(vector3::Add(node->position, carried), node->radius);
    }
  }
}

// PASS 2B: wind sway from beam mechanics
void Grower::windSway() {
  pass("wind mechanics", 0.62);
  const double dynamicPressure = 0.5 * 1.2 * config.windRefSpeed * config.windRefSpeed;
  const Vec3 upwind = vector3::Scale(windDirection, -1);
  struct Mech {
    double force{}, mass{};
    Vec3 center{};
    std::vector<double> moments;
    // each node's wind force and mass, an axis it bears lumped at the node it leaves from
    std::vector<double> nodeLoads, nodeMasses;
  };
  std::map<const Branch*, Mech> mechanics;
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    const Branch& branch = *branches[branchIndex];
    const size_t nodeCount = branch.nodes.size();
    const std::vector<double> leafAreas = nodeLeafAreas(branch, ageYears, leafAgeScale);
    std::vector<double> nodeForces(nodeCount, 0.0);
    std::vector<Vec3> positions;
    positions.reserve(branch.nodes.size());
    for (const Node* node : branch.nodes) positions.push_back(node->position);
    for (size_t i = 1; i < nodeCount; i++) {
      const double segmentLength = vector3::Len(vector3::Sub(positions[i], positions[i - 1]));
      const double pressure = dynamicPressure * js::Exp(-WIND_SHELTER_PER_LEAF_AREA * foliage.depth(positions[i], upwind));
      nodeForces[i] = pressure * (1.0 * 2 * branch.nodes[i]->radius * segmentLength);
      nodeForces[i] += pressure * 0.3 * leafAreas[i];
    }
    std::vector<double> nodeLoads(nodeForces), nodeMasses(nodeCount, 0.0);
    for (size_t i = 1; i < nodeCount; i++) {
      const double segmentLength = vector3::Len(vector3::Sub(positions[i], positions[i - 1])), radius = branch.nodes[i]->radius;
      nodeMasses[i] = GREEN_WOOD_KG_PER_M3 * js::PI * radius * radius * segmentLength + FRESH_LEAF_KG_PER_M2 * leafAreas[i];
    }
    struct ChildLoad {
      size_t nodeIndex;
      double force;
      Vec3 position;
    };
    std::vector<ChildLoad> extra;
    for (const Child& child : branch.children) {
      auto found = mechanics.find(child.branch);
      if (found == mechanics.end()) continue;
      extra.push_back({static_cast<size_t>(child.nodeIndex), found->second.force, found->second.center});
      const size_t at = std::min(nodeCount - 1, static_cast<size_t>(child.nodeIndex));
      nodeLoads[at] += found->second.force;
      nodeMasses[at] += found->second.mass;
    }
    double totalMass = 0;
    for (const double nodeMass : nodeMasses) totalMass += nodeMass;
    std::vector<double> moments(nodeCount, 0.0);
    double totalForce = 0, sumX = 0, sumY = 0, sumZ = 0;
    for (size_t i = 0; i < nodeCount; i++) {
      double moment = 0;
      for (size_t j = i + 1; j < nodeCount; j++) moment += nodeForces[j] * vector3::Len(vector3::Sub(positions[j], positions[i]));
      for (const ChildLoad& childLoad : extra)
        if (childLoad.nodeIndex >= i) moment += childLoad.force * vector3::Len(vector3::Sub(childLoad.position, positions[i]));
      moments[i] = moment;
      totalForce += nodeForces[i];
      sumX += nodeForces[i] * positions[i][0];
      sumY += nodeForces[i] * positions[i][1];
      sumZ += nodeForces[i] * positions[i][2];
    }
    for (const ChildLoad& childLoad : extra) {
      totalForce += childLoad.force;
      sumX += childLoad.force * childLoad.position[0];
      sumY += childLoad.force * childLoad.position[1];
      sumZ += childLoad.force * childLoad.position[2];
    }
    mechanics[&branch] = {totalForce, totalMass, totalForce > 0 ? Vec3{sumX / totalForce, sumY / totalForce, sumZ / totalForce} : positions[nodeCount - 1], std::move(moments), std::move(nodeLoads), std::move(nodeMasses)};
  }
  std::map<const Branch*, std::vector<double>> slope;
  for (Branch* branch : branches) {
    const Params& settings = orderSettings(settingsOrder(*branch));
    const double elasticModulus = js::Max(1e6, settings.stemModulusGPa * 1e9 * gravimorphStiffness);
    const Mech& mechanic = mechanics[branch];
    const std::vector<double>& moments = mechanic.moments;
    double displacement = 0, angle = 0;
    if (branch->parentBranch) {
      displacement = js::OrElse(branch->parentBranch->nodes[branch->parentIndex]->sway, 0);
      angle = slope[branch->parentBranch][branch->parentIndex];
    }
    // the axis's own bend (its turn from its base, its move off its base's line) for its
    // frequency, by Rayleigh's quotient with that bend as the mode's shape
    double baseAngle = angle, ownMove = 0, work = 0, inertia = 0;
    std::vector<double> nodeAngles(branch->nodes.size(), 0.0);
    for (size_t i = 0; i < branch->nodes.size(); i++) {
      Node& node = *branch->nodes[i];
      if (supportOf(node).supported) {
        displacement = 0;
        angle = 0;
        baseAngle = 0;
        ownMove = 0;
        node.windFree = 0;
      }
      node.windTurn = static_cast<float>(angle - baseAngle);
      work += mechanic.nodeLoads[i] * ownMove;
      inertia += mechanic.nodeMasses[i] * ownMove * ownMove;
      node.sway = static_cast<float>(displacement);
      nodeAngles[i] = angle;
      node.wind[0] = static_cast<float>(Clamp(displacement / 0.22, 0, 6));
      if (i + 1 < branch->nodes.size()) {
        const double segmentLength = vector3::Len(vector3::Sub(branch->nodes[i + 1]->position, node.position)), radius = js::Max(1e-4, node.radius);
        const double cosine = js::Cos(angle);
        angle = js::Min(1.2, angle + moments[i] / (elasticModulus * js::PI * radius * radius * radius * radius / 4) * segmentLength * cosine * cosine);
        displacement += js::Sin(angle) * segmentLength;
        ownMove += js::Sin(angle - baseAngle) * segmentLength;
      }
    }
    branch->windFrequency = inertia > 0 && work > 0 ? js::Sqrt(work / inertia) / (2 * js::PI) : 0;
    slope[branch] = std::move(nodeAngles);
  }
  for (Branch* aerialRoot : aerialRoots)
    for (Node* rootNode : aerialRoot->nodes) {
      const RootNode& root = rootOf(*static_cast<const Node*>(rootNode));
      if (root.sharedWindNode) rootNode->wind = root.sharedWindNode->wind;
      if (root.windSource) rootNode->wind[0] = static_cast<float>(root.windSource->wind[0] * root.windShare);
    }
}

} // namespace verdant
