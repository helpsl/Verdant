// PASS 3: the stem tube sweep with fluted normals, buttresses, nodal rings and dome caps;
// setCar.
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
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

void Grower::woodMesh() {
  pass("wood mesh", 0.66);
  const Vec3 barkCol = HexRgb(config.barkColor.view());
  const Vec3 deadBarkCol = HexRgb(config.deadBarkColor.view());
  const Vec3 greenStemCol = HexRgb(config.stemGreenColor.view());
  const Vec3 velamenCol = HexRgb(config.velamenColor.view());
  const bool isRibbed = config.crossSectionMode == CrossSectionMode::Ribbed;
  const bool isCladode = config.crossSectionMode == CrossSectionMode::CladodeFlat;
  std::vector<Branch*> allStems = branches;
  allStems.insert(allStems.end(), aerialRoots.begin(), aerialRoots.end());

  struct Ring {
    Vec3 position, direction, normal;
    double radius, axisFraction;
    Vec3 wind;
    double occlusion, capTilt;
    const Node* node;
  };
  for (Branch* brp : allStems) {
    Branch& branch = *brp;
    record(woodRecorder, &branch);
    if (skipCluster(branch)) continue;
    const bool hasButtress = !branch.isAerial && branch.order == 0 && config.buttressCount > 0 && config.buttressReach > 0.02;
    const double baseSides = branch.isAerial ? 6 : (isRibbed ? Clamp(js::Round(config.ribCount) * 4, 16, 48) : (branch.order == 0 ? 12 : (branch.order == 1 ? 8 : 6)));
    const int sides = static_cast<int>(hasButtress ? js::Max(baseSides, js::Round(config.buttressCount) * 6) : baseSides);
    const auto stride = static_cast<uint32_t>(sides + 1);
    const uint32_t baseV = wood.count;
    const size_t nCount = branch.nodes.size();
    const bool hasNodalMod = !branch.isAerial && (config.nodalRingBulge > 0.01 || config.internodeConstriction > 0.01);

    std::vector<Ring> rings;
    std::vector<double> sNode{0};
    for (size_t i = 1; i < nCount; i++) sNode.push_back(sNode[i - 1] + vector3::Len(vector3::Sub(branch.nodes[i]->position, branch.nodes[i - 1]->position)));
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
      const double parentAxisFraction = parentNode.axisFraction, pChl = config.stemChlorophyll * Clamp(0.35 + parentAxisFraction * 0.65 + parentBranch.order * 0.25, 0, 1);
      weld = Weld{parentNode.position, parentNode.direction, parentNode.normal, parentNode.radius, parentNode.occlusion, vector3::Lerp(barkCol, greenStemCol, pChl),
                  js::Max(1e-4, config.junctionBlend * 0.6 * branch.nodes[0]->radius)};
    }
    for (size_t i = 0; i < nCount; i++) {
      const Node& node = *branch.nodes[i];
      double rScale = 1.0;
      if ((isRibbed || isCladode) && !branch.isAerial && branch.order > 0 && i == 0) rScale = 1 - config.jointConstriction;
      if (isCladode && !branch.isAerial) rScale *= cladodeK(node.axisFraction / js::Max(1e-6, branch.nodes[nCount - 1]->axisFraction));
      if (branch.parentBranch && !branch.isAerial && config.branchCollar > 0) {
        const double collarProgress = Clamp(sNode[i] / js::Max(1e-4, 1.5 * branch.nodes[0]->radius), 0, 1);
        rScale *= 1 + config.branchCollar * (1 - collarProgress) * (1 - collarProgress);
      }
      if (hasNodalMod && i > 0 && i < nCount - 1) {
        const Node &prev = *branch.nodes[i - 1], &next = *branch.nodes[i + 1];
        const double pinchR = node.radius * js::Max(0.12, 1.0 - config.internodeConstriction);
        const double bulgeR = node.radius * (1.0 + config.nodalRingBulge);
        rings.push_back({vector3::Lerp(prev.position, node.position, 0.88), node.direction, node.normal, node.radius * rScale, Mix(prev.axisFraction, node.axisFraction, 0.88), node.wind, node.occlusion, 0, &prev});
        rings.push_back({node.position, node.direction, node.normal, (config.internodeConstriction > config.nodalRingBulge ? pinchR : bulgeR) * rScale, node.axisFraction, node.wind, node.occlusion, 0, &node});
        rings.push_back({vector3::Lerp(node.position, next.position, 0.12), node.direction, node.normal, node.radius * rScale, Mix(node.axisFraction, next.axisFraction, 0.12), node.wind, node.occlusion, 0, &node});
      } else {
        rings.push_back({node.position, node.direction, node.normal, node.radius * rScale, node.axisFraction, node.wind, node.occlusion, 0, &node});
      }
    }
    const Node& tip = *branch.nodes[nCount - 1];
    const double tipR = tip.radius * (isCladode && !branch.isAerial ? cladodeK(1) : 1);
    const double capLen = tipR * (isRibbed ? 0.95 : 0.65);
    for (int capStep = 1; capStep <= 3; capStep++) {
      const double phi = (capStep / 3.0) * (js::PI * 0.5);
      rings.push_back({vector3::AddS(tip.position, tip.direction, js::Sin(phi) * capLen), tip.direction, tip.normal, js::Max(1e-4, tipR * js::Cos(phi)), 1 + capStep * 0.02,
                       tip.wind, tip.occlusion, phi, &tip});
    }

    const double buttK = js::Round(config.buttressCount);
    for (const Ring& ring : rings) {
      const Vec3 bVec = vector3::Cross(ring.direction, ring.normal);
      const double chloro = branch.isAerial ? 0 : orderSettings(settingsOrder(branch)).stemChlorophyll * Clamp(0.35 + ring.axisFraction * 0.65 + branch.order * 0.25, 0, 1);
      const bool isDeadTip = !branch.isAerial && config.dieback > 0.02 && branch.order >= effectiveMaxOrder - 1 && ring.axisFraction > (1 - config.dieback * 0.85);
      const Vec3 stemBaseCol = branch.isEpiphyte ? velamenCol : (isDeadTip ? deadBarkCol : vector3::Lerp(barkCol, greenStemCol, chloro));
      const double ribFade = js::Cos(ring.capTilt);
      setCar(carOf(ring.node));
      const double buttFade = hasButtress ? js::Pow(js::Max(0, 1 - ring.axisFraction / 0.45), 1.8) * ribFade : 0;
      for (int j = 0; j <= sides; j++) {
        const double frac = static_cast<double>(j) / sides;
        const double theta = frac * js::PI * 2;
        const double cosTheta = js::Cos(theta), sinTheta = js::Sin(theta);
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
        if (buttFade > 0.002) {
          const double buttressCos = js::Cos(theta * buttK);
          if (buttressCos > 0) {
            const double buttressLobe = js::Pow(buttressCos, 5.0);
            const double addR = ring.radius * config.buttressReach * buttFade * buttressLobe;
            radiusX += addR;
            radiusY += addR;
            radiusSlope += -ring.radius * config.buttressReach * buttFade * 5.0 * js::Pow(buttressCos, 4.0) * buttK * js::Sin(theta * buttK);
          }
        }
        Vec3 vertexPos = vector3::Add(ring.position, vector3::Add(vector3::Scale(ring.normal, cosTheta * radiusX), vector3::Scale(bVec, sinTheta * radiusY)));
        if (!branch.isAerial && branch.order == 0 && ring.axisFraction < 0.1 && heightOf(vertexPos) < 0) vertexPos = liftTo(vertexPos, 0);
        Vec3 vertexNormal;
        if (ring.capTilt > 1.45) {
          vertexNormal = ring.direction;
        } else if (js::Abs(radiusSlope) > 1e-6) {
          const Vec3 dTh = vector3::Add(vector3::Scale(ring.normal, -sinTheta * radiusX + cosTheta * radiusSlope), vector3::Scale(bVec, cosTheta * radiusX + sinTheta * radiusSlope));
          const Vec3 radN = vector3::Norm(vector3::Cross(dTh, ring.direction));
          vertexNormal = vector3::Norm(vector3::Add(vector3::Scale(radN, js::Cos(ring.capTilt)), vector3::Scale(ring.direction, js::Sin(ring.capTilt))));
        } else {
          const Vec3 radN = vector3::Norm(vector3::Add(vector3::Scale(ring.normal, cosTheta / js::Max(1e-4, radiusX)), vector3::Scale(bVec, sinTheta / js::Max(1e-4, radiusY))));
          vertexNormal = vector3::Norm(vector3::Add(vector3::Scale(radN, js::Cos(ring.capTilt)), vector3::Scale(ring.direction, js::Sin(ring.capTilt))));
        }
        const double ribShade = isRibbed && !branch.isAerial ? (0.86 + 0.14 * js::Cos(theta * config.ribCount) * ribFade) : 1.0;
        Vec3 vCol = vector3::Scale(stemBaseCol, ribShade);
        double vAO = ring.occlusion;
        if (weld && ring.axisFraction < 0.5) {
          const Vec3 rel = vector3::Sub(vertexPos, weld->position), radial = vector3::Sub(rel, vector3::Scale(weld->direction, vector3::Dot(rel, weld->direction)));
          const double dPar = vector3::Len(radial);
          const double weldProgress = (dPar - weld->radius * (isRibbed ? 1 + config.ribDepth * 0.5 : 1)) / weld->width;
          const double weldWeight = weldProgress <= 0 ? 1 : (weldProgress >= 1 ? 0 : 1 - weldProgress * weldProgress * (3 - 2 * weldProgress));
          if (weldWeight > 0 && dPar > 1e-6) {
            const Vec3 parentNormal = vector3::Scale(radial, 1 / dPar);
            vertexNormal = vector3::Norm(vector3::Lerp(vertexNormal, parentNormal, weldWeight));
            const double pTh = js::Atan2(vector3::Dot(parentNormal, vector3::Cross(weld->direction, weld->normal)), vector3::Dot(parentNormal, weld->normal));
            const double pShade = isRibbed ? 0.86 + 0.14 * js::Cos(pTh * config.ribCount) : 1.0;
            vCol = vector3::Lerp(vCol, vector3::Scale(weld->color, pShade), weldWeight);
            vAO = Mix(vAO, weld->occlusion, weldWeight);
          }
        }
        wood.addVertex(vertexPos, vertexNormal, frac, ring.axisFraction * 4, vCol, ring.wind, branch.order, vAO);
      }
    }
    for (uint32_t i = 0; i + 1 < rings.size(); i++)
      for (uint32_t j = 0; j < static_cast<uint32_t>(sides); j++) {
        const uint32_t lowerVertex = baseV + i * stride + j, upperVertex = lowerVertex + stride;
        wood.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
      }
  }
  record(woodRecorder, nullptr);
  setCar(-1);
}

} // namespace verdant
