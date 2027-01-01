// PASS 4's helpers: playback's intervals, the leaf settings, meshed leaves, leaf templates
// and instances. The pass itself is in GrowerFoliagePass.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LeafTone.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"

namespace verdant {

namespace {
constexpr double LEAF_FALL_SPAN = 0.12, LEAF_OUT_STAGGER = 0.03, LEAF_OUT_SPAN = 0.07;
inline double JsMod(double a, double b) { return std::fmod(a, b); }
} // namespace

// playback's intervals
Grower::Span Grower::dateLineOf(const Node& node) const {
  if (IsUndef(node.shownFormedAt) || IsUndef(node.playbackFormedAt) || !std::isfinite(node.playbackFormedAt)) return {!IsUndef(node.playbackFormedAt) ? node.playbackFormedAt : node.formedAt, 0};
  return {node.shownFormedAt, (node.playbackFormedAt - node.shownFormedAt) / yearsToMaturity};
}
Grower::Span Grower::axisInterval(const Branch& branch) const {
  const Node& firstNode = *(branch.hasNodesAll ? branch.nodesAll : branch.nodes)[0];
  return intersectIntervals(formedInterval(firstNode), {-js::POSITIVE_INFINITY, !IsUndef(branch.deathX) ? branch.deathX : js::POSITIVE_INFINITY});
}
Grower::Span Grower::bareCut(const Branch& branch, Span interval) {
  if (!(interval[0] < interval[1])) return interval;
  if (!branch.hasBareGrid) return intersectIntervals(interval, {-js::POSITIVE_INFINITY, branch.bareFrom});
  const std::vector<double>& bareGrid = branch.bareGrid;
  const double cellCount = static_cast<double>(bareGrid.size()) - 1, cellWidth = branch.bareGridAge / cellCount;
  auto bareAt = [&](double atAge) {
    const double gridPosition = Clamp(atAge / cellWidth, 0, cellCount), cell = js::Min(cellCount - 1, js::Floor(gridPosition));
    return Mix(bareGrid[static_cast<size_t>(cell)], bareGrid[static_cast<size_t>(cell) + 1], gridPosition - cell);
  };
  const double start = js::Max(0, interval[0]);
  if (bareAt(start) <= start) return NONE;
  for (double cell = js::Floor(start / cellWidth); cell < cellCount; cell++) {
    const double cellStart = js::Max(start, cell * cellWidth), cellEnd = (cell + 1) * cellWidth, gapStart = bareAt(cellStart) - cellStart, gapEnd = bareGrid[static_cast<size_t>(cell) + 1] - cellEnd;
    if (gapEnd <= 0) return {interval[0], js::Min(interval[1], cellStart + gapStart / js::Max(1e-12, gapStart - gapEnd) * (cellEnd - cellStart))};
  }
  return interval;
}
Grower::Span Grower::leafingInterval(const Branch& branch, const Node& node, bool spur) const {
  const Span dateLine = dateLineOf(node);
  const Span aliveInterval = intersectIntervals(formedInterval(node), axisInterval(branch));
  Span foliageInterval = below(-(foliageYearsOf(branch) + dateLine[0]), 1 - dateLine[1]);
  if (branch.early && !IsUndef(branch.renewFrom0)) {
    const double renewTime = branch.renewFrom0, shownRenewTime = branch.hasShownTime ? branch.shownTime(renewTime) : renewTime;
    foliageInterval = joinIntervals(foliageInterval, below(shownRenewTime - dateLine[0], (renewTime - shownRenewTime) / yearsToMaturity - dateLine[1]));
  }
  if (spur) foliageInterval = IsUndef(node.spurOff) ? Span{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY} : joinIntervals(foliageInterval, {-js::POSITIVE_INFINITY, node.spurOff});
  return bareCut(branch, intersectIntervals(aliveInterval, foliageInterval));
}
namespace {
const std::vector<Branch*>* KidsOf(const Branch& branch, int i) {
  const int crownIndex = !branch.crownIndices.empty() && i < static_cast<int>(branch.crownIndices.size()) ? branch.crownIndices[static_cast<size_t>(i)] : -1;
  if (crownIndex < 0) return nullptr;
  auto found = branch.kidsAt.find(crownIndex);
  return found == branch.kidsAt.end() || found->second.empty() ? nullptr : &found->second;
}
} // namespace
Grower::Span Grower::juvenileInterval(const Branch& branch, int i, const Node& node, double juvenileShare) const {
  const std::vector<Branch*>* kids = KidsOf(branch, i);
  if (!kids) return NONE;
  const Span dateLine = dateLineOf(node);
  Span interval = intersectIntervals(formedInterval(node), axisInterval(branch));
  interval = intersectIntervals(interval, below(-(dateLine[0] + juvenileShare * juvenileYears), 1 - dateLine[1]));
  for (const Branch* k : *kids) {
    const Span kidDateLine = dateLineOf(*(k->hasNodesAll ? k->nodesAll : k->nodes)[0]);
    interval = intersectIntervals(interval, below(-((1 - juvenileShare) * dateLine[0] + juvenileShare * kidDateLine[0]), 1 - (1 - juvenileShare) * dateLine[1] - juvenileShare * kidDateLine[1]));
  }
  return bareCut(branch, interval);
}
Grower::Span Grower::tipInterval(const Branch& branch, const Node& previousNode, const Node& nextNode, double fraction) const {
  const Span previousDateLine = dateLineOf(previousNode), nextDateLine = dateLineOf(nextNode);
  const double formedTime = formedInterval(nextNode)[0];
  const double k = 1 - previousDateLine[1] - fraction * (nextDateLine[1] - previousDateLine[1]), reachedAt = k > 1e-12 ? (previousDateLine[0] + fraction * (nextDateLine[0] - previousDateLine[0])) / k : js::POSITIVE_INFINITY;
  return intersectIntervals({js::Max(reachedAt, formedInterval(previousNode)[0]), formedTime}, axisInterval(branch));
}
Grower::Span Grower::beforeKids(const Branch& branch, int i, Span interval) const {
  const std::vector<Branch*>* kids = KidsOf(branch, i);
  if (!kids) return NONE;
  for (const Branch* k : *kids) {
    const Span kidDateLine = dateLineOf(*(k->hasNodesAll ? k->nodesAll : k->nodes)[0]);
    interval = intersectIntervals(interval, below(-kidDateLine[0], 1 - kidDateLine[1]));
  }
  return interval;
}
std::optional<Grower::Span> Grower::playbackLife(const Span& interval, bool now) const {
  if (now) return Span{Clamp(interval[0], 0, ageYears), js::POSITIVE_INFINITY};
  const Span life = {js::Max(0, interval[0]), js::Min(interval[1], ageYears)};
  if (life[1] > life[0]) return life;
  return std::nullopt;
}

double Grower::instanceLight(const Vec3& point) {
  if (shownNow || !instanceSpan || !hasFoliageAt || !(ageYears > 0)) return lightAt(point);
  const Span& span = *instanceSpan; // NOLINT(bugprone-unchecked-optional-access): checked just above
  const int k = static_cast<int>(Clamp(js::Round((span[0] + js::Min(span[1], ageYears)) / 2 / ageYears * 8), 1, 8));
  if (k == 8) return lightAt(point);
  auto& field = playbackFields[k];
  if (!field) field = foliageAt(ageYears * k / 8);
  return lightIn(*field, point);
}

// the leaf settings
std::optional<Timeline> Grower::leafLife(double draw) const {
  // weightless, a shed leaf stays in place till the next takes it, so one is there all year
  if (isWeightless || !(draw < leafSettings->abscission)) return std::nullopt;
  const double fraction = draw / leafSettings->abscission, out = config.leafOutTime + LEAF_OUT_STAGGER * fraction;
  const double fallTime = config.leafFallTime + LEAF_FALL_SPAN * fraction;
  return Timeline{out, out + LEAF_OUT_SPAN, fallTime, fallTime};
}
void Grower::useLeafSettings(const Params* settings, bool force) {
  if (leafSettings == settings && !force) return;
  leafSettings = settings;
  springColor = HexRgb(leafSettings->leafSpringColor.view());
  summerColor = HexRgb(leafSettings->leafSummerColor.view());
  autumnColor = HexRgb(leafSettings->leafAutumnColor.view());
  variegationColor = HexRgb(leafSettings->variegationColor.view());
  baseLeafColor = Color::sized(9);
  const Vec3 fallColor = vector3::Lerp(summerColor.first(), autumnColor.first(), leafSettings->abscission);
  for (int k = 0; k < 3; k++) {
    baseLeafColor[k] = springColor[k];
    baseLeafColor[3 + k] = summerColor[k];
    baseLeafColor[6 + k] = fallColor[k];
  }
  abaxialColor = HexRgb(leafSettings->abaxialColor.view());
  peakPow = js::Log(0.5) / js::Log(Clamp(leafSettings->laminaPeak, 0.15, 0.85));
  vFoldAngle = DegreesToRadians(leafSettings->bladeVFold);
  vernationCoil = (1 - age) * (leafSettings->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4);
}
LeafContext& Grower::bladeX() {
  LeafContext& leafContext = bladeContext;
  leafContext.leafSettings = leafSettings;
  leafContext.leafFloor = LEAF_FLOOR;
  leafContext.abaxialColor = abaxialColor;
  leafContext.alongSubstrate = alongFunction;
  leafContext.baseLeafColor = baseLeafColor;
  leafContext.bladeLod = bladeLod;
  leafContext.outlineTolerance = outlineTolerance;
  leafContext.outlineDeviation = outlineDeviation;
  leafContext.gravityDirection = gravityDirection;
  leafContext.heightOf = heightFunction;
  leafContext.leafRandom = &leafSource;
  leafContext.leaves = leaves;
  leafContext.featureDroppedMax = leaves == &leavesOwn ? &bladeFeatureDropped : nullptr;
  leafContext.liftTo = liftFunction;
  leafContext.lightAt = lightFunction;
  leafContext.leafAgeNow = leafAgeNow;
  leafContext.furl = leafFurl;
  leafContext.wilt = leafWilt;
  leafContext.peakPow = peakPow;
  leafContext.gravityScale = gravityScale;
  leafContext.upAxis = upAxis;
  leafContext.vFoldAngle = vFoldAngle;
  leafContext.variegationColor = variegationColor;
  leafContext.vernationCoil = vernationCoil;
  leafContext.waterY = waterY;
  leafContext.counted = countFunction;
  return leafContext;
}

// meshed leaves
void Grower::emitHeadLeaf(const Vec3& base, const Vec3& axis, const Vec3& radial, double headFraction, double headRadius, double elongation, double fullWrapAngle, double peel,
                          const Color& leafColor, const Vec3& wind, double occlusion) const {
  MeshBuffer& mesh = *leaves;
  const double scale = Mix(0.42, 1.0, headFraction), scaledRadius = headRadius * scale, scaledHeight = headRadius * elongation * scale;
  const Vec3 center = vector3::AddScaled(base, axis, scaledHeight), side = vector3::Norm(vector3::Cross(axis, radial));
  const double startPolarAngle = 0.22, endPolarAngle = js::PI * Mix(1.25, 0.9, headFraction), maxHalfWrap = js::Min(fullWrapAngle, js::PI * 0.98) * 0.5;
  const int rows = 24, columns = 20, stride = columns + 1;
  const uint32_t baseVertex = mesh.count;
  const Color ribColor = color3::Lerp(leafColor, LinRgb(0.94, 0.95, 0.82), 0.4);
  const Color rimColor = color3::Scale(color3::Lerp(leafColor, LinRgb(0.30, 0.52, 0.40), 0.45), 0.92);
  for (int i = 0; i <= rows; i++) {
    const double u = static_cast<double>(i) / rows, polarAngle = Mix(startPolarAngle, endPolarAngle, u);
    const Vec3 meridianDirection = vector3::Add(vector3::Scale(axis, -js::Cos(polarAngle)), vector3::Scale(radial, js::Sin(polarAngle)));
    const double halfWrapAngle = i < rows ? maxHalfWrap * js::Pow(js::Sin(js::PI * Mix(0.12, 0.88, u)), 0.35) : 0;
    const double lift = peel * headFraction * headFraction * u * u * u * headRadius * 0.7;
    for (int j = 0; j <= columns; j++) {
      const double v = (static_cast<double>(j) / columns) * 2 - 1, wrapAngle = v * halfWrapAngle;
      const Vec3 surfaceDirection = vector3::Add(vector3::Scale(meridianDirection, js::Cos(wrapAngle)), vector3::Scale(side, js::Sin(wrapAngle)));
      const double upComponent = vector3::Dot(surfaceDirection, axis);
      const Vec3 horizontal = vector3::Sub(surfaceDirection, vector3::Scale(axis, upComponent));
      const Vec3 surfaceNormal = vector3::Norm(vector3::Add(vector3::Scale(horizontal, 1 / scaledRadius), vector3::Scale(axis, upComponent / scaledHeight)));
      const double rib = js::Exp(-(v * 6) * (v * 6));
      const double veinPhase = JsMod(u * 5.5 - js::Abs(v) * 1.6, 1);
      const double vein = js::Abs(v) > 0.08 ? js::Exp(-js::Pow(js::Min(veinPhase, 1 - veinPhase) * 9, 2)) * (1 - 0.6 * js::Abs(v)) : 0;
      const double edge = js::Pow(js::Abs(v), 6) * (0.5 + 0.5 * js::Sin(u * 23 + headFraction * 7)) * headRadius * 0.06 * scale;
      const Vec3 point = vector3::AddScaled(vector3::Add(vector3::AddScaled(center, horizontal, scaledRadius), vector3::Scale(axis, upComponent * scaledHeight)), surfaceNormal,
                                            lift * (1 - 0.5 * v * v) + (rib * 0.012 + vein * 0.006) * scaledRadius + edge);
      const Color color = color3::Lerp(color3::Lerp(color3::Lerp(leafColor, rimColor, js::Pow(js::Abs(v), 3)), ribColor, rib), color3::Lerp(leafColor, ribColor, 0.55), vein);
      mesh.addVertex(point, surfaceNormal, static_cast<double>(j) / columns, u, color, {wind[0], Clamp(wind[1] + u * 0.15, 0, 1), wind[2]}, 1, occlusion);
    }
  }
  for (int i = 0; i < rows; i++)
    for (int j = 0; j < columns; j++) {
      const uint32_t lowerVertex = baseVertex + static_cast<uint32_t>(i * stride + j), upperVertex = lowerVertex + stride;
      mesh.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
    }
}

void Grower::emitFoliarOrgan(const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind,
                             double order, std::optional<double> archOverride, double colorTint) {
  MeshBuffer* leafMesh = leaves;
  const std::optional<Timeline> keep = leafMesh->newTimeline;
  const std::optional<Vec3> keepOrigin = leafMesh->newOrigin;
  leafMesh->newTimeline = leafLife(leafSource.next());
  leafMesh->newOrigin = leafMesh->newTimeline ? std::optional<Vec3>(basePoint) : std::nullopt;
  emitFoliarOrganBody(basePoint, outDirection, sideHint, size, wind, order, archOverride, colorTint);
  leafMesh->newTimeline = keep;
  leafMesh->newOrigin = keepOrigin;
}
void Grower::emitFoliarOrganBody(const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind,
                                 double order, std::optional<double> archOverride, double colorTint) {
  const double arch = archOverride ? *archOverride : leafSettings->bladeArch;
  if (leafSettings->leafComplexity == LeafComplexity::SpineCluster) {
    MeshBuffer& mesh = *leaves;
    const double occlusion = Clamp(lightAt(basePoint), 0.22, 1.0);
    const Vec3 spineColor = HexRgb(leafSettings->spineColor.view()), centralColor = HexRgb(leafSettings->centralSpineColor.view());
    const double jit = Clamp(leafSettings->spineLengthJitter, 0, 1);
    auto emitSpine = [&](double azimuth, double tilt, double length, double halfWidth, const Vec3& color) {
      const Vec3 radial = vector3::RotAxis(sideHint, outDirection, azimuth);
      const Vec3 spineDirection = vector3::Norm(vector3::Add(vector3::Scale(outDirection, js::Cos(tilt)), vector3::Scale(radial, js::Sin(tilt))));
      const Vec3 spineSide = vector3::Norm(vector3::Cross(spineDirection, radial));
      const Vec3 spineNormal = vector3::Norm(vector3::Cross(spineSide, spineDirection));
      const uint32_t baseVertex = mesh.count;
      mesh.addVertex(vector3::AddScaled(basePoint, spineSide, -halfWidth), spineNormal, 0, 0, color, wind, order, occlusion);
      mesh.addVertex(vector3::AddScaled(basePoint, spineSide, halfWidth), spineNormal, 1, 0, color, wind, order, occlusion);
      mesh.addVertex(vector3::AddScaled(basePoint, spineDirection, length), spineNormal, 0.5, 1, vector3::Scale(color, 0.85), wind, order, occlusion);
      mesh.tri(baseVertex, baseVertex + 1, baseVertex + 2);
    };
    if (leafSettings->areoleSize > 0) {
      const double areoleRadius = size * leafSettings->areoleSize;
      const uint32_t baseVertex = mesh.count;
      const Vec3 padColor = HexRgb(leafSettings->areoleColor.view());
      const Vec3 padCenter = vector3::AddScaled(basePoint, outDirection, areoleRadius * 0.15);
      mesh.addVertex(padCenter, outDirection, 0.5, 0.5, padColor, wind, order, occlusion);
      for (int k = 0; k < 6; k++) {
        const Vec3 rimDirection = vector3::RotAxis(sideHint, outDirection, (k / 6.0) * js::PI * 2);
        mesh.addVertex(vector3::AddScaled(basePoint, rimDirection, areoleRadius), outDirection, 0.5, 0.5, padColor, wind, order, occlusion);
      }
      for (int k = 0; k < 6; k++) mesh.tri(baseVertex, baseVertex + 1 + k, baseVertex + 1 + ((k + 1) % 6));
    }
    const double spineCount = js::Max(0, js::Round(leafSettings->spineCount)), spread = DegreesToRadians(leafSettings->spineSpreadDeg);
    const double halfWidth = size * leafSettings->spineWidth * 0.5, startAzimuth = leafSource.range(0, js::PI * 2);
    for (double k = 0; k < spineCount; k++) {
      const double azimuth = startAzimuth + ((k + 0.5 * leafSource.nextSigned()) / js::Max(1, spineCount)) * js::PI * 2;
      const double tilt = spread * (1 + 0.15 * leafSource.nextSigned());
      const double length = size * (1 - jit * leafSource.next());
      const Vec3 color = vector3::Scale(spineColor, 1 + 0.12 * leafSource.nextSigned());
      emitSpine(azimuth, tilt, length, halfWidth, color);
    }
    const double centralCount = js::Max(0, js::Round(leafSettings->centralSpineCount));
    for (double k = 0; k < centralCount; k++) {
      const double azimuth = startAzimuth + (k / js::Max(1, centralCount)) * js::PI * 2 + leafSource.nextSigned() * 0.4;
      const double tilt = centralCount == 1 ? DegreesToRadians(8) * leafSource.next() : DegreesToRadians(leafSettings->centralSpineSpreadDeg) * (1 + 0.2 * leafSource.nextSigned());
      const double length = size * leafSettings->centralSpineLength * (1 - jit * 0.5 * leafSource.next());
      emitSpine(azimuth, tilt, length, halfWidth * 1.6, centralColor);
    }
    leafCount++;
    return;
  }
  if (leafSettings->leafComplexity == LeafComplexity::Pinnate) {
    LeafContext& frondContext = bladeX();
    frondContext.interjectedLeafletRatio = meristem == MeristemLayout::BranchingAxes ? Clamp(leafSettings->interjectedLeafletRatio, 0, 0.6) : 0;
    FrondMesh(frondContext, basePoint, outDirection, sideHint, size, wind, order, arch, colorTint);
    frondContext.interjectedLeafletRatio = 0;
    return;
  }
  if (leafSettings->leafComplexity == LeafComplexity::Palmate) {
    PalmateLeafMesh(bladeX(), basePoint, outDirection, sideHint, size, wind, order, arch, colorTint);
    return;
  }
  BladeMesh(bladeX(), basePoint, outDirection, sideHint, size, size * leafSettings->laminaAspect * 0.5, arch, leafSettings->laminaCamber, leafSettings->marginRuffle,
            leafSettings->petioleRatio, wind, order, colorTint);
}

// leaf instancing
namespace {
double MeshArea(const MeshBuffer& mesh) {
  double area = 0;
  for (size_t i = 0; i < mesh.indices.size(); i += 3) {
    auto vertexAt = [&](uint32_t vertex) { return Vec3{mesh.positions[vertex * 3], mesh.positions[vertex * 3 + 1], mesh.positions[vertex * 3 + 2]}; };
    const Vec3 first = vertexAt(mesh.indices[i]), second = vertexAt(mesh.indices[i + 1]), third = vertexAt(mesh.indices[i + 2]);
    area += 0.5 * vector3::Len(vector3::Cross(vector3::Sub(second, first), vector3::Sub(third, first)));
  }
  return area;
}

// A compound leaf's last level: the whole leaf as one kite along its length (+Z), its
// corners at the mean height and colour of the coarse level's vertices near them, as wide
// as keeps the full leaf's area.
MeshBuffer OneBladeLevel(const MeshBuffer& full, const MeshBuffer& coarse) {
  MeshBuffer kite;
  if (coarse.count < 3) return kite;
  double startZ = js::POSITIVE_INFINITY, endZ = -js::POSITIVE_INFINITY;
  for (uint32_t vertex = 0; vertex < coarse.count; vertex++) {
    startZ = js::Min(startZ, coarse.positions[vertex * 3 + 2]);
    endZ = js::Max(endZ, coarse.positions[vertex * 3 + 2]);
  }
  const double length = endZ - startZ;
  if (!(length > 1e-9)) return kite;
  // the leaf in thirds along its length: each third's mean vertex
  struct Mean {
    Vec3 position{}, normal{}, wind{};
    Color color = Color::sized(Color::MAX_KEYS * 3); // every colour key's sum
    double order = 0, occlusion = 0, count = 0;
  };
  const int keyCount = coarse.hasColorKeys ? static_cast<int>(std::min(coarse.colorKeys.size(), size_t{Color::MAX_KEYS - 1})) : 0;
  std::array<Mean, 3> thirds{};
  for (uint32_t vertex = 0; vertex < coarse.count; vertex++) {
    Mean& mean = thirds[static_cast<size_t>(Clamp(js::Floor((coarse.positions[vertex * 3 + 2] - startZ) / length * 3), 0, 2))];
    for (int axis = 0; axis < 3; axis++) {
      mean.position[axis] += coarse.positions[vertex * 3 + axis];
      mean.normal[axis] += coarse.normals[vertex * 3 + axis];
      mean.color[axis] += coarse.colors[vertex * 3 + axis];
      for (int key = 0; key < keyCount; key++) mean.color[3 * (key + 1) + axis] += coarse.colorKeys[static_cast<size_t>(key)][vertex * 3 + axis];
      mean.wind[axis] += coarse.wind[vertex * 3 + axis];
    }
    mean.order += coarse.order[vertex];
    mean.occlusion += coarse.occlusion[vertex];
    mean.count++;
  }
  for (size_t third = 0; third < 3; third++) {
    if (!(thirds[third].count > 0)) thirds[third] = thirds[third == 0 ? 1 : third - 1];
    if (!(thirds[third].count > 0)) return kite;
  }
  const double halfWidth = MeshArea(full) / length;
  auto corner = [&](const Mean& mean, double x, double z, double u, double v) {
    const double share = 1 / mean.count;
    Color color = Color::sized(3 * (keyCount + 1));
    for (int k = 0; k < 3 * (keyCount + 1); k++) color[k] = mean.color[k] * share;
    kite.addVertex({x, mean.position[1] * share, z}, vector3::Norm(mean.normal), u, v, color, vector3::Scale(mean.wind, share), mean.order * share, mean.occlusion * share);
  };
  corner(thirds[0], 0, startZ, 0.5, 0);
  corner(thirds[1], -halfWidth, startZ + length * 0.5, 0, 0.5);
  corner(thirds[1], halfWidth, startZ + length * 0.5, 1, 0.5);
  corner(thirds[2], 0, endZ, 0.5, 1);
  kite.tri(0, 2, 1);
  kite.tri(1, 2, 3);
  return kite;
}
double VariantDraw(int variant, uint32_t salt, int i) {
  return Hash32(0x5eed5eed, salt, variant, i) / 4294967296.0 * 2 - 1;
}
// a leaf template's variant: its outline's lobes, teeth and tip moved by leaf.outlineJitter01,
// hanging straight (its instances curl by the sag)
std::unique_ptr<Params> VariantLeafSettings(const Params& settings, int variant, double outlineJitter) {
  auto draw = [variant](int i) { return VariantDraw(variant, 0x1eaf, i); };
  auto heldVariant = std::make_unique<Params>(settings);
  Params& variantSettings = *heldVariant;
  variantSettings.laminaSag = 0;
  variantSettings.normalBias = 0;
  variantSettings.marginLobeDepth = Clamp(js::OrElse(settings.marginLobeDepth, 0) * (1 + outlineJitter * 0.6 * draw(1)), 0, 0.95);
  variantSettings.marginSerration = js::Max(0, js::OrElse(settings.marginSerration, 0) * (1 + outlineJitter * 0.6 * draw(2)));
  variantSettings.laminaApexShape = Clamp(js::OrElse(settings.laminaApexShape, 0) + outlineJitter * 0.5 * draw(3), 0, 1);
  return heldVariant;
}
} // namespace

uint64_t LeafSetKey(const Grower::LeafSet& leafSet) {
  // (FNV-1a over its finest level's shape and colour, and its needles' width)
  uint64_t hash = 0xcbf29ce484222325ull;
  auto add = [&](const void* data, size_t byteCount) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < byteCount; i++) hash = (hash ^ bytes[i]) * 0x100000001b3ull;
  };
  add(&leafSet.needleWidth, sizeof(double));
  add(&leafSet.isWood, sizeof(bool));
  if (leafSet.lods.empty()) return hash;
  const MeshBuffer& finest = leafSet.lods[0];
  add(finest.positions.data(), finest.positions.size() * sizeof(float));
  add(finest.colors.data(), finest.colors.size() * sizeof(float));
  add(finest.indices.data(), finest.indices.size() * sizeof(uint32_t));
  return hash;
}

