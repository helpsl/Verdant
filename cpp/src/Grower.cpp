// Grower's setup and PASS 1, the skeleton.
#include "Grower.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Support.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace verdant {

Grower::Grower(const PlantParams& inputParams, const GrowHooks* hooks, const ClusterContext* clusterCtx)
    : plantParams(inputParams),
      config(inputParams.cfg),
      hooks(hooks),
      clusterContext(clusterCtx),
      clusterRecord((clusterCtx != nullptr) && clusterCtx->record),
      random(config.seed),
      leafRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x5A3C91)),
      reproductionRandom(js::ToUint32(js::ToInt32(config.seed) ^ 0x91E42B)),
      lightField(1, 24),
      foliage(1, 12) {
  // gravity in Earth gravities, so its effects vanish at 0 g
  gravityScale = Clamp(config.gravity / 9.81, 0, 2);
  const double senseHalfGravity = js::Max(0, js::OrElse(config.gravSenseHalfG, 0));
  sensedGravity = senseHalfGravity > 0 ? gravityScale * (1 + senseHalfGravity) / (gravityScale + senseHalfGravity) : gravityScale;
  // Gravimorphism
  const double gmK = js::Max(0, js::OrElse(config.gravimorphism, 0));
  const double gmS = js::Max(gravityScale, Clamp(IsNull(config.gravimorphFloorG) ? 0.25 : config.gravimorphFloorG, 0.01, 1));
  gravimorphLength = gmK > 0 ? js::Pow(gmS, -0.12 * gmK) : 1;
  gravimorphRadius = gmK > 0 ? js::Pow(gmS, 0.03 * gmK) : 1;
  gravimorphStiffness = gmK > 0 ? js::Pow(gmS, 0.2 * gmK) : 1;
  gravimorphSag = 1 / (gravimorphRadius * gravimorphRadius * gravimorphStiffness);
  support = BuildSupport(config);
  const double lightAzimuth = Deg2rad(config.lightAz), lightElevation = Deg2rad(config.lightEl);
  lightDirection = vector3::Norm({js::Cos(lightElevation) * js::Cos(lightAzimuth), js::Sin(lightElevation), js::Cos(lightElevation) * js::Sin(lightAzimuth)});
  windDirection = vector3::Norm({1.0, 0.0, 0.25});
  skyFraction = Clamp(js::OrElse(config.skyLightFraction, 0), 0, 1);
  skyDirections.push_back({0, 1, 0});
  for (int k = 0; k < 6; k++) {
    const double azimuth = (k / 6.0) * js::PI * 2, elevation = Deg2rad(40);
    skyDirections.push_back({js::Cos(elevation) * js::Cos(azimuth), js::Sin(elevation), js::Cos(elevation) * js::Sin(azimuth)});
  }
  waterY = js::Max(0, js::OrElse(config.waterLevel, 0));
  substrateTilt = Deg2rad(js::OrElse(config.substrateTilt, 0));
  upAxis = {js::Sin(substrateTilt), js::Cos(substrateTilt), 0};
  sideAxisX = {js::Cos(substrateTilt), -js::Sin(substrateTilt), 0};
  photoZeroBoost = 1.0 + 0.65 * (1.0 - Clamp(sensedGravity, 0, 1));
  age = Clamp(config.ontogenyAge, 0.08, 1.0);
  yearsToMaturity = js::Max(0.05, config.yearsToMaturity);
  ageYears = age * yearsToMaturity;
  leafAgeScale = Mix(0.38, 1.0, age);
  foliageYears = js::Max(0.05, config.foliageSeasons);
  juvenileYears = js::Max(foliageYears, Clamp(config.juvenileFoliageFraction, 0, 1) * yearsToMaturity);

  meristem = config.meristemLayout;
  maxOrders = static_cast<int>(js::Max(1, js::Round(config.orders)));
  effectiveMaxOrder = maxOrders;
  effectiveProstration = Clamp(config.prostrate, 0, 1) * Clamp(gravityScale, 0, 1);
  isGroundRosette = meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock;
  fieldExtent = isGroundRosette ? js::Max(0.4, config.leafSize * 1.7 + config.crownRadius)
                                : js::Max({0.6, config.trunkHeight * 1.7, config.leafSize * 2.0});
  lightField = LightField3D(fieldExtent, 24);
  foliageResolution = static_cast<int>(Clamp(js::Round((2 * fieldExtent) / js::Max(1e-3, config.leafSize * 0.8)), 12, 64));
  foliage = FoliageLight(fieldExtent, foliageResolution);
  lightExtinction = js::Max(0, config.lightExtinction);

  maxBranches = static_cast<int>(js::Max(1, js::Round(config.maxBranches)));

  // per-order parameters: AUTO gives a key that neither the preset nor perOrder sets
  for (int k = 0; k <= maxOrders + 1; k++) {
    Params settings = OrderSettings(inputParams, k);
    settings.leafyWhenYoung = settings.bearsLeaves != 0;
    if (IsNull(settings.segsPerM)) settings.segsPerM = k == 0 ? 5.5 : 4.5;
    if (IsNull(settings.nutationWavelength)) settings.nutationWavelength = 0.6;
    if (IsNull(settings.leafCluster)) {
      const double buds = settings.phyllo == Phyllo::Whorled ? js::Max(2, js::Round(settings.whorlCount)) : (settings.phyllo == Phyllo::Decussate ? 2 : 1);
      settings.leafCluster = js::Max(1, js::Round((settings.crossSectionMode == CrossSectionMode::Ribbed ? 3 : 2) * settings.leafDensity / buds));
    }
    if (IsNull(settings.flexCompliance)) settings.flexCompliance = 0.25 + k * 0.55;
    if (IsNull(settings.nutationDegPerM)) settings.nutationDegPerM = (0.14 + k * 0.06) * (1 - settings.apical * 0.45) * 180 / js::PI;
    if (IsNull(settings.bendLimit)) settings.bendLimit = 0.22 + k * 0.06;
    if (IsNull(settings.windFlagWeight)) settings.windFlagWeight = 0.45 + k * 0.45;
    if (IsNull(settings.spawnStart)) settings.spawnStart = k == 0 ? Mix(0.08, 0.40, settings.acrotony) : 0.16;
    if (IsNull(settings.earlyShootStart)) {
      settings.earlyShootStart = (k < js::Round(config.orders) - 2 && config.meristemLayout == MeristemLayout::BranchingAxes && config.yearsToMaturity >= 3 &&
                                  settings.crossSectionMode != CrossSectionMode::Ribbed && settings.crossSectionMode != CrossSectionMode::CladodeFlat &&
                                  !(settings.stemChlorophyll > 0.5) && settings.climbingMode == ClimbingMode::None && config.supportMode == SupportMode::None)
                                     ? js::Min(settings.spawnStart, 0.05)
                                     : settings.spawnStart;
    }
    if (IsNull(settings.budBreakProb)) settings.budBreakProb = settings.crossSectionMode == CrossSectionMode::Ribbed ? 0.24 : (0.36 + (1 - settings.apical) * 0.28);
    if (IsNull(settings.lengthRatio)) settings.lengthRatio = Mix(0.45, 0.72, 1 - settings.apical);
    if (IsNull(settings.forkAngle)) settings.forkAngle = Clamp(settings.insertionAngle * 0.62, 18, 52);
    if (settings.bearsLeaves < 0) settings.bearsLeaves = k >= ((settings.acrotony < 0.35 || settings.stemChlorophyll > 0.5) ? 0 : js::Max(0, effectiveMaxOrder - 2)) ? 1 : 0;
    if (IsNull(settings.foliageStart)) settings.foliageStart = k == 0 && settings.crossSectionMode != CrossSectionMode::Ribbed ? 0.25 : 0;
    orderConfigs.push_back(settings);
  }

  effectiveHeight = config.trunkHeight * gravimorphLength;
  effectiveRadius = config.trunkRadius * js::Pow(age, 0.72);
  trunkRadius = config.trunkRadius;
  effectiveLeafSize = config.leafSize * Mix(0.38, 1.0, age);
}

