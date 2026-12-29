#include "Support.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include <array>
#include <cstddef>
#include <optional>

namespace verdant {

namespace {
// upright enough to be climbed as a post, not run along as a beam
constexpr double POST_UPRIGHT = 0.7;
// reach (m) for a Given support when support.reachM is null
constexpr double GIVEN_REACH = 0.3;
} // namespace

std::optional<Support> BuildSupport(const Params& config, const ParamLists& lists) {
  const SupportKind mode = config.supportMode;
  if (mode == SupportKind::None) return std::nullopt;
  Support support{mode, {}, std::nullopt, std::nullopt, {}};
  support.reach = !IsNull(config.supportReach) ? config.supportReach : mode == SupportKind::Given ? GIVEN_REACH
                                                                                                  : js::POSITIVE_INFINITY;
  const double height = js::Max(0.2, config.supportHeight), off = config.supportOffset, span = js::Max(0.2, config.supportSpan);
  const double gap = js::Max(0.05, config.supportWireSpacing), post = js::Max(0.004, config.supportRadius), wire = 0.003;
  using CapKind = Support::Kind;
  auto cap = [&](const Vec3& start, const Vec3& end, double radius, CapKind kind) -> Support::Cap& {
    const Vec3 segment = vector3::Sub(end, start);
    const double length = vector3::Len(segment);
    support.caps.push_back({start, end, radius, kind, length, vector3::Scale(segment, 1 / js::Max(1e-9, length))});
    return support.caps.back();
  };
  if (mode == SupportKind::Pillar) {
    // an unbounded column (drawn to 4.5 m)
    Support::Cap& pillar = cap({0.35, -100, 0}, {0.35, 100, 0}, 0.22, CapKind::Post);
    pillar.hasDraw = true;
    pillar.draw0 = {0.35, 0, 0};
    pillar.draw1 = {0.35, 4.5, 0};
  } else if (mode == SupportKind::Stake) {
    cap({off, 0, 0}, {off, height, 0}, post, CapKind::Post);
  } else if (mode == SupportKind::Trellis || mode == SupportKind::Mesh) {
    // two posts in the plane x = supportOffset, wires strung between them; a mesh adds
    // vertical wires (a fence or netting)
    const double startZ = -span / 2, endZ = span / 2;
    cap({off, 0, startZ}, {off, height, startZ}, post, CapKind::Post);
    cap({off, 0, endZ}, {off, height, endZ}, post, CapKind::Post);
    for (double y = js::Min(height, config.supportWireStart); y <= height + 1e-6; y += gap) cap({off, y, startZ}, {off, y, endZ}, wire, CapKind::Wire);
    if (mode == SupportKind::Mesh)
      for (double z = startZ + gap; z < endZ - 1e-6; z += gap) cap({off, 0, z}, {off, height, z}, wire, CapKind::Wire);
  } else if (mode == SupportKind::Pergola) {
    // four posts round the plant, a frame on top and rafters across it
    const double halfSpan = span / 2;
    const double corners[4][2] = {{-halfSpan, -halfSpan}, {halfSpan, -halfSpan}, {halfSpan, halfSpan}, {-halfSpan, halfSpan}};
    for (const auto& corner : corners) cap({corner[0], 0, corner[1]}, {corner[0], height, corner[1]}, post, CapKind::Post);
    for (int k = 0; k < 4; k++) {
      const double* startCorner = corners[k];
      const double* endCorner = corners[(k + 1) % 4];
      cap({startCorner[0], height, startCorner[1]}, {endCorner[0], height, endCorner[1]}, post * 0.8, CapKind::Beam);
    }
    for (double z = -halfSpan + gap; z < halfSpan - 1e-6; z += gap) cap({-halfSpan, height, z}, {halfSpan, height, z}, post * 0.5, CapKind::Beam);
  } else if (mode == SupportKind::Wall) {
    support.wall = Support::Wall{off, 4.5, 5}; // its face at x = supportOffset
  } else if (mode == SupportKind::Pod) {
    support.pod = Support::Pod{2.2, 2.2};
  } else if (mode == SupportKind::Given) {
    for (const GivenCapsule& given : lists.givenCapsules) {
      const Vec3 start = {given.start[0], given.start[1], given.start[2]}, end = {given.end[0], given.end[1], given.end[2]};
      const Vec3 segment = vector3::Sub(end, start);
      const double length = vector3::Len(segment);
      cap(start, end, given.radius, length > 1e-9 && js::Abs(segment[1]) < POST_UPRIGHT * length ? CapKind::Beam : CapKind::Post);
    }
    for (const GivenBox& given : lists.givenBoxes) {
      Support::Box box{{given.center[0], given.center[1], given.center[2]}, {}, {}};
      for (size_t k = 0; k < 3; k++) {
        const Vec3 halfAxis = {given.halfAxes[k][0], given.halfAxes[k][1], given.halfAxes[k][2]};
        box.halfLengths[k] = vector3::Len(halfAxis);
        box.axes[k] = box.halfLengths[k] > 1e-12 ? vector3::Scale(halfAxis, 1 / box.halfLengths[k]) : Vec3{0, 0, 0};
      }
      support.boxes.push_back(box);
    }
  }
  return support;
}

namespace {
// the box's surface nearest p: its distance (negative inside), outward normal and point
Surface BoxSurface(const Vec3& point, const Support::Box& box) {
  const Vec3 offset = vector3::Sub(point, box.center);
  Vec3 local{}, clamped{};
  bool inside = true;
  for (size_t k = 0; k < 3; k++) {
    local[k] = vector3::Dot(offset, box.axes[k]);
    clamped[k] = Clamp(local[k], -box.halfLengths[k], box.halfLengths[k]);
    inside = inside && clamped[k] == local[k];
  }
  if (!inside) {
    Vec3 closest = box.center;
    for (size_t k = 0; k < 3; k++) closest = vector3::AddScaled(closest, box.axes[k], clamped[k]);
    const Vec3 away = vector3::Sub(point, closest);
    const double distance = vector3::Len(away);
    return Surface{distance, distance > 1e-12 ? vector3::Scale(away, 1 / distance) : box.axes[1], closest};
  }
  // inside: out through the nearest face
  size_t face = 0;
  for (size_t k = 1; k < 3; k++)
    if (box.halfLengths[k] - js::Abs(local[k]) < box.halfLengths[face] - js::Abs(local[face])) face = k;
  const double side = local[face] < 0 ? -1 : 1, depth = box.halfLengths[face] - js::Abs(local[face]);
  const Vec3 normal = vector3::Scale(box.axes[face], side);
  return Surface{-depth, normal, vector3::AddScaled(point, normal, depth)};
}
} // namespace

std::optional<Surface> QuerySurface(const Vec3& point, const std::optional<Support>& support, bool wiresOnly) {
  if (!support) return std::nullopt;
  const Support& structure = *support;
  if (structure.wall && !wiresOnly) {
    // the wall as drawn: a face h tall and w wide, 0.12 thick; past its top or ends the
    // nearest point is on its edge (shoots don't cling to the air above it)
    const double wallX = structure.wall->x, clampedY = Clamp(point[1], 0, structure.wall->height), clampedZ = Clamp(point[2], -structure.wall->width / 2, structure.wall->width / 2);
    if (clampedY == point[1] && clampedZ == point[2]) return Surface{wallX - point[0], {-1, 0, 0}, {wallX, point[1], point[2]}};
    const Vec3 closest = {Clamp(point[0], wallX, wallX + 0.12), clampedY, clampedZ}, offset = vector3::Sub(point, closest);
    const double distance = vector3::Len(offset);
    return Surface{distance, distance > 1e-6 ? vector3::Scale(offset, 1 / distance) : Vec3{0, 1, 0}, closest};
  }
  if (structure.pod && !wiresOnly) {
    const double centerY = structure.pod->centerHeight, podRadius = structure.pod->radius;
    const Vec3 offset = {point[0], point[1] - centerY, point[2]};
    const double distance = js::OrElse(vector3::Len(offset), 1e-5);
    const Vec3 normal = vector3::Scale(offset, -1 / distance);
    return Surface{podRadius - distance, normal, {offset[0] / distance * podRadius, centerY + offset[1] / distance * podRadius, offset[2] / distance * podRadius}};
  }
  std::optional<Surface> best;
  // (the highest level wire)
  double topWireY = -js::POSITIVE_INFINITY;
  for (const auto& cap : structure.caps)
    if (cap.kind != Support::Kind::Post && js::Abs(cap.axis[1]) < 0.5) topWireY = js::Max(topWireY, cap.start[1]);
  for (const auto& cap : structure.caps) {
    if (wiresOnly && cap.kind == Support::Kind::Post) continue;
    const double along = vector3::Dot(vector3::Sub(point, cap.start), cap.axis), alongAxis = Clamp(along, 0, cap.length);
    const Vec3 nearest = vector3::AddScaled(cap.start, cap.axis, alongAxis), offset = vector3::Sub(point, nearest);
    const double axisDistance = vector3::Len(offset), distance = axisDistance - cap.radius;
    if (best && distance >= best->distance) continue;
    const Vec3 normal = axisDistance > 1e-6 ? vector3::Scale(offset, 1 / axisDistance) : Vec3{1, 0, 0};
    Surface surface{distance, normal, vector3::AddScaled(nearest, normal, cap.radius)};
    if (cap.kind != Support::Kind::Post) surface.axis = cap.axis;
    surface.roundAxis = cap.axis;
    surface.radius = cap.radius;
    if (cap.kind != Support::Kind::Post) {
      surface.toEnd = js::Min(along, cap.length - along);
      surface.endward = along < cap.length / 2 ? vector3::Scale(cap.axis, -1) : cap.axis;
      surface.topWire = js::Abs(cap.axis[1]) < 0.5 && cap.start[1] >= topWireY - 1e-6;
    }
    best = surface;
  }
  if (!wiresOnly)
    for (const Support::Box& box : structure.boxes) {
      const Surface surface = BoxSurface(point, box);
      if (!best || surface.distance < best->distance) best = surface;
    }
  return best;
}

double FirstContact(const Vec3& a, const Vec3& b, const std::optional<Support>& support, double clearance) {
  const double length = vector3::Len(vector3::Sub(b, a));
  if (length < 1e-12) return 1;
  // (each step no longer than the clearance found there: it cannot pass a shape by)
  double travelled = 0;
  for (int step = 0; step < 64 && travelled < length; step++) {
    const std::optional<Surface> surface = QuerySurface(vector3::Lerp(a, b, travelled / length), support);
    if (!surface) return 1;
    const double free = surface->distance - clearance;
    if (free < 1e-5) return travelled / length;
    travelled += free;
  }
  return travelled >= length ? 1 : travelled / length;
}

bool KeepOut(Vec3& p, const std::optional<Support>& support, double clearance) {
  for (int pass = 0; pass < 8; pass++) {
    const std::optional<Surface> surface = QuerySurface(p, support);
    if (!surface || surface->distance >= clearance - 1e-9) return true;
    p = vector3::AddScaled(surface->closest, surface->normal, clearance);
  }
  return false;
}

SupportShapes SupportPrimitives(const std::optional<Support>& support, const Params& config) {
  SupportShapes shapes;
  const Vec3 wood = HexRgb(config.supportColor.view()), metal = LinRgb(0.56, 0.57, 0.59);
  // an epiphyte's substrate: a plank of bark, its top face the tilted plane the plant grows from
  const double tilt = DegreesToRadians(js::OrElse(config.substrateTilt, 0));
  if (tilt > 0.01) {
    const Vec3 upAxis = {js::Sin(tilt), js::Cos(tilt), 0}, sideAxisX = {js::Cos(tilt), -js::Sin(tilt), 0}, sideAxisZ = {0, 0, 1};
    const double plankHalfLength = 0.3, plankHalfWidth = 0.11, plankTop = -0.004, plankBottom = -0.03;
    shapes.boxes.push_back({vector3::Scale(upAxis, (plankTop + plankBottom) / 2),
                            {vector3::Scale(sideAxisX, plankHalfLength), vector3::Scale(upAxis, (plankTop - plankBottom) / 2), vector3::Scale(sideAxisZ, plankHalfWidth)},
                            wood});
  }
  // (a Given support is the caller's, who draws it)
  if (!support || support->mode == SupportKind::Given) return shapes;
  for (const Support::Cap& cap : support->caps)
    shapes.capsules.push_back({cap.hasDraw ? cap.draw0 : cap.start, cap.hasDraw ? cap.draw1 : cap.end, cap.radius, cap.kind == Support::Kind::Wire ? metal : wood});
  if (support->wall) {
    const double thickness = 0.12;
    shapes.boxes.push_back({{support->wall->x + thickness / 2, support->wall->height / 2, 0},
                            {Vec3{thickness / 2, 0, 0}, Vec3{0, support->wall->height / 2, 0}, Vec3{0, 0, support->wall->width / 2}},
                            LinRgb(0.62, 0.58, 0.52)});
  }
  return shapes;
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