MeshBuffer Grower::leafTemplateLevel(int lod) {
  // (the leaf made far from the plant, so nothing of it meets the ground)
  const Vec3 templateOrigin = vector3::Scale(upAxis, 1000);
  bladeLod = lod;
  MeshBuffer lodMesh;
  leaves = &lodMesh;
  emitFoliarOrgan(templateOrigin, {0, 0, 1}, {1, 0, 0}, 1, {0, 0, 0}, 0);
  for (size_t i = 0; i < lodMesh.positions.size(); i += 3) {
    lodMesh.positions[i] = static_cast<float>(lodMesh.positions[i] - templateOrigin[0]);
    lodMesh.positions[i + 1] = static_cast<float>(lodMesh.positions[i + 1] - templateOrigin[1]);
    lodMesh.positions[i + 2] = static_cast<float>(lodMesh.positions[i + 2] - templateOrigin[2]);
  }
  for (float& value : lodMesh.occlusion) value = 1;
  return lodMesh;
}

std::vector<int> Grower::leafTemplates(const Params* settings, std::optional<double> coil) {
  auto& templatesByCoil = leafTemplateCache[settings];
  auto found = templatesByCoil.find(coil);
  if (found != templatesByCoil.end()) return found->second;
  std::vector<int> ids;
  MeshBuffer* keepBuffer = leaves;
  const DrawSource keepLeafSource = leafSource;
  const double keepCount = leafCount;
  const Params* keepLeafSettings = leafSettings;
  const auto heldBase = std::make_unique<Params>(*settings); // (on the heap: a Params is too large for WebAssembly's stack)
  Params& baseSettings = *heldBase;
  baseSettings.laminaSag = 0; // (a template hangs straight: its instances curl by the sag)
  baseSettings.normalBias = 0;
  useLeafSettings(&baseSettings, true);
  if (coil) vernationCoil = *coil;
  const int variantCount = static_cast<int>(Clamp(js::Round(settings->leafVariants), 1, 16));
  const double outlineJitter = Clamp(js::OrElse(settings->leafOutlineJitter, 0), 0, 1);
  for (int variant = 0; variant < variantCount; variant++) {
    const double phase = ((variant + 0.5) / variantCount) * js::PI * 2;
    std::unique_ptr<Params> heldVariant;
    if (outlineJitter > 0) {
      heldVariant = VariantLeafSettings(*settings, variant, outlineJitter);
      useLeafSettings(heldVariant.get(), true);
      if (coil) vernationCoil = *coil;
    }
    PRNG spineRandom(Hash32(0x5917e, variant));
    leafSource = settings->leafComplexity == LeafComplexity::SpineCluster ? DrawSource::live(spineRandom) : DrawSource::forTemplate(phase);
    std::vector<MeshBuffer> lods;
    bladeLengthMaxValue = 0;
    bladeContext.bladeLengthMax = &bladeLengthMaxValue;
    for (int lod = 0; lod < BLADE_LOD_LEVELS; lod++) {
      MeshBuffer lodMesh = leafTemplateLevel(lod);
      if (lod > 0) {
        const double k = MeshArea(lods[0]) / js::Max(1e-12, MeshArea(lodMesh));
        if (k > 0.5 && k < 3)
          for (size_t i = 0; i < lodMesh.positions.size(); i += 3) lodMesh.positions[i] = static_cast<float>(lodMesh.positions[i] * k);
      }
      leaves = keepBuffer;
      // (a level no coarser than the full blade, as one keeping its holes: left out)
      if (lod > 0 && lodMesh.indices.size() >= lods[0].indices.size()) lodMesh = MeshBuffer{};
      lods.push_back(std::move(lodMesh));
    }
    bladeLod = meshBladeLod;
    const bool compound = settings->leafComplexity == LeafComplexity::Pinnate || settings->leafComplexity == LeafComplexity::Palmate;
    if (compound) {
      MeshBuffer oneBlade = OneBladeLevel(lods[0], lods.back());
      if (!oneBlade.indices.empty() && oneBlade.indices.size() < lods.back().indices.size()) lods.push_back(std::move(oneBlade));
    }
    const double lodSize = compound && bladeLengthMaxValue > 0 && bladeLengthMaxValue < 1 ? bladeLengthMaxValue : UNDEFINED_NUMBER;
    bladeContext.bladeLengthMax = nullptr;
    ids.push_back(static_cast<int>(leafSets.size()));
    LeafSet leafSet;
    leafSet.lods = std::move(lods);
    leafSet.bladeLods = true;
    leafSet.heldOffGround = true;
    leafSet.lodSize = lodSize;
    leafSets.push_back(std::move(leafSet));
    if (outlineJitter > 0) useLeafSettings(&baseSettings, true); // cv goes out of scope: back to c0, which derives the same
  }
  leaves = keepBuffer;
  leafSource = keepLeafSource;
  leafCount = keepCount;
  leafSettings = nullptr;
  useLeafSettings(keepLeafSettings);
  templatesByCoil[coil] = ids;
  return ids;
}