double Grower::cladodeK(double axisFraction) const {
  return config.crossSectionMode == CrossSectionMode::CladodeFlat && config.cladodeProfile > 0
             ? Mix(1, 0.16 + 0.84 * js::Pow(js::Sin(js::PI * Clamp(axisFraction, 0, 1)), 0.5), Clamp(config.cladodeProfile, 0, 1))
             : 1;
}

std::array<double, 2> Grower::padAxes(double radius) {
  if (!padR0) {
    padR0 = js::POSITIVE_INFINITY;
    for (const Branch* branch : branches)
      if (!branch->isAerial && branch->children.empty() && !branch->nodes.empty()) padR0 = js::Min(*padR0, branch->nodes[0]->radius);
  }
  const double flatRadius = js::Min(radius, *padR0), excessRadius = js::Max(0, radius - *padR0);
  return {flatRadius * config.cladodeWidth + excessRadius, flatRadius * config.cladodeThickness + excessRadius};
}

int Grower::leafState(const Branch& branch, const Node& node, double yearTime) const {
  if (!(node.formedAt <= yearTime) || yearTime >= branch.bareFrom) return 0;
  if (node.formedAt >= branch.renewFrom) return 2;
  const double leafAge = yearTime - node.formedAt;
  return leafAge < foliageYears ? 2 : (IsUndef(node.spurOff) || yearTime < node.spurOff) ? 1
                                                                                         : 0;
}

double Grower::lightIn(const FoliageLight& foliageLight, const Vec3& point) const {
  const double sun = js::Exp(-lightExtinction * foliageLight.depth(point, lightDirection));
  if (skyFraction <= 0) return sun;
  double sky = 0;
  for (const Vec3& skyDir : skyDirections) sky += js::Exp(-lightExtinction * foliageLight.depth(point, skyDir));
  return Mix(sun, sky / static_cast<double>(skyDirections.size()), skyFraction);
}

