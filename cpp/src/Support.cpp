#include "Support.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace verdant {

std::optional<Support> BuildSupport(const Params& config) {
  const SupportMode mode = config.supportMode;
  if (mode == SupportMode::None) return std::nullopt;
  Support support{mode, {}, std::nullopt, std::nullopt};
  const double height = js::Max(0.2, config.supportHeight), off = config.supportOffset, span = js::Max(0.2, config.supportSpan);
  const double gap = js::Max(0.05, config.supportWireSpacing), post = js::Max(0.004, config.supportRadius), wire = 0.003;
  using SupportKind = Support::Kind;
  auto cap = [&](const Vec3& start, const Vec3& end, double radius, SupportKind kind) -> Support::Cap& {
    const Vec3 segment = vector3::Sub(end, start);
    const double length = vector3::Len(segment);
    support.caps.push_back({start, end, radius, kind, length, vector3::Scale(segment, 1 / js::Max(1e-9, length))});
    return support.caps.back();
  };
  if (mode == SupportMode::Pillar) {
    // an unbounded column (drawn to 4.5 m)
    Support::Cap& pillar = cap({0.35, -100, 0}, {0.35, 100, 0}, 0.22, SupportKind::Post);
    pillar.hasDraw = true;
    pillar.draw0 = {0.35, 0, 0};
    pillar.draw1 = {0.35, 4.5, 0};
  } else if (mode == SupportMode::Stake) {
    cap({off, 0, 0}, {off, height, 0}, post, SupportKind::Post);
  } else if (mode == SupportMode::Trellis || mode == SupportMode::Mesh) {
    // two posts in the plane x = supportOffset, wires strung between them; a mesh adds
    // vertical wires (a fence or netting)
    const double startZ = -span / 2, endZ = span / 2;
    cap({off, 0, startZ}, {off, height, startZ}, post, SupportKind::Post);
    cap({off, 0, endZ}, {off, height, endZ}, post, SupportKind::Post);
    for (double y = js::Min(height, config.supportWireStart); y <= height + 1e-6; y += gap) cap({off, y, startZ}, {off, y, endZ}, wire, SupportKind::Wire);
    if (mode == SupportMode::Mesh)
      for (double z = startZ + gap; z < endZ - 1e-6; z += gap) cap({off, 0, z}, {off, height, z}, wire, SupportKind::Wire);
  } else if (mode == SupportMode::Pergola) {
    // four posts round the plant, a frame on top and rafters across it
    const double halfSpan = span / 2;
    const double corners[4][2] = {{-halfSpan, -halfSpan}, {halfSpan, -halfSpan}, {halfSpan, halfSpan}, {-halfSpan, halfSpan}};
    for (const auto& corner : corners) cap({corner[0], 0, corner[1]}, {corner[0], height, corner[1]}, post, SupportKind::Post);
    for (int k = 0; k < 4; k++) {
      const double* startCorner = corners[k];
      const double* endCorner = corners[(k + 1) % 4];
      cap({startCorner[0], height, startCorner[1]}, {endCorner[0], height, endCorner[1]}, post * 0.8, SupportKind::Beam);
    }
    for (double z = -halfSpan + gap; z < halfSpan - 1e-6; z += gap) cap({-halfSpan, height, z}, {halfSpan, height, z}, post * 0.5, SupportKind::Beam);
  } else if (mode == SupportMode::Wall) {
    support.wall = Support::Wall{off, 4.5, 5}; // its face at x = supportOffset
  } else if (mode == SupportMode::Pod) {
    support.pod = Support::Pod{2.2, 2.2};
  }
  return support;
}

