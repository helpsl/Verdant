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

// Posts, wires and beams are capsules (a segment and a radius); the wall is a plane and
// the pod a sphere.
struct Support {
  enum class Kind : uint8_t { Post,
                              Wire,
                              Beam };
  struct Cap {
    Vec3 start{}, end{};
    double radius{};
    Kind kind{};
    double length{};
    Vec3 axis{};
    bool hasDraw = false; // drawn between draw0 and draw1 instead of a, b
    Vec3 draw0{}, draw1{};
  };
  struct Wall {
    double x, height, width;
  };
  struct Pod {
    double centerHeight, radius;
  };
  SupportKind mode{};
  std::vector<Cap> caps;
  std::optional<Wall> wall;
  std::optional<Pod> pod;
};

// null (no support) when supportMode is none
std::optional<Support> BuildSupport(const Params& config);

// The nearest support surface to p: distance (negative inside), outward normal, the
// closest surface point, and for a wire or beam its axis (climbers run along it). r is
// the capsule's radius; NaN for a wall or pod. wiresOnly: the nearest wire or beam (null
// without one).
struct Surface {
  double distance{};
  Vec3 normal{};
  Vec3 closest{};
  std::optional<Vec3> axis;
  double radius = js::NOT_A_NUMBER;
  std::optional<Vec3> roundAxis; // a post, beam or wire's (a capsule's) axis, about which a tendril can wind
  // a wire's or a beam's: how far along it the nearer end is (negative past it), the way to
  // that end, and whether no level wire or beam runs above it
  double toEnd = js::POSITIVE_INFINITY;
  Vec3 endward{};
  bool topWire = false;
};
std::optional<Surface> QuerySurface(const Vec3& p, const std::optional<Support>& support, bool wiresOnly = false);

// The support as shapes a viewer draws (scene props, static): posts, beams and wires as
// capsules, the wall and an epiphyte's substrate plank (substrateTilt) as boxes; colours
// linear RGB.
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
SupportShapes SupportPrimitives(const std::optional<Support>& support, const Params& config);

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