std::vector<double> Grower::nodeLeafAreas(const Branch& branch, double yearTime, double mul, bool young) const {
  const Params& settings = orderSettings(settingsOrder(branch));
  const size_t nodeCount = branch.nodes.size();
  std::vector<double> areas(nodeCount, 0.0);
  if (!(IsNull(yearTime) && !young ? settings.bearsLeaves == 1 : settings.leafyWhenYoung) || settings.leafComplexity == LeafComplexity::SpineCluster) return areas;
  const double foliageStartIndex = js::Floor(branch.matureNodeCount * settings.foliageStart), leafSize = settings.leafSize * mul;
  const double one = leafSize * leafSize * (settings.leafComplexity == LeafComplexity::Simple ? 0.3 * js::Max(0.15, settings.laminaAspect) * 2 : 0.35);
  const double shortShootFraction = Clamp(settings.shortShootFraction, 0, 1),
               perBud = settings.leafCluster * (1 - shortShootFraction) + shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves));
  for (auto i = static_cast<size_t>(js::Max(1, foliageStartIndex)); i < nodeCount; i++) {
    const int nodeLeafState = IsNull(yearTime) ? 2 : leafState(branch, *branch.nodes[i], yearTime);
    if (nodeLeafState == 0 || (nodeLeafState == 1 && !(shortShootFraction > 0))) continue;
    if (settings.leafComplexity == LeafComplexity::Needle) {
      if (nodeLeafState < 2) continue;
      const double segL = vector3::Len(vector3::Sub(branch.nodes[i]->position, branch.nodes[i - 1]->position));
      areas[i] = settings.needlesPerM * segL * leafSize * leafSize * js::Max(0.02, settings.laminaAspect);
    } else if (branch.nodes[i]->isNode) {
      areas[i] = one * (nodeLeafState == 2 ? perBud : shortShootFraction * js::Max(1, js::Round(settings.shortShootLeaves))) *
                 (branch.nodes[i]->hasBuds ? static_cast<double>(branch.nodes[i]->buds.size()) : 1);
    }
  }
  return areas;
}

// PASS 1: skeleton topology, tropisms, the light field, thigmotropism
void Grower::queueEarly(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (static_cast<double>(earlyQueue.size()) < maxBranches * 0.5) earlyQueue.push_back({parent, nodeIdx, args});
}
void Grower::queueAxis(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (parent && parent->early) {
    queueEarly(parent, nodeIdx, args);
    return;
  }
  if (pendingAxes() < static_cast<size_t>(maxBranches)) growQueue.push_back({parent, nodeIdx, args});
}
void Grower::growEarly() {
  growingEarly = true;
  for (size_t q = 0; q < earlyQueue.size(); q++) { // NOLINT(modernize-loop-convert): growing one queues more
    const QueuedAxis queued = earlyQueue[q];       // a copy, for the same reason
    Branch* child = growBranch(queued.args);
    if (child) {
      earlyCount++;
      queued.parent->children.push_back({child, queued.nodeIndex});
    }
  }
  growingEarly = false;
}
void Grower::growQueued() {
  while (growNext < growQueue.size()) {
    const QueuedAxis queued = growQueue[growNext++];
    Branch* child = growBranch(queued.args);
    if (child && queued.parent) queued.parent->children.push_back({child, queued.nodeIndex});
  }
}

