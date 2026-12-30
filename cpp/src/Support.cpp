#include "Support.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace verdant {

namespace {
// upright enough to be climbed as a post, not run along as a wire or beam
constexpr double POST_UPRIGHT = 0.7;
// reach (m) with the caller's supports when support.reachM is null
constexpr double GIVEN_REACH = 0.3;

// a capsule's axis (one half axis, the others 0, a radius): its index, else -1
int CapsuleAxis(const Shape& shape) {
  if (shape.halfSpace || !(shape.radius > 0)) return -1;
  int axis = -1;
  for (int k = 0; k < 3; k++)
    if (shape.halfLengths[size_t(k)] > 0) {
      if (axis >= 0) return -1;
      axis = k;
    }
  return axis;
}
bool RunAlong(const Shape& shape, int axis) { return axis >= 0 && js::Abs(shape.axes[size_t(axis)][1]) < POST_UPRIGHT; }

// the shape's surface nearest p: its distance (negative in its solid), the normal out of the
// solid and the point
Surface SurfaceOf(const Vec3& point, const Shape& shape) {
  Surface surface;
  if (shape.halfSpace) {
    const double distance = vector3::Dot(vector3::Sub(point, shape.center), shape.axes[0]);
    surface = {distance, shape.axes[0], vector3::AddScaled(point, shape.axes[0], -distance)};
  } else {
    const Vec3 offset = vector3::Sub(point, shape.center);
    Vec3 local{}, clamped{}, closest = shape.center;
    bool within = true; // (inside the box itself: a box has three half lengths)
    for (size_t k = 0; k < 3; k++) {
      if (!(shape.halfLengths[k] > 0)) {
        within = false;
        continue;
      }
      local[k] = vector3::Dot(offset, shape.axes[k]);
      clamped[k] = Clamp(local[k], -shape.halfLengths[k], shape.halfLengths[k]);
      within = within && clamped[k] == local[k];
      closest = vector3::AddScaled(closest, shape.axes[k], clamped[k]);
    }
    if (!within) {
      const Vec3 away = vector3::Sub(point, closest);
      const double distance = vector3::Len(away);
      const Vec3 normal = distance > 1e-12 ? vector3::Scale(away, 1 / distance) : Vec3{0, 1, 0};
      surface = {distance - shape.radius, normal, vector3::AddScaled(closest, normal, shape.radius)};
    } else {
      // out through the nearest face
      size_t face = 0;
      for (size_t k = 1; k < 3; k++)
        if (shape.halfLengths[k] - js::Abs(local[k]) < shape.halfLengths[face] - js::Abs(local[face])) face = k;
      const double depth = shape.halfLengths[face] - js::Abs(local[face]) + shape.radius;
      const Vec3 normal = vector3::Scale(shape.axes[face], local[face] < 0 ? -1 : 1);
      surface = {-depth, normal, vector3::AddScaled(point, normal, depth)};
    }
  }
  if (shape.inside) {
    surface.distance = -surface.distance;
    surface.normal = vector3::Scale(surface.normal, -1);
  }
  return surface;
}

// the nearest kept shape's surface (bounds only: inside ones)
std::optional<Surface> NearestKept(const Vec3& point, const Support& support, bool boundsOnly) {
  std::optional<Surface> best;
  for (const Shape& shape : support.shapes) {
    if (!shape.kept || (boundsOnly && !shape.inside)) continue;
    const Surface surface = SurfaceOf(point, shape);
    if (!best || surface.distance < best->distance) best = surface;
  }
  return best;
}
} // namespace

void FinishSupport(Support& support) {
  support.climbed = support.kept = support.bounded = false;
  support.topWireY = -js::POSITIVE_INFINITY;
  for (const Shape& shape : support.shapes) {
    support.climbed = support.climbed || shape.climbed;
    support.kept = support.kept || shape.kept;
    support.bounded = support.bounded || (shape.kept && shape.inside);
    const int axis = CapsuleAxis(shape);
    if (shape.climbed && RunAlong(shape, axis) && js::Abs(shape.axes[size_t(axis)][1]) < 0.5) support.topWireY = js::Max(support.topWireY, shape.center[1]);
  }
}