void Grower::fitLeafOutlines() {
  std::vector<double> tolerances = OutlineTolerances(config);
  if (tolerances.empty()) return;
  // (a cluster pool's reference tree: its leaves' levels as the clusters take them, by blade
  // level, the full one to the first tolerance)
  if (clusterRecord) tolerances.resize(1);
  MeshBuffer* keepBuffer = leaves;
  const DrawSource keepLeafSource = leafSource;
  const double keepCount = leafCount;
  const Params* keepLeafSettings = leafSettings;
  // (sets of one shape are one template: each judged at the longest instance of any of them)
  std::map<uint64_t, double> lengthMaxByShape;
  for (const LeafSet& leafSet : leafSets) {
    double& lengthMax = lengthMaxByShape[LeafSetKey(leafSet)];
    lengthMax = js::Max(lengthMax, leafSet.lengthMax);
  }
  for (const auto& [settings, templatesByCoil] : leafTemplateCache) {
    for (const auto& [coil, ids] : templatesByCoil) {
      // (as leafTemplates made them: each variant's settings, coil and draws)
      const auto heldBase = std::make_unique<Params>(*settings);
      heldBase->laminaSag = 0;
      heldBase->normalBias = 0;
      const double outlineJitter = Clamp(js::OrElse(settings->leafOutlineJitter, 0), 0, 1);
      for (size_t variant = 0; variant < ids.size(); variant++) {
        LeafSet& leafSet = leafSets[static_cast<size_t>(ids[variant])];
        const double lengthMax = lengthMaxByShape[LeafSetKey(leafSet)];
        if (!(lengthMax > 0) || leafSet.lods.empty()) continue;
        const std::unique_ptr<Params> heldVariant = outlineJitter > 0 ? VariantLeafSettings(*settings, static_cast<int>(variant), outlineJitter) : nullptr;
        useLeafSettings(heldVariant ? heldVariant.get() : heldBase.get(), true);
        if (coil) vernationCoil = *coil;
        PRNG spineRandom(Hash32(0x5917e, static_cast<int>(variant)));
        leafSource = settings->leafComplexity == LeafComplexity::SpineCluster ? DrawSource::live(spineRandom)
                                                                              : DrawSource::forTemplate(((static_cast<double>(variant) + 0.5) / static_cast<double>(ids.size())) * js::PI * 2);
        // each tolerance's full level, and how far it lies from the blade's shape (m at the
        // longest instance; -1 where no blade of it measures it); one not coarser than the
        // one before left out (empty); 0 the full level as made
        std::vector<MeshBuffer> fullLevels;
        std::vector<double> deviations;
        size_t coarsest = SIZE_MAX;
        for (const double tolerance : tolerances) {
          double deviation = -1;
          outlineTolerance = tolerance / lengthMax;
          outlineDeviation = &deviation;
          MeshBuffer level = leafTemplateLevel(0);
          outlineDeviation = nullptr;
          outlineTolerance = 0;
          if (!(tolerance > 0)) level = leafSet.lods[0];
          deviations.push_back(deviation < 0 ? -1 : deviation * lengthMax);
          if (level.indices.size() < coarsest) {
            coarsest = level.indices.size();
            fullLevels.push_back(std::move(level));
          } else {
            fullLevels.emplace_back();
          }
        }
        // (a template none of whose blades measures it: its full level drawn to the first
        // tolerance alone)
        if (deviations[0] < 0) {
          leafSet.lods[0] = std::move(fullLevels[0]);
          continue;
        }
        leafSet.lods.erase(leafSet.lods.begin());
        leafSet.lods.insert(leafSet.lods.begin(), std::make_move_iterator(fullLevels.begin()), std::make_move_iterator(fullLevels.end()));
        leafSet.lodDeviation = std::move(deviations);
      }
    }
  }
  bladeLod = meshBladeLod;
  leaves = keepBuffer;
  leafSource = keepLeafSource;
  leafCount = keepCount;
  leafSettings = nullptr;
  useLeafSettings(keepLeafSettings);
}