Branch* Grower::growBranch(const AxisArgs& axisArgs) {
  const int order = axisArgs.order;
  const double length = axisArgs.length, baseR = axisArgs.baseR, baseWind = axisArgs.baseWind, seed = axisArgs.seed;
  Branch* const parentBr = axisArgs.parentBranch;
  const int parentIdx = axisArgs.parentIndex;
  if ((!growingEarly && branches.size() >= static_cast<size_t>(maxBranches)) || length < 0.04) return nullptr;
  const int configOrder = axisArgs.settingsOrder ? *axisArgs.settingsOrder : order;
  const Params &settings = orderSettings(configOrder), &childSettings = orderSettings(configOrder + 1);
  PRNG rng(seed); // this axis's own stream
  Branch* branch = newBranch();
  branch->order = order;
  branch->settingsOrder = configOrder;
  branch->parentBranch = parentBr;
  branch->parentIndex = parentIdx;
  branch->baseR = baseR;
  branch->seed = seed;
  branch->length = length;
  branch->early = growingEarly;
  branches.push_back(branch);

  const double internode = settings.internodeLength > 0 ? js::Max(0.005, settings.internodeLength * gravimorphLength)
                                                        : js::Max({0.01, length / 16, js::Min(order == 0 ? 0.18 : 0.22, length / js::Max(1, settings.minNodesPerAxis))});
  const double stepsPerNode = js::Max(1, js::Round(internode * settings.segsPerM));
  const double stepLength = internode / stepsPerNode;
  const double segsD = js::Max(2, js::Round(length / stepLength));
  const int segs = static_cast<int>(segsD);
  branch->stepLength = stepLength;
  branch->matureNodeCount = segs + 1;
  branch->internode = internode;
  shortestInternode = js::Min(shortestInternode, internode);

  // Nutation: smooth noise in arc length
  PRNG nrng(Hash32(seed, 0x6e6f6973));
  PRNG dnrng(Hash32(seed, 0x64666c));
  std::vector<std::array<double, 2>> lattice;
  auto latAt = [&](size_t k) -> const std::array<double, 2>& {
    while (lattice.size() <= k) {
      const double x = nrng.nextSigned(), y = nrng.nextSigned();
      lattice.push_back({x, y});
    }
    return lattice[k];
  };
  const double lam = js::Max(0.05, settings.nutationWavelength);
  auto noiseAt = [&](double sArc) -> std::array<double, 2> {
    const double wavePosition = sArc / lam, k = js::Floor(wavePosition), fraction = wavePosition - k, t = fraction * fraction * (3 - 2 * fraction);
    const std::array<double, 2> lowerKnot = latAt(static_cast<size_t>(k)), upperKnot = latAt(static_cast<size_t>(k) + 1);
    return {Mix(lowerKnot[0], upperKnot[0], t), Mix(lowerKnot[1], upperKnot[1], t)};
  };

  Vec3 position = axisArgs.startPosition, direction = vector3::Norm(axisArgs.startDirection);
  Vec3 normal = axisArgs.startNormal ? vector3::Norm(vector3::Perp(*axisArgs.startNormal, direction)) : InitNormal(direction);

  // Phyllotaxis: the bud azimuths at node j, about the node's normal
  const double az0 = rng.range(0, js::PI * 2), divRad = Deg2rad(settings.divAngle);
  auto budsAt = [&](int j) -> std::vector<double> {
    if (settings.phyllo == Phyllo::Distichous) {
      double rankAzimuth = az0;
      if (settings.distichousPlane == DistichousPlane::Horizontal) {
        const Vec3 horizontal = vector3::Cross(upAxis, direction);
        if (vector3::Len(horizontal) > 0.05) rankAzimuth = js::Atan2(vector3::Dot(horizontal, vector3::Cross(direction, normal)), vector3::Dot(horizontal, normal));
      }
      return {rankAzimuth + j * js::PI + rng.nextSigned() * Deg2rad(settings.rankJitter)};
    }
    if (settings.phyllo == Phyllo::Decussate) {
      const double pairAzimuth = az0 + j * Deg2rad(settings.pairTwist);
      return {pairAzimuth, pairAzimuth + js::PI};
    }
    if (settings.phyllo == Phyllo::Whorled) {
      const double whorlCount = js::Max(2, js::Round(settings.whorlCount)), whorlAzimuth = az0 + j * divRad;
      std::vector<double> out;
      out.reserve(static_cast<size_t>(whorlCount));
      for (int budIndex = 0; budIndex < whorlCount; budIndex++) out.push_back(whorlAzimuth + (budIndex / whorlCount) * js::PI * 2);
      return out;
    }
    return {az0 + j * divRad}; // spiral
  };
  int nodeJ = 0;
  const double flex = settings.flexCompliance;
  const double torsionStep = Deg2rad(settings.torsion) * stepLength;

  // Sway phase: an axis moves with its parent where it attaches
  const double phR = rng.range(0, 6.28);
  const double phase = parentBr ? parentBr->nodes[parentIdx]->wind[2] : phR, phLag = parentBr ? (phR - 3.14) * 0.06 : 0;
  {
    Node* node = newNode();
    node->position = position;
    node->direction = direction;
    node->normal = normal;
    node->radius = baseR;
    node->axisFraction = 0;
    node->wind = {baseWind, order * 0.18, phase};
    node->occlusion = 1.0;
    branch->nodes.push_back(node);
  }

  int i = 0;
  double freeFrom = 0;
  for (; i < segs; i++) {
    const double axisFraction = (i + 1) / segsD;
    const double sArc = i * stepLength;

    // 1. Gravitropism & order-weighted self-weight sag
    const double onsetT = settings.gravTropOnset > 0 ? Clamp(sArc / settings.gravTropOnset, 0, 1) : 1;
    Vec3 gPerp = vector3::Perp(gravityDirection, direction);
    if (settings.gravTrop > 0 && vector3::Len(gPerp) < 0.2 && vector3::Dot(direction, gravityDirection) < 0) gPerp = vector3::AddS(gPerp, normal, 0.2);
    const Vec3 fGrav = vector3::Scale(gPerp, sensedGravity * settings.gravTrop * 0.85 * stepLength * onsetT * onsetT * (3 - 2 * onsetT));
    const Vec3 fSag = vector3::Scale(vector3::Perp(gravityDirection, direction), gravityScale * gravimorphSag * settings.sag * flex * (0.25 + axisFraction * 0.95) * stepLength);
    // 2. Phototropism
    const Vec3 fPhoto = vector3::Scale(vector3::Perp(lightDirection, direction), settings.photo * photoZeroBoost * 0.85 * stepLength);
    // 3. Autotropism
    const Vec3 fAuto = vector3::Scale(vector3::Perp(axisArgs.referenceDirection, direction), settings.autotropism * 1.15 * stepLength);
    // 4. 3D space competition
    const Vec3 fSpace = growingEarly ? Vec3{0, 0, 0} : vector3::Scale(vector3::Perp(lightField.avoidanceGradient(position), direction), settings.spaceComp * 0.55 * stepLength);
    // 5. Nutation's imprint
    const Vec3 bVec = vector3::Cross(direction, normal);
    const double nAmp = Deg2rad(settings.nutationDegPerM) * stepLength;
    const std::array<double, 2> noise = noiseAt(sArc);
    const Vec3 fNoise = vector3::Add(vector3::Scale(normal, noise[0] * nAmp), vector3::Scale(bVec, noise[1] * nAmp));

    Vec3 fTotal = vector3::Add(vector3::Add(fGrav, fSag), vector3::Add(vector3::Add(fPhoto, fAuto), vector3::Add(fSpace, fNoise)));

    // 5b. Aquatic buoyancy & fluid current
    if (waterY > 0.02 && position[1] < waterY) {
      const Vec3 fBuoy = vector3::Scale(vector3::Perp({0, 1, 0}, direction), gravityScale * settings.buoyancy * 1.65 * stepLength);
      const Vec3 fCurr = vector3::Scale(vector3::Perp(windDirection, direction), settings.fluidCurrent * 1.45 * stepLength);
      fTotal = vector3::Add(fTotal, vector3::Add(fBuoy, fCurr));
    }
    // 5c. Prevailing wind flagging
    if (settings.windFlagging > 0.01) fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(windDirection, direction), settings.windFlagging * settings.windFlagWeight * stepLength));
    // 6. Prostrate ground conformance
    if (effectiveProstration > 0.02) {
      const Vec3 horizontal = vector3::Norm(vector3::AddS(direction, upAxis, -vector3::Dot(direction, upAxis)));
      const double targetY = js::Max(0.03, baseR * 1.25);
      const Vec3 desired = vector3::Norm(vector3::AddS(horizontal, upAxis, Clamp((targetY - heightOf(position)) * 1.8, -1.2, 0.8)));
      fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(desired, direction), effectiveProstration * 3.8 * stepLength));
    }
    // 6b. A climbing stem past its self-supporting length arches over
    const double selfSupportLength = settings.selfSupportLength;
    const double flop = selfSupportLength > 0 && settings.climbingMode != ClimbingMode::None && gravityScale > 0.05 ? Clamp((sArc - freeFrom - selfSupportLength) / selfSupportLength, 0, 1) : 0;
    if (flop > 0) {
      Vec3 flopPerp = vector3::Perp(gravityDirection, direction);
      if (vector3::Len(flopPerp) < 0.2 && vector3::Dot(direction, gravityDirection) < 0) flopPerp = vector3::AddS(flopPerp, normal, 0.2);
      fTotal = vector3::Add(vector3::Scale(fTotal, 1 - flop), vector3::Scale(flopPerp, flop * js::Min(1, gravityScale) * 5 * stepLength));
    }
    // 7. Thigmotropism & obstacle avoidance
    const std::optional<Surface> surf = QuerySurface(position, support);
    const double nutationRadius = settings.circumnutationRadius;
    const double reach = nutationRadius > 0 ? js::Max(baseR + settings.climbContactGap, nutationRadius * Clamp((sArc - freeFrom) / (3 * nutationRadius), 0.15, 1)) : 1.8;
    if (surf) {
      if (settings.climbingMode != ClimbingMode::None && settings.thigmoWeight > 0.01 && surf->distance < reach) {
        if (surf->distance > baseR + settings.climbContactGap) {
          const Vec3 toSurf = vector3::Norm(vector3::Sub(surf->closest, position));
          fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(toSurf, direction), settings.thigmoWeight * 2.2 * stepLength));
        } else {
          const Vec3 pref = gravityScale > 0.05 ? Vec3{0, 1, 0} : lightDirection;
          Vec3 tangUp;
          if (surf->axis) {
            const double axisAlignment = vector3::Dot(pref, *surf->axis);
            tangUp = vector3::Scale(*surf->axis, js::Abs(axisAlignment) > 0.5 ? js::Sign(axisAlignment) : js::OrElse(js::Sign(vector3::Dot(direction, *surf->axis)), 1));
          } else
            tangUp = vector3::Norm(vector3::Perp(pref, surf->normal));
          const Vec3 tangSide = vector3::Norm(vector3::Cross(surf->normal, tangUp));
          Vec3 climbDir;
          if (settings.climbingMode == ClimbingMode::Twining)
            climbDir = vector3::Norm(vector3::Add(vector3::Scale(tangUp, 0.58), vector3::Scale(tangSide, 0.82)));
          else if (settings.climbingMode == ClimbingMode::Tied)
            climbDir = surf->axis && js::Abs(vector3::Dot(pref, *surf->axis)) < 0.5 && vector3::Dot(direction, pref) > 0.7 ? direction : tangUp;
          else {
            const Vec3 own = vector3::Perp(direction, surf->normal);
            const double ownLength = vector3::Len(own);
            climbDir = vector3::Norm(vector3::AddS(vector3::Add(ownLength > 1e-3 ? vector3::Scale(own, 1 / ownLength) : tangUp, vector3::Scale(tangUp, 0.45)), surf->normal, -0.25));
          }
          fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(climbDir, direction), settings.thigmoWeight * 3.4 * stepLength));
        }
      } else if (surf->distance < 0.25 && !(nutationRadius > 0 && settings.climbingMode != ClimbingMode::None)) {
        fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(surf->normal, direction), (0.25 - surf->distance) * 8.0 * stepLength));
      }
    }

    const double fMag = vector3::Len(fTotal);
    if (fMag > 1e-5) {
      const double maxBend = js::Min(0.42, settings.bendLimit * 2.5 * stepLength);
      const double ang = maxBend * js::Tanh(fMag / maxBend);
      const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(ang)), vector3::Scale(vector3::Scale(fTotal, 1 / fMag), js::Sin(ang))));
      normal = Transport(direction, normal, nextD);
      direction = nextD;
    }
    if (js::Abs(torsionStep) > 1e-5) normal = vector3::Norm(vector3::RotAxis(normal, direction, torsionStep));

    position = vector3::AddS(position, direction, stepLength);

    // Ground clamp so weeping/prostrate limbs stay above floor
    const double floorY = effectiveProstration > 0.05 ? js::Max(0.025, baseR * 1.1) : 0.08;
    bool supported = false;
    std::optional<Vec3> supN;
    double supR = js::POSITIVE_INFINITY;
    if (heightOf(position) < floorY && (order > 0 || effectiveProstration > 0.05 || flop > 0)) {
      if (growingEarly && effectiveProstration <= 0.05 && i > 2) {
        break;
      }
      position = liftTo(position, floorY);
      supported = gravityScale > 0.05;
      if (vector3::Dot(direction, upAxis) < 0) {
        const Vec3 nextD = alongSubstrate(direction, 0.02);
        normal = Transport(direction, normal, nextD);
        direction = nextD;
      }
    }
    if (effectiveProstration > 0.2 && gravityScale > 0.05 && heightOf(position) < js::Max(0.03, baseR * 1.25) * 1.6 + 0.02) supported = true;
    const std::optional<Surface> sNow = surf ? QuerySurface(position, support) : std::nullopt;
    if (sNow && sNow->distance < baseR + js::Min(0.02, settings.climbContactGap)) {
      position = vector3::AddS(sNow->closest, sNow->normal, baseR + js::Min(0.025, settings.climbContactGap));
      supported = true;
      supN = sNow->normal;
      supR = js::OrElse(sNow->radius, js::POSITIVE_INFINITY);
      freeFrom = sArc;
      const double normalComponent = vector3::Dot(direction, sNow->normal);
      if (normalComponent < 0) {
        const Vec3 nextD = vector3::Norm(vector3::AddS(direction, sNow->normal, -normalComponent));
        normal = Transport(direction, normal, nextD);
        direction = nextD;
      }
    }

    if (!growingEarly) lightField.add(position, (0.25 + (order > 0 ? 0.18 : 0.1)) * js::Min(1, stepLength / 0.22));
    const double stemA = 2 * baseR * (1 - 0.55 * axisFraction) * stepLength;
    if (!growingEarly) foliage.add(position, stemA);
    const double wSway = Clamp(baseWind + axisFraction * (0.24 + order * 0.22), 0, 1);
    const bool isNode = (i + 1) % static_cast<int>(stepsPerNode) == 0;
    {
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = baseR * (1 - 0.55 * axisFraction);
      node->axisFraction = axisFraction;
      node->wind = {wSway, Clamp(order * 0.25 + axisFraction * 0.35, 0, 1), phase + phLag * axisFraction};
      node->occlusion = 1;
      node->stemA = stemA;
      node->isNode = isNode;
      if (isNode) {
        node->hasBuds = true;
        node->buds = budsAt(nodeJ++);
      }
      node->supported = supported;
      node->supportNormal = supN;
      node->supportRadius = supR;
      branch->nodes.push_back(node);
    }

    // Sympodial / dichotomous early apical termination: the apex of this axis forks at a node
    if (isNode && order < effectiveMaxOrder - 1 && settings.habit != Habit::Monopodial && axisFraction > 0.55 && rng.next() < settings.forkProb * 0.38) {
      const double forks = settings.forkCount > 0 ? js::Max(1, js::Round(settings.forkCount)) : settings.habit == Habit::Dichotomous ? 2
                                                                                                                                     : (rng.next() < 0.65 ? 2 : 3);
      const double forkAng = Deg2rad(settings.forkAngle);
      const double baseAz = rng.range(0, js::PI * 2);
      const bool isPad = settings.crossSectionMode == CrossSectionMode::CladodeFlat;
      for (int forkIndex = 0; forkIndex < forks; forkIndex++) {
        const double jit = rng.nextSigned() * 0.25;
        const double azf = isPad ? (forkIndex == 2 ? 0 : forkIndex * js::PI) + jit * 0.3 : baseAz + (forkIndex / forks) * js::PI * 2 + jit;
        const Vec3 rad = vector3::RotAxis(normal, direction, azf);
        const double forkTilt = isPad && forkIndex == 2 ? forkAng * 0.15 : forkAng;
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(forkTilt)), vector3::Scale(rad, js::Sin(forkTilt))));
        std::optional<Vec3> chN;
        if (isPad) chN = vector3::RotAxis(Transport(direction, normal, chD), chD, (Hash32(seed, i + 1, 200 + forkIndex) / 4294967296.0 - 0.5) * 0.7);
        const double chLen = length * rng.range(settings.forkLengthMin, settings.forkLengthMax);
        const AxisArgs args{order + 1, position, chD, chD, chLen, baseR * 0.68, branch, i + 1, wSway, static_cast<double>(Hash32(seed, i + 1, 100 + forkIndex)), chN,
                            settings.forkContinuesAxis ? std::optional<int>(configOrder) : std::nullopt};
        queueAxis(branch, i + 1, args);
      }
      break; // the apex is spent
    }

    // Node deflection
    if (isNode && settings.nodeDeflectionDeg > 0) {
      const std::vector<double>& buds = branch->nodes.back()->buds;
      double budSumX = 0, budSumY = 0;
      for (const double budAzimuth : buds) {
        budSumX += js::Cos(budAzimuth);
        budSumY += js::Sin(budAzimuth);
      }
      const double k = js::Hypot(budSumX, budSumY) / static_cast<double>(buds.size());
      if (k > 1e-6) {
        const Vec3 away = vector3::RotAxis(normal, direction, js::Atan2(budSumY, budSumX) + js::PI);
        const double ang = Deg2rad(settings.nodeDeflectionDeg) * k * (1 + 0.25 * dnrng.nextSigned());
        const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(ang)), vector3::Scale(away, js::Sin(ang))));
        normal = Transport(direction, normal, nextD);
        direction = nextD;
      }
    }
  }

  // this axis's mature leaves now shade what grows after it
  branch->leafAreas = nodeLeafAreas(*branch);
  branch->hasLeafAreas = true;
  const double clumping = Clamp(settings.clumpingIndex, 0.05, 1);
  for (size_t k = 0; k < branch->nodes.size(); k++)
    if (branch->leafAreas[k] > 0) foliage.add(branch->nodes[k]->position, branch->leafAreas[k] * clumping);

  if (order < effectiveMaxOrder - 1 && pendingAxes() < static_cast<size_t>(maxBranches)) {
    for (size_t k = 1; k < branch->nodes.size(); k++) {
      const Node& node = *branch->nodes[k];
      const int nodeIndex = static_cast<int>(k);
      if (!node.isNode || node.axisFraction < settings.spawnStart) continue;
      if (!growingEarly && order > 0 && settings.shadeTol < 1 && lightAt(node.position) < (1 - settings.shadeTol) * 0.32) continue;
      if (rng.next() > settings.budBreakProb) continue;
      for (size_t budIndex = 0; budIndex < node.buds.size(); budIndex++) {
        if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
        const double budAz = settings.crossSectionMode == CrossSectionMode::CladodeFlat ? (js::Cos(node.buds[budIndex]) >= 0 ? 0 : js::PI) : node.buds[budIndex];
        const Vec3 rad = vector3::RotAxis(node.normal, node.direction, budAz + rng.nextSigned() * Deg2rad(settings.azimuthJitter));
        const double insAng = Deg2rad(childSettings.insertionAngle + rng.nextSigned() * childSettings.insertionJitter);
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(insAng)), vector3::Scale(rad, js::Sin(insAng))));
        if (settings.windFlagging > 0.05 && vector3::Dot(chD, windDirection) < -0.15 && rng.next() < settings.windFlagging * 0.85) continue;
        const double lenWeight = Mix(js::Max(0.03, 1.05 - node.axisFraction * settings.lateralLengthTaper), 0.45 + js::Sin(node.axisFraction * js::PI) * 0.65, settings.acrotony);
        const double chLen = length * childSettings.lengthRatio * lenWeight * rng.range(childSettings.lateralLengthMin, childSettings.lateralLengthMax);
        const double nComp = js::Max(1, js::Round(settings.branchComplement));
        for (int j = 0; j < nComp; j++) {
          if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
          const double off = nComp > 1 ? (j - (nComp - 1) / 2) / ((nComp - 1) / 2) : 0;
          const Vec3 complementDir = nComp > 1 ? vector3::Norm(vector3::RotAxis(chD, node.direction, off * Deg2rad(settings.complementSpreadDeg) * 0.5)) : chD;
          const double complementLength = chLen * (1 - 0.35 * js::Abs(off));
          std::optional<Vec3> chN;
          if (settings.crossSectionMode == CrossSectionMode::CladodeFlat)
            chN = vector3::RotAxis(Transport(node.direction, node.normal, complementDir), complementDir, (Hash32(seed, nodeIndex, 300 + static_cast<double>(budIndex)) / 4294967296.0 - 0.5) * 0.7);
          const double childSeed = j == 0 ? Hash32(seed, nodeIndex, static_cast<double>(budIndex)) : Hash32(seed, nodeIndex, static_cast<double>(budIndex) * 31 + j);
          queueAxis(branch, nodeIndex, {order + 1, node.position, complementDir, complementDir, complementLength, node.radius * (nComp > 1 ? 0.5 : 0.65), branch, nodeIndex, node.wind[0], childSeed, chN, std::nullopt});
        }
      }
    }
  }
  // Early shoots below spawnStart (earlyShootStart)
  if (order < effectiveMaxOrder - 1 && settings.earlyShootStart < settings.spawnStart) {
    for (size_t k = 1; k < branch->nodes.size(); k++) {
      const Node& node = *branch->nodes[k];
      const int nodeIndex = static_cast<int>(k);
      if (!node.isNode || node.axisFraction < settings.earlyShootStart || node.axisFraction >= settings.spawnStart) continue;
      auto hashFraction = [&](double budSlot, double salt) { return Hash32(seed, nodeIndex * 64 + budSlot, salt) / 4294967296.0; };
      if (hashFraction(0, 0x657262) > settings.budBreakProb) continue;
      for (size_t budIndex = 0; budIndex < node.buds.size(); budIndex++) {
        const auto budSlot = static_cast<double>(budIndex);
        const Vec3 rad = vector3::RotAxis(node.normal, node.direction, node.buds[budIndex] + (hashFraction(budSlot, 0x65617a) * 2 - 1) * Deg2rad(settings.azimuthJitter));
        const double insAng = Deg2rad(childSettings.insertionAngle + (hashFraction(budSlot, 0x65696e) * 2 - 1) * childSettings.insertionJitter);
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(node.direction, js::Cos(insAng)), vector3::Scale(rad, js::Sin(insAng))));
        const double lenWeight = Mix(js::Max(0.03, 1.05 - node.axisFraction * settings.lateralLengthTaper), 0.45 + js::Sin(node.axisFraction * js::PI) * 0.65, settings.acrotony);
        const double chLen = js::Min(length * childSettings.lengthRatio * lenWeight * Mix(childSettings.lateralLengthMin, childSettings.lateralLengthMax, hashFraction(budSlot, 0x656c6e)),
                                     js::Max(0.3, 1.2 * heightOf(node.position)));
        queueEarly(branch, nodeIndex, {order + 1, node.position, chD, chD, chLen, node.radius * 0.65, branch, nodeIndex, node.wind[0], static_cast<double>(Hash32(seed, nodeIndex, budSlot, 0x656172)), std::nullopt, std::nullopt});
      }
    }
  }
  return branch;
}