std::optional<Support> BuildSupport(const Params& config, const ParamLists& lists) {
  Support support;
  const SupportKind kind = config.supportMode;
  const double height = js::Max(0.2, config.supportHeight), off = config.supportOffset, span = js::Max(0.2, config.supportSpan);
  const double gap = js::Max(0.05, config.supportWireSpacing), post = js::Max(0.004, config.supportRadius), wire = 0.003;
  const Vec3 wood = HexRgb(config.supportColor.view()), metal = LinRgb(0.56, 0.57, 0.59);
  // a built-in prop: climbed, kept out of, drawn (as the caller's supports, but drawn)
  auto box = [&](const Vec3& center, const std::array<Vec3, 3>& axes, const Vec3& halfLengths, double radius, const Vec3& color) {
    support.shapes.push_back({center, axes, halfLengths, radius, false, true, true, false, true, color});
  };
  auto capsule = [&](const Vec3& start, const Vec3& end, double radius, const Vec3& color) {
    const Vec3 segment = vector3::Sub(end, start);
    const double length = vector3::Len(segment);
    box(vector3::Lerp(start, end, 0.5), {vector3::Scale(segment, 1 / js::Max(1e-9, length)), Vec3{}, Vec3{}}, {length / 2, 0, 0}, radius, color);
  };
  if (kind == SupportKind::Pillar) {
    capsule({0.35, 0, 0}, {0.35, 4.5, 0}, 0.22, wood);
  } else if (kind == SupportKind::Stake) {
    capsule({off, 0, 0}, {off, height, 0}, post, wood);
  } else if (kind == SupportKind::Trellis || kind == SupportKind::Mesh) {
    // two posts in the plane x = supportOffset, wires strung between them; a mesh adds
    // upright wires (a fence or netting)
    const double startZ = -span / 2, endZ = span / 2;
    capsule({off, 0, startZ}, {off, height, startZ}, post, wood);
    capsule({off, 0, endZ}, {off, height, endZ}, post, wood);
    for (double y = js::Min(height, config.supportWireStart); y <= height + 1e-6; y += gap) capsule({off, y, startZ}, {off, y, endZ}, wire, metal);
    if (kind == SupportKind::Mesh)
      for (double z = startZ + gap; z < endZ - 1e-6; z += gap) capsule({off, 0, z}, {off, height, z}, wire, metal);
  } else if (kind == SupportKind::Pergola) {
    // four posts round the plant, a frame on top and rafters across it
    const double halfSpan = span / 2;
    const double corners[4][2] = {{-halfSpan, -halfSpan}, {halfSpan, -halfSpan}, {halfSpan, halfSpan}, {-halfSpan, halfSpan}};
    for (const auto& corner : corners) capsule({corner[0], 0, corner[1]}, {corner[0], height, corner[1]}, post, wood);
    for (int k = 0; k < 4; k++) capsule({corners[k][0], height, corners[k][1]}, {corners[(k + 1) % 4][0], height, corners[(k + 1) % 4][1]}, post * 0.8, wood);
    for (double z = -halfSpan + gap; z < halfSpan - 1e-6; z += gap) capsule({-halfSpan, height, z}, {halfSpan, height, z}, post * 0.5, wood);
  } else if (kind == SupportKind::Wall) {
    // its face at x = supportOffset, 4.5 m high, 5 m wide, 0.12 m thick
    box({off + 0.06, 2.25, 0}, {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}, {0.06, 2.25, 2.5}, 0, LinRgb(0.62, 0.58, 0.52));
  } else if (kind == SupportKind::Pod) {
    // a ball the plant grows inside, climbs and is kept inside (not drawn)
    support.shapes.push_back({{0, 2.2, 0}, {}, {}, 2.2, false, true, true, true, false, {}});
  }
  // an epiphyte's substrate: a plank of bark, its top face the tilted plane the plant grows from (drawn only)
  const double tilt = DegreesToRadians(js::OrElse(config.substrateTilt, 0));
  if (tilt > 0.01) {
    const Vec3 upAxis = {js::Sin(tilt), js::Cos(tilt), 0}, sideAxisX = {js::Cos(tilt), -js::Sin(tilt), 0};
    const double plankTop = -0.004, plankBottom = -0.03;
    support.shapes.push_back({vector3::Scale(upAxis, (plankTop + plankBottom) / 2), {sideAxisX, upAxis, Vec3{0, 0, 1}}, {0.3, (plankTop - plankBottom) / 2, 0.11}, 0, false, false, false, false, true, wood});
  }
  // the caller's: supports climbed and kept out of, obstacles kept out of, bounds kept inside
  const bool given = !lists.supportPrimitives.empty() || !lists.supportHalfSpaces.empty();
  auto add = [&](const std::vector<Primitive>& primitives, const std::vector<HalfSpace>& halfSpaces, bool climbed, bool inside) {
    for (const Primitive& primitive : primitives) {
      Shape shape{{primitive.center[0], primitive.center[1], primitive.center[2]}, {}, {}, js::Max(0, primitive.radiusM), false, climbed, true, inside, false, {}};
      for (size_t k = 0; k < 3; k++) {
        const Vec3 halfAxis = {primitive.halfAxes[k][0], primitive.halfAxes[k][1], primitive.halfAxes[k][2]};
        shape.halfLengths[k] = vector3::Len(halfAxis);
        shape.axes[k] = shape.halfLengths[k] > 1e-12 ? vector3::Scale(halfAxis, 1 / shape.halfLengths[k]) : Vec3{};
        if (!(shape.halfLengths[k] > 1e-12)) shape.halfLengths[k] = 0;
      }
      support.shapes.push_back(shape);
    }
    for (const HalfSpace& halfSpace : halfSpaces) {
      const Vec3 normal = {halfSpace.normal[0], halfSpace.normal[1], halfSpace.normal[2]};
      if (!(vector3::Len(normal) > 1e-12)) continue;
      support.shapes.push_back({{halfSpace.point[0], halfSpace.point[1], halfSpace.point[2]}, {vector3::Norm(normal), Vec3{}, Vec3{}}, {}, 0, true, climbed, true, inside, false, {}});
    }
  };
  add(lists.supportPrimitives, lists.supportHalfSpaces, true, false);
  add(lists.obstaclePrimitives, lists.obstacleHalfSpaces, false, false);
  add(lists.boundPrimitives, lists.boundHalfSpaces, false, true);
  if (support.shapes.empty()) return std::nullopt;
  support.reach = !IsNull(config.supportReach) ? config.supportReach : given ? GIVEN_REACH
                                                                             : js::POSITIVE_INFINITY;
  FinishSupport(support);
  return support;
}