void Grower::addLeafInstance(LeafSet& set, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double length,
                             const Vec3& wind, double order) {
  const Vec3 lengthAxis = vector3::Norm(outDirection);
  Vec3 widthAxis = vector3::Perp(sideHint, lengthAxis);
  widthAxis = vector3::Len(widthAxis) < 1e-4 ? vector3::Scale(InitialNormal(lengthAxis), -1) : vector3::Norm(widthAxis);
  const Vec3 normalAxis = vector3::Norm(vector3::Cross(vector3::Scale(widthAxis, -1), lengthAxis));
  double bendX = 0, bendY = 0, curl = 0;
  const double sagRate = gravityScale * LaminaSag(*leafSettings) * 0.42;
  const Vec3 sideGravity = vector3::Perp(gravityDirection, lengthAxis);
  if (sagRate > 0 && vector3::Len(sideGravity) > 1e-4) {
    const double gravityAngle = js::Acos(Clamp(vector3::Dot(lengthAxis, gravityDirection), -1, 1));
    curl = gravityAngle - 2 * js::Atan(js::Tan(gravityAngle / 2) * js::Exp(-sagRate * length));
    const Vec3 bendDirection = vector3::Norm(sideGravity);
    bendX = vector3::Dot(bendDirection, widthAxis);
    bendY = vector3::Dot(bendDirection, normalAxis);
  }
  const double occlusion = Clamp(instanceLight(basePoint), 0.22, 1.0);
  keepLeafRow(set,
              {basePoint[0], basePoint[1], basePoint[2], widthAxis[0] * length, widthAxis[1] * length, widthAxis[2] * length, normalAxis[0] * length, normalAxis[1] * length,
               normalAxis[2] * length, lengthAxis[0] * length, lengthAxis[1] * length, lengthAxis[2] * length, bendX, bendY, curl, leafSettings->normalBias, LeafTone(config).brightness(basePoint, lengthAxis), order, occlusion,
               wind[0], wind[1], wind[2]},
              instanceTimeline, instanceSpan ? *instanceSpan : Span{0, js::POSITIVE_INFINITY});
}