void Grower::skeleton() {
  pass("skeleton", 0);
  if (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) {
    const double stems = meristem == MeristemLayout::ApicalRosette ? 1 : js::Max(1, js::Round(config.stemCount));
    const double spreadRad = Deg2rad(config.basalSpread);
    for (int s = 0; s < stems; s++) {
      const double azimuth = (s / stems) * js::PI * 2 + random.nextSigned() * 0.22;
      const double stemOffset = stems > 1 ? config.crownRadius * js::Sqrt(random.range(0.15, 1.0)) : 0;
      const Vec3 radSub = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
      const Vec3 stemBase = vector3::AddS(vector3::Scale(radSub, stemOffset), upAxis, effectiveProstration > 0.1 ? trunkRadius * 1.15 : 0);
      const double tilt = Mix(stems > 1 ? spreadRad * random.range(0.45, 1.05) : spreadRad, js::PI * 0.48, effectiveProstration);
      const Vec3 stemDir = vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(tilt)), vector3::Scale(radSub, js::Sin(tilt))));
      const double len = effectiveHeight * (stems > 1 ? random.range(0.75, 1.15) : 1.0);
      queueAxis(nullptr, -1, {0, stemBase, stemDir, stemDir, len, trunkRadius, nullptr, -1, 0, static_cast<double>(Hash32(config.seed, 0x73746d, s)), std::nullopt, std::nullopt});
    }
    if (meristem == MeristemLayout::ApicalRosette) {
      auto gfwd = [](double fraction) { return js::Pow((1 - js::Exp(-GROWTH_CURVE_RATE * fraction)) / (1 - js::Exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
      const double suckerCount = Clamp(js::Round(js::OrElse(config.suckerCount, 0)), 0, 6);
      PRNG srng(js::OrElse(Hash32(config.seed, 0x73636b), 1));
      const double startAzimuth = srng.range(0, js::PI * 2);
      for (int k = 0; k < suckerCount; k++) {
        const double emergence = js::Max(0, config.suckerEmergence + k * js::Max(0, config.suckerInterval));
        if (emergence > 0.92) break;
        const double sizeFraction = gfwd(1 - emergence), radius = trunkRadius * js::Pow(sizeFraction, 0.75), azimuth = startAzimuth + k * 2.39996 + srng.nextSigned() * 0.3;
        const Vec3 radSub = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
        const double lean = Deg2rad(Clamp(config.suckerLeanDeg, 0, 45));
        const Vec3 stemDir = vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(lean)), vector3::Scale(radSub, js::Sin(lean))));
        const double seed = Hash32(config.seed, 0x73636b, k + 1);
        suckerOf[seed] = {emergence, sizeFraction};
        queueAxis(nullptr, -1, {0, vector3::Scale(radSub, trunkRadius * (1 + js::Max(0, config.suckerSpacing)) + radius), stemDir, stemDir, effectiveHeight * sizeFraction, radius, nullptr, -1, 0, seed, std::nullopt, std::nullopt});
      }
    }
    growQueued();
    for (Branch* branch : branches)
      if (!branch->parentBranch) {
        auto suckerEntry = suckerOf.find(branch->seed);
        if (suckerEntry != suckerOf.end()) branch->sucker = suckerEntry->second;
      }
    growEarly();
  }
}

} // namespace verdant
