// PASS 3: the stem tube sweep with fluted normals, buttresses, nodal rings, dome caps and the
// root flare; setCar.
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace verdant {

int32_t Grower::carOf(const Node* node) {
  auto carEntry = carIds.find(node);
  if (carEntry != carIds.end()) return carEntry->second;
  cars.push_back({node, nullptr, false, {}});
  return carIds[node] = static_cast<int32_t>(cars.size() - 1);
}
int32_t Grower::carOf(const Branch* branch) {
  auto carEntry = carIds.find(branch);
  if (carEntry != carIds.end()) return carEntry->second;
  cars.push_back({nullptr, branch, false, {}});
  return carIds[branch] = static_cast<int32_t>(cars.size() - 1);
}
void Grower::setCar(int32_t car) {
  windCarNow = car;
  if (carNow == car) return;
  carNow = car;
  for (MeshBuffer* buffer : {&wood, leaves, reproduction}) {
    buffer->hasCarRuns = true;
    auto& carRuns = buffer->carRuns;
    if (!carRuns.empty() && carRuns.back().firstVertex == buffer->count)
      carRuns.back().car = car;
    else
      carRuns.push_back({buffer->count, car});
  }
}

namespace {
constexpr int FLARE_STEPS = 5;
constexpr double FLARE_HEIGHT_RADII = 0.7; // the flare's fall-off height, × the trunk's radius above it
constexpr double FLARE_LOBE_SHARPNESS = 6, FLARE_BETWEEN_ROOTS = 0.3;
constexpr double FLARE_LOBED_SIDES = 28;
} // namespace

void Grower::woodMesh() {
  pass("wood mesh", 0.66);
  const Vec3 barkColor = HexRgb(config.barkColor.view());
  const Vec3 deadBarkColor = HexRgb(config.deadBarkColor.view());
  const Vec3 greenStemColor = HexRgb(config.stemGreenColor.view());
  const Vec3 velamenColor = paleRootColor();
  // the bark of a stem of this radius: young bark below wood.youngBarkToRadiusM over the band
  // the hosts draw the tubes' with (Material.extras.bark.young), so a twig cluster's wood is
  // the colour of a tube as thin
  const Vec3 youngBarkColor = HexRgb(config.youngBarkColor.view());
  auto barkOfRadius = [&](double radius) {
    if (!(config.youngBarkToRadius > 0)) return barkColor;
    return vector3::Lerp(barkColor, youngBarkColor, 1 - SmoothStep(YOUNG_BARK_BAND_FROM, YOUNG_BARK_BAND_TO, radius / config.youngBarkToRadius));
  };
  const double diedDown = diedDownAt(config.season);
  const bool isRibbed = config.crossSectionMode == CrossSection::Ribbed;
  const bool isCladode = config.crossSectionMode == CrossSection::CladodeFlat;
  std::vector<Branch*> allStems = branches;
  allStems.insert(allStems.end(), aerialRoots.begin(), aerialRoots.end());

  struct Ring {
    Vec3 position, direction, normal;
    double radius, axisFraction;
    Vec3 wind;
    double occlusion, capTilt;
    const Node* node;
    double radiusSlope = 0; // d radius / d distance along the stem
    double pipeRadius = 0;  // in the root flare: the radius without it
  };
  for (Branch* stem : allStems) {
    Branch& branch = *stem;
    // (only the wood of the twig clusters the reference tree's templates are baked from: the
    // plant's wood is its tubes)
    if (!clusterRecord || !branch.inCluster || !std::binary_search(templateRoots.begin(), templateRoots.end(), branch.clusterRoot)) continue;
    record(woodRecorder, &branch);
    const bool hasButtress = !branch.isAerial && branch.order == 0 && config.buttressCount > 0 && config.buttressReach > 0.02;
    const double baseSides = branch.isAerial ? 6 : (isRibbed ? Clamp(js::Round(config.ribCount) * 4, 16, 48) : (branch.order == 0 ? 12 : (branch.order == 1 ? 8 : 6)));
    const auto bearingsFound = lateralRootBearings.find(&branch);
    const std::vector<Vec3>* rootBearings = bearingsFound == lateralRootBearings.end() ? nullptr : &bearingsFound->second;
    const bool hasFlareLobes = isSwellingTrunk(branch) && config.flare > 1.01 && rootBearings != nullptr;
    const int sides = static_cast<int>(hasButtress ? js::Max(baseSides, js::Round(config.buttressCount) * 6) : (hasFlareLobes ? js::Max(baseSides, FLARE_LOBED_SIDES) : baseSides));
    const auto stride = static_cast<uint32_t>(sides + 1);
    branch.woodSides = sides;
    const uint32_t baseVertex = wood.count;
    const size_t nodeCount = branch.nodes.size();
    // (as the tubes: a ring at each node between shoulders, a waist midway between two nodes)
    const bool hasNodalRing = !branch.isAerial && config.nodalRingBulge > 0.01, hasWaist = !branch.isAerial && config.internodeConstriction > 0.01;

    std::vector<Ring> rings;
    std::vector<double> nodeDistances{0};
    for (size_t i = 1; i < nodeCount; i++) nodeDistances.push_back(nodeDistances[i - 1] + vector3::Len(vector3::Sub(branch.nodes[i]->position, branch.nodes[i - 1]->position)));
    struct Weld {
      Vec3 position, direction, normal;
      double radius, occlusion;
      Vec3 color;
      double width;
    };
    std::optional<Weld> weld;
    if (branch.parentBranch && !branch.isAerial && config.junctionBlend > 0) {
      const Branch& parentBranch = *branch.parentBranch;
      const Node& parentNode = *parentBranch.nodes[branch.parentIndex];
      const double parentAxisFraction = parentNode.axisFraction, parentChlorophyll = orderSettings(settingsOrder(parentBranch)).stemChlorophyll * Clamp(0.35 + parentAxisFraction * 0.65 + parentBranch.order * 0.25, 0, 1);
      weld = Weld{parentNode.position, parentNode.direction, parentNode.normal, parentNode.radius, parentNode.occlusion, vector3::Lerp(barkOfRadius(parentNode.radius), greenStemColor, parentChlorophyll),
                  js::Max(1e-4, config.junctionBlend * 0.6 * branch.nodes[0]->radius)};
    }
    // the root flare: concave, mostly within a trunk's radius of the soil
    const bool hasSmoothFlare = isSwellingTrunk(branch) && config.flare > 1.01;
    const double flareHeight = hasSmoothFlare ? FLARE_HEIGHT_RADII * branch.nodes[0]->radius / rootFlare(0) : 1;
    auto flared = [&](double pipeRadius, double distance, double axisFraction) {
      return pipeRadius * (1 + (config.flare - 1) * js::Exp(-distance / flareHeight) * js::Max(0, 1 - axisFraction * TRUNK_FLARE_FADE));
    };
    // with lateral roots the flare swells out where each leaves the trunk, and little between
    auto flareLobe = [&](const Vec3& radial) {
      double lobe = 0;
      for (const Vec3& bearing : *rootBearings) lobe = js::Max(lobe, js::Pow(js::Max(0, vector3::Dot(radial, bearing)), FLARE_LOBE_SHARPNESS));
      return Mix(FLARE_BETWEEN_ROOTS, 1, lobe);
    };
    auto inFlare = [&](size_t i) { return hasSmoothFlare && branch.nodes[i]->axisFraction * TRUNK_FLARE_FADE < 1; };
    for (size_t i = 0; i < nodeCount; i++) {
      const Node& node = *branch.nodes[i];
      if (i > 0 && inFlare(i - 1)) {
        const Node& previous = *branch.nodes[i - 1];
        const double previousPipe = previous.radius / rootFlare(previous.axisFraction), pipe = node.radius / rootFlare(node.axisFraction);
        for (int step = 1; step < FLARE_STEPS; step++) {
          const double t = static_cast<double>(step) / FLARE_STEPS, axisFraction = Mix(previous.axisFraction, node.axisFraction, t);
          const double pipeRadius = Mix(previousPipe, pipe, t);
          rings.push_back({vector3::Lerp(previous.position, node.position, t), vector3::Norm(vector3::Lerp(previous.direction, node.direction, t)), previous.normal,
                           flared(pipeRadius, Mix(nodeDistances[i - 1], nodeDistances[i], t), axisFraction), axisFraction, previous.wind, previous.occlusion, 0, &previous, 0, pipeRadius});
        }
      }
      if (inFlare(i)) {
        const double pipeRadius = node.radius / rootFlare(node.axisFraction);
        rings.push_back({node.position, node.direction, node.normal, flared(pipeRadius, nodeDistances[i], node.axisFraction), node.axisFraction, node.wind, node.occlusion, 0, &node, 0, pipeRadius});
        continue;
      }
      double radiusScale = 1.0;
      if ((isRibbed || isCladode) && !branch.isAerial && branch.order > 0 && i == 0) radiusScale = 1 - config.jointConstriction;
      if (isCladode && !branch.isAerial) radiusScale *= cladodeScale(node.axisFraction / js::Max(1e-6, branch.nodes[nodeCount - 1]->axisFraction));
      if (branch.parentBranch && !branch.isAerial && config.branchCollar > 0) {
        const std::vector<Node*>& parentNodes = branch.parentBranch->nodes;
        const double parentRadius = branch.parentIndex >= 0 && static_cast<size_t>(branch.parentIndex) < parentNodes.size() ? parentNodes[static_cast<size_t>(branch.parentIndex)]->radius : 0;
        const double collarProgress = Clamp((nodeDistances[i] - parentRadius) / js::Max(1e-4, COLLAR_LENGTH_RADII * branch.nodes[0]->radius), 0, 1);
        radiusScale *= 1 + config.branchCollar * (1 - collarProgress) * (1 - collarProgress);
      }
      if (isCladode && config.cladodeProfile > 0 && !branch.isAerial && i > 0) {
        const Node& previous = *branch.nodes[i - 1];
        auto outlineRing = [&](double along) {
          const double axisFraction = Mix(previous.axisFraction, node.axisFraction, along);
          rings.push_back({vector3::Lerp(previous.position, node.position, along), vector3::Norm(vector3::Lerp(previous.direction, node.direction, along)), previous.normal,
                           Mix(previous.radius, node.radius, along) * cladodeScale(axisFraction / js::Max(1e-6, branch.nodes[nodeCount - 1]->axisFraction)), axisFraction, previous.wind, previous.occlusion, 0, &previous});
        };
        if (i + 1 < nodeCount)
          outlineRing(0.5);
        else
          for (const double along : PAD_END_POINTS) outlineRing(along);
      }
      if (hasWaist && i > 0) {
        const Node& previous = *branch.nodes[i - 1];
        rings.push_back({vector3::Lerp(previous.position, node.position, 0.5), vector3::Norm(vector3::Lerp(previous.direction, node.direction, 0.5)), previous.normal,
                         previous.radius * js::Max(0.12, 1.0 - config.internodeConstriction) * radiusScale, Mix(previous.axisFraction, node.axisFraction, 0.5), previous.wind, previous.occlusion, 0, &previous});
      }
      if (hasNodalRing && i > 0 && i < nodeCount - 1) {
        const Node &previous = *branch.nodes[i - 1], &next = *branch.nodes[i + 1];
        rings.push_back({vector3::Lerp(previous.position, node.position, 0.88), node.direction, node.normal, node.radius * radiusScale, Mix(previous.axisFraction, node.axisFraction, 0.88), node.wind, node.occlusion, 0, &previous});
        rings.push_back({node.position, node.direction, node.normal, node.radius * (1.0 + config.nodalRingBulge) * radiusScale, node.axisFraction, node.wind, node.occlusion, 0, &node});
        rings.push_back({vector3::Lerp(node.position, next.position, 0.12), node.direction, node.normal, node.radius * radiusScale, Mix(node.axisFraction, next.axisFraction, 0.12), node.wind, node.occlusion, 0, &node});
      } else {
        rings.push_back({node.position, node.direction, node.normal, node.radius * radiusScale, node.axisFraction, node.wind, node.occlusion, 0, &node});
      }
    }
    if (hasSmoothFlare)
      for (size_t r = 1; r + 1 < rings.size() && rings[r].axisFraction * TRUNK_FLARE_FADE < 1; r++)
        rings[r].radiusSlope = (rings[r + 1].radius - rings[r - 1].radius) / js::Max(1e-9, vector3::Len(vector3::Sub(rings[r + 1].position, rings[r - 1].position)));
    const Node& tip = *branch.nodes[nodeCount - 1];
    const double tipRadius = tip.radius * (isCladode && !branch.isAerial ? cladodeScale(1) : 1);
    const double capLength = tipRadius * (isRibbed ? 0.95 : TUBE_ROUND_CAP_RADII);
    for (int capStep = 1; capStep <= 3; capStep++) {
      const double phi = (capStep / 3.0) * (js::PI * 0.5);
      rings.push_back({vector3::AddScaled(tip.position, tip.direction, js::Sin(phi) * capLength), tip.direction, tip.normal, js::Max(1e-4, tipRadius * js::Cos(phi)), 1 + capStep * 0.02,
                       tip.wind, tip.occlusion, phi, &tip});
    }

    const double buttressCount = js::Round(config.buttressCount);
    const Params& settings = orderSettings(settingsOrder(branch));
    for (const Ring& ring : rings) {
      const Vec3 binormal = vector3::Cross(ring.direction, ring.normal);
      const double chlorophyll = branch.isAerial ? 0 : settings.stemChlorophyll * Clamp(0.35 + ring.axisFraction * 0.65 + branch.order * 0.25, 0, 1);
      const bool isDeadTip = branch.isAerial ? branch.bareRoot == Branch::BareRoot::Dry : diedBack(settings, branch, ring.axisFraction);
      Vec3 stemBaseColor = branch.isEpiphyte || branch.isStolon || branch.bareRoot == Branch::BareRoot::Pale ? velamenColor : (isDeadTip ? deadBarkColor : vector3::Lerp(barkOfRadius(ring.radius), greenStemColor, chlorophyll));
      if (!branch.isAerial && chlorophyll > 0 && diedDown > 0) stemBaseColor = vector3::Lerp(stemBaseColor, deadBarkColor, diedDown);
      if (!branch.isAerial && chlorophyll > 0 && drying.stem > 0) stemBaseColor = vector3::Lerp(stemBaseColor, deadBarkColor, driedStem(chlorophyll));
      if (!branch.isAerial && site.diebackShare > 0) {
        const MediumDamage damage = mediumDamage(branch, ring.axisFraction);
        stemBaseColor = vector3::Lerp(vector3::Lerp(stemBaseColor, barkColor, damage.rotted), deadBarkColor, damage.dead);
      }
      const double ribFade = js::Cos(ring.capTilt);
      setCar(carOf(ring.node));
      const double buttFade = hasButtress ? js::Pow(js::Max(0, 1 - ring.axisFraction / 0.45), 1.8) * ribFade : 0;
      for (int j = 0; j <= sides; j++) {
        const double fraction = static_cast<double>(j) / sides;
        const double theta = fraction * js::PI * 2;
        const double cosine = js::Cos(theta), sine = js::Sin(theta);
        double radiusX = ring.radius, radiusY = ring.radius, radiusSlope = 0;
        if (!branch.isAerial && isRibbed && config.ribDepth > 0.005) {
          const double wave = js::Cos(theta * config.ribCount);
          radiusX = radiusY = ring.radius * (1 + config.ribDepth * ribFade * wave);
          radiusSlope = -ring.radius * config.ribDepth * ribFade * config.ribCount * js::Sin(theta * config.ribCount);
        } else if (!branch.isAerial && isCladode) {
          const std::array<double, 2> padRadii = padAxes(ring.radius);
          radiusX = padRadii[0];
          radiusY = padRadii[1];
        }
        if (hasFlareLobes && ring.pipeRadius > 0)
          radiusX = radiusY = ring.pipeRadius + (ring.radius - ring.pipeRadius) * flareLobe(vector3::Add(vector3::Scale(ring.normal, cosine), vector3::Scale(binormal, sine)));
        if (buttFade > 0.002) {
          const double buttressCosine = js::Cos(theta * buttressCount);
          if (buttressCosine > 0) {
            const double buttressLobe = js::Pow(buttressCosine, 5.0);
            const double addedRadius = ring.radius * config.buttressReach * buttFade * buttressLobe;
            radiusX += addedRadius;
            radiusY += addedRadius;
            radiusSlope += -ring.radius * config.buttressReach * buttFade * 5.0 * js::Pow(buttressCosine, 4.0) * buttressCount * js::Sin(theta * buttressCount);
          }
        }
        Vec3 vertexPosition = vector3::Add(ring.position, vector3::Add(vector3::Scale(ring.normal, cosine * radiusX), vector3::Scale(binormal, sine * radiusY)));
        if (!branch.isAerial && branch.order == 0 && ring.axisFraction < 0.1 && heightOf(vertexPosition) < 0) vertexPosition = liftTo(vertexPosition, 0);
        Vec3 vertexNormal;
        if (ring.capTilt > 1.45) {
          vertexNormal = ring.direction;
        } else if (js::Abs(radiusSlope) > 1e-6) {
          const Vec3 aroundTangent = vector3::Add(vector3::Scale(ring.normal, -sine * radiusX + cosine * radiusSlope), vector3::Scale(binormal, cosine * radiusX + sine * radiusSlope));
          const Vec3 radialNormal = vector3::Norm(vector3::Cross(aroundTangent, ring.direction));
          vertexNormal = vector3::Norm(vector3::Add(vector3::Scale(radialNormal, js::Cos(ring.capTilt)), vector3::Scale(ring.direction, js::Sin(ring.capTilt))));
        } else {
          const Vec3 radialNormal = vector3::Norm(vector3::AddScaled(vector3::Norm(vector3::Add(vector3::Scale(ring.normal, cosine / js::Max(1e-4, radiusX)), vector3::Scale(binormal, sine / js::Max(1e-4, radiusY)))), ring.direction, -ring.radiusSlope));
          vertexNormal = vector3::Norm(vector3::Add(vector3::Scale(radialNormal, js::Cos(ring.capTilt)), vector3::Scale(ring.direction, js::Sin(ring.capTilt))));
        }
        const double ribShade = isRibbed && !branch.isAerial ? (0.86 + 0.14 * js::Cos(theta * config.ribCount) * ribFade) : 1.0;
        Vec3 vertexColor = vector3::Scale(stemBaseColor, ribShade);
        double vertexOcclusion = ring.occlusion;
        if (weld && ring.axisFraction < 0.5) {
          const Vec3 weldOffset = vector3::Sub(vertexPosition, weld->position), radial = vector3::Sub(weldOffset, vector3::Scale(weld->direction, vector3::Dot(weldOffset, weld->direction)));
          const double parentDistance = vector3::Len(radial);
          const double weldProgress = (parentDistance - weld->radius * (isRibbed ? 1 + config.ribDepth * 0.5 : 1)) / weld->width;
          const double weldWeight = weldProgress <= 0 ? 1 : (weldProgress >= 1 ? 0 : 1 - weldProgress * weldProgress * (3 - 2 * weldProgress));
          if (weldWeight > 0 && parentDistance > 1e-6) {
            const Vec3 parentNormal = vector3::Scale(radial, 1 / parentDistance);
            vertexNormal = vector3::Norm(vector3::Lerp(vertexNormal, parentNormal, weldWeight));
            const double parentTheta = js::Atan2(vector3::Dot(parentNormal, vector3::Cross(weld->direction, weld->normal)), vector3::Dot(parentNormal, weld->normal));
            const double parentShade = isRibbed ? 0.86 + 0.14 * js::Cos(parentTheta * config.ribCount) : 1.0;
            vertexColor = vector3::Lerp(vertexColor, vector3::Scale(weld->color, parentShade), weldWeight);
            vertexOcclusion = Mix(vertexOcclusion, weld->occlusion, weldWeight);
          }
        }
        wood.addVertex(vertexPosition, vertexNormal, fraction, ring.axisFraction * 4, vertexColor, ring.wind, branch.order, vertexOcclusion);
      }
    }
    for (uint32_t i = 0; i + 1 < rings.size(); i++)
      for (uint32_t j = 0; j < static_cast<uint32_t>(sides); j++) {
        const uint32_t lowerVertex = baseVertex + i * stride + j, upperVertex = lowerVertex + stride;
        wood.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
      }
  }
  record(woodRecorder, nullptr);
  setCar(-1);
}

} // namespace verdant
