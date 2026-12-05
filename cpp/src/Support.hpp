// Supports a plant leans on, climbs or is tied to (src/verdant-core.js buildSupport,
// querySurface, supportMesh), and the plant's year (plantYear).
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
    Vec3 a, b;
    double r;
    Kind kind;
    double len;
    Vec3 ax;
    bool hasDraw = false; // drawn between draw0 and draw1 instead of a, b
    Vec3 draw0{}, draw1{};
  };
  struct Wall {
    double x, h, w;
  };
  struct Pod {
    double cy, radius;
  };
  SupportMode mode;
  std::vector<Cap> caps;
  std::optional<Wall> wall;
  std::optional<Pod> pod;
};

// null (no support) when supportMode is none
std::optional<Support> BuildSupport(const Params& cfg);

// The nearest support surface to p: distance (negative inside), outward normal, the
// closest surface point, and for a wire or beam its axis (climbers run along it). r is
// the capsule's radius; a wall or pod has none (NaN: the JavaScript's undefined).
struct Surface {
  double dist;
  Vec3 normal;
  Vec3 closest;
  std::optional<Vec3> axis;
  double r = js::NOT_A_NUMBER;
};
std::optional<Surface> QuerySurface(const Vec3& p, const std::optional<Support>& support);

// The support as a mesh of its own: posts, beams and wires as tubes, the wall as a slab,
// and an epiphyte's substrate plank (substrateTilt). Static: no wind.
MeshBuf SupportMesh(const std::optional<Support>& support, const Params& cfg);

// ---------------------------------------------------------------------------------
// The plant's year: the old stages (stalk 0, bud 0.08, full bloom 0.34, wilted 0.60,
// ripe 0.82) put on the year by the growth dates, piecewise. yr(stage) is a stage's time
// in this year's cycle, stageAt(t) its inverse, spread(dph) a site's own offset
// (phenologySpread, in stages) as a time shift.
struct PlantYear {
  double bloomT, ripeT, rate;
  std::array<double, 5> stageTimes;
  double yr(double st) const;
  double stageAt(double t) const;
  double spread(double dph) const { return dph / rate; }
};
PlantYear ComputePlantYear(const Params& cfg);

} // namespace verdant