std::optional<Surface> QuerySurface(const Vec3& point, const std::optional<Support>& support) {
  if (!support) return std::nullopt;
  const Support& structure = *support;
  if (structure.wall) {
    // the wall as drawn: a face h tall and w wide, 0.12 thick; past its top or ends the
    // nearest point is on its edge (shoots don't cling to the air above it)
    const double wallX = structure.wall->x, clampedY = Clamp(point[1], 0, structure.wall->height), clampedZ = Clamp(point[2], -structure.wall->width / 2, structure.wall->width / 2);
    if (clampedY == point[1] && clampedZ == point[2]) return Surface{wallX - point[0], {-1, 0, 0}, {wallX, point[1], point[2]}};
    const Vec3 closest = {Clamp(point[0], wallX, wallX + 0.12), clampedY, clampedZ}, offset = vector3::Sub(point, closest);
    const double distance = vector3::Len(offset);
    return Surface{distance, distance > 1e-6 ? vector3::Scale(offset, 1 / distance) : Vec3{0, 1, 0}, closest};
  }
  if (structure.pod) {
    const double centerY = structure.pod->centerHeight, podRadius = structure.pod->radius;
    const Vec3 offset = {point[0], point[1] - centerY, point[2]};
    const double distance = js::OrElse(vector3::Len(offset), 1e-5);
    const Vec3 normal = vector3::Scale(offset, -1 / distance);
    return Surface{podRadius - distance, normal, {offset[0] / distance * podRadius, centerY + offset[1] / distance * podRadius, offset[2] / distance * podRadius}};
  }
  std::optional<Surface> best;
  for (const auto& cap : structure.caps) {
    const double alongAxis = Clamp(vector3::Dot(vector3::Sub(point, cap.start), cap.axis), 0, cap.length);
    const Vec3 nearest = vector3::AddScaled(cap.start, cap.axis, alongAxis), offset = vector3::Sub(point, nearest);
    const double axisDistance = vector3::Len(offset), distance = axisDistance - cap.radius;
    if (best && distance >= best->distance) continue;
    const Vec3 normal = axisDistance > 1e-6 ? vector3::Scale(offset, 1 / axisDistance) : Vec3{1, 0, 0};
    Surface surface{distance, normal, vector3::AddScaled(nearest, normal, cap.radius)};
    if (cap.kind != Support::Kind::Post) surface.axis = cap.axis;
    surface.radius = cap.radius;
    best = surface;
  }
  return best;
}

