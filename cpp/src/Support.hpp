// Supports a plant leans on, climbs or is tied to, and the plant's year.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"

namespace verdant {

// The shapes the plant meets: environment.support's, obstacles' and bounds' primitives and
// half-spaces, and the built-in support kinds (support.kind), made of the same. Each is a box
// swept by a ball (centre ± a share of each half axis, then within radius: a box, a capsule
// with one half axis, a ball with none) or a half-space (behind the plane through center,
// axes[0] its normal), with its roles: climbed (a support: climbed and held), kept (every axis
// kept out of it, or with inside kept inside it: a bound, whose solid is all outside it, and
// which every leaf, flower, fruit and organ above the ground keeps inside too), drawn (a
// built-in prop, in color).
struct Shape {
  Vec3 center{};
  std::array<Vec3, 3> axes{}; // unit directions (one with no half length: unused)
  Vec3 halfLengths{};
  double radius = 0;
  bool halfSpace = false, climbed = false, kept = false, inside = false, drawn = false;
  Vec3 color{};
};

struct Support {
  std::vector<Shape> shapes;
  // how far (m) an axis held by it may grow from it (support.reachM); infinite: no limit
  double reach = js::POSITIVE_INFINITY;
  // (the height of the highest level wire or beam; any climbed, kept, kept inside)
  double topWireY = -js::POSITIVE_INFINITY;
  bool climbed = false, kept = false, bounded = false;
};

// null when there are no shapes (support.kind None, no lists, no epiphyte plank)
std::optional<Support> BuildSupport(const Params& config, const ParamLists& lists);
// the flags and top wire from the shapes (after BuildSupport or reading a form)
void FinishSupport(Support& support);

// The nearest climbed surface to p: distance (negative inside), outward normal, the closest
// surface point, and for a capsule its radius and axis, about which a tendril can wind (NaN and
// none for another shape). A capsule lying more than 45° off upright is a wire or beam
// climbers run along (axis): how far along it the nearer end is (negative past it), the way to
// that end, and whether no level wire or beam runs above it. wiresOnly: the nearest wire or
// beam (null without one).
struct Surface {
  double distance{};
  Vec3 normal{};
  Vec3 closest{};
  std::optional<Vec3> axis;
  double radius = js::NOT_A_NUMBER;
  std::optional<Vec3> roundAxis;
  double toEnd = js::POSITIVE_INFINITY;
  Vec3 endward{};
  bool topWire = false;
};
std::optional<Surface> QuerySurface(const Vec3& p, const std::optional<Support>& support, bool wiresOnly = false);

// The kept shapes, for an axis clearance (its radius) thick. FirstContact: the share of the way
// from a to b where the axis first comes within clearance of one (1: it doesn't), by sphere
// tracing. KeepOut: p pushed out of every one (inside every bound) to clearance off it; false
// if it could not be. KeepInside: the same for the bounds alone. BoundsRoom: how far p lies
// inside every bound (negative outside one; infinite with none). Inside: whether p is inside
// every bound (true with none).
double FirstContact(const Vec3& a, const Vec3& b, const std::optional<Support>& support, double clearance);
bool KeepOut(Vec3& p, const std::optional<Support>& support, double clearance);
bool KeepInside(Vec3& p, const std::optional<Support>& support, double clearance);
double BoundsRoom(const Vec3& p, const std::optional<Support>& support);
bool Inside(const Vec3& p, const std::optional<Support>& support);
// The stretch of center + t direction, t in -half .. half, whose ball `radius` round each point
// lies inside every bound (the ground none: a point nearer it taken as up off it by radius):
// [low, high], null where none does; -half .. half with no bounds.
std::optional<std::array<double, 2>> BoundsSpan(const Vec3& center, const Vec3& direction, double half, double radius, const std::optional<Support>& support);

// A path kept inside the bounds, a tube `radius` thick round it (a tendril, a runner): its base
// moved in first if it has less room than that; then, where the path leaves them, turned about
// its base, its length kept, by the least angle that keeps it inside, else shrunk toward its
// base as little as will. Near a base with little room, the room the base has and a share of
// the way from it is enough (the path leaves the bound at a slope); points under the ground
// (height along up below 0) are the ground's, and none is turned lower than the ground or
// the base. Nothing changes with no bounds; false if nothing moved.
bool KeepPathInside(std::vector<Vec3>& points, double radius, const Vec3& up, const std::optional<Support>& support);

// The drawn shapes (scene props, static): capsules and boxes, colours linear RGB.
struct SupportShapes {
  struct Capsule {
    Vec3 start, end;
    double radius;
    Vec3 color;
  };
  struct Box {
    Vec3 center;
    std::array<Vec3, 3> halfAxes;
    Vec3 color;
  };
  std::vector<Capsule> capsules;
  std::vector<Box> boxes;
};
SupportShapes DrawnSupport(const std::optional<Support>& support);

// The plant's year: the stages (stalk 0, bud 0.08, full bloom 0.34, wilted 0.60,
// ripe 0.82) put on the year by the growth dates, piecewise. yr(stage) is a stage's time
// in this year's cycle, stageAt(t) its inverse, spread(stageOffset) a site's own offset
// (phenologySpread, in stages) as a time shift.
struct PlantYear {
  double bloomTime, ripeTime, rate;
  std::array<double, 5> stageTimes;
  double yr(double st) const;
  double stageAt(double yearTime) const;
  double spread(double stageOffset) const { return stageOffset / rate; }
};
PlantYear ComputePlantYear(const Params& config);

} // namespace verdant