std::optional<Surface> QuerySurface(const Vec3& point, const std::optional<Support>& support, bool wiresOnly) {
  if (!support || !support->climbed) return std::nullopt;
  std::optional<Surface> best;
  for (const Shape& shape : support->shapes) {
    if (!shape.climbed) continue;
    const int axis = CapsuleAxis(shape);
    const bool runAlong = RunAlong(shape, axis);
    if (wiresOnly && !runAlong) continue;
    Surface surface = SurfaceOf(point, shape);
    if (best && surface.distance >= best->distance) continue;
    if (axis >= 0) {
      const Vec3& direction = shape.axes[size_t(axis)];
      surface.roundAxis = direction;
      surface.radius = shape.radius;
      if (runAlong) {
        const double along = vector3::Dot(vector3::Sub(point, shape.center), direction), half = shape.halfLengths[size_t(axis)];
        surface.axis = direction;
        surface.toEnd = half - js::Abs(along);
        surface.endward = along < 0 ? vector3::Scale(direction, -1) : direction;
        surface.topWire = js::Abs(direction[1]) < 0.5 && shape.center[1] >= support->topWireY - 1e-6;
      }
    }
    best = surface;
  }
  return best;
}

double FirstContact(const Vec3& a, const Vec3& b, const std::optional<Support>& support, double clearance) {
  const double length = vector3::Len(vector3::Sub(b, a));
  if (!support || !support->kept || length < 1e-12) return 1;
  // (each step no longer than the clearance found there: it cannot pass a shape by)
  double travelled = 0;
  for (int step = 0; step < 64 && travelled < length; step++) {
    const std::optional<Surface> surface = NearestKept(vector3::Lerp(a, b, travelled / length), *support, false);
    if (!surface) return 1;
    const double free = surface->distance - clearance;
    if (free < 1e-5) return travelled / length;
    travelled += free;
  }
  return travelled >= length ? 1 : travelled / length;
}

bool KeepOut(Vec3& p, const std::optional<Support>& support, double clearance) {
  if (!support || !support->kept) return true;
  for (int pass = 0; pass < 8; pass++) {
    const std::optional<Surface> surface = NearestKept(p, *support, false);
    if (!surface || surface->distance >= clearance - 1e-9) return true;
    p = vector3::AddScaled(surface->closest, surface->normal, clearance);
  }
  return false;
}

bool Inside(const Vec3& p, const std::optional<Support>& support) {
  if (!support || !support->bounded) return true;
  const std::optional<Surface> surface = NearestKept(p, *support, true);
  return !surface || surface->distance >= -1e-9;
}

SupportShapes DrawnSupport(const std::optional<Support>& support) {
  SupportShapes shapes;
  if (!support) return shapes;
  for (const Shape& shape : support->shapes) {
    if (!shape.drawn) continue;
    const int axis = CapsuleAxis(shape);
    if (axis >= 0) {
      const Vec3 half = vector3::Scale(shape.axes[size_t(axis)], shape.halfLengths[size_t(axis)]);
      shapes.capsules.push_back({vector3::Sub(shape.center, half), vector3::Add(shape.center, half), shape.radius, shape.color});
    } else
      shapes.boxes.push_back({shape.center, {vector3::Scale(shape.axes[0], shape.halfLengths[0]), vector3::Scale(shape.axes[1], shape.halfLengths[1]), vector3::Scale(shape.axes[2], shape.halfLengths[2])}, shape.color});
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