Grower::LeafSet::Gone& Grower::goneOf(LeafSet& set) {
  if (set.gone) return *set.gone;
  if (!goneBox) {
    // every node, and room beyond for what leaves from them
    std::array<float, 3> low{0, 0, 0}, high{0, 0, 0};
    nodePool.forEach([&](const Node& node) {
      for (size_t k = 0; k < 3; k++) {
        low[k] = static_cast<float>(js::Min(low[k], node.position[k]));
        high[k] = static_cast<float>(js::Max(high[k], node.position[k]));
      }
    });
    double extent = 0;
    for (size_t k = 0; k < 3; k++) extent = js::Max(extent, high[k] - low[k]);
    const double margin = 0.5 + 0.25 * extent;
    goneBox.emplace();
    for (size_t k = 0; k < 3; k++) {
      (*goneBox)[0][k] = static_cast<float>(low[k] - margin);
      (*goneBox)[1][k] = static_cast<float>(high[k] - low[k] + 2 * margin);
    }
  }
  set.gone = LeafSet::Gone{};
  set.gone->rows.boxMin = (*goneBox)[0];
  set.gone->rows.boxSpan = (*goneBox)[1];
  set.gone->rows.age = ageYears;
  return *set.gone;
}

Grower::Placement Grower::heldOffGround(const Placement& placement, const Vec3& along, const std::vector<Vec3>& drawn) const {
  const double floor = LEAF_FLOOR, baseHeight = heightOf(placement.position);
  auto lowestOf = [&](const std::array<Vec3, 3>& axes) {
    const double x = vector3::Dot(axes[0], upAxis), y = vector3::Dot(axes[1], upAxis), z = vector3::Dot(axes[2], upAxis);
    double lowest = js::POSITIVE_INFINITY;
    for (const Vec3& point : drawn) lowest = js::Min(lowest, point[0] * x + point[1] * y + point[2] * z);
    return baseHeight + lowest;
  };
  const std::array<Vec3, 3>& frame = placement.axes;
  double lowest = lowestOf(frame);
  if (lowest >= floor) return placement;
  const Vec3 tilt = vector3::Cross(along, upAxis);
  const Vec3 pivot = vector3::Len(tilt) > 1e-9 ? vector3::Norm(tilt) : vector3::Norm(frame[0]);
  const double turnToUp = js::Acos(Clamp(vector3::Dot(along, upAxis), -1, 1));
  Placement held = placement;
  for (int step = 1; step <= GROUND_HOLD_STEPS && lowest < floor; step++) {
    const double angle = turnToUp * step / GROUND_HOLD_STEPS;
    const std::array<Vec3, 3> turned = {vector3::RotAxis(frame[0], pivot, angle), vector3::RotAxis(frame[1], pivot, angle), vector3::RotAxis(frame[2], pivot, angle)};
    const double turnedLowest = lowestOf(turned);
    if (turnedLowest > lowest) {
      held.axes = turned;
      lowest = turnedLowest;
    }
  }
  if (lowest < floor) held.position = vector3::AddScaled(held.position, upAxis, floor - lowest);
  return held;
}

// a leaf, needle set or catkin (row: its instance) held off the ground, its template bent as
// drawn (and as not, for a host that draws it unbent); one whose base is on or under the ground
// is left as it is
void Grower::holdRowOffGround(LeafSet& set, std::array<float, LEAF_INST_STRIDE>& row) const {
  if (set.lods.empty()) return;
  const MeshBuffer& mesh = set.lods[0];
  if (set.reach < 0) {
    set.reach = 0;
    for (size_t v = 0; v + 2 < mesh.positions.size(); v += 3) set.reach = js::Max(set.reach, vector3::Len({mesh.positions[v], mesh.positions[v + 1], mesh.positions[v + 2]}));
  }
  const Placement placement{{row[0], row[1], row[2]}, {Vec3{row[3], row[4], row[5]}, Vec3{row[6], row[7], row[8]}, Vec3{row[9], row[10], row[11]}}};
  const double baseHeight = heightOf(placement.position);
  const double scale = js::Max({vector3::Len(placement.axes[0]), vector3::Len(placement.axes[1]), vector3::Len(placement.axes[2])});
  if (!(baseHeight > 0) || !(scale > 0) || baseHeight - set.reach * scale >= LEAF_FLOOR) return;
  const double bendX = row[12], bendY = row[13], curl = row[14];
  std::vector<Vec3> drawn;
  drawn.reserve(mesh.positions.size() / 3 * 2);
  for (size_t v = 0; v + 2 < mesh.positions.size(); v += 3) {
    drawn.push_back({mesh.positions[v], mesh.positions[v + 1], mesh.positions[v + 2]});
    if (!(curl < 1e-6)) {
      const auto bent = BendLeafVertex(mesh.positions[v], mesh.positions[v + 1], mesh.positions[v + 2], 0, 0, 1, bendX, bendY, curl);
      drawn.push_back({bent[0], bent[1], bent[2]});
    }
  }
  const Placement held = heldOffGround(placement, vector3::Norm(placement.axes[2]), drawn);
  for (size_t k = 0; k < 3; k++) {
    row[k] = static_cast<float>(held.position[k]);
    for (size_t axis = 0; axis < 3; axis++) row[3 + axis * 3 + k] = static_cast<float>(held.axes[axis][k]);
  }
}