MeshBuffer SupportMesh(const std::optional<Support>& support, const Params& config) {
  MeshBuffer mesh;
  const double tilt = DegreesToRadians(js::OrElse(config.substrateTilt, 0));
  if (!support && !(tilt > 0.01)) return mesh;
  const Color wood = HexRgb(config.supportColor.view()), metal = LinRgb(0.56, 0.57, 0.59);
  const Vec3 noWind = {0, 0, 0};
  auto tube = [&](const Vec3& start, const Vec3& end, double radius, const Color& color, int sides) {
    const Vec3 axis = vector3::Norm(vector3::Sub(end, start)), normal = InitialNormal(axis), binormal = vector3::Cross(axis, normal);
    const uint32_t base = mesh.count;
    const std::pair<Vec3, double> ends[2] = {{start, 0}, {end, 1}};
    for (const auto& [p, v] : ends)
      for (int j = 0; j <= sides; j++) {
        const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 rimNormal = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
        mesh.addVertex(vector3::AddScaled(p, rimNormal, radius), rimNormal, static_cast<double>(j) / sides, v, color, noWind, 0, 1);
      }
    for (int j = 0; j < sides; j++) mesh.quad(base + j, base + j + 1, base + sides + 1 + j, base + sides + 2 + j);
  };
  auto face = [&](const std::array<Vec3, 4>& corners, const Vec3& normal, const Color& color) {
    const uint32_t firstVertex = mesh.count;
    for (const Vec3& corner : corners) mesh.addVertex(corner, normal, 0, 0, color, noWind, 0, 1);
    mesh.quad(firstVertex, firstVertex + 1, firstVertex + 2, firstVertex + 3);
  };
  // an epiphyte's substrate (substrateTilt): a plank of bark under the plant, its face
  // the tilted plane the plant grows from
  if (tilt > 0.01) {
    const Vec3 upAxis = {js::Sin(tilt), js::Cos(tilt), 0}, sideAxisX = {js::Cos(tilt), -js::Sin(tilt), 0}, sideAxisZ = {0, 0, 1};
    const double plankHalfLength = 0.3, plankHalfWidth = 0.11, plankThickness = 0.03;
    const Color barkColor = HexRgb(config.supportColor.view());
    auto plankPoint = [&](double alongX, double alongZ, double lift) { return vector3::Add(vector3::Add(vector3::Scale(sideAxisX, alongX), vector3::Scale(sideAxisZ, alongZ)), vector3::Scale(upAxis, lift)); };
    face({plankPoint(-plankHalfLength, -plankHalfWidth, -0.004), plankPoint(plankHalfLength, -plankHalfWidth, -0.004), plankPoint(-plankHalfLength, plankHalfWidth, -0.004), plankPoint(plankHalfLength, plankHalfWidth, -0.004)}, upAxis, barkColor);
    face({plankPoint(-plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(-plankHalfLength, -plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, -plankHalfWidth, -plankThickness)}, vector3::Scale(upAxis, -1), barkColor);
    for (const double sign : {-1.0, 1.0}) {
      if (sign > 0)
        face({plankPoint(-plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(-plankHalfLength, plankHalfWidth, -0.004), plankPoint(plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, plankHalfWidth, -0.004)}, vector3::Scale(sideAxisZ, sign), barkColor);
      else
        face({plankPoint(plankHalfLength, -plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, -plankHalfWidth, -0.004), plankPoint(-plankHalfLength, -plankHalfWidth, -plankThickness), plankPoint(-plankHalfLength, -plankHalfWidth, -0.004)}, vector3::Scale(sideAxisZ, sign), barkColor);
      if (sign > 0)
        face({plankPoint(plankHalfLength, -plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, -plankHalfWidth, -0.004), plankPoint(plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(plankHalfLength, plankHalfWidth, -0.004)}, vector3::Scale(sideAxisX, sign), barkColor);
      else
        face({plankPoint(-plankHalfLength, plankHalfWidth, -plankThickness), plankPoint(-plankHalfLength, plankHalfWidth, -0.004), plankPoint(-plankHalfLength, -plankHalfWidth, -plankThickness), plankPoint(-plankHalfLength, -plankHalfWidth, -0.004)}, vector3::Scale(sideAxisX, sign), barkColor);
    }
  }
  if (!support) return mesh;
  for (const auto& cap : support->caps) {
    const bool isWire = cap.kind == Support::Kind::Wire;
    tube(cap.hasDraw ? cap.draw0 : cap.start, cap.hasDraw ? cap.draw1 : cap.end, cap.radius, isWire ? metal : wood, isWire ? 4 : 8);
  }
  if (support->wall) {
    const double x = support->wall->x, wallHeight = support->wall->height, halfWidth = support->wall->width / 2, thickness = 0.12;
    const Color wallColor = LinRgb(0.62, 0.58, 0.52);
    face({Vec3{x, 0, -halfWidth}, Vec3{x, 0, halfWidth}, Vec3{x, wallHeight, -halfWidth}, Vec3{x, wallHeight, halfWidth}}, {-1, 0, 0}, wallColor);
    face({Vec3{x + thickness, 0, halfWidth}, Vec3{x + thickness, 0, -halfWidth}, Vec3{x + thickness, wallHeight, halfWidth}, Vec3{x + thickness, wallHeight, -halfWidth}}, {1, 0, 0}, wallColor);
    face({Vec3{x, wallHeight, -halfWidth}, Vec3{x, wallHeight, halfWidth}, Vec3{x + thickness, wallHeight, -halfWidth}, Vec3{x + thickness, wallHeight, halfWidth}}, {0, 1, 0}, wallColor);
  }
  return mesh;
}

namespace {
constexpr std::array<double, 5> STAGE_KNOTS = {0, 0.08, 0.34, 0.60, 0.82};
int SegmentIndex(const std::array<double, 5>& knots, double value) {
  const int segmentCount = 4;
  int i = 0;
  while (i < segmentCount - 1 && value > knots[i + 1]) i++;
  return i;
}
} // namespace

PlantYear ComputePlantYear(const Params& config) {
  PlantYear year{};
  year.bloomTime = config.bloomTime;
  year.ripeTime = js::Max(config.ripeTime, config.bloomTime + 0.02);
  const double floweringSpan = Clamp(config.floweringTime, 0.005, 1.6 * (year.ripeTime - year.bloomTime));
  year.stageTimes = {year.bloomTime - floweringSpan, year.bloomTime - 0.5 * floweringSpan, year.bloomTime, year.bloomTime + 0.5 * floweringSpan, year.ripeTime};
  year.rate = (0.82 - 0.34) / (year.ripeTime - year.bloomTime); // stages a year, bloom to ripe
  return year;
}
double PlantYear::yr(double stage) const {
  const auto& stageKnots = STAGE_KNOTS;
  const int i = SegmentIndex(stageKnots, stage);
  return stageTimes[i] + (stage - stageKnots[i]) * (stageTimes[i + 1] - stageTimes[i]) / (stageKnots[i + 1] - stageKnots[i]);
}
double PlantYear::stageAt(double yearTime) const {
  const auto& stageKnots = STAGE_KNOTS;
  const int i = SegmentIndex(stageTimes, yearTime);
  return Clamp(stageKnots[i] + (yearTime - stageTimes[i]) * (stageKnots[i + 1] - stageKnots[i]) / (stageTimes[i + 1] - stageTimes[i]), 0, 1);
}

} // namespace verdant
