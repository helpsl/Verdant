// Parametric organs (docs/parametric-organs.md). An organ set holds each organ's inputs as
// a + b x in the age fraction x; evaluated at any x it is the mesh a build at that age
// makes.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

// A set's light field over the plant's growth: snapshots of the foliage's cells, and the
// intervals between them (a and b: snapshot indices), linearly between.
struct LightKeys {
  double fieldExtent = 1;
  int cellsPerSide = 1;
  double extinction = 0;            // extinction
  Vec3 sunDirection{0, 1, 0};       // to the sun
  std::vector<LightSample> samples; // the lights over their paths (Lighting); none: the sun alone
  std::vector<Vec3> sky;            // the sky's directions
  double skyFraction = 0, end = 1;
  std::vector<std::vector<float>> snaps;
  int last = 0; // the snapshot at the age
  struct Interval {
    double startAge, endAge;
    int fromSnapshot, toSnapshot;
  };
  std::vector<Interval> intervals;
};

// A crown's trunk, every node it will grow (time, frame, radius, occlusion), its tip's radius and
// the age it is built to.
struct CrownAnchor {
  std::vector<double> times, radius, occlusion;
  std::vector<Vec3> position, direction, normal, wind;
  double tipRadius = 0, upTo = 1;
};

using LinearInAge = std::array<double, 2>; // a + b x

// Where an instance or organ came from ('N' seed ':' m, 'J' seed ':' i ':' k, 'L' seed ':'
// i, 'L' seed ':' i 's'): an organ's identity across builds of one plant at different ages
// (its key: the tag '@' the placements under it before it).
struct InstTag {
  char kind = 0;
  uint8_t count = 0; // numbers in v
  bool spur = false;
  std::array<double, 3> values{};
};
struct OrganKey {
  InstTag tag;
  int placeIndex = 0;
}; // (placeIndex -1: no '@': a tendril's, 'T' seed ':' i)

struct OrganSheath {
  LinearInAge length{};
  double radiusScale{};
  Color color;
};

// a flower or fruit stalk: a quadratic Bézier (StalkMesh), or an inflorescence's axis through
// its points with a radius at each (StalkPathMesh; start and end its first and last); its sway
// from its site's and its growth from its origin. A Bézier stalk is drawn from `from` to `to`
// along it (a stretch: the stub an unset flower leaves, closedEnd, or the part that falls with
// it); an axis is drawn whole, its tip closed
struct StalkShape {
  Vec3 start{}, control{}, end{};
  double startRadius = 0, endRadius = 0;
  int segments = 5;
  std::optional<MeshBuffer::Anchor> anchor;
  std::optional<Vec3> origin;
  double from = 0, to = 1;
  bool closedEnd = false;
  std::vector<Vec3> path;
  std::vector<double> pathRadii;
};

struct Organ {
  // a blade (or frond)
  std::array<Vec3, 2> base{};
  Vec3 direction{}, side{};
  LinearInAge length{};
  double aspect = 0, arch = 0, camber = 0, ruffle = 0, petioleRatio = 0;
  Vec3 wind{};
  double order = 0, tint = 1;
  Color color;
  double light = 1, phase = 0;
  std::optional<Timeline> timeline;
  bool hasDraws = false;
  std::vector<double> draws;
  struct Crown {
    double azimuth, pitch;
    double drop = 0; // below the tip, × the leaf's length
  };
  std::optional<Crown> crown;
  std::optional<OrganSheath> sheath;
  std::optional<LinearInAge> life;
  Vec3 radialOffset{};
  bool hasRadiusKeys = false, hasLightKeys = false, hasBend = false;
  std::vector<double> radiusKeys, lightKeys, bend;
  double furl = 0, wilt = 0, leafAge = 0;
  // a tendril (direction, length, color, wind, order too)
  Vec3 position{}, radial{};
  double coils = 0, radius = 0, occlusion = 1;
  // a stolon (position, radial, side, length, radius, color too): its run when grown out
  double fullRun = 0;
  // a crown frond's layout (each pinna's blade grid: pair, side, sub-pinna, its side, rows, columns)
  std::vector<std::array<int, 6>> layout;
  std::optional<StalkShape> stalk;
  int32_t car = -1;            // its carrier (Grower::carOf); -1: none
  double attachPoint = -1;     // the tube point it moves with in the wind (a stalk's or tendril's; Grower::attachStalks); -1: none
  std::optional<OrganKey> key; // an axis leaf's
};