void Grower::keepLeafRow(LeafSet& set, std::initializer_list<double> values, const Timeline& timeline, const Span& life) {
  std::array<float, LEAF_INST_STRIDE> row{};
  std::transform(values.begin(), values.end(), row.begin(), [](double value) { return static_cast<float>(value); });
  std::array<float, 2> lifetime{static_cast<float>(life[0]), static_cast<float>(life[1])};
  set.lengthMax = js::Max(set.lengthMax, js::Hypot({row[9], row[10], row[11]}));
  // a dead plant's leaf broken off since it died: gone at the age, on the ground while it lasts
  // there, and left out where nothing lands (0 g) or in a cluster's template
  double fellYearsAgo = 0;
  const bool fellDry = !set.isWood && !(lifetime[1] <= ageYears) && driedLeafFell({row[0], row[1], row[2]}, &fellYearsAgo);
  if (fellDry) {
    if (clusterRecord) return;
    lifetime[1] = static_cast<float>(ageYears);
  }
  // (a cluster's template is held where the cluster is placed; one on the ground lies as it fell)
  const std::array<float, LEAF_INST_STRIDE> grownRow = row;
  if (set.heldOffGround && !clusterRecord) holdRowOffGround(set, row);
  if (clusterRecord || !(lifetime[1] <= ageYears)) {
    Extend(set.instances, row);
    Extend(set.timeline, timeline);
    Extend(set.life, lifetime);
    set.car.push_back(carNow);
    set.windCar.push_back(windCarNow);
    set.instanceCount++;
    return;
  }
  LeafSet::Gone& gone = goneOf(set);
  const LeafTone tone(config);
  const std::array<float, 4> times{static_cast<float>(timeline[0]), static_cast<float>(timeline[1]), static_cast<float>(timeline[2]), static_cast<float>(timeline[3])};
  gone.rows.add(row.data(), times.data(), lifetime, &tone);
  Room(gone.windCar, 1);
  gone.windCar.push_back(windCarNow);
  gone.instanceCount++;
  // (one on the ground at the age: litter)
  const double litterYears = js::Max(0, config.leafLitterYears);
  const float fell = lifetime[1];
  if (fellDry ? !isWeightless && litterYears > 0 && upAxis[1] > 0.3 && fellYearsAgo < litterYears : !set.isWood && litterYears > 0 && upAxis[1] > 0.3 && ageYears + drying.years < fell + litterYears)
    Extend(gone.litter, std::array<float, LeafSet::LITTER_STRIDE>{grownRow[0], grownRow[1], grownRow[2], grownRow[9], grownRow[10], grownRow[11], grownRow[17], grownRow[18], fell});
}

std::vector<NodeFrame> Grower::frames(const std::vector<Node*>& nodes) {
  std::vector<NodeFrame> nodeFrames;
  nodeFrames.reserve(nodes.size());
  for (const Node* node : nodes) nodeFrames.push_back({node->position, node->direction, node->normal, node->radius, node->wind, node->occlusion});
  return nodeFrames;
}

// keeping the leaves apart
namespace {
// a blade passing through another by less than this either side of its plane touches it
constexpr double LEAF_CONTACT_M = 0.0005;
// a leaf turned about its base to clear another in steps of this (12 degrees), as far as so
// many (36): a petiole's bend or pulvinus turns a blade out of another's way (the leaf mosaic);
// and so many times round the leaves
constexpr double LEAF_APART_STEP_RAD = 0.21;
constexpr int LEAF_APART_STEPS = 3, LEAF_APART_ROUNDS = 2;
// a plant of more leaves than this is left as it is: the pass's cost grows with how many cross,
// and most of a dense crown's tens of thousands do
constexpr size_t LEAF_APART_LEAVES_MAX = 20000;
// a leaf is left as placed where its neighbours' triangles about it are more than so many
// times its own, or it crosses more than so many of theirs: so crowded, turning it by
// LEAF_APART_STEPS steps seldom clears it (a pear in a tight box: 6 of 2,600 leaves cleared
// among 8 to 16 times their triangles, none among more; 7 of 3,100 that crossed more of
// theirs than it has, at 71% of the pass's cost); a leaf tries no further turn once so many
// triangles have been tested and gathered for it (of the leaves a rose, rowan, elder, cocoa,
// fig or baobab turned clear, 1 in 100 or fewer needed more); and the pass ends once so many
// a leaf have been, all told (the most any preset standing free does: 52,000 for a baobab).
// Work, not time, so that a plant comes out the same each time.
constexpr size_t LEAF_APART_CROWD = 16;
constexpr size_t LEAF_APART_LEAF_WORK = 50000;
constexpr size_t LEAF_APART_WORK_PER_LEAF = 60000;
// the cells its neighbours' triangles are found in, at least (else as large as twice their
// mean); a template's triangles in runs of so many, each with its ball, to pass over those far
// from a leaf; and the level that stands in for a blade, the first of at most so many triangles
constexpr double LEAF_APART_CELL_M = 0.005;
constexpr size_t LEAF_APART_RUN = 16;
constexpr size_t LEAF_APART_TRIANGLES = 160;
using Triangle = std::array<Vec3, 3>;
// (the lesser and greater of two, no NaN among them: for boxes)
double Lesser(double a, double b) { return a < b ? a : b; }
double Greater(double a, double b) { return a > b ? a : b; }
// whether the segment p..q passes through triangle t (Möller–Trumbore)
bool SegmentThrough(const Vec3& p, const Vec3& q, const Triangle& t) {
  const Vec3 e1 = vector3::Sub(t[1], t[0]), e2 = vector3::Sub(t[2], t[0]), d = vector3::Sub(q, p), s = vector3::Sub(p, t[0]);
  const Vec3 h = vector3::Cross(d, e2);
  const double det = vector3::Dot(e1, h);
  if (!(std::fabs(det) > 1e-18)) return false;
  const double u = vector3::Dot(s, h) / det;
  if (u < 0 || u > 1) return false;
  const Vec3 across = vector3::Cross(s, e1);
  const double v = vector3::Dot(d, across) / det;
  if (v < 0 || u + v > 1) return false;
  const double along = vector3::Dot(e2, across) / det;
  return along >= 0 && along <= 1;
}
// whether triangle a passes through b's plane by at least LEAF_CONTACT_M either side
bool PassesThroughPlane(const Triangle& a, const Triangle& b) {
  const Vec3 normal = vector3::Cross(vector3::Sub(b[1], b[0]), vector3::Sub(b[2], b[0]));
  const double length = std::sqrt(vector3::Dot(normal, normal));
  if (!(length > 0)) return false;
  double above = 0, below = 0;
  for (const Vec3& corner : a) {
    const double d = vector3::Dot(vector3::Sub(corner, b[0]), normal);
    above = Greater(above, d);
    below = Greater(below, -d);
  }
  return Lesser(above, below) >= LEAF_CONTACT_M * length;
}
// whether two triangles cut through each other (more than touch)
bool TrianglesCross(const Triangle& a, const Triangle& b) {
  if (!PassesThroughPlane(a, b) || !PassesThroughPlane(b, a)) return false;
  int hits = 0;
  for (size_t e = 0; e < 3; e++) hits += static_cast<int>(SegmentThrough(a[e], a[(e + 1) % 3], b)) + static_cast<int>(SegmentThrough(b[e], b[(e + 1) % 3], a));
  return hits >= 2;
}
uint64_t CellKey(double x, double y, double z) {
  auto code = [](double value) { return static_cast<uint64_t>(static_cast<int64_t>(value) + (int64_t{1} << 20)) & 0x1fffff; };
  return (code(x) << 42) | (code(y) << 21) | code(z);
}
size_t CellSlot(uint64_t key, size_t slots) { return static_cast<size_t>((key * 0x9e3779b97f4a7c15ull) >> 40) & (slots - 1); }
} // namespace