enum class OrganKind : uint8_t { Blade,
                                 Frond,
                                 Linear,
                                 Tendril,
                                 Stolon,
                                 Stalk };

struct OrganSet {
  OrganKind kind = OrganKind::Blade;
  double years = 1, age = 1;
  bool gpu = false, axis = false, reproductive = false; // reproductive: its material (else leaves)
  int rows = 0, columns = 0;
  Params blade; // the leaf settings
  struct Derived {
    double peakPow = 1, vFoldAngle = 0;
    Color variegationColor, abaxialColor, stipeColor;
  };
  Derived derived;
  double initialCoil = 0, coilRows = 0;
  struct Scene {
    double gravityScale = 1;
    Vec3 gravityDirection{0, -1, 0}, upAxis{0, 1, 0};
    double waterY = 0, floor = 0;
    std::optional<Support> support; // a tendril set's
  };
  Scene scene;
  std::optional<CrownAnchor> anchor;
  const LightKeys* light = nullptr; // owned by the plant (crowns share one)
  bool hasLightKeyTimes = false;
  std::vector<double> lightKeyTimes;
  std::vector<Organ> organs;
  // a linear set: its mesh at x = 1 and each vertex's rate
  MeshBuffer mesh;
  std::vector<double> rate;
  // a rosette frond set's layout (as Organ::layout)
  std::vector<std::array<int, 6>> layout;

  // the light field at the last x asked (CrownField)
  mutable double fieldX = js::NOT_A_NUMBER;
  mutable std::optional<FoliageLight> field;
};

// A frond's hooks (the layout's record)
struct OrganHooks {
  FnRef<void(int, int, int, int)> onPinna;
  FnRef<void(double, int, int)> onBlade;
};

struct TipFrame {
  Vec3 position, direction, normal, wind;
};
TipFrame CrownTip(const CrownAnchor& an, double ageFraction);
const FoliageLight& CrownField(const OrganSet& organSet, double ageFraction);
double LightThrough(const LightKeys& lightKeys, const FoliageLight& foliageLight, const Vec3& p);
std::vector<NodeFrame> CrownTrunk(const CrownAnchor& an, double ageFraction);
double KeyedLight(const OrganSet& organSet, const std::vector<double>& lightKeys, double ageFraction);
Vec3 OrganBase(const OrganSet& organSet, const Organ& o, double ageFraction);
double OrganLight(const OrganSet& organSet, const Organ& o, double ageFraction);
struct CrownPlace {
  Vec3 base, direction, side, wind;
};
CrownPlace PlaceInCrown(const OrganSet& organSet, const Organ& o, double ageFraction);

Color ColAt(const MeshBuffer& m, uint32_t v);
void EvalOrgan(const OrganSet& organSet, const Organ& o, double ageFraction, MeshBuffer& mesh, const OrganHooks* hooks = nullptr, int lod = 0);
void EvalTendril(const OrganSet& organSet, const Organ& o, double ageFraction, MeshBuffer& mesh);
void EvalStolon(const OrganSet& organSet, const Organ& organ, double ageFraction, MeshBuffer& mesh);
void EvalStalk(const OrganSet& organSet, const Organ& organ, MeshBuffer& mesh);
void EvalOrganSet(const OrganSet& organSet, double ageFraction, MeshBuffer& mesh);
void EvalOrganSetBody(const OrganSet& organSet, double ageFraction, MeshBuffer& outputMesh, int lod = 0);
inline constexpr double ORGAN_BOUNDS_PAD = 0.03;
void OrganSetBounds(const OrganSet& organSet, double ageFraction, Vec3& boundsMin, Vec3& boundsMax);
void ExpandOrgans(const std::vector<OrganSet>& sets, double yearTime, MeshBuffer& mesh);

} // namespace verdant