void Grower::keepLeavesApart() {
  // a template's triangles in runs of LEAF_APART_RUN, each with the ball round it (template units)
  struct Run {
    Vec3 centre;
    double radius;
    size_t first, count;
  };
  struct Placed {
    size_t set, row;
    double appear;
    Vec3 low, high;
    bool crossing;
  };
  std::vector<std::vector<Run>> runsOf(leafSets.size());
  std::vector<double> reachOf(leafSets.size(), 0);
  std::vector<size_t> levelOf(leafSets.size(), 0);
  std::vector<Placed> placed;
  for (size_t s = 0; s < leafSets.size(); s++) {
    LeafSet& set = leafSets[s];
    if (!set.bladeLods || set.isWood || set.needlesPerInstance > 0 || set.lods.empty() || set.lods[0].indices.empty()) continue;
    // (a coarse level stands in for the blade: the first of at most LEAF_APART_TRIANGLES)
    size_t level = 0;
    while (level + 1 < set.lods.size() && (set.lods[level].indices.empty() || set.lods[level].indices.size() > LEAF_APART_TRIANGLES * 3)) level++;
    if (set.lods[level].indices.empty()) level = 0;
    levelOf[s] = level;
    const MeshBuffer& mesh = set.lods[level];
    auto vertex = [&](size_t i) {
      const size_t v = mesh.indices[i] * size_t{3};
      return Vec3{mesh.positions[v], mesh.positions[v + 1], mesh.positions[v + 2]};
    };
    const size_t triangleCount = mesh.indices.size() / 3;
    for (size_t first = 0; first < triangleCount; first += LEAF_APART_RUN) {
      Run run{{0, 0, 0}, 0, first, std::min(LEAF_APART_RUN, triangleCount - first)};
      Vec3 low{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, high = vector3::Scale(low, -1);
      for (size_t i = first * 3; i < (first + run.count) * 3; i++)
        for (size_t k = 0; k < 3; k++) {
          low[k] = js::Min(low[k], vertex(i)[k]);
          high[k] = js::Max(high[k], vertex(i)[k]);
        }
      run.centre = vector3::Lerp(low, high, 0.5);
      for (size_t i = first * 3; i < (first + run.count) * 3; i++) run.radius = js::Max(run.radius, vector3::Len(vector3::Sub(vertex(i), run.centre)));
      for (size_t i = first * 3; i < (first + run.count) * 3; i++) reachOf[s] = js::Max(reachOf[s], vector3::Len(vertex(i)));
      runsOf[s].push_back(run);
    }
    for (size_t row = 0; row < static_cast<size_t>(set.instanceCount); row++) placed.push_back({s, row, set.life[row * 2], {}, {}, false});
  }
  if (!config.leavesApart || placed.size() < 2 || placed.size() > LEAF_APART_LEAVES_MAX) return;
  const size_t workBudget = LEAF_APART_WORK_PER_LEAF * placed.size();
  size_t work = 0;
  // the older leaf holds its place, the younger turns
  std::sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) { return a.appear < b.appear || (a.appear == b.appear && (a.set < b.set || (a.set == b.set && a.row < b.row))); });
  auto rowOf = [&](const Placed& leaf) { return leafSets[leaf.set].instances.data() + leaf.row * LEAF_INST_STRIDE; };
  auto placedPoint = [](const float* row, double x, double y, double z) {
    return Vec3{row[0] + row[3] * x + row[6] * y + row[9] * z, row[1] + row[4] * x + row[7] * y + row[10] * z, row[2] + row[5] * x + row[8] * y + row[11] * z};
  };
  auto scaleOf = [](const float* row) { return js::Max({vector3::Len({row[3], row[4], row[5]}), vector3::Len({row[6], row[7], row[8]}), vector3::Len({row[9], row[10], row[11]})}); };
  auto boxMeets = [](const Vec3& aLow, const Vec3& aHigh, const Vec3& bLow, const Vec3& bHigh) {
    return aLow[0] <= bHigh[0] && aHigh[0] >= bLow[0] && aLow[1] <= bHigh[1] && aHigh[1] >= bLow[1] && aLow[2] <= bHigh[2] && aHigh[2] >= bLow[2];
  };
  auto triangleBox = [](const Triangle& t, Vec3& low, Vec3& high) {
    for (size_t k = 0; k < 3; k++) {
      low[k] = Lesser(Lesser(t[0][k], t[1][k]), t[2][k]);
      high[k] = Greater(Greater(t[0][k], t[1][k]), t[2][k]);
    }
  };
  // where a leaf lies (adding: as well as those before): a ball round each of its runs
  std::vector<std::pair<Vec3, double>> reachBalls;
  auto reachOfRuns = [&](const Placed& leaf, const float* row, bool adding) {
    if (!adding) reachBalls.clear();
    const double scale = scaleOf(row);
    for (const Run& run : runsOf[leaf.set]) reachBalls.emplace_back(placedPoint(row, run.centre[0], run.centre[1], run.centre[2]), run.radius * scale);
  };
  // a leaf's triangles as placed by row (with low, those of its runs within low..high and the
  // reach balls)
  // (each vertex placed once a call)
  std::vector<Vec3> placedVertices;
  std::vector<size_t> vertexStamp;
  size_t vertexVisit = 0;
  auto trianglesOf = [&](const Placed& leaf, const float* row, std::vector<Triangle>& out, const Vec3* low, const Vec3* high, std::vector<size_t>* owners, size_t owner) {
    const MeshBuffer& mesh = leafSets[leaf.set].lods[levelOf[leaf.set]];
    const double scale = scaleOf(row);
    const size_t vertexCount = mesh.positions.size() / 3;
    if (placedVertices.size() < vertexCount) {
      placedVertices.resize(vertexCount);
      vertexStamp.resize(vertexCount, 0);
    }
    vertexVisit++;
    for (const Run& run : runsOf[leaf.set]) {
      if (low) {
        const Vec3 centre = placedPoint(row, run.centre[0], run.centre[1], run.centre[2]);
        const double radius = run.radius * scale;
        if (!boxMeets(vector3::AddScaled(centre, {1, 1, 1}, -radius), vector3::AddScaled(centre, {1, 1, 1}, radius), *low, *high)) continue;
        bool meets = false;
        for (size_t b = 0; b < reachBalls.size() && !meets; b++) meets = vector3::Len(vector3::Sub(centre, reachBalls[b].first)) <= radius + reachBalls[b].second;
        if (!meets) continue;
      }
      for (size_t i = run.first * 3; i < (run.first + run.count) * 3; i += 3) {
        Triangle t;
        for (size_t c = 0; c < 3; c++) {
          const size_t index = mesh.indices[i + c], v = index * 3;
          if (vertexStamp[index] != vertexVisit) {
            vertexStamp[index] = vertexVisit;
            placedVertices[index] = placedPoint(row, mesh.positions[v], mesh.positions[v + 1], mesh.positions[v + 2]);
          }
          t[c] = placedVertices[index];
        }
        if (low) {
          Vec3 from, to;
          triangleBox(t, from, to);
          if (!boxMeets(from, to, *low, *high)) continue;
          bool meets = false;
          for (size_t b = 0; b < reachBalls.size() && !meets; b++) {
            double gap = 0;
            for (size_t k = 0; k < 3; k++) {
              const double out = Greater(Greater(from[k] - reachBalls[b].first[k], reachBalls[b].first[k] - to[k]), 0);
              gap += out * out;
            }
            meets = gap <= reachBalls[b].second * reachBalls[b].second;
          }
          if (!meets) continue;
        }
        out.push_back(t);
        if (owners) owners->push_back(owner);
      }
    }
  };
  auto boxOf = [&](const std::vector<Triangle>& triangles, Vec3& low, Vec3& high) {
    low = {js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY};
    high = vector3::Scale(low, -1);
    for (const Triangle& t : triangles) {
      Vec3 from, to;
      triangleBox(t, from, to);
      for (size_t k = 0; k < 3; k++) {
        low[k] = Lesser(low[k], from[k]);
        high[k] = Greater(high[k], to[k]);
      }
    }
  };
  // the placed leaves, by cells as large as a mean leaf's reach
  double cell = 0;
  for (const Placed& leaf : placed) cell += reachOf[leaf.set] * scaleOf(rowOf(leaf)) / static_cast<double>(placed.size());
  if (!(cell > 0)) return;
  auto leafCell = [&](double value) { return static_cast<int64_t>(std::floor(value / cell)); };
  std::map<std::array<int64_t, 3>, std::vector<size_t>> cells;
  auto addToCells = [&](size_t i) {
    const Placed& leaf = placed[i];
    for (int64_t x = leafCell(leaf.low[0]); x <= leafCell(leaf.high[0]); x++)
      for (int64_t y = leafCell(leaf.low[1]); y <= leafCell(leaf.high[1]); y++)
        for (int64_t z = leafCell(leaf.low[2]); z <= leafCell(leaf.high[2]); z++) {
          std::vector<size_t>& inCell = cells[{x, y, z}];
          if (inCell.empty() || inCell.back() != i) inCell.push_back(i);
        }
  };
  std::vector<Triangle> own, turned, near;
  std::vector<size_t> nearOwner, stamp(placed.size(), 0), seen;
  // the others' triangles by fine cell: each slot's latest entry, each entry the one before it in its slot
  struct CellEntry {
    uint64_t key;
    uint32_t triangle, next;
  };
  std::vector<CellEntry> cellEntries;
  std::vector<std::array<Vec3, 2>> nearBoxes;
  std::vector<uint32_t> cellHeads;
  double fineCell = LEAF_APART_CELL_M, perFineCell = 1 / LEAF_APART_CELL_M;
  auto fineCellOf = [&](const Vec3& p) { return Vec3{std::floor(p[0] * perFineCell), std::floor(p[1] * perFineCell), std::floor(p[2] * perFineCell)}; };
  size_t visitLeaf = 0, visit = 0;
  // the others' triangles within low..high and the reach balls, with the fine cells they lie in
  // (false, and none gathered: more than crowd of them)
  auto gatherNear = [&](size_t i, const Vec3& low, const Vec3& high, size_t crowd) {
    near.clear();
    nearOwner.clear();
    visitLeaf++;
    for (int64_t x = leafCell(low[0]); x <= leafCell(high[0]); x++)
      for (int64_t y = leafCell(low[1]); y <= leafCell(high[1]); y++)
        for (int64_t z = leafCell(low[2]); z <= leafCell(high[2]); z++) {
          auto found = cells.find({x, y, z});
          if (found == cells.end()) continue;
          for (const size_t j : found->second) {
            if (j == i || stamp[j] == visitLeaf) continue;
            stamp[j] = visitLeaf;
            if (boxMeets(placed[j].low, placed[j].high, low, high)) trianglesOf(placed[j], rowOf(placed[j]), near, &low, &high, &nearOwner, j);
            if (near.size() > crowd) {
              work += near.size();
              near.clear();
              nearOwner.clear();
              return false;
            }
          }
        }
    work += near.size();
    // (cells about as large as the triangles)
    double extent = 0;
    for (const Triangle& t : near) {
      double largest = 0;
      for (size_t k = 0; k < 3; k++) largest = Greater(largest, Greater(Greater(t[0][k], t[1][k]), t[2][k]) - Lesser(Lesser(t[0][k], t[1][k]), t[2][k]));
      extent += largest;
    }
    fineCell = js::Max(LEAF_APART_CELL_M, near.empty() ? 0 : 2 * extent / static_cast<double>(near.size()));
    perFineCell = 1 / fineCell;
    size_t slots = 16;
    while (slots < near.size() * 4) slots *= 2;
    cellHeads.assign(slots, UINT32_MAX);
    cellEntries.clear();
    nearBoxes.resize(near.size());
    for (size_t t = 0; t < near.size(); t++) {
      Vec3& from = nearBoxes[t][0];
      Vec3& to = nearBoxes[t][1];
      triangleBox(near[t], from, to);
      const Vec3 first = fineCellOf(from), last = fineCellOf(to);
      for (double x = first[0]; x <= last[0]; x++)
        for (double y = first[1]; y <= last[1]; y++)
          for (double z = first[2]; z <= last[2]; z++) {
            const uint64_t key = CellKey(x, y, z);
            uint32_t& head = cellHeads[CellSlot(key, slots)];
            cellEntries.push_back({key, static_cast<uint32_t>(t), head});
            head = static_cast<uint32_t>(cellEntries.size() - 1);
          }
    }
    seen.assign(near.size(), 0);
    return true;
  };
  // how many of the triangles' crossings with the others' (at most limit); mark: each other leaf
  // crossed marked; lever: the turns that take them out of the others' planes summed
  Vec3 leverSum{0, 0, 0}, firstNormal{0, 0, 0}, leverBase{0, 0, 0};
  auto crossings = [&](const std::vector<Triangle>& triangles, size_t limit, bool mark, bool lever = false) {
    size_t count = 0;
    for (size_t t = 0; t < triangles.size() && count < limit; t++) {
      visit++;
      Vec3 from, to;
      triangleBox(triangles[t], from, to);
      const Vec3 first = fineCellOf(from), last = fineCellOf(to);
      for (double x = first[0]; x <= last[0]; x++)
        for (double y = first[1]; y <= last[1]; y++)
          for (double z = first[2]; z <= last[2]; z++) {
            const uint64_t key = CellKey(x, y, z);
            for (uint32_t e = cellHeads[CellSlot(key, cellHeads.size())]; e != UINT32_MAX; e = cellEntries[e].next) {
              const CellEntry& entry = cellEntries[e];
              if (entry.key != key || seen[entry.triangle] == visit) continue;
              seen[entry.triangle] = visit;
              work++;
              if (!boxMeets(from, to, nearBoxes[entry.triangle][0], nearBoxes[entry.triangle][1]) || !TrianglesCross(triangles[t], near[entry.triangle])) continue;
              count++;
              if (mark) placed[nearOwner[entry.triangle]].crossing = true;
              if (lever) {
                // the turn that takes this crossing out of the other's plane
                const Triangle& other = near[entry.triangle];
                Vec3 normal = vector3::Norm(vector3::Cross(vector3::Sub(other[1], other[0]), vector3::Sub(other[2], other[0])));
                if (vector3::Dot(firstNormal, firstNormal) == 0) firstNormal = normal;
                if (vector3::Dot(normal, firstNormal) < 0) normal = vector3::Scale(normal, -1);
                const Vec3 middle = vector3::Scale(vector3::Add(vector3::Add(triangles[t][0], triangles[t][1]), triangles[t][2]), 1.0 / 3);
                leverSum = vector3::Add(leverSum, vector3::Cross(vector3::Sub(middle, leverBase), normal));
              }
            }
          }
    }
    return count;
  };
  const LeafTone tone(config);
  // the first time round each against those before it; then each that one was left crossing,
  // against all the others, so that an older leaf turns where a younger one's base lies in its way
  for (int round = 0; round < LEAF_APART_ROUNDS; round++) {
    for (size_t i = 0; i < placed.size(); i++) {
      Placed& leaf = placed[i];
      if (round > 0 && !leaf.crossing) continue;
      leaf.crossing = false;
      float* row = rowOf(leaf);
      own.clear();
      trianglesOf(leaf, row, own, nullptr, nullptr, nullptr, 0);
      boxOf(own, leaf.low, leaf.high);
      // (the work done: the rest of the leaves as placed)
      if (work > workBudget) return;
      const size_t crowd = LEAF_APART_CROWD * own.size(), leafWork = work + LEAF_APART_LEAF_WORK;
      reachOfRuns(leaf, row, false);
      size_t least = gatherNear(i, leaf.low, leaf.high, crowd) && !near.empty() ? crossings(own, 1, false) : 0;
      if (least > 0) {
        const Vec3 base{row[0], row[1], row[2]};
        leverSum = firstNormal = {0, 0, 0};
        leverBase = base;
        least = crossings(own, own.size() + 1, false, true);
        // (too crowded to turn clear: left as placed, and the others it crosses too)
        if (least > own.size()) least = 0;
        const std::array<Vec3, 3> axes{Vec3{row[3], row[4], row[5]}, Vec3{row[6], row[7], row[8]}, Vec3{row[9], row[10], row[11]}};
        // first about the axis that takes its crossings out of the others' planes, then about its
        // own width (up and down), normal (sideways) and midrib
        const std::array<Vec3, 4> pivots{vector3::Len(leverSum) > 1e-12 ? leverSum : axes[0], axes[0], axes[1], axes[2]};
        std::array<float, LEAF_INST_STRIDE> best{}, trial{};
        bool turnedBest = false;
        auto turnedCount = [&](const Vec3& pivot, double angle, size_t limit) {
          std::copy(row, row + LEAF_INST_STRIDE, trial.begin());
          for (size_t a = 0; a < 3; a++) {
            const Vec3 axis = vector3::RotAxis(axes[a], pivot, angle);
            for (size_t k = 0; k < 3; k++) trial[3 + a * 3 + k] = static_cast<float>(axis[k]);
          }
          turned.clear();
          trianglesOf(leaf, trial.data(), turned, nullptr, nullptr, nullptr, 0);
          return crossings(turned, limit, false);
        };
        // a turn found against the others gathered so far, counted against those about where it
        // is turned to as well (gathered with them, for the turns tried after)
        Vec3 gatheredLow = leaf.low, gatheredHigh = leaf.high;
        auto turnedCrossings = [&](const std::array<float, LEAF_INST_STRIDE>& candidate, size_t limit) -> size_t {
          turned.clear();
          trianglesOf(leaf, candidate.data(), turned, nullptr, nullptr, nullptr, 0);
          Vec3 low, high;
          boxOf(turned, low, high);
          for (size_t k = 0; k < 3; k++) {
            gatheredLow[k] = js::Min(gatheredLow[k], low[k]);
            gatheredHigh[k] = js::Max(gatheredHigh[k], high[k]);
          }
          reachOfRuns(leaf, candidate.data(), true);
          if (!gatherNear(i, gatheredLow, gatheredHigh, crowd)) return SIZE_MAX;
          return near.empty() ? size_t{0} : crossings(turned, limit, false);
        };
        // each way tried at its full turn first (none helping: the way passed over), then a
        // step further each time till it clears them
        for (size_t pivotAxis = 0; pivotAxis < pivots.size() && least > 0 && work <= leafWork; pivotAxis++)
          for (const double sign : {1.0, -1.0}) {
            if (work > leafWork) break;
            const Vec3 pivot = vector3::Norm(pivots[pivotAxis]);
            const size_t fullCount = turnedCount(pivot, sign * LEAF_APART_STEPS * LEAF_APART_STEP_RAD, least);
            if (fullCount >= least) continue;
            std::array<float, LEAF_INST_STRIDE> found = trial;
            for (int step = 1; step < LEAF_APART_STEPS; step++)
              if (turnedCount(pivot, sign * step * LEAF_APART_STEP_RAD, 1) == 0) {
                found = trial;
                break;
              }
            const size_t count = turnedCrossings(found, least);
            if (count >= least) continue;
            least = count;
            best = found;
            turnedBest = true;
            if (least == 0) break;
          }
        if (turnedBest) {
          std::copy(best.begin() + 3, best.begin() + 12, row + 3);
          row[16] = static_cast<float>(tone.brightness(base, vector3::Norm({row[9], row[10], row[11]})));
          own.clear();
          trianglesOf(leaf, row, own, nullptr, nullptr, nullptr, 0);
          boxOf(own, leaf.low, leaf.high);
        }
        // (left crossing some: they are tried again, and it once one of them is left crossing it)
        if (least > 0) crossings(own, SIZE_MAX, true);
      }
      addToCells(i);
    }
  }
}

} // namespace verdant
