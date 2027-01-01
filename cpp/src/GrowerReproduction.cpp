// PASS 5: flowers and fruit. The inflorescence scaffolds (stalks, rachis, culms) as mesh
// with per-vertex timelines; every flower, fruit, cone, ray, spathe and spikelet as an
// instance of its template, on the plant's year; the sites they are borne at, the same at
// every age.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "ReproductiveSurface.hpp"
#include "Support.hpp"

namespace verdant {

std::array<double, 6> BendLeafVertex(double positionX, double positionY, double positionZ, double normalX, double normalY, double normalZ, double bendX, double bendY,
                                     double curl) {
  if (curl < 1e-6) return {positionX, positionY, positionZ, normalX, normalY, normalZ};
  const double bendAngle = curl * positionZ, cosine = js::Cos(bendAngle), sine = js::Sin(bendAngle);
  const double positionAlong = positionX * bendX + positionY * bendY, sideX = positionX - positionAlong * bendX, sideY = positionY - positionAlong * bendY;
  const double bentPositionZ = sine / curl - positionAlong * sine, bentPositionAlong = (1 - cosine) / curl + positionAlong * cosine;
  const double normalAlong = normalX * bendX + normalY * bendY, normalSideX = normalX - normalAlong * bendX, normalSideY = normalY - normalAlong * bendY;
  const double bentNormalZ = normalZ * cosine - normalAlong * sine, bentNormalAlong = normalZ * sine + normalAlong * cosine;
  return {sideX + bentPositionAlong * bendX, sideY + bentPositionAlong * bendY, bentPositionZ, normalSideX + bentNormalAlong * bendX, normalSideY + bentNormalAlong * bendY, bentNormalZ};
}
namespace {
inline double JsMod(double a, double b) { return std::fmod(a, b); }
inline uint32_t Nz(uint32_t hash) { return hash ? hash : 1; }
// a double capitulum's inner ray series: fewer, and shorter
constexpr double RAY_SERIES_THINNING = 0.35, RAY_SERIES_SHORTENING = 0.6;
constexpr double RAY_TIP_LIGHTEN = 1.3;
// a panicle branch tip's umbellate cluster: its outer pedicels' spread from the branch (radians)
constexpr double CLUSTER_SPREAD = 1.1, GOLDEN_ANGLE = 2.39996;
constexpr double UMBEL_RING_STEP = 0.3;
// an umbel's flowers at each ray's tip, at most; a spread umbel's rays' radius at their base (m)
constexpr double UMBEL_CLUSTER_MAX = 60, UMBEL_RAY_RADIUS = 0.0012;
// how far a floating flower's base stands over the water (m)
constexpr double SCAPE_FLOAT_RISE = 0.01;
constexpr double RACEME_PEDICEL_RATIO = 0.6; // a raceme's pedicel, in petal lengths
// a raceme's rachis (radius at its base), in petal lengths, and its bounds (m): a heath's
// 0.7 mm, an aloe's 4.5 mm
constexpr double RACEME_RACHIS_RATIO = 0.18, RACEME_RACHIS_MIN = 0.0006, RACEME_RACHIS_MAX = 0.007;
// a raceme's apex past its last flower, in the rachis's radii there (our judgement: about a
// bud's length, a foxglove's or a tomato's)
constexpr double RACEME_APEX_RADII = 4;
// a flat pad's flowers: the stretch of its rim that bears them (shares of its length) and how far they lean out from its axis there
constexpr double PAD_RIM_TOP = 0.96, PAD_RIM_LOW = 0.72, PAD_RIM_TOP_LEAN_DEG = 15, PAD_RIM_LOW_LEAN_DEG = 65;
// a spike: how far its florets lean from its axis (radians), and its awns; its axis' radius
// in spike radii; the most flowers one bears
constexpr double SPIKE_FLORET_LEAN = 0.6, SPIKE_AWN_LEAN = 0.28, SPIKE_AXIS_RATIO = 0.16, SPIKE_MAX_FLOWERS = 60;
constexpr uint32_t COROLLA_CONE_SIDES = 6;
constexpr int FRUIT_WINGS_MAX = 5;
constexpr double FRUIT_WING_TINT = 1.12;
// a split fruit's valves turn about a hinge this far off its base (× its radius); the seeds of a
// round one stand this share of its radius off its axis
constexpr double VALVE_HINGE = 0.3, SEED_OFF_AXIS = 0.45;
// a pappus: its bristles (each standing for several hairs), their half width over their length;
// its beak's radius in fruit radii
constexpr double PAPPUS_BRISTLES = 18, PAPPUS_BRISTLE_WIDTH = 0.07, PAPPUS_BEAK_RADIUS = 0.25;
// a cupule stands off the fruit it holds; its spines lean back toward the stalk
constexpr double CUPULE_FIT = 1.06, CUPULE_WALL = 0.05, CUPULE_SPINES_MAX = 48, CUPULE_SPINE_LENGTH = 0.55, CUPULE_SPINE_FOOT = 0.16, CUPULE_SPINE_RECURVE = 0.35;
// a petal's area over its length times its width; its width at mid length over its greatest
constexpr double PETAL_FILL = 0.66, PETAL_MID_WIDTH = 0.94;
// a capitulum's disc florets: each a dome as wide as their spacing, rising this share of its
// half width over the disc (chosen for looks: an achene's or a floret's top, a little raised)
constexpr double DISC_FLORET_RISE = 0.6;
// ... and the share of the disc's radius they cover, short of its steep rim, where the rays stand
constexpr double DISC_FLORET_REACH = 0.96;
// seeds set in a fruit's flat face: the share of its radius they fill, and their shade of the
// fruit's own colour (a lotus's seeds darker than the receptacle they sit in)
constexpr double FACE_SEED_REACH = 0.82, FACE_SEED_SHADE = 0.62;
// a disc floret's shade: within this share either side of the disc's colour, so its spirals show
constexpr double DISC_FLORET_SHADE_SPREAD = 0.06;
// the open florets' ring fades in over this share of the disc's radius
constexpr double OPEN_FLORET_EDGE = 0.06;
// involucral bracts: in this many overlapping series, each further in on the head's back, shorter
// and leaning further back; their width over their length
constexpr double INVOLUCRE_SERIES = 3, INVOLUCRE_SERIES_SHORTENING = 0.25, INVOLUCRE_WIDTH = 0.32;
// the receptacle turns the bracts' green over this share of its depth behind the rim
constexpr double INVOLUCRE_BACK_BLEND = 0.25;
// a flower's young receptacle (a fruit that ends in a seeded face), its radius in petal lengths;
// the stamens' filament share of their length, and widths (× length) of filament and anther
constexpr double RECEPTACLE_AT_BLOOM = 0.09, STAMEN_FILAMENT = 0.7, STAMEN_FILAMENT_WIDTH = 0.02, STAMEN_ANTHER_WIDTH = 0.05;
// how far ray florets vary with flower.petalJitter01: length, place round the head (× their
// spacing) and lean off the head's plane (radians)
constexpr double RAY_JITTER_LENGTH = 0.18, RAY_JITTER_PLACE = 0.3, RAY_JITTER_LEAN = 0.18;
// the least fruit radius drawn (m): an Arabidopsis silique's half width; a fruit is kept at
// least as long as wide below a 2 mm radius
constexpr double FRUIT_RADIUS_MIN = 0.0003;
// a cauliflorous fascicle's flowers apart round the stem (radians)
constexpr double CAULIFLOROUS_CLUSTER_TURN = 0.55;
// a hooded bract: its base behind the flower's (petal lengths), its lean over it, its half
// width (in its lengths) and its arch
constexpr double HOOD_BASE_BACK = 0.08, HOOD_LEAN = 0.45, HOOD_HALF_WIDTH = 0.32, HOOD_CUP = 0.45;
// cymes: at most this many flowers; a dichasium's forks (degrees off their axis) and how much
// shorter each level; a scorpioid's flowers off its flanks (radians) and its curl (radians a
// step at its tip)
constexpr double CYME_FLOWERS_MAX = 63, CYME_FORK_DEG = 38, CYME_FORK_SHORTENING = 0.72, CYME_FLANK = 1.2, CYME_CURL = 0.9;
double PericarpLength(double radius, double elongation) { return js::Max(js::Min(0.004, 2 * radius), radius * 2 * elongation); }
double VariantDraw(int variant, uint32_t salt, int i) { return Hash32(0x5eed5eed, salt, variant, i) / 4294967296.0 * 2 - 1; }
constexpr Timeline NO_BEND = {0, 0, 0, 0};
// a dead plant's fruit: no smaller than this share of its length (its skin and seeds keep a
// shape), and its colour this share of its own, air-dry (our judgement of dried fruit)
constexpr double DRIED_FRUIT_LEAST_SIZE = 0.35, DRIED_FRUIT_TONE = 0.55;
enum Name { Flower,
            Fruit,
            FruitRest,
            Spathe,
            Ray,
            Spikelet,
            Disc,
            TerminalBud,
            Tuber,
            Spike,
            CulmLeaf,
            FruitOpen };

// the volume a mesh's first indexCount indices enclose
double MeshVolume(const MeshBuffer& mesh, size_t indexCount = SIZE_MAX) {
  const auto& positions = mesh.positions;
  const auto& indices = mesh.indices;
  double volume = 0;
  const size_t end = std::min(indices.size(), indexCount);
  for (size_t i = 0; i < end; i += 3) {
    const size_t cornerA = indices[i] * 3, cornerB = indices[i + 1] * 3, cornerC = indices[i + 2] * 3;
    volume += positions[cornerA] * (positions[cornerB + 1] * positions[cornerC + 2] - positions[cornerB + 2] * positions[cornerC + 1]) - positions[cornerA + 1] * (positions[cornerB] * positions[cornerC + 2] - positions[cornerB + 2] * positions[cornerC]) +
              positions[cornerA + 2] * (positions[cornerB] * positions[cornerC + 1] - positions[cornerB + 1] * positions[cornerC]);
  }
  return js::Max(0, volume / 6);
}
Color Cat(const Vec3& a, const Vec3& b) {
  Color color = Color::sized(6);
  for (int k = 0; k < 3; k++) {
    color[k] = a[k];
    color[3 + k] = b[k];
  }
  return color;
}
} // namespace

struct ReproductionPass {
  using Site = Grower::Site;
  Grower& grower;
  const Params& config;
  explicit ReproductionPass(Grower& plantGrower) : grower(plantGrower), config(plantGrower.config) {}

  struct Sock {
    Vec3 position, direction;
    std::optional<Vec3> side;
    Vec3 wind;
    double order, occlusion;
  };
  static Sock sockOf(const Site& site) { return {site.position, site.direction, std::nullopt, site.wind, site.order, site.occlusion}; }
  struct OrganVariant {
    int variant = 0;
    double petal = 0;
    bool fruit = false;
    double asymmetry = 0, lean = 0, leanAzimuth = 0;
  };
  struct PericarpOptions {
    double maxRadius = 0, elongation = 1, peak = 0.5, taper = 0, polarIndent = 0, ribCount = 0, ribDepth = 0, flat = 0, loment = 0, gravityBend = 0, curvature = 0;
    double skinU = 0; // the skin's uv offset (FRUIT_SKIN_U on a patterned fruit's)
    bool packed = false, groundRest = false, noCalyx = false;
    double wingCount = 0, wingLength = 1.5, wingWidth = 0.3, wingSpreadDeg = 0, cupuleCover = 0, cupuleSpines = 0, shortWingCount = 0, shortWingRatio = 0.25;
    double truncation = 0, faceSeedCount = 0, faceSeedRadius = 0, faceSeedSink = 0;
    // split open into valveCount valves, each turned back valveOpen (radians) about the fruit's
    // base, baring seedCount seeds of seedRadius
    double valveCount = 0, valveOpen = 0, seedCount = 0, seedRadius = 0;
    Vec3 seedColor{};
    double baseRadius = 0;             // the least radius its profile takes (a receptacle as wide as the stalk it tops)
    std::optional<double> endExponent; // how pointed the ends are (1 a spindle, 0.5 an ellipsoid); unset: the fruit's
    int ringCount = 0, sideCount = 0;  // 0: by its size and ribs
  };

  Vec3 immatureColor{}, matureColor{}, bractRgb{}, petalRgb{};
  PlantYear plantYear{};
  double fallTime = 0;
  Timeline flowerTimeline{}, fruitTimeline{}, coneTimeline{}, spikeletTimeline{}, stalkTimeline{};
  std::vector<double> cycles;
  // the site's scape that its axis's stalk (stalkPath) carries on, while the site is built
  const Site::Scape* scapeToJoin = nullptr;
  double siteShift = 0;
  std::optional<MeshBuffer::Anchor> siteAnchor;
  bool noFruitGravity = false;
  double unitSerial = 0, organSerial = 0;
  uint32_t siteSeed = 0;
  const OrganVariant* organVariant = nullptr;
  double templateFruitRadius = 0, fruitLength = 0;
  int fruitRings = 0;
  double appearTime = 0, stalkAppear = 0, anchorTime = -1;
  // while a template's finest level is made (HostOptions.outlineToleranceM): the greatest
  // distance (m) its fruit's body and calyx may lie from their shapes; 0 otherwise
  double outlineTolerance = 0;
  // while a template's full level is measured: its fruit bodies' and calyces' greatest distance
  // (m) from their shapes (-1: none made)
  double* outlineDeviation = nullptr;
  // a calyx's lens (rim radius, depth) drawn with stacks and slices: its greatest distance from
  // its shape, as the tolerance sets them (its rim's circle, its section's sharpest bend)
  static double calyxDeviation(double radius, double depth, int stacks, int slices) {
    const double rimStep = js::PI / slices, sectionStep = js::PI / stacks;
    return js::Max(radius * rimStep * rimStep, js::Max(radius, depth) * sectionStep * sectionStep / 4);
  }

  MeshBuffer& reproduction() const { return *grower.reproduction; }
  Timeline shifted(const Timeline& timeline) const { return {timeline[0] + siteShift, timeline[1] + siteShift, timeline[2] + siteShift, timeline[3] + siteShift}; }
  int pickVariant(double count) {
    const double variantCount = Clamp(js::Round(js::OrElse(count, 1)), 1, 16);
    if (!(variantCount > 1)) return 0;
    return static_cast<int>(Hash32(config.seed, 0x7a41, siteSeed, organSerial++) % static_cast<uint32_t>(variantCount));
  }
  template <typename F>
  void withVariant(const OrganVariant* variant, const F& action) {
    const OrganVariant* keep = organVariant;
    organVariant = variant;
    action();
    organVariant = keep;
  }
  template <typename F>
  MeshBuffer buildInto(const F& build) {
    MeshBuffer* keep = grower.reproduction;
    MeshBuffer mesh;
    grower.reproduction = &mesh;
    build();
    grower.reproduction = keep;
    return mesh;
  }
  std::vector<Vec3> fruitLine(const Vec3& startDirection, const Vec3& startNormal, bool withGravity, int rings) const {
    Vec3 direction = startDirection, normal = startNormal, point = {0, 0, 0};
    std::vector<Vec3> points = {{0, 0, 0}};
    for (int i = 0; i < rings; i++) {
      const Vec3 bendStep = vector3::Add(vector3::Scale(vector3::Perp(grower.gravityDirection, direction), withGravity ? grower.sensedGravity * config.fruitGrav * 2.15 / rings : 0),
                                         vector3::Scale(normal, config.fruitCurve * 1.15 / rings));
      const double stepSize = vector3::Len(bendStep);
      if (stepSize > 1e-5) {
        const double angle = js::Min(0.45, stepSize);
        const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(angle)), vector3::Scale(vector3::Scale(bendStep, 1 / stepSize), js::Sin(angle))));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
      point = vector3::Add(point, direction);
      points.push_back(point);
    }
    return points;
  }

  // `direction` from `from`, turned up just enough that the axis `reach` along it stays `clearance`
  // over the ground (the leaves' floor): a stalk that would go into the ground meets it and runs on
  // along it (one that clears keeps its direction)
  Vec3 heldOffGround(const Vec3& from, const Vec3& direction, double reach, double clearance) const {
    const double floor = Grower::LEAF_FLOOR + clearance, rise = vector3::Dot(direction, grower.upAxis);
    if (!(reach > 0) || grower.heightOf(from) + reach * rise >= floor) return direction;
    const double heldRise = Clamp((floor - grower.heightOf(from)) / reach, -1, 1);
    const Vec3 level = vector3::Perp(direction, grower.upAxis);
    const Vec3 heading = vector3::Len(level) > 1e-9 ? vector3::Norm(level) : grower.sideAxisX;
    return vector3::Norm(vector3::AddScaled(vector3::Scale(heading, js::Sqrt(1 - heldRise * heldRise)), grower.upAxis, heldRise));
  }
  using Placement = Grower::Placement;
  // (an organ held off the ground in bounds grown no smaller than this share of its size)
  static constexpr double HELD_LEAST_SHARE = 1e-3;
  // an organ held off the ground (Grower::heldOffGround), its template bent as drawn and nodded
  // as when ripe. One whose base is on or under the ground (a resting fruit, a tuber, a buried
  // pod) is left as it is. In bounds one the turn can't hold up is made smaller instead.
  Placement heldOffGround(const Grower::ReproductionSet& reproductionSet, const Placement& placement, const Timeline& bend, double ripeNod) const {
    const double floor = Grower::LEAF_FLOOR, baseHeight = grower.heightOf(placement.position);
    const double scale = js::Max({vector3::Len(placement.axes[0]), vector3::Len(placement.axes[1]), vector3::Len(placement.axes[2])});
    if (reproductionSet.onGround || !(baseHeight > 0) || baseHeight - reproductionSet.reach * scale >= floor) return placement;
    const std::vector<float>& positions = reproductionSet.templateMesh.positions;
    std::vector<Vec3> drawn;
    drawn.reserve(positions.size() / 3);
    const double nodCosine = js::Cos(ripeNod), nodSine = js::Sin(ripeNod);
    for (size_t v = 0; v + 2 < positions.size(); v += 3) {
      const auto bent = BendLeafVertex(positions[v], positions[v + 1], positions[v + 2], 0, 0, 1, bend[0], bend[1], bend[2]);
      drawn.push_back({bent[0], bent[1], bent[2]});
      if (ripeNod > 0) drawn.push_back({bent[0], bent[1] * nodCosine + bent[2] * nodSine, bent[2] * nodCosine - bent[1] * nodSine});
    }
    Placement held = grower.heldOffGround(placement, vector3::Norm(placement.axes[2]), drawn);
    // (in bounds, where the ground is one of them, one turned up as far as it goes and still
    // too low is grown smaller about its base, not lifted off it: it stays on its stalk)
    const double lift = grower.heightOf(held.position) - baseHeight;
    if (grower.support && grower.support->bounded && lift > 0) {
      const double depth = baseHeight - floor + lift, share = Clamp((baseHeight - floor) / depth, HELD_LEAST_SHARE, 1);
      held.position = placement.position;
      for (Vec3& axis : held.axes) axis = vector3::Scale(axis, share);
    }
    return held;
  }

  Grower::ReproductionSet* findSet(int name, int variant) {
    for (auto& reproductionSet : grower.reproductionSets)
      if (reproductionSet.name == name && reproductionSet.variant == variant) return &reproductionSet;
    return nullptr;
  }
  template <typename B>
  void organInstance(int name, int variant, int kind, const B& build, const Vec3& position, const Vec3& axisX, const Vec3& axisY, const Vec3& axisZ,
                     const Timeline& bend, const Timeline& timeline, const Sock& sock, bool fruitExtra) {
    organInstance(name, variant, kind, build, [] {}, position, axisX, axisY, axisZ, bend, timeline, sock, fruitExtra);
  }
  // buildCoarse: the template's level for one a few pixels across, setting coarseSpan (the
  // length a viewer picks it by); kept where it has fewer triangles
  template <typename B, typename C>
  void organInstance(int name, int variant, int kind, const B& build, const C& buildCoarse, const Vec3& position, const Vec3& axisX, const Vec3& axisY,
                     const Vec3& axisZ, const Timeline& bend, const Timeline& timeline, const Sock& sock, bool fruitExtra) {
    Grower::ReproductionSet* reproductionSet = findSet(name, variant);
    if (!reproductionSet) {
      Grower::ReproductionSet newSet;
      newSet.name = name;
      newSet.variant = variant;
      newSet.kind = kind;
      fruitBodyIndices = SIZE_MAX;
      newSet.templateMesh = buildInto(build);
      const size_t bodyIndices = fruitBodyIndices;
      for (size_t v = 0; v + 2 < newSet.templateMesh.positions.size(); v += 3)
        newSet.reach = js::Max(newSet.reach, vector3::Len({newSet.templateMesh.positions[v], newSet.templateMesh.positions[v + 1], newSet.templateMesh.positions[v + 2]}));
      MeshBuffer coarse = buildInto(buildCoarse);
      if (!coarse.indices.empty() && coarse.indices.size() < newSet.templateMesh.indices.size()) {
        newSet.coarseLevels.push_back(std::move(coarse));
        newSet.lodSize = coarseSpan;
      }
      if (fruitExtra) {
        newSet.length = fruitLength;
        newSet.hasCollider = true;
        newSet.colliderRadius = templateFruitRadius;
        newSet.colliderHeight = fruitLength;
        newSet.massKg = massOverride ? *massOverride : config.fruitDensity * MeshVolume(newSet.templateMesh, bodyIndices);
      }
      newSet.leafMaterial = name == CulmLeaf;
      // (the finest level made again to the host's tolerance: only it is drawn so, the plant
      // placed, weighed and its coarser levels fitted by the level as always)
      // each tolerance's (HostOptions.outlineToleranceM), with how far it lies from the fruit's
      // shape; one not coarser than the one before left out (empty); 0 the level as made
      const size_t keptBodyIndices = fruitBodyIndices;
      size_t coarsest = SIZE_MAX;
      for (const double tolerance : OutlineTolerances(config)) {
        double deviation = -1;
        outlineTolerance = tolerance;
        outlineDeviation = &deviation;
        MeshBuffer level = tolerance > 0 ? buildInto(build) : MeshBuffer{};
        if (!(tolerance > 0)) {
          // (the level as made, measured on a build of it)
          buildInto(build);
          level = newSet.templateMesh;
        }
        outlineDeviation = nullptr;
        outlineTolerance = 0;
        newSet.lodDeviation.push_back(deviation);
        if (level.indices.size() < coarsest) {
          coarsest = level.indices.size();
          newSet.fullLevels.push_back(std::move(level));
        } else {
          newSet.fullLevels.emplace_back();
        }
      }
      fruitBodyIndices = keptBodyIndices;
      // (a template with no fruit body or calyx: its full level drawn to the first tolerance alone)
      if (!newSet.lodDeviation.empty() && newSet.lodDeviation[0] < 0) {
        newSet.fullLevels.resize(1);
        newSet.lodDeviation.clear();
      }
      grower.reproductionSets.push_back(std::move(newSet));
      reproductionSet = &grower.reproductionSets.back();
    }
    const double ripeNod = name == Fruit || name == FruitOpen ? DegreesToRadians(Clamp(config.fruitRipeNodDeg, 0, 150)) : 0;
    Vec3 placedAt = position, placedX = axisX, placedY = axisY, placedZ = axisZ;
    moveOntoStalk(placedAt, placedX, placedY, placedZ);
    const Placement held = heldOffGround(*reproductionSet, {placedAt, {placedX, placedY, placedZ}}, bend, ripeNod);
    instanceInto(*reproductionSet, name, kind, held.position, held.axes[0], held.axes[1], held.axes[2], bend, timeline, sock);
  }
  void instanceInto(Grower::ReproductionSet& reproductionSet, int name, int kind, const Vec3& position, const Vec3& axisX, const Vec3& axisY, const Vec3& axisZ,
                    const Timeline& bend, const Timeline& timeline, const Sock& sock) {
    if (!reproductionSet.templateMesh.count) return;
    const Vec3 instanceWind = siteAnchor ? Vec3{siteAnchor->wind[0] + siteAnchor->swayPerMetre * vector3::Len(vector3::Sub(position, siteAnchor->position)), sock.wind[1],
                                                siteAnchor->wind[2]}
                                         : sock.wind;
    const Timeline shiftedTimeline = shifted(timeline);
    if (shiftedTimeline[3] <= 0 || shiftedTimeline[0] >= 1) return;
    // a dead plant's (environment.deadForYears): its petals wither and fall as its leaves dry;
    // its fruit falls or shrinks to its dry mass, darker
    double driedScale = 1, driedTone = 1;
    const Grower::Drying& drying = grower.drying;
    const bool fruitPart = name == Fruit || name == FruitOpen || name == FruitRest, petals = name == Flower || name == Ray;
    if (drying.isDead() && (fruitPart || petals)) {
      const double draw = Hash32(js::Round(position[0] * 1e5), js::Round(position[1] * 1e5), js::Round(position[2] * 1e5), 0x667274) / 4294967296.0;
      if (draw < (fruitPart ? drying.fruitFallen : drying.leaf)) return;
      if (fruitPart) {
        driedScale = js::Max(DRIED_FRUIT_LEAST_SIZE, js::Cbrt(1 - Clamp(config.fruitWaterContent, 0, 0.98) * drying.fruit));
        driedTone = Mix(1, DRIED_FRUIT_TONE, drying.fruit);
      }
    }
    const Vec3 dryX = vector3::Scale(axisX, driedScale), dryY = vector3::Scale(axisY, driedScale), dryZ = vector3::Scale(axisZ, driedScale);
    Append(reproductionSet.instances, {position[0], position[1], position[2], dryX[0], dryX[1], dryX[2], dryY[0], dryY[1], dryY[2], dryZ[0], dryZ[1], dryZ[2], bend[0], bend[1],
                                       bend[2], bend[3], driedTone, sock.order, sock.occlusion, instanceWind[0], instanceWind[1], instanceWind[2]});
    Extend(reproductionSet.timeline, shiftedTimeline);
    Append(reproductionSet.life, {appearTime, js::POSITIVE_INFINITY});
    reproductionSet.anchor.push_back(static_cast<float>(anchorTime));
    reproductionSet.car.push_back(grower.carNow);
    reproductionSet.windCar.push_back(grower.windCarNow);
    if (kind == 1 && name != FruitRest && reproductionSet.hasCollider && grower.carNow >= 0) {
      const double k = vector3::Len(dryZ);
      if (reproductionSet.massKg > 0) grower.loads.push_back({position, reproductionSet.massKg * k * k * k, grower.carNow, shiftedTimeline});
    }
    reproductionSet.instanceCount++;
  }
  static std::array<Vec3, 3> petalFrame(const Vec3& direction, const Vec3& side, double k) {
    const Vec3 axisZ = vector3::Norm(direction), axisX = vector3::Norm(vector3::Perp(side, axisZ));
    return {vector3::Scale(axisX, k), vector3::Scale(vector3::Cross(axisZ, axisX), k), vector3::Scale(axisZ, k)};
  }
  const Sock unitSock0{{0, 0, 0}, {0, 0, 1}, Vec3{1, 0, 0}, {0, 0, 0}, 0, 1};

  void unitInstances(const Sock& sock, double scale, bool sets) {
    const Vec3 organDirection = vector3::Norm(sock.direction);
    const bool isCone = config.inflorescenceType == InflorescenceLayout::Strobilus;
    if (!isCone && !fruitOnly) {
      const auto frame = petalFrame(organDirection, sock.side ? *sock.side : InitialNormal(organDirection), scale);
      const int flowerVariant = pickVariant(config.flowerVariants);
      const double petalJitter = Clamp(js::OrElse(config.petalJitter, 0), 0, 1);
      const OrganVariant flowerVariantSpec{flowerVariant, petalJitter};
      auto build = [&]() { withVariant(&flowerVariantSpec, [&]() { emitUnit(unitSock0, 1, 0, 0, 1, true); }); };
      auto buildCone = [&]() {
        corollaAsCone = true;
        build();
        corollaAsCone = false;
      };
      organInstance(Flower, flowerVariant, 0, build, buildCone, sock.position, frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, sock, false);
    }
    if (!sets) return;
    const int fruitVariant = pickVariant(config.fruitVariants);
    const double asymmetry = Clamp(js::OrElse(config.fruitAsymmetry, 0), 0, 1);
    OrganVariant fruitVariantSpec;
    fruitVariantSpec.variant = fruitVariant;
    fruitVariantSpec.fruit = true;
    fruitVariantSpec.asymmetry = asymmetry * 0.25 * js::Abs(VariantDraw(fruitVariant, 0xa5e, 0));
    fruitVariantSpec.lean = asymmetry * 0.1 * VariantDraw(fruitVariant, 0xa5e, 1);
    fruitVariantSpec.leanAzimuth = js::PI * VariantDraw(fruitVariant, 0xa5e, 2);
    auto buildFruit = [&]() {
      noFruitGravity = true;
      withVariant(asymmetry > 0 ? &fruitVariantSpec : nullptr, [&]() { emitUnit(unitSock0, 0, 1, 0, 1, true); });
      noFruitGravity = false;
    };
    const Vec3 templateDirection = {0, 0, 1}, templateNormal = InitialNormal(templateDirection), templateBinormal = vector3::Cross(templateDirection, templateNormal);
    auto frameOf = [&](const Vec3& heading, const Vec3& normal) {
      const Vec3 binormal = vector3::Cross(heading, normal);
      auto mapAxis = [&](const Vec3& axis) {
        return vector3::Add(vector3::Scale(normal, vector3::Dot(axis, templateNormal)), vector3::Add(vector3::Scale(binormal, vector3::Dot(axis, templateBinormal)), vector3::Scale(heading, vector3::Dot(axis, templateDirection))));
      };
      return std::array<Vec3, 2>{mapAxis({1, 0, 0}), mapAxis({0, 1, 0})};
    };
    const double fruitRadius = config.fruitScale * scale, restRadius = js::Max(FRUIT_RADIUS_MIN, fruitRadius), restFruitLength = PericarpLength(restRadius, config.fruitElongation);
    if (!isCone && config.prostrate > 0.35 && fruitRadius > 0.08 && grower.gravityScale > 0.05 && sock.position[1] - restFruitLength * 0.55 < restRadius * 0.45) {
      const Vec3 settleTop = {sock.position[0], restFruitLength * 0.94, sock.position[2]};
      const auto restFrame = frameOf({0, -1, 0}, {1, 0, 0});
      MeshBuffer& mesh = reproduction();
      const std::optional<Timeline> savedTimeline = mesh.newTimeline;
      const std::optional<Vec3> savedOrigin = mesh.newOrigin;
      const uint32_t firstVertex = mesh.count;
      if (savedTimeline) {
        const Timeline shiftedTimeline = shifted(fruitTimeline);
        mesh.newTimeline = Timeline{shiftedTimeline[0], shiftedTimeline[1], shiftedTimeline[3], shiftedTimeline[3]};
        mesh.newOrigin = sock.position;
      }
      stalk(sock.position, settleTop, restRadius * 0.14, restRadius * 0.19, HexRgb(config.calyxColor.view()), sock.wind, sock.order, sock.occlusion, 0.22);
      mesh.newTimeline = savedTimeline;
      mesh.newOrigin = savedOrigin;
      double tipZ = 0;
      auto buildRest = [&]() {
        buildFruit();
        MeshBuffer& templateMesh = reproduction();
        for (uint32_t vertex = 0; vertex < templateMesh.count; vertex++) tipZ = js::Max(tipZ, templateMesh.positions[vertex * 3 + 2]);
        for (uint32_t vertex = 0; vertex < templateMesh.count; vertex++) {
          templateMesh.positions[vertex * 3 + 1] = -templateMesh.positions[vertex * 3 + 1];
          templateMesh.positions[vertex * 3 + 2] = static_cast<float>(tipZ - templateMesh.positions[vertex * 3 + 2]);
          templateMesh.normals[vertex * 3 + 1] = -templateMesh.normals[vertex * 3 + 1];
          templateMesh.normals[vertex * 3 + 2] = -templateMesh.normals[vertex * 3 + 2];
        }
      };
      Grower::ReproductionSet* rest = findSet(FruitRest, 0);
      if (!rest) {
        Grower::ReproductionSet newSet;
        newSet.name = FruitRest;
        newSet.onGround = true;
        newSet.kind = 1;
        newSet.templateMesh = buildInto(buildRest);
        newSet.length = fruitLength;
        newSet.tipZ = tipZ;
        newSet.hasCollider = true;
        newSet.colliderRadius = templateFruitRadius;
        newSet.colliderHeight = fruitLength;
        newSet.massKg = config.fruitDensity * MeshVolume(newSet.templateMesh);
        grower.reproductionSets.push_back(std::move(newSet));
        rest = &grower.reproductionSets.back();
      }
      const double restLength = rest->tipZ * scale;
      if (savedTimeline) {
        const Vec3 contact = {settleTop[0], settleTop[1] - restLength, settleTop[2]};
        for (uint32_t vertex = firstVertex; vertex < mesh.count; vertex++) {
          const Vec3 origin = vector3::Lerp(sock.position, contact, mesh.uv[vertex * 2 + 1]);
          mesh.origins[vertex * 3] = static_cast<float>(origin[0]);
          mesh.origins[vertex * 3 + 1] = static_cast<float>(origin[1]);
          mesh.origins[vertex * 3 + 2] = static_cast<float>(origin[2]);
        }
      }
      instanceInto(*rest, FruitRest, 1, {settleTop[0], settleTop[1] - restLength, settleTop[2]}, vector3::Scale(restFrame[0], scale), vector3::Scale(restFrame[1], -scale),
                   {0, scale, 0}, NO_BEND, fruitTimeline, sock);
      return;
    }
    const Vec3 normal = InitialNormal(organDirection);
    const auto fruitFrame = frameOf(organDirection, normal);
    const Vec3 axisX = fruitFrame[0], axisY = fruitFrame[1];
    const double step = fruitLength / fruitRings;
    auto toFruitFrame = [&](const Vec3& linePoint) { return Vec3{vector3::Dot(linePoint, axisX) * step, vector3::Dot(linePoint, axisY) * step, vector3::Dot(linePoint, organDirection) * step}; };
    std::vector<Vec3> full = fruitLine(organDirection, normal, true, fruitRings), own = fruitLine(organDirection, normal, false, fruitRings);
    for (Vec3& point : full) point = toFruitFrame(point);
    for (Vec3& point : own) point = toFruitFrame(point);
    const Vec3 fullDirection = vector3::Norm(full[static_cast<size_t>(fruitRings)]), ownDirection = vector3::Norm(own[static_cast<size_t>(fruitRings)]);
    const double angle = 2 * js::Acos(Clamp(vector3::Dot(fullDirection, ownDirection), -1, 1));
    const Vec3 tipDelta = vector3::Sub(fullDirection, ownDirection);
    const double lateralDelta = js::Hypot(tipDelta[0], tipDelta[1]);
    Timeline bend = NO_BEND;
    if (angle > 1e-5 && lateralDelta > 1e-9) {
      auto fitError = [&](double phi, double curl) {
        const double bendX = js::Cos(phi), bendY = js::Sin(phi);
        double error = 0;
        for (int i = 1; i <= fruitRings; i++) {
          const Vec3& ownPoint = own[static_cast<size_t>(i)];
          const Vec3& fullPoint = full[static_cast<size_t>(i)];
          const auto bent = BendLeafVertex(ownPoint[0], ownPoint[1], ownPoint[2], 0, 0, 1, bendX, bendY, curl);
          error += js::Pow(bent[0] - fullPoint[0], 2) + js::Pow(bent[1] - fullPoint[1], 2) + js::Pow(bent[2] - fullPoint[2], 2);
        }
        return error;
      };
      double phi = js::Atan2(tipDelta[1], tipDelta[0]), curl = angle / fruitLength, best = fitError(phi, curl), phiStep = 0.25, curlStep = curl * 0.25;
      for (int iteration = 0; iteration < 40 && (phiStep > 1e-4 || curlStep > curl * 1e-4); iteration++) {
        bool moved = false;
        const double moves[4][2] = {{phiStep, 0}, {-phiStep, 0}, {0, curlStep}, {0, -curlStep}};
        for (const auto& trial : moves) {
          const double trialCurl = js::Max(0, curl + trial[1]), trialError = fitError(phi + trial[0], trialCurl);
          if (trialError < best) {
            best = trialError;
            phi += trial[0];
            curl = trialCurl;
            moved = true;
            break;
          }
        }
        if (!moved) {
          phiStep *= 0.5;
          curlStep *= 0.5;
        }
      }
      bend = curl > 1e-6 ? Timeline{js::Cos(phi), js::Sin(phi), curl, 0} : NO_BEND;
    }
    // a dehiscent fruit: closed till it is ripe, then the same fruit split open, its valves
    // turned back, till it falls
    const bool dehisces = !isCone && Clamp(js::Round(config.fruitValves), 0, 6) >= 2;
    const Timeline closedTimeline = dehisces ? Timeline{fruitTimeline[0], fruitTimeline[1], fruitTimeline[2], fruitTimeline[2]} : isCone ? coneTimeline
                                                                                                                                         : fruitTimeline;
    organInstance(Fruit, fruitVariant, 1, buildFruit, sock.position, vector3::Scale(axisX, scale), vector3::Scale(axisY, scale), vector3::Scale(organDirection, scale), bend,
                  closedTimeline, sock, true);
    if (isCone) return;
    auto keyFruitSet = [&](int name) {
      Grower::ReproductionSet* fruitSet = findSet(name, fruitVariant);
      fruitSet->ripeNod = DegreesToRadians(Clamp(config.fruitRipeNodDeg, 0, 150));
      fruitSet->sizeAtSet = Clamp(config.fruitSizeAtSet, 0, 0.9);
      fruitSet->dehisces = dehisces && name == Fruit;
    };
    keyFruitSet(Fruit);
    if (!dehisces) return;
    auto buildOpen = [&]() {
      fruitOpen = true;
      buildFruit();
      fruitOpen = false;
    };
    // (it weighs what the closed fruit does)
    massOverride = findSet(Fruit, fruitVariant)->massKg;
    organInstance(FruitOpen, fruitVariant, 1, buildOpen, sock.position, vector3::Scale(axisX, scale), vector3::Scale(axisY, scale), vector3::Scale(organDirection, scale), bend,
                  Timeline{fruitTimeline[2], fruitTimeline[2], fruitTimeline[2], fruitTimeline[3]}, sock, true);
    massOverride.reset();
    keyFruitSet(FruitOpen);
  }

  void emitPetal(const Vec3& base, const Vec3& direction, const Vec3& side, double length, double halfWidth, const Color& baseColor, const Color& tipColor,
                 const Vec3& wind, double order, double occlusion, double cup = 0.14, double apex = 0, double curl = 0, double surfaceU = 0, double teeth = 0,
                 double toothDepth = 0) const {
    MeshBuffer& mesh = reproduction();
    const Vec3 upward = vector3::Norm(vector3::Cross(side, direction));
    const uint32_t baseVertex = mesh.count;
    const int segmentCount = apex > 0 ? 6 : 3;
    // a toothed tip: the blade cut short by the teeth's depth, each tooth a triangle on the cut
    const double toothCount = js::Round(Clamp(teeth, 0, 24)), cut = toothCount > 0 ? 1 - Clamp(toothDepth, 0.02, 0.6) : 1;
    auto widthAt = [&](double u) {
      const double pointedWidth = js::Sin(js::Pow(u, 0.7) * js::PI);
      const double roundedWidth = u < 0.65 ? js::Pow(js::Sin((js::PI / 2) * (u / 0.65)), 0.8)
                                           : js::Sqrt(js::Max(0, 1 - js::Pow((u - 0.65) / 0.35, 2)));
      return halfWidth * (apex > 0 ? Mix(pointedWidth, roundedWidth, apex) : pointedWidth);
    };
    auto centerAt = [&](double u) { return vector3::Add(vector3::AddScaled(base, direction, u * length), vector3::Scale(upward, js::Sin(u * js::PI) * length * cup)); };
    auto emitTeeth = [&]() {
      if (toothCount <= 0) return;
      const double widthCut = widthAt(cut);
      const Vec3 cutCenter = centerAt(cut), tipCenter = centerAt(1);
      const Color cutColor = color3::Lerp(baseColor, tipColor, cut);
      for (double i = 0; i < toothCount; i++) {
        const double left = -1 + 2 * i / toothCount, right = -1 + 2 * (i + 1) / toothCount, middle = (left + right) / 2;
        const uint32_t first = mesh.count;
        mesh.addVertex(vector3::AddScaled(cutCenter, side, left * widthCut), upward, surfaceU + (left + 1) / 2, cut, cutColor, wind, order, occlusion);
        mesh.addVertex(vector3::AddScaled(cutCenter, side, right * widthCut), upward, surfaceU + (right + 1) / 2, cut, cutColor, wind, order, occlusion);
        mesh.addVertex(vector3::AddScaled(tipCenter, side, middle * widthCut), upward, surfaceU + (middle + 1) / 2, 1, tipColor, wind, order, occlusion);
        mesh.tri(first, first + 1, first + 2);
      }
    };
    if (curl > 0) {
      for (int s = 0; s <= segmentCount; s++) {
        const double u = static_cast<double>(s) / segmentCount * cut, widthNow = widthAt(u);
        const Vec3 center = vector3::Add(vector3::AddScaled(base, direction, u * length), vector3::Scale(upward, js::Sin(u * js::PI) * length * cup));
        const Color color = color3::Lerp(baseColor, tipColor, u);
        const double lift = widthNow * curl * 0.7;
        const Vec3 leftNormal = vector3::Norm(vector3::AddScaled(upward, side, curl * 0.6)), rightNormal = vector3::Norm(vector3::AddScaled(upward, side, -curl * 0.6));
        mesh.addVertex(vector3::AddScaled(vector3::AddScaled(center, side, -widthNow), upward, lift), leftNormal, surfaceU, u, color, wind, order, occlusion);
        mesh.addVertex(center, upward, surfaceU + 0.5, u, color, wind, order, occlusion);
        mesh.addVertex(vector3::AddScaled(vector3::AddScaled(center, side, widthNow), upward, lift), rightNormal, surfaceU + 1, u, color, wind, order, occlusion);
      }
      for (int s = 0; s < segmentCount; s++) {
        const uint32_t rowStart = baseVertex + static_cast<uint32_t>(s * 3);
        mesh.quad(rowStart, rowStart + 1, rowStart + 3, rowStart + 4);
        mesh.quad(rowStart + 1, rowStart + 2, rowStart + 4, rowStart + 5);
      }
      emitTeeth();
      return;
    }
    for (int s = 0; s <= segmentCount; s++) {
      const double u = static_cast<double>(s) / segmentCount * cut, widthNow = widthAt(u);
      const Vec3 center = vector3::Add(vector3::AddScaled(base, direction, u * length), vector3::Scale(upward, js::Sin(u * js::PI) * length * cup));
      const Color color = color3::Lerp(baseColor, tipColor, u);
      mesh.addVertex(vector3::AddScaled(center, side, -widthNow), upward, surfaceU, u, color, wind, order, occlusion);
      mesh.addVertex(vector3::AddScaled(center, side, widthNow), upward, surfaceU + 1, u, color, wind, order, occlusion);
    }
    for (int s = 0; s < segmentCount; s++) {
      const uint32_t rowStart = baseVertex + static_cast<uint32_t>(s * 2);
      mesh.quad(rowStart, rowStart + 1, rowStart + 2, rowStart + 3);
    }
    emitTeeth();
  }
  void emitSphereAxis(const Vec3& center, const Vec3& axis, double sideRadius, double axisRadius, const Color& color, const Vec3& wind, double order, double occlusion,
                      int stacks = 4, int slices = 6) const {
    MeshBuffer& mesh = reproduction();
    const Vec3 firstSide = vector3::Norm(vector3::Perp(js::Abs(axis[1]) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, axis)), secondSide = vector3::Cross(firstSide, axis);
    const int stride = slices + 1;
    const uint32_t baseVertex = mesh.count;
    for (int i = 0; i <= stacks; i++) {
      const double phi = (static_cast<double>(i) / stacks) * js::PI, sinPhi = js::Sin(phi), cosPhi = js::Cos(phi);
      for (int j = 0; j <= slices; j++) {
        const double theta = (static_cast<double>(j) / slices) * js::PI * 2, cosTheta = js::Cos(theta), sinTheta = js::Sin(theta);
        const Vec3 normal = vector3::Norm(vector3::Add(vector3::Scale(axis, cosPhi / axisRadius), vector3::Add(vector3::Scale(firstSide, sinPhi * cosTheta / sideRadius), vector3::Scale(secondSide, sinPhi * sinTheta / sideRadius))));
        const Vec3 point = vector3::Add(center, vector3::Add(vector3::Scale(axis, cosPhi * axisRadius), vector3::Add(vector3::Scale(firstSide, sinPhi * cosTheta * sideRadius), vector3::Scale(secondSide, sinPhi * sinTheta * sideRadius))));
        mesh.addVertex(point, normal, static_cast<double>(j) / slices, static_cast<double>(i) / stacks, color3::Scale(color, 0.85 + 0.15 * cosPhi), wind, order, occlusion);
      }
    }
    for (int i = 0; i < stacks; i++)
      for (int j = 0; j < slices; j++) {
        const uint32_t lower = baseVertex + static_cast<uint32_t>(i * stride + j), upper = lower + static_cast<uint32_t>(stride);
        mesh.quad(lower, lower + 1, upper, upper + 1);
      }
  }
  // a seed set in a surface: the part of an ellipsoid above it, the ellipsoid sunk sink01 of
  // its depth (0 sitting on the surface, 1 just under it) and drawn a little below the surface
  void emitSunkSeed(const Vec3& surfacePoint, const Vec3& axis, double sideRadius, double axisRadius, double sink01, const Color& color, const Vec3& wind, double order, double occlusion,
                    int stacks, int slices) const {
    MeshBuffer& mesh = reproduction();
    const double rise = 1 - 2 * Clamp(sink01, 0, 1);
    const Vec3 center = vector3::AddScaled(surfacePoint, axis, axisRadius * rise);
    const double phiMax = js::Min(js::PI, js::Acos(Clamp(-rise, -1, 1)) + 0.2);
    const Vec3 firstSide = vector3::Norm(vector3::Perp(js::Abs(axis[1]) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, axis)), secondSide = vector3::Cross(firstSide, axis);
    const int stride = slices + 1;
    const uint32_t baseVertex = mesh.count;
    for (int i = 0; i <= stacks; i++) {
      const double phi = (static_cast<double>(i) / stacks) * phiMax, sinPhi = js::Sin(phi), cosPhi = js::Cos(phi);
      for (int j = 0; j <= slices; j++) {
        const double theta = (static_cast<double>(j) / slices) * js::PI * 2, cosTheta = js::Cos(theta), sinTheta = js::Sin(theta);
        const Vec3 normal = vector3::Norm(vector3::Add(vector3::Scale(axis, cosPhi / axisRadius), vector3::Add(vector3::Scale(firstSide, sinPhi * cosTheta / sideRadius), vector3::Scale(secondSide, sinPhi * sinTheta / sideRadius))));
        const Vec3 point = vector3::Add(center, vector3::Add(vector3::Scale(axis, cosPhi * axisRadius), vector3::Add(vector3::Scale(firstSide, sinPhi * cosTheta * sideRadius), vector3::Scale(secondSide, sinPhi * sinTheta * sideRadius))));
        mesh.addVertex(point, normal, static_cast<double>(j) / slices, static_cast<double>(i) / stacks, color3::Scale(color, 0.85 + 0.15 * cosPhi), wind, order, occlusion);
      }
    }
    for (int i = 0; i < stacks; i++)
      for (int j = 0; j < slices; j++) {
        const uint32_t lower = baseVertex + static_cast<uint32_t>(i * stride + j), upper = lower + static_cast<uint32_t>(stride);
        mesh.quad(lower, lower + 1, upper, upper + 1);
      }
  }
  void emitSphere(const Vec3& center, double sideRadius, double axisRadius, const Color& color, const Vec3& wind, double order, double occlusion, int stacks = 4,
                  int slices = 6) const {
    MeshBuffer& mesh = reproduction();
    const int stride = slices + 1;
    const uint32_t baseVertex = mesh.count;
    for (int i = 0; i <= stacks; i++) {
      const double phi = (static_cast<double>(i) / stacks) * js::PI, sinPhi = js::Sin(phi), cosPhi = js::Cos(phi);
      for (int j = 0; j <= slices; j++) {
        const double theta = (static_cast<double>(j) / slices) * js::PI * 2;
        const Vec3 normal = {sinPhi * js::Cos(theta), cosPhi, sinPhi * js::Sin(theta)};
        mesh.addVertex({center[0] + normal[0] * sideRadius, center[1] + normal[1] * axisRadius, center[2] + normal[2] * sideRadius}, normal, static_cast<double>(j) / slices, static_cast<double>(i) / stacks,
                       color3::Scale(color, 0.85 + 0.15 * cosPhi), wind, order, occlusion);
      }
    }
    for (int i = 0; i < stacks; i++)
      for (int j = 0; j < slices; j++) {
        const uint32_t lower = baseVertex + static_cast<uint32_t>(i * stride + j), upper = lower + static_cast<uint32_t>(stride);
        mesh.quad(lower, lower + 1, upper, upper + 1);
      }
  }
  // a stalk in a flower or fruit template stays in its mesh; one on the plant is a stalk
  // organ, with the timeline, sway anchor, growth origin and carrier its mesh would give it
  OrganSet* stalkSet = nullptr;
  int lastStalk = -1;    // the last stalk organ made (in stalkSet), for the flower on its end; -1 none
  size_t siteStalks = 0; // the first of stalkSet's organs made for the site being built
  void stalk(const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& color, const Vec3& wind, double order, double occlusion,
             double archY = 0.08, const std::optional<Vec3>& controlPoint = std::nullopt, int segments = 5, const std::pair<std::vector<Vec3>, std::vector<double>>& path = {}) {
    lastStalk = -1;
    if (grower.reproduction != &grower.reproductionOwn) {
      StalkMesh(reproduction(), start, end, startRadius, endRadius, color, wind, order, occlusion, archY, controlPoint, segments);
      return;
    }
    if (vector3::Len(vector3::Sub(end, start)) < 1e-4) return;
    const MeshBuffer& mesh = grower.reproductionOwn;
    Organ organ;
    const Vec3 control = controlPoint ? *controlPoint : vector3::Add(vector3::Lerp(start, end, 0.5), {0, vector3::Len(vector3::Sub(end, start)) * archY, 0});
    organ.stalk = StalkShape{start, control, end, startRadius, endRadius, segments, mesh.anchor, mesh.newOrigin};
    organ.stalk->path = path.first;
    organ.stalk->pathRadii = path.second;
    if (grower.support && grower.support->bounded) keepStalkInside(*organ.stalk);
    organ.timeline = mesh.newTimeline;
    organ.color = color;
    organ.wind = wind;
    organ.order = order;
    organ.occlusion = occlusion;
    organ.life = LinearInAge{stalkAppear, js::POSITIVE_INFINITY};
    organ.car = grower.carNow;
    if (!stalkSet) {
      auto newSet = std::make_unique<OrganSet>();
      newSet->kind = OrganKind::Stalk;
      newSet->years = grower.yearsToMaturity;
      newSet->age = grower.age;
      newSet->scene.upAxis = grower.upAxis;
      stalkSet = newSet.get();
      grower.bladeOrgans.push_back(std::move(newSet));
    }
    stalkSet->organs.push_back(std::move(organ));
    lastStalk = static_cast<int>(stalkSet->organs.size()) - 1;
  }
  // In bounds (environment.bounds) a stalk keeps inside them, its radius included: it is
  // carried as what it stands on was moved, then turned about its base, its length kept, by the
  // least angle that keeps it inside, else shortened; what is placed on it later (a stalk, a
  // flower, a fruit) is moved with it. A base with less room than its radius is first moved in
  // that far (into what it stands on). Each stalk the site has made: as it was asked for, what
  // it stands on (an index; -1 none) and its own move (shifted, then about pivot: turned, then
  // scaled). An axis made as one path (stalkPath) is kept so too, its points and radii as asked
  // for.
  struct StalkMove {
    Vec3 start, control, end;
    double startRadius, endRadius;
    int host;
    Vec3 pivot, shift, axis;
    double angle, scale;
    std::vector<Vec3> path;
    std::vector<double> pathRadii;
  };
  // a stalk's points as asked for, so many along it, and its radius at each (a path's own)
  static void stalkPoints(const StalkMove& move, std::vector<Vec3>& points, std::vector<double>& radii) {
    points.clear();
    radii.clear();
    if (!move.path.empty()) {
      points = move.path;
      radii = move.pathRadii;
      radii.resize(points.size(), radii.empty() ? 0 : radii.back());
      return;
    }
    for (int k = 0; k <= STALK_FIT_POINTS; k++) {
      const double t = static_cast<double>(k) / STALK_FIT_POINTS;
      points.push_back(bezierAt(move.start, move.control, move.end, t));
      radii.push_back(Mix(move.startRadius, move.endRadius, t));
    }
  }
  std::vector<StalkMove> siteMoves;
  bool siteMoved = false;
  // (a stalk tested at so many points along it; turned about so many axes round it, by steps of
  // so many to a half turn)
  static constexpr int STALK_FIT_POINTS = 16, STALK_TURN_AXES = 8, STALK_TURN_STEPS = 12;
  // (near a base with less room than its radius, the room a stalk must gain along it, per metre
  // of it: leaving the bound at some 15° or more)
  static constexpr double STALK_LEAVING_SLOPE = 0.25;
  // (a scape's curve in so many segments, as a lone stalk's; the axis it carries on bending
  // away from it over so many of its steps)
  static constexpr int SCAPE_SEGMENTS = 5;
  static constexpr double SCAPE_AXIS_BEND_STEPS = 4;
  static Vec3 bezierAt(const Vec3& start, const Vec3& control, const Vec3& end, double t) {
    const double complement = 1 - t;
    return vector3::Add(vector3::Add(vector3::Scale(start, complement * complement), vector3::Scale(control, 2 * complement * t)), vector3::Scale(end, t * t));
  }
  // the stalk a point as asked for lies on (past its base, within its radius), the latest made
  int stalkUnder(const Vec3& point) const {
    std::vector<Vec3> points;
    std::vector<double> radii;
    for (size_t i = siteMoves.size(); i-- > 0;) {
      stalkPoints(siteMoves[i], points, radii);
      double length = 0;
      for (size_t k = 1; k < points.size(); k++) length += vector3::Len(vector3::Sub(points[k], points[k - 1]));
      double along = 0;
      for (size_t k = 1; k < points.size(); k++) {
        const Vec3 a = points[k - 1], ab = vector3::Sub(points[k], a);
        const double lengthSquared = vector3::Dot(ab, ab), segment = js::Sqrt(lengthSquared);
        const double share = lengthSquared > 0 ? Clamp(vector3::Dot(vector3::Sub(point, a), ab) / lengthSquared, 0, 1) : 0;
        const double t = length > 0 ? (along + share * segment) / length : 0;
        along += segment;
        if (t < 0.02) continue;
        const double radius = js::Max(Mix(radii[k - 1], radii[k], share), js::Max(radii[k - 1], radii[k]) * 0.5);
        if (vector3::Len(vector3::Sub(point, vector3::AddScaled(a, ab, share))) <= radius * 1.2 + 1e-6) return static_cast<int>(i);
      }
    }
    return -1;
  }
  Vec3 movedPoint(int index, const Vec3& point) const {
    if (index < 0) return point;
    const StalkMove& move = siteMoves[size_t(index)];
    const Vec3 carried = movedPoint(move.host, point);
    return vector3::AddScaled(move.pivot, vector3::RotAxis(vector3::Sub(vector3::Add(carried, move.shift), move.pivot), move.axis, move.angle), move.scale);
  }
  Vec3 movedDirection(int index, const Vec3& direction) const {
    if (index < 0) return direction;
    const StalkMove& move = siteMoves[size_t(index)];
    return vector3::RotAxis(movedDirection(move.host, direction), move.axis, move.angle);
  }
  void keepStalkInside(StalkShape& shape) {
    StalkMove move{shape.start, shape.control, shape.end, shape.startRadius, shape.endRadius, siteMoved ? stalkUnder(shape.start) : -1, {}, {}, {1, 0, 0}, 0, 1, shape.path, shape.pathRadii};
    std::vector<Vec3> asked;
    std::vector<double> radii;
    stalkPoints(move, asked, radii);
    const Vec3 carriedStart = movedPoint(move.host, shape.start);
    if (grower.heightOf(carriedStart) >= 0 && BoundsRoom(carriedStart, grower.support) < shape.startRadius) {
      Vec3 kept = carriedStart;
      if (KeepInside(kept, grower.support, shape.startRadius)) move.shift = vector3::Sub(kept, carriedStart);
    }
    const Vec3 start = vector3::Add(carriedStart, move.shift), control = vector3::Add(movedPoint(move.host, shape.control), move.shift), end = vector3::Add(movedPoint(move.host, shape.end), move.shift);
    std::vector<Vec3> carried;
    std::vector<double> reach{0};
    carried.reserve(asked.size());
    reach.reserve(asked.size());
    for (const Vec3& point : asked) carried.push_back(vector3::Add(movedPoint(move.host, point), move.shift));
    for (size_t k = 1; k < carried.size(); k++) reach.push_back(reach.back() + vector3::Len(vector3::Sub(carried[k], carried[k - 1])));
    move.pivot = start;
    auto placed = [&](const Vec3& point, const Vec3& axis, double angle, double scale) { return vector3::AddScaled(start, vector3::RotAxis(vector3::Sub(point, start), axis, angle), scale); };
    // (near a base with less room than its radius, the room the base has and a share of the way
    // from it; tested at its points and between them; the bounds are above the ground, and a
    // stalk is not turned into it: none goes lower than the ground or its own base)
    const double baseRoom = js::Max(0, BoundsRoom(start, grower.support)), floor = js::Min(0, grower.heightOf(start));
    auto fits = [&](const Vec3& axis, double angle, double scale) {
      for (size_t k = 1; k < carried.size(); k++)
        for (double half = 0.5; half <= 1; half += 0.5) {
          const Vec3 point = placed(vector3::Lerp(carried[k - 1], carried[k], half), axis, angle, scale);
          const double clearance = js::Min(Mix(radii[k - 1], radii[k], half), baseRoom + Mix(reach[k - 1], reach[k], half) * scale * STALK_LEAVING_SLOPE), height = grower.heightOf(point);
          if (height < floor - 1e-9 || (height >= 0 && BoundsRoom(point, grower.support) < clearance - 1e-9)) return false;
        }
      return true;
    };
    if (!fits(move.axis, 0, 1)) {
      const Vec3 along = vector3::Norm(vector3::Sub(end, start)), across = InitialNormal(along);
      bool turned = false;
      for (int step = 1; step <= STALK_TURN_STEPS && !turned; step++)
        for (int k = 0; k < STALK_TURN_AXES && !turned; k++) {
          const Vec3 axis = vector3::RotAxis(across, along, k * js::PI * 2 / STALK_TURN_AXES);
          const double angle = step * js::PI / STALK_TURN_STEPS;
          if (!fits(axis, angle, 1)) continue;
          move.axis = axis;
          move.angle = angle;
          turned = true;
        }
      if (!turned) {
        double in = 0, out = 1;
        for (int k = 0; k < 16; k++) (fits(move.axis, 0, (in + out) / 2) ? in : out) = (in + out) / 2;
        move.scale = js::Max(in, 1e-3);
      }
      siteMoved = true;
    }
    shape.start = start;
    shape.control = placed(control, move.axis, move.angle, move.scale);
    shape.end = placed(end, move.axis, move.angle, move.scale);
    for (size_t k = 0; k < shape.path.size(); k++) shape.path[k] = placed(carried[k], move.axis, move.angle, move.scale);
    siteMoves.push_back(move);
    if (move.host >= 0 || vector3::Len(move.shift) > 0) siteMoved = true;
  }
  // an organ placed on the plant moved as the stalk it stands on was
  void moveOntoStalk(Vec3& position, Vec3& axisX, Vec3& axisY, Vec3& axisZ) const {
    if (!siteMoved) return;
    const int index = stalkUnder(position);
    if (index < 0) return;
    position = movedPoint(index, position);
    axisX = movedDirection(index, axisX);
    axisY = movedDirection(index, axisY);
    axisZ = movedDirection(index, axisZ);
  }

  // A flower that sets no fruit falls as it would wilt, and its stalk (the last made, if it ends
  // where the flower stands) past its abscission zone (fruit.pedicelAbscissionAt01) with it; the
  // stub before the zone stays as long as the stalk would, healed over. An axis of the site's
  // that ends there and bears others (a panicle's rachis under its end flower) stays, healed.
  void shedUnsetStalk(const Vec3& askedBase) {
    const int index = lastStalk;
    lastStalk = -1;
    if (!stalkSet) return;
    Vec3 flowerBase = askedBase, unusedX{}, unusedY{}, unusedZ{};
    moveOntoStalk(flowerBase, unusedX, unusedY, unusedZ);
    auto endsThere = [&](const Organ& organ) { return vector3::Len(vector3::Sub(organ.stalk->end, flowerBase)) <= 1e-9; }; // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
    if (index < 0 || !endsThere(stalkSet->organs[size_t(index)])) {
      for (size_t i = siteStalks; i < stalkSet->organs.size(); i++)
        if (endsThere(stalkSet->organs[i]) && stalkSet->organs[i].stalk->to == 1) stalkSet->organs[i].stalk->closedEnd = true; // NOLINT(bugprone-unchecked-optional-access): as above
      return;
    }
    Organ& organ = stalkSet->organs[size_t(index)];
    StalkShape& shape = *organ.stalk; // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
    if (!organ.timeline) return;
    const double zone = Clamp(config.pedicelAbscission, 0, 1);
    Organ falling = organ;
    Timeline& falls = *falling.timeline; // NOLINT(bugprone-unchecked-optional-access): copied from one that has it
    falls[2] = falls[3] = js::Max(shifted(flowerTimeline)[3], falls[1]);
    if (!(zone > 0)) {
      organ = std::move(falling);
      return;
    }
    shape.to = zone;
    shape.closedEnd = true;
    if (zone >= 1) return;
    falling.stalk->from = zone; // NOLINT(bugprone-unchecked-optional-access): copied from a stalk
    stalkSet->organs.push_back(std::move(falling));
  }
  // an inflorescence's axis: one stalk through its points (StalkPathMesh), as stalk() keeps one;
  // one from its scape's top carries the scape on (scapeStalk)
  void stalkPath(const std::vector<Vec3>& points, const std::vector<double>& radii, const Color& color, const Vec3& wind, double order, double occlusion) {
    if (points.size() < 2) return;
    if (scapeToJoin != nullptr && vector3::Len(vector3::Sub(points.front(), scapeToJoin->top)) <= 1e-9 && grower.reproduction == &grower.reproductionOwn) {
      scapeStalk(*scapeToJoin, points, radii, wind);
      return;
    }
    if (grower.reproduction != &grower.reproductionOwn) {
      StalkPathMesh(reproduction(), points, radii, color, wind, order, occlusion);
      return;
    }
    double length = 0;
    for (size_t i = 1; i < points.size(); i++) length += vector3::Len(vector3::Sub(points[i], points[i - 1]));
    if (length < 1e-4) return;
    stalk(points.front(), points.back(), radii.front(), radii.back(), color, wind, order, occlusion, 0, std::nullopt, 5, {points, radii});
  }

  // whether the layout's axis starts on its scape's top as a path (stalkPath): a raceme's,
  // panicle's or tiered whorl's rachis, a scorpioid cyme's axis
  bool axisOnScape() const {
    const InflorescenceLayout type = config.inflorescenceType;
    return type == InflorescenceLayout::Raceme || type == InflorescenceLayout::Panicle || type == InflorescenceLayout::TieredWhorl ||
           (type == InflorescenceLayout::Cyme && config.cymeForm == CymeForm::Scorpioid);
  }
  // A scape and the axis it carries (axis: its points from the scape's top; none: the scape
  // alone) as one stalk: the scape's curve, tapering to half its radius at its top, then the
  // axis; with the scape's sway anchor, growth origin and culm leaves, and
  // the site's timeline (its rising before the bud and standing till its fruit falls)
  void scapeStalk(const Site::Scape& scape, const std::vector<Vec3>& axis, const std::vector<double>& axisRadii, const Vec3& wind) {
    scapeToJoin = nullptr;
    const double topRadius = config.scapeRadius * 0.5;
    std::vector<Vec3> points;
    std::vector<double> radii;
    for (int k = 0; k < SCAPE_SEGMENTS; k++) {
      const double t = static_cast<double>(k) / SCAPE_SEGMENTS;
      points.push_back(bezierAt(scape.base, scape.control, scape.top, t));
      radii.push_back(Mix(config.scapeRadius, topRadius, t));
    }
    if (axis.empty()) {
      points.push_back(scape.top);
      radii.push_back(topRadius);
    }
    for (size_t k = 0; k < axis.size(); k++) {
      points.push_back(axis[k]);
      radii.push_back(axisRadii[k]);
    }
    MeshBuffer& mesh = reproduction();
    const std::optional<MeshBuffer::Anchor> keepAnchor = mesh.anchor;
    const std::optional<Vec3> keepOrigin = mesh.newOrigin;
    mesh.anchor = MeshBuffer::Anchor{scape.base, {0, 0, scape.phase}, 0.6};
    mesh.newOrigin = scape.base;
    stalk(points.front(), points.back(), radii.front(), radii.back(), vector3::Lerp(HexRgb(config.stalkColor.view()), {1, 1, 1}, 0.08), wind, 1.2, 0.92, 0, std::nullopt, 5, {points, radii});
    const int axisStalk = lastStalk;
    // (in bounds the stalk may have been turned or shortened to stay inside: the leaves stand on
    // the scape as kept)
    Vec3 keptTop = scape.top;
    if (lastStalk >= 0 && grower.support && grower.support->bounded) {
      const std::vector<Vec3>& kept = stalkSet->organs[size_t(lastStalk)].stalk->path; // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
      if (kept.size() > static_cast<size_t>(SCAPE_SEGMENTS)) keptTop = kept[size_t(SCAPE_SEGMENTS)];
    }
    if (mesh.newTimeline) culmLeaves(scape.base, keptTop, 0.12, scape.phase, scape.culm, *mesh.newTimeline);
    lastStalk = axisStalk;
    mesh.anchor = keepAnchor;
    mesh.newOrigin = keepOrigin;
  }

  // a scape's stem leaves (inflorescence.culmLeafCount): at nodes over its lower two thirds, on the
  // stalk's curve (archY), alternate; a sheath to near the next node, a blade arching out from it
  void culmLeaves(const Vec3& base, const Vec3& top, double archY, double phase, int culm, const Timeline& timeline) {
    const int count = static_cast<int>(Clamp(js::Round(config.culmLeaves), 0, 6));
    if (count == 0) return;
    const double culmLength = vector3::Len(vector3::Sub(top, base));
    if (culmLength < 1e-3) return;
    const Vec3 control = vector3::Add(vector3::Lerp(base, top, 0.5), {0, culmLength * archY, 0});
    auto at = [&](double t) { return vector3::Add(vector3::Add(vector3::Scale(base, (1 - t) * (1 - t)), vector3::Scale(control, 2 * t * (1 - t))), vector3::Scale(top, t * t)); };
    auto tangent = [&](double t) { return vector3::Norm(vector3::Add(vector3::Scale(vector3::Sub(control, base), 2 * (1 - t)), vector3::Scale(vector3::Sub(top, control), 2 * t))); };
    const Color leafRgb = HexRgb(config.leafSummerColor.view());
    const double halfWidth = Clamp(config.laminaAspect, 0.01, 0.2) * 0.5;
    auto build = [&]() {
      MeshBuffer& mesh = reproduction();
      const uint32_t baseVertex = mesh.count;
      const int rows = 8;
      for (int s = 0; s <= rows; s++) {
        const double u = static_cast<double>(s) / rows, width = halfWidth * (1 - js::Pow(u, 1.6)) * Mix(0.7, 1, Clamp(u * 6, 0, 1));
        // the blade arches over: it falls 0.38 of its length by its tip (template: along +Z, its
        // face +Y)
        const Vec3 center = {0, -0.38 * u * u, u * (1 - 0.12 * u)}, normal = vector3::Norm({0, 1 - 0.24 * u, 0.76 * u});
        mesh.addVertex({-width, center[1], center[2]}, normal, 0, u, leafRgb, {0, 0, 0}, 0, 1);
        mesh.addVertex({width, center[1], center[2]}, normal, 1, u, leafRgb, {0, 0, 0}, 0, 1);
      }
      for (int s = 0; s < rows; s++) {
        const uint32_t rowStart = baseVertex + static_cast<uint32_t>(s * 2);
        mesh.quad(rowStart, rowStart + 1, rowStart + 2, rowStart + 3);
      }
    };
    const Vec3 sheathRgb = vector3::Scale(leafRgb.first(), 0.92);
    const double spacing = 0.55 / count, startAzimuth = Hash32(config.seed, culm, 0x636c66) / 4294967296.0 * js::PI * 2;
    const std::optional<MeshBuffer::Anchor> keepAnchor = siteAnchor;
    const double keepAppear = appearTime;
    siteAnchor = reproduction().anchor;
    appearTime = stalkAppear;
    for (int k = 0; k < count; k++) {
      const double t = 0.12 + k * spacing, rank = count > 1 ? static_cast<double>(k) / (count - 1) : 0;
      const Vec3 node = at(t), culmDirection = tangent(t);
      // the sheath: round the culm (its radius tapers to half at the top) most of the way up
      const double culmRadius = config.scapeRadius * (1 - 0.5 * t);
      const double sheathEnd = js::Min(t + spacing * 0.85, 0.95);
      stalk(node, at(sheathEnd), culmRadius * 1.3, culmRadius * 1.2, sheathRgb, {0.6 * culmLength * t, 0, phase}, 1.2, 0.92, 0, std::nullopt, 2);
      // the blade, from the sheath's top, alternate round the culm
      const Vec3 bladeFoot = at(sheathEnd), bladeAxis = tangent(sheathEnd);
      const Vec3 radial = vector3::RotAxis(InitialNormal(bladeAxis), bladeAxis, startAzimuth + k * js::PI);
      const double divergence = DegreesToRadians(Mix(32, 22, rank));
      const Vec3 bladeDirection = vector3::Norm(vector3::Add(vector3::Scale(bladeAxis, js::Cos(divergence)), vector3::Scale(radial, js::Sin(divergence))));
      const double length = grower.effectiveLeafSize * Clamp(config.culmLeafLength, 0.05, 1.5) * Mix(1, 0.6, rank);
      const Vec3 axisY = vector3::Norm(vector3::Perp(culmDirection, bladeDirection)), axisX = vector3::Norm(vector3::Cross(axisY, bladeDirection));
      const Sock sock{bladeFoot, bladeDirection, axisX, {0, 0, phase}, 1.2, 0.92};
      organInstance(CulmLeaf, 0, 0, build, vector3::AddScaled(bladeFoot, radial, culmRadius * 1.2), vector3::Scale(axisX, length), vector3::Scale(axisY, length),
                    vector3::Scale(bladeDirection, length), NO_BEND, timeline, sock, false);
    }
    siteAnchor = keepAnchor;
    appearTime = keepAppear;
  }

  struct Tip {
    Vec3 tipPosition, tipDirection;
  };
  Tip emitPericarp(const Vec3& basePoint, const Vec3& startDirection, const PericarpOptions& options, const Color& color, const Vec3& wind, double order,
                   double occlusion) {
    const double maxRadius = js::Max(FRUIT_RADIUS_MIN, options.maxRadius), length = PericarpLength(maxRadius, options.elongation);
    const double ribCount = js::OrElse(options.ribCount, 0), ribDepth = js::OrElse(options.ribDepth, 0), loment = js::OrElse(options.loment, 0),
                 polarIndent = js::OrElse(options.polarIndent, 0);
    const double peak = std::isnan(options.peak) ? 0.5 : options.peak;
    const double peakExponent = js::Log(0.5) / js::Log(Clamp(peak, 0.18, 0.82));
    const int evenRings = options.ringCount > 0 ? options.ringCount : ((ribCount >= 8 || polarIndent > 0.15) ? 10 : (maxRadius < 0.02 && options.elongation < 1.8 ? 6 : 8));
    const int valves = static_cast<int>(Clamp(js::Round(options.valveCount), 0, 6));
    const bool valved = valves >= 2;
    int closedSides = options.sideCount > 0 ? options.sideCount : static_cast<int>(ribCount > 0 ? Clamp(ribCount * 2, 10, 26) : (maxRadius < 0.02 ? 7 : 10));
    const double flat = js::OrElse(options.flat, 0), ribs = js::Round(ribCount);
    const double variantAsymmetry = organVariant && organVariant->fruit ? organVariant->asymmetry : 0;
    // (a surface curved both ways: half the tolerance round it, half along it, as a quad's
    // middle lies off by both)
    const double halfTolerance = outlineTolerance / 2;
    // sides enough for the section's sharpest bend (κ h² / 8 within the tolerance): a circle's
    // 1 / r, an ellipse's, and a ribbed one's 1 + depth × ribs² times as sharp
    auto sectionReach = [&] { return maxRadius * (1 + ribDepth) * (1 + variantAsymmetry); };
    auto sectionSharpest = [&] { return (1 + ribDepth * ribs * ribs) / (maxRadius * js::Max(0.05, js::Pow(1 - Clamp(flat, 0, 0.95), 2))); };
    if (outlineTolerance > 0) {
      const double reach = sectionReach(), sharpest = sectionSharpest();
      const double fitted = js::Ceil(2 * js::PI * reach * js::Sqrt(sharpest / (8 * halfTolerance)));
      if (fitted > closedSides) closedSides = static_cast<int>(ribs > 0 ? js::Ceil(fitted / ribs) * ribs : fitted);
    }
    const int sides = valved ? static_cast<int>(js::Ceil(closedSides / static_cast<double>(valves))) * valves : closedSides;
    // (HostOptions.outlineToleranceM: the level's distance from the fruit's shape, round it here,
    // along it and at its calyx below)
    double deviation = 0;
    if (outlineDeviation) {
      const double chord = 2 * js::PI * sectionReach() / sides;
      deviation = sectionSharpest() * chord * chord / 8;
    }
    // each ring's columns: j round it, and the valve it is on (-1 none); a valved fruit's seams
    // are doubled, so its valves part
    std::vector<std::array<int, 2>> columns;
    if (!valved)
      for (int j = 0; j <= sides; j++) columns.push_back({j, -1});
    else
      for (int valve = 0; valve < valves; valve++)
        for (int j = valve * sides / valves; j <= (valve + 1) * sides / valves; j++) columns.push_back({j, valve});
    const int stride = static_cast<int>(columns.size());
    std::vector<std::array<uint32_t, 2>> valveVertices; // each vertex on a valve, and its valve
    Vec3 point = basePoint, direction = vector3::Norm(startDirection), normal = InitialNormal(direction);
    bool resting = false;
    if (options.groundRest && grower.gravityScale > 0.05 && basePoint[1] - length * 0.55 < maxRadius * 0.45) {
      resting = true;
      const Vec3 settleTop = {basePoint[0], length * 0.94, basePoint[2]};
      stalk(basePoint, settleTop, maxRadius * 0.14, maxRadius * 0.19, HexRgb(config.calyxColor.view()), wind, order, occlusion, 0.22);
      point = settleTop;
      direction = {0, -1, 0};
      normal = {1, 0, 0};
    }
    if (!options.noCalyx && !(options.cupuleCover > 0)) {
      const Color calyxRgb = HexRgb(config.calyxColor.view());
      const bool starred = js::Round(config.fruitCalyxSepals) >= 1;
      // a star of sepals keeps a small disc of receptacle at its heart
      const double calyxRadius = maxRadius * (polarIndent > 0.1 ? 0.28 : 0.58) * (starred ? 0.45 : 1), calyxDepth = maxRadius * 0.26 * (starred ? 0.35 : 1);
      // a lens round the fruit's axis, with or without a tolerance: slices for its rim's circle,
      // stacks for its section's sharpest bend (an ellipse's, a / b² where its arc runs b a
      // radian), each within half the tolerance, as the body's
      const int slices = outlineTolerance > 0 ? static_cast<int>(js::Max(5, js::Ceil(js::PI * js::Sqrt(calyxRadius / outlineTolerance)))) : 5;
      const int stacks = outlineTolerance > 0 ? static_cast<int>(js::Max(3, js::Ceil(js::PI * js::Sqrt(js::Max(calyxRadius, calyxDepth) / (4 * outlineTolerance))))) : 3;
      emitSphereAxis(point, direction, calyxRadius, calyxDepth, calyxRgb, wind, order, occlusion, stacks, slices);
      if (outlineDeviation) *outlineDeviation = js::Max(*outlineDeviation, calyxDeviation(calyxRadius, calyxDepth, stacks, slices));
    }
    MeshBuffer& mesh = reproduction();
    // a truncated fruit: its profile cut short of the distal end, closed by a flat face
    const double truncation = Clamp(options.truncation, 0, 0.6), kept = 1 - truncation;
    const double endExponent = options.endExponent ? *options.endExponent : (!IsNull(config.fruitBluntness) ? Mix(1, 0.3, Clamp(config.fruitBluntness, 0, 1)) : (options.elongation < 1.3 ? 0.6 : 1));
    // the profile's radius at u along the fruit, and its axis's offset there (a polar dimple)
    auto ringRadiusAt = [&](double u) {
      double profile = js::Pow(js::Sin(js::Pow(u, peakExponent) * js::PI), endExponent);
      if (options.taper > 0.01 && u > peak) {
        const double pastPeak = (u - peak) / js::Max(0.05, 1 - peak);
        profile = Mix(profile, js::Pow(js::Max(0, 1 - pastPeak), 1.45), options.taper * js::Pow(pastPeak, 0.65));
      }
      if (loment > 0.005) profile *= 1 + loment * js::Sin(u * js::PI * 10) * js::Sin(u * js::PI);
      return js::Max({1e-4, maxRadius * profile, options.baseRadius});
    };
    auto axisOffsetAt = [&](double u) {
      return polarIndent > 0.005 ? (js::Pow(js::Max(0, 1 - u * 4.2), 2) - js::Pow(js::Max(0, (u - 0.76) * 4.2), 2)) * polarIndent * length * 0.45 : 0;
    };
    // HostOptions.outlineToleranceM: rings placed where the profile and the fruit's bend curve
    const bool fitOutline = outlineTolerance > 0;
    // (the profile's widest and narrowest lines round the fruit at a share of its length; its
    // bend's turn per length)
    auto profileAt = [&](double share, OutlinePoints& points) {
      const double u = share * kept, radius = ringRadiusAt(u), midFade = js::Sin(u * js::PI), along = u * length + axisOffsetAt(u);
      const double widest = radius * (1 + ribDepth * midFade) * (1 + variantAsymmetry * midFade), narrowest = radius * (1 - ribDepth * midFade);
      points = {{{along, widest}, {along, narrowest}, {along, widest * (1 - flat)}, {along, narrowest * (1 - flat)}}};
    };
    auto bendAt = [&](double) { return (js::Abs(grower.sensedGravity * options.gravityBend) * 2.15 + js::Abs(options.curvature) * 1.15) / (length * kept); };
    const std::vector<double> fittedRings = fitOutline ? OutlineRows(evenRings, halfTolerance, length * kept, profileAt, bendAt) : std::vector<double>{};
    const int rings = fitOutline ? static_cast<int>(fittedRings.size()) - 1 : evenRings;
    if (outlineDeviation) *outlineDeviation = js::Max(*outlineDeviation, deviation + OutlineDeviation(fitOutline ? fittedRings : EvenRows(evenRings), length * kept, profileAt, bendAt));
    // the ring at a share of the fruit's length, with its fraction toward the next
    auto ringIndexAt = [&](double share) {
      if (!fitOutline) return share * rings;
      size_t lower = 0;
      while (lower + 2 < fittedRings.size() && fittedRings[lower + 1] <= share) lower++;
      return static_cast<double>(lower) + Clamp((share - fittedRings[lower]) / (fittedRings[lower + 1] - fittedRings[lower]), 0, 1);
    };
    // a star of sepals, each laid over the fruit's shoulder: rows out from its base along the
    // body as drawn, a little clear of it, each as broad as a lanceolate sepal there
    const int sepals = options.noCalyx || options.cupuleCover > 0 ? 0 : static_cast<int>(Clamp(js::Round(config.fruitCalyxSepals), 0, 12));
    if (sepals > 0) {
      const Color calyxRgb = HexRgb(config.calyxColor.view());
      const double sepalLength = maxRadius * Clamp(config.fruitCalyxSepalLength, 0.1, 0.95), halfWidth = sepalLength * Clamp(config.fruitCalyxSepalWidth, 0.05, 1) * 0.5;
      const double clearance = maxRadius * 0.03;
      // the drawn body's profile from its base (straight between rings), as (off the axis, along
      // it) and the length walked to each point
      std::vector<std::array<double, 3>> profile = {{0, 0, 0}};
      for (int ring = 0; ring <= rings; ring++) {
        const double u = (fitOutline ? fittedRings[size_t(ring)] : static_cast<double>(ring) / rings) * kept;
        const double off = ringRadiusAt(u), along = u * length + axisOffsetAt(u) - axisOffsetAt(0);
        profile.push_back({off, along, profile.back()[2] + js::Hypot(off - profile.back()[0], along - profile.back()[1])});
      }
      auto profileAtLength = [&](double walked) {
        size_t i = 1;
        while (i + 1 < profile.size() && profile[i][2] < walked) i++;
        const double share = Clamp((walked - profile[i - 1][2]) / js::Max(1e-12, profile[i][2] - profile[i - 1][2]), 0, 1);
        return std::array<double, 2>{Mix(profile[i - 1][0], profile[i][0], share), Mix(profile[i - 1][1], profile[i][1], share)};
      };
      const Vec3 firstSide = vector3::Norm(vector3::Perp(js::Abs(direction[1]) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, direction)), secondSide = vector3::Cross(firstSide, direction);
      // rows enough for its outline's and the shoulder's bends within half the tolerance
      const int sepalRows = outlineTolerance > 0 ? static_cast<int>(js::Max({6.0, js::Ceil(js::PI * js::Sqrt(halfWidth / (8 * halfTolerance))), js::Ceil(sepalLength / js::Sqrt(8 * maxRadius * halfTolerance))})) : 6;
      for (int k = 0; k < sepals; k++) {
        const double theta = 2 * js::PI * k / sepals;
        const Vec3 radial = vector3::Add(vector3::Scale(firstSide, js::Cos(theta)), vector3::Scale(secondSide, js::Sin(theta))), side = vector3::Cross(direction, radial);
        auto centreAt = [&](double t) {
          const std::array<double, 2> at = profileAtLength(t * sepalLength);
          return vector3::AddScaled(vector3::AddScaled(point, radial, at[0]), direction, at[1]);
        };
        const uint32_t first = mesh.count;
        for (int row = 0; row <= sepalRows; row++) {
          const double t = static_cast<double>(row) / sepalRows, width = halfWidth * js::Sin(js::Pow(t, 0.6) * js::PI);
          const Vec3 along = vector3::Sub(centreAt(js::Min(1, t + 0.02)), centreAt(js::Max(0, t - 0.02)));
          Vec3 normal = vector3::Norm(vector3::Cross(side, along));
          if (vector3::Dot(normal, vector3::Sub(radial, direction)) < 0) normal = vector3::Scale(normal, -1);
          const Vec3 centre = vector3::AddScaled(centreAt(t), normal, clearance);
          const Color color = color3::Scale(calyxRgb, 1 + 0.08 * t);
          mesh.addVertex(vector3::AddScaled(centre, side, -width), normal, 0, t, color, wind, order, occlusion);
          mesh.addVertex(vector3::AddScaled(centre, side, width), normal, 1, t, color, wind, order, occlusion);
        }
        for (int row = 0; row < sepalRows; row++) {
          const uint32_t lower = first + static_cast<uint32_t>(row * 2);
          mesh.quad(lower, lower + 1, lower + 2, lower + 3);
        }
      }
    }
    const double ringStep = length * kept / rings;
    const uint32_t baseVertex = mesh.count;
    struct SpinePoint {
      Vec3 position, direction, normal;
      double radius;
    };
    std::vector<SpinePoint> spine;
    const OrganVariant* fruitVariant = organVariant && organVariant->fruit ? organVariant : nullptr;
    for (int i = 0; i <= rings; i++) {
      const double ringShare = fitOutline ? fittedRings[static_cast<size_t>(i)] : static_cast<double>(i) / rings, u = ringShare * kept;
      const double ringRadius = ringRadiusAt(u), axisOffset = axisOffsetAt(u);
      Vec3 ringCenter = vector3::AddScaled(point, direction, axisOffset);
      const Vec3 binormal = vector3::Cross(direction, normal);
      const double midFade = js::Sin(u * js::PI), flatScale = 1 - flat;
      if (fruitVariant && fruitVariant->lean != 0)
        ringCenter = vector3::Add(ringCenter, vector3::Add(vector3::Scale(normal, js::Cos(fruitVariant->leanAzimuth) * fruitVariant->lean * length * u * u), vector3::Scale(binormal, js::Sin(fruitVariant->leanAzimuth) * fruitVariant->lean * length * u * u)));
      spine.push_back({ringCenter, direction, normal, ringRadius});
      for (const auto& column : columns) {
        const int j = column[0];
        const double theta = (static_cast<double>(j) / sides) * js::PI * 2, cosTheta = js::Cos(theta), sinTheta = js::Sin(theta);
        const double ribModulation = ribCount > 0 ? (1 + ribDepth * midFade * js::Cos(theta * ribCount)) : 1;
        const double asymmetryScale = fruitVariant && fruitVariant->asymmetry > 0 ? 1 + fruitVariant->asymmetry * midFade * js::Cos(theta - fruitVariant->leanAzimuth) : 1;
        const double normalRadius = ringRadius * ribModulation * asymmetryScale, binormalRadius = ringRadius * ribModulation * flatScale * asymmetryScale;
        const Vec3 ringPoint = vector3::Add(ringCenter, vector3::Add(vector3::Scale(normal, cosTheta * normalRadius), vector3::Scale(binormal, sinTheta * binormalRadius)));
        Vec3 ringNormal;
        if (i == 0)
          ringNormal = vector3::Scale(direction, -1);
        else if (i == rings && truncation == 0)
          ringNormal = direction;
        else if (ribCount > 0 && ribDepth > 0.01) {
          const double radiusDerivative = -ringRadius * ribDepth * midFade * ribCount * js::Sin(theta * ribCount);
          const Vec3 thetaTangent = vector3::Add(vector3::Scale(normal, -sinTheta * normalRadius + cosTheta * radiusDerivative), vector3::Scale(binormal, (cosTheta * normalRadius + sinTheta * radiusDerivative) * flatScale));
          ringNormal = vector3::Norm(vector3::Add(vector3::Norm(vector3::Cross(thetaTangent, direction)), vector3::Scale(direction, -(0.5 - u) * 0.65)));
        } else {
          const Vec3 radialNormal = vector3::Norm(vector3::Add(vector3::Scale(normal, cosTheta / js::Max(1e-4, normalRadius)), vector3::Scale(binormal, sinTheta / js::Max(1e-4, binormalRadius))));
          ringNormal = vector3::Norm(vector3::Add(radialNormal, vector3::Scale(direction, -(0.5 - u) * 0.72)));
        }
        const double shade = (0.86 + 0.16 * (1 - u * 0.35)) * (ribCount > 0 ? 0.86 + 0.14 * js::Cos(theta * ribCount) * midFade : 1);
        const uint32_t vertex = mesh.addVertex(ringPoint, ringNormal, options.skinU + static_cast<double>(j) / sides, ringShare, color3::Scale(color, shade), wind, order, occlusion);
        if (column[1] >= 0) valveVertices.push_back({vertex, static_cast<uint32_t>(column[1])});
      }
      if (i == rings) break;
      // (a fitted ring's share of the bend is its span's, and it steps along the turn's middle)
      const double ringSpan = fitOutline ? fittedRings[static_cast<size_t>(i) + 1] - ringShare : 0;
      const Vec3 ringDirection = direction;
      if (!resting) {
        const double gravityTurn = fitOutline ? grower.sensedGravity * options.gravityBend * 2.15 * ringSpan : grower.sensedGravity * options.gravityBend * 2.15 / rings;
        const double curvatureTurn = fitOutline ? options.curvature * 1.15 * ringSpan : options.curvature * 1.15 / rings;
        const Vec3 bendStep = vector3::Add(vector3::Scale(vector3::Perp(grower.gravityDirection, direction), gravityTurn), vector3::Scale(normal, curvatureTurn));
        const double stepSize = vector3::Len(bendStep);
        if (stepSize > 1e-5) {
          const double angle = js::Min(0.45, stepSize);
          const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(angle)), vector3::Scale(vector3::Scale(bendStep, 1 / stepSize), js::Sin(angle))));
          normal = Transport(direction, normal, nextDirection);
          direction = nextDirection;
        }
      }
      point = fitOutline ? vector3::AddScaled(point, vector3::Norm(vector3::Add(ringDirection, direction)), length * kept * ringSpan) : vector3::AddScaled(point, direction, ringStep);
    }
    for (int i = 0; i < rings; i++)
      for (int c = 0; c + 1 < stride; c++) {
        if (columns[size_t(c)][1] != columns[size_t(c) + 1][1]) continue;
        const uint32_t lower = baseVertex + static_cast<uint32_t>(i * stride + c), upper = lower + static_cast<uint32_t>(stride);
        mesh.quad(lower, lower + 1, upper, upper + 1);
      }
    if (truncation > 0) {
      const SpinePoint& face = spine.back();
      const uint32_t lastRing = baseVertex + static_cast<uint32_t>(rings * stride);
      const uint32_t faceCenter = mesh.addVertex(face.position, face.direction, 0.5, 1, color, wind, order, occlusion);
      for (int c = 0; c < stride; c++) {
        const uint32_t ringVertex = lastRing + static_cast<uint32_t>(c);
        const Vec3 rimPoint = {mesh.positions[ringVertex * 3], mesh.positions[ringVertex * 3 + 1], mesh.positions[ringVertex * 3 + 2]};
        mesh.addVertex(rimPoint, face.direction, static_cast<double>(columns[size_t(c)][0]) / sides, 1, color3::Scale(color, 0.94), wind, order, occlusion);
      }
      for (int c = 0; c + 1 < stride; c++) mesh.tri(faceCenter, faceCenter + 1 + static_cast<uint32_t>(c), faceCenter + 2 + static_cast<uint32_t>(c));
      // seeds sunk in pits over the face, on the golden angle (a lotus's receptacle)
      const double seedCount = js::Round(Clamp(options.faceSeedCount, 0, 60));
      if (seedCount > 0 && options.faceSeedRadius > 0) {
        const Vec3 binormal = vector3::Cross(face.direction, face.normal);
        const Color seedColor = color3::Scale(color, FACE_SEED_SHADE);
        for (double k = 0; k < seedCount; k++) {
          const double reach = face.radius * FACE_SEED_REACH * js::Sqrt((k + 0.5) / seedCount), turn = k * GOLDEN_ANGLE;
          const Vec3 seedPoint = vector3::Add(face.position, vector3::Add(vector3::Scale(face.normal, js::Cos(turn) * reach), vector3::Scale(binormal, js::Sin(turn) * reach * (1 - flat))));
          emitSunkSeed(seedPoint, face.direction, options.faceSeedRadius, options.faceSeedRadius * 1.15, options.faceSeedSink, seedColor, wind, order, occlusion, 3, 7);
        }
      }
    }
    if (options.packed) {
      const double subunitCount = js::Max(1, js::Round(config.subunitCount));
      for (double k = 0; k < subunitCount; k++) {
        const int spineIndex = static_cast<int>(Clamp(js::Floor(ringIndexAt(0.14 + (k / js::Max(1, subunitCount - 1)) * 0.74)), 0, rings));
        const SpinePoint& spinePoint = spine[static_cast<size_t>(spineIndex)];
        const Vec3 radial = vector3::RotAxis(spinePoint.normal, spinePoint.direction, k * 2.39996);
        emitSphere(vector3::AddScaled(spinePoint.position, radial, spinePoint.radius * 0.88), maxRadius * 0.28, maxRadius * 0.24, color3::Scale(color, 1.05), wind, order, occlusion, 3, 5);
      }
    }
    // wings: papery blades from the fruit's base, each leaning wingSpreadDeg off its axis
    // (and short wings after the long, as a dipterocarp's 2 short to its 3 long)
    const int longWings = static_cast<int>(Clamp(js::Round(options.wingCount), 0, FRUIT_WINGS_MAX));
    const int wingCount = longWings > 0 ? longWings + static_cast<int>(Clamp(js::Round(options.shortWingCount), 0, FRUIT_WINGS_MAX - longWings)) : 0;
    if (wingCount > 0 && options.wingLength > 0) {
      const SpinePoint& base = spine.front();
      const double wingLength = length * options.wingLength, spread = DegreesToRadians(Clamp(options.wingSpreadDeg, 0, 90));
      const Color wingColor = color3::Scale(color, FRUIT_WING_TINT);
      for (int k = 0; k < wingCount; k++) {
        const double thisLength = k < longWings ? wingLength : wingLength * Clamp(options.shortWingRatio, 0.05, 1);
        const Vec3 radial = vector3::RotAxis(base.normal, base.direction, k * 2 * js::PI / wingCount);
        const Vec3 wingDirection = vector3::Norm(vector3::Add(vector3::Scale(base.direction, js::Cos(spread)), vector3::Scale(radial, js::Sin(spread))));
        // (its face turned so the blade's plane holds the axis: a samara's wing stands edge on to its seed's side)
        Vec3 wingSide = vector3::Cross(wingDirection, vector3::Cross(base.direction, radial));
        wingSide = vector3::Len(wingSide) > 1e-6 ? vector3::Norm(wingSide) : radial;
        emitPetal(base.position, wingDirection, wingSide, thisLength, thisLength * options.wingWidth * 0.5, wingColor, wingColor, wind, order, occlusion, 0, 0.7);
      }
    }
    // a cupule: a cup over the fruit's base, following its outline, smooth or set with spines
    const double cupuleCover = Clamp(options.cupuleCover, 0, 1);
    if (cupuleCover > 0) {
      const Color cupuleColor = HexRgb(config.calyxColor.view());
      const double coveredRings = ringIndexAt(cupuleCover);
      const int cupRings = static_cast<int>(js::Ceil(coveredRings));
      auto cupPoint = [&](double ringAt) {
        const auto lower = static_cast<size_t>(js::Min(rings - 1, js::Floor(ringAt)));
        const double share = ringAt - static_cast<double>(lower);
        const SpinePoint &from = spine[lower], &to = spine[lower + 1];
        return SpinePoint{vector3::Lerp(from.position, to.position, share), vector3::Norm(vector3::Lerp(from.direction, to.direction, share)), vector3::Norm(vector3::Lerp(from.normal, to.normal, share)),
                          Mix(from.radius, to.radius, share) * CUPULE_FIT + maxRadius * CUPULE_WALL};
      };
      const uint32_t cupBase = mesh.count;
      for (int i = 0; i <= cupRings; i++) {
        const SpinePoint ring = cupPoint(js::Min(coveredRings, i));
        const Vec3 binormal = vector3::Cross(ring.direction, ring.normal);
        const double radius = i == 0 ? ring.radius * 0.5 : ring.radius;
        for (const auto& column : columns) {
          const int j = column[0];
          const double theta = (static_cast<double>(j) / sides) * js::PI * 2;
          const Vec3 radial = vector3::Add(vector3::Scale(ring.normal, js::Cos(theta)), vector3::Scale(binormal, js::Sin(theta)));
          const uint32_t vertex = mesh.addVertex(vector3::AddScaled(ring.position, radial, radius), i == 0 ? vector3::Scale(ring.direction, -1) : radial, static_cast<double>(j) / sides,
                                                 static_cast<double>(i) / cupRings, color3::Scale(cupuleColor, 0.9 + 0.1 * i / cupRings), wind, order, occlusion);
          if (column[1] >= 0) valveVertices.push_back({vertex, static_cast<uint32_t>(column[1])});
        }
      }
      for (int i = 0; i < cupRings; i++)
        for (int c = 0; c + 1 < stride; c++) {
          if (columns[size_t(c)][1] != columns[size_t(c) + 1][1]) continue;
          const uint32_t lower = cupBase + static_cast<uint32_t>(i * stride + c), upper = lower + static_cast<uint32_t>(stride);
          mesh.quad(lower, lower + 1, upper, upper + 1);
        }
      const double spines = Clamp(options.cupuleSpines, 0, 1);
      const int spineCount = static_cast<int>(js::Round(spines * CUPULE_SPINES_MAX * cupuleCover));
      for (int k = 0; k < spineCount; k++) {
        const SpinePoint ring = cupPoint(coveredRings * js::Sqrt((k + 0.5) / spineCount));
        const Vec3 radial = vector3::RotAxis(ring.normal, ring.direction, k * 2.39996);
        const Vec3 outward = vector3::Norm(vector3::AddScaled(radial, ring.direction, -CUPULE_SPINE_RECURVE));
        const Vec3 across = vector3::Norm(vector3::Cross(outward, ring.direction)), along = vector3::Cross(outward, across);
        const Vec3 foot = vector3::AddScaled(ring.position, radial, ring.radius * 0.96);
        const double spineLength = maxRadius * CUPULE_SPINE_LENGTH * spines, footRadius = spineLength * CUPULE_SPINE_FOOT;
        const uint32_t spineBase = mesh.count;
        for (int corner = 0; corner < 3; corner++) {
          const double angle = corner * 2 * js::PI / 3;
          const Vec3 cornerDirection = vector3::Add(vector3::Scale(across, js::Cos(angle)), vector3::Scale(along, js::Sin(angle)));
          mesh.addVertex(vector3::AddScaled(foot, cornerDirection, footRadius), cornerDirection, 0, 0, cupuleColor, wind, order, occlusion);
        }
        mesh.addVertex(vector3::AddScaled(foot, outward, spineLength), outward, 0, 1, color3::Scale(cupuleColor, 1.1), wind, order, occlusion);
        for (uint32_t corner = 0; corner < 3; corner++) mesh.tri(spineBase + corner, spineBase + (corner + 1) % 3, spineBase + 3);
        if (valved) {
          // (on the valve its azimuth falls in)
          const auto valve = static_cast<uint32_t>(js::Floor(JsMod(k * 2.39996, js::PI * 2) / (js::PI * 2) * valves)) % static_cast<uint32_t>(valves);
          for (uint32_t corner = 0; corner < 4; corner++) valveVertices.push_back({spineBase + corner, valve});
        }
      }
    }
    if (valved) {
      // each valve turns back about a hinge just off the fruit's base, on its own middle's side
      const SpinePoint& foot = spine.front();
      const Vec3 footBinormal = vector3::Cross(foot.direction, foot.normal);
      for (const auto& [vertex, valve] : valveVertices) {
        const double middle = (valve + 0.5) / valves * js::PI * 2;
        const Vec3 radial = vector3::Add(vector3::Scale(foot.normal, js::Cos(middle)), vector3::Scale(footBinormal, js::Sin(middle)));
        const Vec3 hingeAxis = vector3::Norm(vector3::Cross(foot.direction, radial)), hinge = vector3::AddScaled(foot.position, radial, maxRadius * VALVE_HINGE);
        const Vec3 position = {mesh.positions[vertex * 3], mesh.positions[vertex * 3 + 1], mesh.positions[vertex * 3 + 2]};
        const Vec3 vertexNormal = {mesh.normals[vertex * 3], mesh.normals[vertex * 3 + 1], mesh.normals[vertex * 3 + 2]};
        const Vec3 turned = vector3::Add(hinge, vector3::RotAxis(vector3::Sub(position, hinge), hingeAxis, options.valveOpen));
        const Vec3 turnedNormal = vector3::RotAxis(vertexNormal, hingeAxis, options.valveOpen);
        for (int k = 0; k < 3; k++) {
          mesh.positions[vertex * 3 + k] = static_cast<float>(turned[k]);
          mesh.normals[vertex * 3 + k] = static_cast<float>(turnedNormal[k]);
        }
      }
      // the seeds it bares: a pod's in a row along its axis, a capsule's round its axis, a
      // lone one (a nut in its husk) on it
      const double seedCount = js::Round(Clamp(options.seedCount, 0, 40));
      const bool pod = options.elongation >= 2;
      for (double k = 0; k < seedCount && options.seedRadius > 0; k++) {
        const double along = pod ? Mix(0.15, 0.85, seedCount > 1 ? k / (seedCount - 1) : 0.5) : Mix(0.3, 0.6, seedCount > 1 ? JsMod(k * 0.618034, 1) : 0.5);
        const double ringAt = ringIndexAt(along);
        const auto lower = static_cast<size_t>(js::Min(rings - 1, js::Floor(ringAt)));
        const double share = ringAt - static_cast<double>(lower);
        const SpinePoint &from = spine[lower], &to = spine[lower + 1];
        const Vec3 seedAxis = vector3::Norm(vector3::Lerp(from.direction, to.direction, share));
        const Vec3 radial = vector3::RotAxis(vector3::Norm(vector3::Lerp(from.normal, to.normal, share)), seedAxis, (k + 0.5) / js::Max(1, seedCount) * js::PI * 2);
        const double offAxis = pod || seedCount < 2 ? 0 : Mix(from.radius, to.radius, share) * SEED_OFF_AXIS;
        emitSphereAxis(vector3::AddScaled(vector3::Lerp(from.position, to.position, share), radial, offAxis), seedAxis, options.seedRadius, options.seedRadius * 1.15, options.seedColor, wind,
                       order, occlusion, 4, 7);
      }
    }
    return {point, direction};
  }

  void emitTermOrgan(const Vec3& tipPosition, const Vec3& tipDirection, double size, TerminalOrgan mode, const Vec3& wind, double order, double occlusion) {
    if (mode == TerminalOrgan::None) return;
    const Vec3 side = InitialNormal(tipDirection);
    if (mode == TerminalOrgan::BractBud) {
      PericarpOptions options;
      options.maxRadius = js::Max(0.055, size * 0.24);
      options.elongation = 1.25;
      options.peak = 0.35;
      options.taper = 0.55;
      options.noCalyx = true;
      emitPericarp(tipPosition, tipDirection, options, bractRgb, wind, order, occlusion);
      for (int k = 0; k < 4; k++) {
        const Vec3 radial = vector3::RotAxis(side, tipDirection, (k / 4.0) * js::PI * 2 + 0.4);
        emitPetal(tipPosition, vector3::Norm(vector3::Add(vector3::Scale(tipDirection, 0.78), vector3::Scale(radial, 0.58))), vector3::Norm(vector3::Cross(tipDirection, radial)), size * 0.55,
                  size * 0.18, bractRgb, vector3::Scale(bractRgb, 1.35), wind, order, occlusion, -0.2);
      }
    } else if (mode == TerminalOrgan::VegetativeCrown) {
      const double bladeLength = js::Max(0.12, size * 1.35);
      for (int k = 0; k < 12; k++) {
        const double fraction = k / 11.0, pitch = Mix(0.22, 1.05, fraction);
        const Vec3 radial = vector3::RotAxis(side, tipDirection, k * 2.39996);
        emitPetal(tipPosition, vector3::Norm(vector3::Add(vector3::Scale(tipDirection, js::Cos(pitch)), vector3::Scale(radial, js::Sin(pitch)))), vector3::Norm(vector3::Cross(tipDirection, radial)),
                  bladeLength * Mix(0.65, 1, fraction), bladeLength * 0.14, HexRgb(config.leafSummerColor.view()), HexRgb(config.leafSpringColor.view()), wind, order, occlusion, 0.12);
      }
    }
  }

  // a rachis's terminal organ: instances of the first one built, scaled by size
  double terminalSize = 0;
  void terminalInstance(const Vec3& position, const Vec3& direction, double size, TerminalOrgan mode, const Sock& sock) {
    if (mode == TerminalOrgan::None || !(size > 0)) return;
    if (!findSet(TerminalBud, 0)) terminalSize = size;
    const double scale = size / terminalSize;
    const Vec3 side = InitialNormal(direction), binormal = vector3::Cross(direction, side);
    auto build = [&]() { emitTermOrgan({0, 0, 0}, {0, 0, 1}, terminalSize, mode, {0, 0, 0}, 0, 1); };
    organInstance(TerminalBud, 0, 0, build, position, vector3::Scale(side, scale), vector3::Scale(binormal, scale), vector3::Scale(direction, scale), NO_BEND, stalkTimeline, sock, false);
  }

  // A spike: an unbranched axis of stalkless florets, one template an ear (its axis from 0
  // along +Z, in metres). Scales and spikelets ripen and stand as a grass's spikelets do; a
  // flowering spike keeps its calyces and bears a flower over each.
  struct SpikeFloretPlace {
    Vec3 base, radial, side, outward;
    double reach, spacing;
  };
  SpikeFloretPlace spikeFloretAt(double index, double count) const {
    const double rows = IsNull(config.spikeRows) ? 0 : Clamp(js::Round(config.spikeRows), 1, 12);
    // more than two ranks stand in rings (a maize ear's rows); one or two alternate up the axis
    const bool rings = rows > 2;
    const double ringCount = rings ? js::Max(1, js::Ceil(count / rows)) : count;
    const double u = ((rings ? js::Floor(index / rows) : index) + 0.5) / ringCount;
    const double azimuth = rows > 0 ? (JsMod(index, rows) / rows) * js::PI * 2 : index * GOLDEN_ANGLE;
    const double taper = 1 - Clamp(config.spikeTaper, 0, 1) * js::Pow(u, 1.5), shoulder = js::Min(1, 0.5 + u / 0.12 * 0.5);
    const Vec3 radial = {js::Cos(azimuth), js::Sin(azimuth), 0};
    SpikeFloretPlace place{};
    place.radial = radial;
    place.side = {-radial[1], radial[0], 0};
    place.outward = vector3::Norm(vector3::Add(vector3::Scale(radial, js::Sin(SPIKE_FLORET_LEAN)), {0, 0, js::Cos(SPIKE_FLORET_LEAN)}));
    place.reach = config.spikeRadius * taper * shoulder;
    place.base = vector3::Add(vector3::Scale(radial, config.spikeRadius * SPIKE_AXIS_RATIO * 0.6), {0, 0, u * config.spikeLength});
    place.spacing = config.spikeLength / ringCount;
    return place;
  }
  void spikeInstance(const Vec3& position, const Vec3& direction, const Vec3& normal, const Sock& sock) {
    const double length = config.spikeLength, radius = config.spikeRadius, axisRadius = js::Max(0.0006, radius * SPIKE_AXIS_RATIO);
    const double floretCount = Clamp(js::Round(config.spikeFloretsPerM * length), 4, 600);
    const bool flowering = config.spikeFloret == SpikeFloret::Flower;
    const Vec3 spikeletColor = HexRgb(config.spikeletColor.view());
    const Color floretColor = Cat(spikeletColor, HexRgb(config.spikeletRipeColor.view()));
    const Color floretTipColor = color3::Scale(floretColor, 1.15);
    auto build = [&]() {
      stalk({0, 0, 0}, {0, 0, length}, axisRadius, axisRadius * 0.5, floretColor, {0, 0, 0}, 0, 1, 0, std::nullopt, 2);
      for (double index = 0; index < floretCount; index++) {
        const SpikeFloretPlace place = spikeFloretAt(index, floretCount);
        const double floretLength = place.reach / js::Sin(SPIKE_FLORET_LEAN);
        if (config.spikeFloret == SpikeFloret::Spikelet) {
          const double halfWidth = js::Min(floretLength * 0.34, js::Max(floretLength * 0.2, place.spacing * 0.9));
          emitSphereAxis(vector3::AddScaled(place.base, place.outward, floretLength * 0.5), place.outward, halfWidth, floretLength * 0.5, floretColor, {0, 0, 0}, 0, 1, 3, 5);
          if (config.spikeAwnLength > 0) {
            const Vec3 awnDirection = vector3::Norm(vector3::Add(vector3::Scale(place.radial, js::Sin(SPIKE_AWN_LEAN)), {0, 0, js::Cos(SPIKE_AWN_LEAN)}));
            const Vec3 awnBase = vector3::AddScaled(place.base, place.outward, floretLength * 0.9);
            stalk(awnBase, vector3::AddScaled(awnBase, awnDirection, config.spikeAwnLength), js::Max(0.00025, halfWidth * 0.12), 0.0001, floretTipColor, {0, 0, 0}, 0, 1, 0, std::nullopt, 1);
          }
        } else {
          // a bract: wide enough to lap its neighbours; a flowering spike's calyx is shorter
          const double scaleLength = floretLength * (flowering ? 0.6 : 1);
          emitPetal(place.base, place.outward, place.side, scaleLength, js::Max(scaleLength * 0.3, js::Min(scaleLength * 0.6, place.spacing * 1.4)), floretColor, floretTipColor, {0, 0, 0}, 0, 1, -0.1);
        }
      }
    };
    const double sizeDraw = Mix(0.88, 1.08, Hash32(config.seed, 0x73706b, siteSeed, 0) / 4294967296.0);
    const auto frame = petalFrame(direction, normal, sizeDraw);
    organInstance(Spike, 0, 1, build, position, frame[0], frame[1], frame[2], NO_BEND, spikeletTimeline, sock, false);
    if (!flowering) return;
    // each flower its own instance, so it opens in its place
    const double flowerCount = js::Min(floretCount, IsNull(config.spikeFlowerCount) ? SPIKE_MAX_FLOWERS : Clamp(js::Round(config.spikeFlowerCount), 1, 600));
    auto placed = [&](const Vec3& local) { return vector3::Add(vector3::Scale(frame[0], local[0]), vector3::Add(vector3::Scale(frame[1], local[1]), vector3::Scale(frame[2], local[2]))); };
    for (double index = 0; index < flowerCount; index++) {
      const SpikeFloretPlace place = spikeFloretAt(index * (floretCount / flowerCount), floretCount);
      const Vec3 flowerBase = vector3::Add(position, placed(vector3::AddScaled(place.base, place.outward, place.reach / js::Sin(SPIKE_FLORET_LEAN) * 0.55)));
      const Vec3 flowerDirection = vector3::Norm(placed(vector3::Add(place.radial, {0, 0, 0.45})));
      const double siteStage = siteShift;
      siteShift += (flowerCount > 1 ? index / (flowerCount - 1) - 0.5 : 0) * js::Max(0, config.acropetalYears);
      emitUnit({flowerBase, flowerDirection, vector3::Norm(placed(place.side)), sock.wind, sock.order, sock.occlusion}, 1, -1, 0);
      siteShift = siteStage;
    }
  }

  // A flower's level for one a few pixels across: a cone of COROLLA_CONE_SIDES sides from
  // its base to the height of its outer whorl's petal tips, as wide as those petals reach
  // (a cupped petal's middle further than its tip), drawn in to the petals' area where
  // they cover less, coloured as they are from base to tip. coarseSpan: its width or its
  // depth, the greater.
  bool corollaAsCone = false;
  // a capitulum's fruit are instanced without a flower; a dehiscent fruit's template built open
  bool fruitOnly = false, fruitOpen = false;
  // a fruit template's indices that enclose its body (its mass's), the rest a pappus or seeds
  size_t fruitBodyIndices = SIZE_MAX;
  std::optional<double> massOverride;
  double coarseSpan = 0;
  // sums over the outer whorl's petals; petalArea over every petal and the corolla's tube
  struct CorollaSums {
    double reach = 0, tipHeight = 0, petalArea = 0;
    Vec3 baseColor{}, tipColor{};
  };
  void emitCorollaCone(const Sock& sock, const Vec3& side, const CorollaSums& sums, double petalCount) {
    double rimRadius = sums.reach / petalCount, rimHeight = sums.tipHeight / petalCount;
    const double halfChord = rimRadius * js::Sin(js::PI / COROLLA_CONE_SIDES);
    const double coneArea = COROLLA_CONE_SIDES * halfChord * sqrt(js::Max(0, rimRadius * rimRadius + rimHeight * rimHeight - halfChord * halfChord));
    if (!(coneArea > 0)) return;
    const double fit = sqrt(js::Min(1, sums.petalArea / coneArea));
    rimRadius *= fit;
    rimHeight *= fit;
    const double slant = sqrt(rimRadius * rimRadius + rimHeight * rimHeight);
    MeshBuffer& mesh = reproduction();
    const Vec3 axis = sock.direction;
    const Vec3 baseColor = vector3::Scale(sums.baseColor, 1 / petalCount), tipColor = vector3::Scale(sums.tipColor, 1 / petalCount);
    auto rim = [&](double turn, double u) {
      const Vec3 radial = vector3::RotAxis(side, axis, turn * js::PI * 2);
      return mesh.addVertex(vector3::AddScaled(vector3::AddScaled(sock.position, radial, rimRadius), axis, rimHeight),
                            vector3::Add(vector3::Scale(radial, rimHeight / slant), vector3::Scale(axis, -rimRadius / slant)), u, 1, tipColor, sock.wind, sock.order, sock.occlusion);
    };
    coarseSpan = js::Max(2 * rimRadius, rimHeight);
    if (PetalsPatterned(config)) {
      // read as a corolla tube's surface: round it, an apex for each side and the seam's rim
      // vertex twice, so u runs on unbroken
      for (uint32_t k = 0; k < COROLLA_CONE_SIDES; k++) {
        const double turn = static_cast<double>(k) / COROLLA_CONE_SIDES, next = static_cast<double>(k + 1) / COROLLA_CONE_SIDES;
        const uint32_t apex = mesh.addVertex(sock.position, vector3::Scale(axis, -1), COROLLA_TUBE_U + (turn + next) / 2, 0, baseColor, sock.wind, sock.order, sock.occlusion);
        const uint32_t from = rim(turn, COROLLA_TUBE_U + turn), to = rim(next, COROLLA_TUBE_U + next);
        mesh.tri(apex, to, from);
      }
      return;
    }
    // (the normals a petal's: off its lower face)
    const uint32_t apex = mesh.addVertex(sock.position, vector3::Scale(axis, -1), 0.5, 0, baseColor, sock.wind, sock.order, sock.occlusion);
    for (uint32_t k = 0; k < COROLLA_CONE_SIDES; k++) {
      const double turn = static_cast<double>(k) / COROLLA_CONE_SIDES;
      rim(turn, turn);
    }
    for (uint32_t k = 0; k < COROLLA_CONE_SIDES; k++) mesh.tri(apex, apex + 1 + (k + 1) % COROLLA_CONE_SIDES, apex + 1 + k);
  }

  // A flower's centre of stamens: they stand round its young receptacle (a fruit that ends in a
  // seeded face, in the floral centre's colour; else a small pistil), each a filament leaning out
  // and an anther.
  void emitStamens(const Sock& sock, const Vec3& side, double petalLength) {
    const Vec3 centreRgb = HexRgb(config.floralCenterColor.view());
    const int variant = organVariant ? organVariant->variant : 0;
    double receptacleRadius = petalLength * RECEPTACLE_AT_BLOOM;
    if (config.fruitTruncation > 0) {
      PericarpOptions options;
      options.maxRadius = receptacleRadius;
      options.elongation = config.fruitElongation;
      options.peak = config.fruitPeak;
      options.taper = config.fruitTaper;
      options.noCalyx = true;
      options.truncation = config.fruitTruncation;
      options.faceSeedCount = config.fruitFaceSeeds;
      options.faceSeedRadius = config.fruitFaceSeedRadius * receptacleRadius / js::Max(FRUIT_RADIUS_MIN, config.fruitScale);
      options.faceSeedSink = config.fruitFaceSeedSink;
      options.baseRadius = receptacleBaseRadius();
      options.skinU = FruitSkinPatterned(config) ? FRUIT_SKIN_U : 0;
      emitPericarp(sock.position, sock.direction, options, centreRgb, sock.wind, sock.order, sock.occlusion);
    } else {
      receptacleRadius *= 0.6;
      emitSphere(sock.position, receptacleRadius, receptacleRadius, centreRgb, sock.wind, sock.order, sock.occlusion, 3, 5);
    }
    const double stamenCount = js::Round(Clamp(config.stamenCount, 1, 400)), stamenLength = petalLength * Clamp(config.stamenLength, 0.05, 1.2);
    const Vec3 filamentRgb = !config.filamentColor.null && config.filamentColor.n > 0 ? HexRgb(config.filamentColor.view()) : vector3::Lerp(centreRgb, {1, 1, 1}, 0.45);
    const Vec3 antherRgb = !config.antherColor.null && config.antherColor.n > 0 ? HexRgb(config.antherColor.view()) : centreRgb;
    MeshBuffer& mesh = reproduction();
    for (double k = 0; k < stamenCount; k++) {
      const double azimuth = k * GOLDEN_ANGLE, place = (k + 0.5) / stamenCount;
      const Vec3 radial = vector3::RotAxis(side, sock.direction, azimuth);
      // the inner ones upright, the outer leaning out over the petals' bases
      const double lean = Mix(0.25, 0.85, place) + 0.12 * VariantDraw(variant, 0x57a3, static_cast<int>(k));
      const double length = stamenLength * (1 + 0.15 * VariantDraw(variant, 0x57a4, static_cast<int>(k)));
      const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(sock.direction, js::Cos(lean)), vector3::Scale(radial, js::Sin(lean))));
      const Vec3 across = vector3::Norm(vector3::Cross(sock.direction, radial)), facing = vector3::Norm(vector3::Cross(across, direction));
      const Vec3 base = vector3::AddScaled(sock.position, radial, receptacleRadius * Mix(0.6, 1.05, place));
      const uint32_t first = mesh.count;
      const double rows[4][2] = {{0, STAMEN_FILAMENT_WIDTH}, {STAMEN_FILAMENT, STAMEN_FILAMENT_WIDTH}, {STAMEN_FILAMENT, STAMEN_ANTHER_WIDTH}, {1, STAMEN_ANTHER_WIDTH * 0.7}};
      for (const auto& row : rows) {
        const Vec3 center = vector3::AddScaled(base, direction, row[0] * length);
        const Color color = row[1] < STAMEN_ANTHER_WIDTH * 0.5 ? filamentRgb : antherRgb;
        mesh.addVertex(vector3::AddScaled(center, across, -row[1] * length), facing, 0, row[0], color, sock.wind, sock.order, sock.occlusion);
        mesh.addVertex(vector3::AddScaled(center, across, row[1] * length), facing, 1, row[0], color, sock.wind, sock.order, sock.occlusion);
      }
      for (uint32_t row = 0; row < 3; row++) mesh.quad(first + row * 2, first + row * 2 + 1, first + row * 2 + 2, first + row * 2 + 3);
    }
  }

  double solitaryPeduncleRadius() const { return Clamp(config.fruitScale * 0.25, 0.0015, 0.005); }
  // the radius a flower's receptacle or a fruit ending in a seeded face keeps at its base: the
  // top of a lone flower's stalk
  double receptacleBaseRadius() const {
    return config.fruitTruncation > 0 && config.inflorescenceType == InflorescenceLayout::Solitary ? solitaryPeduncleRadius() * 0.8 : 0;
  }

  void emitUnit(const Sock& sock, double bloom, double fruit, double ripe, double scale = 1, bool asTemplate = false) {
    (void)ripe;
    if (!asTemplate && config.fruitSet < 1) {
      const bool sets = Hash32(config.seed, 0x5e7f, siteSeed, unitSerial++) / 4294967296.0 < js::Max(0, config.fruitSet);
      if (!sets) {
        fruit = -1;
        shedUnsetStalk(sock.position);
      }
    }
    if (!asTemplate) {
      lastStalk = -1;
      unitInstances(sock, scale, fruit >= 0);
      return;
    }
    const Vec3 organDirection = sock.direction, side = sock.side ? *sock.side : InitialNormal(organDirection);
    const Color fruitColor = Cat(immatureColor, matureColor);
    if (bloom > 0.15 && config.inflorescenceType != InflorescenceLayout::Strobilus) {
      const double petalLength = config.petalLength * bloom * scale;
      const double petalCount = Clamp(js::Round(js::OrElse(config.petalCount, 5)), 3, 60);
      const double whorls = Clamp(js::Round(js::OrElse(config.corollaWhorls, 1)), 1, 4);
      const double fusion = Clamp(js::OrElse(config.corollaFusion, 0), 0, 1);
      const double petalU = PetalsPatterned(config) ? PETAL_U : 0;
      const bool isZygo = config.floralSymmetry == FloralSymmetry::Zygomorphic;
      const PetalShades petalShades = PetalColors(config);
      const Vec3 petalBaseColor = petalShades.base, petalTipColor = petalShades.tip;
      const bool hasPetalTip = !config.petalTipColor.null && config.petalTipColor.n > 0;
      const bool hasLip = !config.labellumColor.null && config.labellumColor.n > 0;
      const Vec3 lipColor = hasLip ? HexRgb(config.labellumColor.view())
                                   : Vec3{Clamp(petalRgb[0] * 1.15, 0, 1), Clamp(petalRgb[1] * 0.55, 0, 1), Clamp(petalRgb[2] * 0.85, 0, 1)};
      const double labellumScale = !IsNull(config.labellumScale) ? config.labellumScale : 1.38;
      Vec3 lobeOrigin = sock.position;
      double tubeRimRadius = 0;
      MeshBuffer& mesh = reproduction();
      if (config.hoodBractRatio > 0) {
        // a hooded bract: from behind the flower's base, arching over its upper side
        const double hoodLength = petalLength * Clamp(config.hoodBractRatio, 0, 3);
        const Vec3 over = vector3::Norm(vector3::Cross(organDirection, side)), bractRgb = HexRgb(config.bractColor.view());
        emitPetal(vector3::AddScaled(sock.position, over, -petalLength * HOOD_BASE_BACK), vector3::Norm(vector3::AddScaled(organDirection, over, HOOD_LEAN)), side, hoodLength,
                  hoodLength * HOOD_HALF_WIDTH, bractRgb, vector3::Lerp(bractRgb, {1, 1, 1}, 0.12), sock.wind, sock.order, sock.occlusion, HOOD_CUP, 0.5);
      }
      CorollaSums coneSums;
      auto tubeRadiusAt = [&](double u) { return petalLength * Mix(0.14, 0.34 + 0.14 * u, js::Pow(u, 0.75)) * Clamp(config.corollaTubeWidth, 0.2, 2); };
      if (fusion > 0.12) {
        const double tubeLength = petalLength * fusion * 0.92;
        tubeRimRadius = tubeRadiusAt(1);
        if (corollaAsCone) {
          coneSums.petalArea += js::PI * (tubeRadiusAt(0) + tubeRimRadius) * tubeLength;
        } else {
          const int rings = 5, sides = static_cast<int>(js::Max(8, petalCount * 2)), stride = sides + 1;
          const uint32_t baseVertex = mesh.count;
          const Vec3 binormal = vector3::Cross(organDirection, side);
          for (int ring = 0; ring <= rings; ring++) {
            const double u = static_cast<double>(ring) / rings;
            const double rNow = tubeRadiusAt(u);
            const Vec3 center = vector3::AddScaled(sock.position, organDirection, u * tubeLength);
            const Vec3 color = vector3::Lerp(petalBaseColor, petalTipColor, u);
            for (int j = 0; j <= sides; j++) {
              const double theta = (static_cast<double>(j) / sides) * js::PI * 2;
              const Vec3 radial = vector3::Add(vector3::Scale(side, js::Cos(theta)), vector3::Scale(binormal, js::Sin(theta)));
              mesh.addVertex(vector3::AddScaled(center, radial, rNow), radial, (petalU > 0 ? COROLLA_TUBE_U : 0) + static_cast<double>(j) / sides, u, color, sock.wind, sock.order,
                             sock.occlusion);
            }
          }
          for (int ring = 0; ring < rings; ring++)
            for (int j = 0; j < sides; j++) {
              const uint32_t lower = baseVertex + static_cast<uint32_t>(ring * stride + j), upper = lower + static_cast<uint32_t>(stride);
              mesh.quad(lower, lower + 1, upper, upper + 1);
            }
        }
        lobeOrigin = vector3::AddScaled(sock.position, organDirection, tubeLength);
      }
      const double freeLength = petalLength * (1.0 - fusion * 0.55);
      // the perianth's outer and inner whorls apart: their angles off the axis, the inner one's
      // size, shape and colour
      const bool whorlAngled = !IsNull(config.outerWhorlAngleDeg) || !IsNull(config.innerWhorlAngleDeg);
      const bool hasInnerColor = !config.innerWhorlColor.null && config.innerWhorlColor.n > 0;
      const Vec3 innerRgb = hasInnerColor ? HexRgb(config.innerWhorlColor.view()) : petalRgb;
      const Vec3 innerBaseColor = hasPetalTip ? innerRgb : vector3::Scale(innerRgb, 0.82);
      const Vec3 innerTipColor = hasPetalTip ? petalTipColor : vector3::Lerp(innerRgb, {1, 1, 1}, 0.22);
      const double outerApex = Clamp(js::OrElse(config.petalApexShape, 0), 0, 1);
      const double innerApex = IsNull(config.innerWhorlApexShape) ? outerApex : Clamp(config.innerWhorlApexShape, 0, 1);
      for (double whorl = 0; whorl < whorls; whorl++) {
        const double whorlFraction = whorls > 1 ? whorl / (whorls - 1) : 0;
        const double cupX = Clamp(js::OrElse(config.corollaCup, 0), 0, 1.5), cupClamped = js::Min(1, cupX);
        const double pitchUp = js::Min(0.985, Mix(Mix(0.45, 0.86, whorlFraction), Mix(0.72, 0.95, whorlFraction), cupX));
        const double pitchOut = js::Sqrt(js::Max(0.05, 1 - pitchUp * pitchUp));
        const double whorlLength = freeLength * Mix(1.0, Clamp(config.innerWhorlLength, 0.1, 2), whorlFraction);
        const double azimuthOffset = JsMod(whorl, 2) * (js::PI / petalCount);
        for (double k = 0; k < petalCount; k++) {
          const OrganVariant* petalVariant = organVariant && organVariant->petal > 0 ? organVariant : nullptr;
          auto petalDraw = [&](int i) { return VariantDraw(petalVariant->variant, 0x9e7a, static_cast<int>(whorl * 97 + k * 5 + i)); };
          const double azimuth = azimuthOffset + (k / petalCount) * js::PI * 2 + (petalVariant ? petalVariant->petal * 0.3 * (js::PI / petalCount) * petalDraw(0) : 0);
          const Vec3 radial = vector3::RotAxis(side, organDirection, azimuth);
          double lobeLength = whorlLength * (tubeRimRadius > 0 ? Clamp(config.corollaTubeWidth, 0.2, 1) : 1);
          double lobeHalfWidth = whorlLength * (petalCount > 6 ? PETAL_HALF_WIDTH_MANY : PETAL_HALF_WIDTH) * (1 + 0.5 * cupClamped) * (tubeRimRadius > 0 ? Clamp(config.corollaTubeWidth, 0.2, 2) : 1);
          double cup = Mix(0.16, 0.42, cupClamped) * Mix(1, 0.35, (cupX - cupClamped) / 0.5);
          Vec3 baseColor = petalBaseColor, tipColor = petalTipColor;
          double outward = pitchOut, upward = pitchUp;
          if (whorlAngled) {
            auto pitchAngle = [&](double fraction) {
              const double up = js::Min(0.985, Mix(Mix(0.45, 0.86, fraction), Mix(0.72, 0.95, fraction), cupX));
              return js::Atan2(js::Sqrt(js::Max(0.05, 1 - up * up)), up);
            };
            const double outerAngle = IsNull(config.outerWhorlAngleDeg) ? pitchAngle(0) : DegreesToRadians(Clamp(config.outerWhorlAngleDeg, 0, 170));
            const double innerAngle = IsNull(config.innerWhorlAngleDeg) ? pitchAngle(1) : DegreesToRadians(Clamp(config.innerWhorlAngleDeg, 0, 170));
            const double angle = Mix(outerAngle, innerAngle, whorlFraction);
            outward = js::Sin(angle);
            upward = js::Cos(angle);
          }
          if (config.innerWhorlWidth != 1) lobeHalfWidth *= Mix(1, Clamp(config.innerWhorlWidth, 0.2, 3), whorlFraction);
          if (hasInnerColor && whorlFraction > 0) {
            baseColor = vector3::Lerp(petalBaseColor, innerBaseColor, whorlFraction);
            tipColor = vector3::Lerp(petalTipColor, innerTipColor, whorlFraction);
          }
          if (isZygo && whorl == 0) {
            if (k == 0) {
              lobeLength *= labellumScale;
              lobeHalfWidth *= !IsNull(config.labellumScale) ? labellumScale * 1.07 : 1.48;
              cup = labellumScale < 1 ? 0.75 : 0.36;
              baseColor = lipColor;
              tipColor = hasLip ? vector3::Lerp(lipColor, petalTipColor, 0.3) : petalTipColor;
              outward = 0.92;
              upward = 0.38;
            } else if (k == 1 || k == petalCount - 1) {
              lobeLength *= 1.05;
              lobeHalfWidth *= 0.72;
              outward = 0.96;
              upward = 0.28;
            } else {
              lobeLength *= 0.95;
              outward = 0.65;
              upward = 0.75;
            }
          }
          if (petalVariant) {
            lobeLength *= 1 + petalVariant->petal * 0.22 * petalDraw(1);
            lobeHalfWidth *= 1 + petalVariant->petal * 0.18 * petalDraw(2);
            upward += petalVariant->petal * 0.15 * petalDraw(3);
          }
          const Vec3 lobeDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, outward), vector3::Scale(organDirection, upward)));
          const Vec3 lobeStart = tubeRimRadius > 0 ? vector3::AddScaled(lobeOrigin, radial, tubeRimRadius * 0.95) : sock.position;
          if (corollaAsCone) {
            coneSums.petalArea += 2 * lobeHalfWidth * lobeLength * PETAL_FILL;
            if (whorl > 0) continue;
            const Vec3 petalSide = vector3::Norm(vector3::Cross(organDirection, radial)), petalNormal = vector3::Norm(vector3::Cross(petalSide, lobeDirection));
            const Vec3 tip = vector3::Sub(vector3::AddScaled(lobeStart, lobeDirection, lobeLength), sock.position);
            const Vec3 middle = vector3::Sub(vector3::AddScaled(vector3::AddScaled(lobeStart, lobeDirection, 0.5 * lobeLength), petalNormal, lobeLength * cup), sock.position);
            auto offAxis = [&](const Vec3& point) { return vector3::Len(vector3::Perp(point, organDirection)); };
            coneSums.tipHeight += vector3::Dot(tip, organDirection);
            coneSums.reach += js::Max(offAxis(tip), js::Hypot(offAxis(middle), lobeHalfWidth * PETAL_MID_WIDTH));
            coneSums.baseColor = vector3::Add(coneSums.baseColor, baseColor);
            coneSums.tipColor = vector3::Add(coneSums.tipColor, tipColor);
            continue;
          }
          emitPetal(lobeStart, lobeDirection, vector3::Norm(vector3::Cross(organDirection, radial)), lobeLength, lobeHalfWidth, baseColor, tipColor, sock.wind, sock.order, sock.occlusion, cup,
                    innerApex != outerApex ? Mix(outerApex, innerApex, whorlFraction) : outerApex, Clamp(js::OrElse(config.petalCurl, 0), 0, 1), petalU, config.petalTeeth,
                    config.petalToothDepth);
        }
      }
      const double tubeWidth = Clamp(config.corollaTubeWidth, 0.2, 2);
      if (corollaAsCone)
        emitCorollaCone(sock, side, coneSums, petalCount);
      else if (config.stamenCount >= 1)
        emitStamens(sock, side, petalLength);
      else if (tubeRimRadius > 0 && tubeWidth < 1)
        emitSphere(lobeOrigin, tubeRimRadius * 0.55, tubeRimRadius * 0.55, HexRgb(config.floralCenterColor.view()), sock.wind, sock.order, sock.occlusion, 3, 5);
      else
        emitSphere(sock.position, petalLength * 0.22, petalLength * 0.22, HexRgb(config.floralCenterColor.view()), sock.wind, sock.order, sock.occlusion, 3, 5);
    }
    if (fruit > 0.12) {
      const double fruitRadius = config.fruitScale * fruit * scale;
      PericarpOptions options;
      options.maxRadius = fruitRadius;
      options.elongation = config.fruitElongation;
      options.peak = config.fruitPeak;
      options.taper = config.fruitTaper;
      options.polarIndent = config.fruitPolarIndent;
      options.ribCount = js::Round(config.fruitRibCount);
      options.ribDepth = config.fruitRibDepth;
      options.flat = config.fruitFlatness;
      options.loment = config.fruitLoment;
      options.gravityBend = noFruitGravity ? 0 : config.fruitGrav;
      options.curvature = config.fruitCurve;
      options.packed = config.fruitAggregation == PericarpAggregation::PackedDrupelets;
      options.groundRest = !asTemplate && config.prostrate > 0.35 && fruitRadius > 0.08;
      options.noCalyx = config.inflorescenceType == InflorescenceLayout::Strobilus || !config.fruitCalyxPersists;
      options.wingCount = config.fruitWingCount;
      options.wingLength = config.fruitWingLength;
      options.wingWidth = config.fruitWingWidth;
      options.wingSpreadDeg = config.fruitWingSpreadDeg;
      options.shortWingCount = config.fruitShortWings;
      options.shortWingRatio = config.fruitShortWingRatio;
      options.cupuleCover = config.fruitCupuleCover;
      options.cupuleSpines = config.fruitCupuleSpines;
      options.truncation = config.fruitTruncation;
      options.faceSeedCount = config.fruitFaceSeeds;
      // (the seeds keep their share of the fruit as it swells)
      options.faceSeedRadius = config.fruitFaceSeedRadius * fruitRadius / js::Max(FRUIT_RADIUS_MIN, config.fruitScale);
      options.faceSeedSink = config.fruitFaceSeedSink;
      options.baseRadius = receptacleBaseRadius();
      if (fruitOpen) {
        options.valveCount = config.fruitValves;
        options.valveOpen = DegreesToRadians(Clamp(config.fruitValveOpenDeg, 5, 170));
        options.seedCount = config.fruitSeedCount;
        options.seedRadius = config.fruitSeedRadius * fruitRadius / js::Max(FRUIT_RADIUS_MIN, config.fruitScale);
        options.seedColor = HexRgb(config.fruitSeedColor.view());
      }
      options.skinU = FruitSkinPatterned(config) ? FRUIT_SKIN_U : 0;
      const Tip pericarpTip = emitPericarp(sock.position, organDirection, options, fruitColor, sock.wind, sock.order, sock.occlusion);
      if (config.inflorescenceType == InflorescenceLayout::Solitary && config.terminalOrgan == TerminalOrgan::VegetativeCrown)
        emitTermOrgan(pericarpTip.tipPosition, pericarpTip.tipDirection, fruitRadius * 2.2, TerminalOrgan::VegetativeCrown, sock.wind, sock.order, sock.occlusion);
      // an achene's beak and pappus (a dandelion's, a salsify's): a slender stalk from its tip,
      // then a parasol of bristles
      const double sizeShare = fruitRadius / js::Max(FRUIT_RADIUS_MIN, config.fruitScale);
      const double beakLength = Clamp(config.fruitBeakLength, 0, 0.1) * sizeShare, pappusLength = Clamp(config.fruitPappusLength, 0, 0.1) * sizeShare;
      if (beakLength > 0 || pappusLength > 0) {
        fruitBodyIndices = reproduction().indices.size();
        const Vec3 tipDirection = vector3::Norm(pericarpTip.tipDirection);
        Vec3 plumeBase = pericarpTip.tipPosition;
        if (beakLength > 0) {
          const Vec3 beakEnd = vector3::AddScaled(plumeBase, tipDirection, beakLength);
          stalk(plumeBase, beakEnd, fruitRadius * PAPPUS_BEAK_RADIUS, fruitRadius * PAPPUS_BEAK_RADIUS * 0.6, fruitColor, sock.wind, sock.order, sock.occlusion, 0, std::nullopt, 2);
          plumeBase = beakEnd;
        }
        if (pappusLength > 0) {
          const Vec3 pappusRgb = HexRgb(config.fruitPappusColor.view());
          const double spread = DegreesToRadians(Clamp(config.fruitPappusSpreadDeg, 5, 120));
          const Vec3 across = InitialNormal(tipDirection);
          for (double k = 0; k < PAPPUS_BRISTLES; k++) {
            const Vec3 radial = vector3::RotAxis(across, tipDirection, k / PAPPUS_BRISTLES * js::PI * 2);
            const Vec3 bristle = vector3::Norm(vector3::Add(vector3::Scale(tipDirection, js::Cos(spread)), vector3::Scale(radial, js::Sin(spread))));
            emitPetal(plumeBase, bristle, vector3::Norm(vector3::Cross(tipDirection, radial)), pappusLength, pappusLength * PAPPUS_BRISTLE_WIDTH, pappusRgb, pappusRgb, sock.wind, sock.order,
                      sock.occlusion, -0.12);
          }
        }
      }
    }
  }

  // A cyme: each axis ends in a flower and goes on from below it. Dichasial: two laterals
  // under every flower, a level a time; scorpioid (helicoid): one, on alternate sides, the
  // whole coiled toward the youngest buds at its tip. The oldest flower opens first, the
  // rest later by their place (acropetalYears).
  void buildCyme(const Site& site, const Vec3& peduncleDirection, const Vec3& side, const Vec3& stalkColor, double bloom, double fruit, double ripe) {
    const double flowerCount = Clamp(js::Round(config.cymeFlowers), 1, CYME_FLOWERS_MAX), opening = js::Max(0, config.acropetalYears);
    // on a scape, from its top; else on a peduncle of its own
    const double pedicel = js::Max(0.006, config.petalLength * RACEME_PEDICEL_RATIO), radius = site.hasCulm ? config.scapeRadius * 0.5 : solitaryPeduncleRadius() * 0.6;
    const Vec3 headPosition = site.hasCulm ? site.position : vector3::AddScaled(site.position, peduncleDirection, config.peduncleLen * 0.55);
    const double peduncleArch = 0.06;
    if (!site.hasCulm && config.cymeForm == CymeForm::Dichasial)
      stalk(site.position, headPosition, solitaryPeduncleRadius(), solitaryPeduncleRadius() * 0.8, stalkColor, site.wind, site.order, site.occlusion, peduncleArch);
    const double siteStage = siteShift;
    auto flower = [&](const Vec3& at, const Vec3& direction, const Vec3& flowerSide, double share) {
      const Vec3 tip = vector3::AddScaled(at, direction, pedicel);
      stalk(at, tip, radius * 0.6, radius * 0.5, stalkColor, site.wind, site.order, site.occlusion, 0);
      const Vec3 unitDirection = vector3::Norm(vector3::Add(direction, vector3::Scale(grower.gravityDirection, grower.sensedGravity * config.fruitGrav * 0.6)));
      siteShift = siteStage + (share - 0.5) * opening;
      emitUnit({tip, unitDirection, flowerSide, site.wind, site.order, site.occlusion}, bloom, fruit, ripe, Mix(1, 0.8, share));
      siteShift = siteStage;
    };
    if (config.cymeForm == CymeForm::Dichasial) {
      const double levels = js::Max(0, js::Round(js::Log2(flowerCount + 1)) - 1);
      const double spread = DegreesToRadians(CYME_FORK_DEG);
      struct Fork {
        Vec3 at, direction, side;
        double level, length;
      };
      std::vector<Fork> forks{{headPosition, peduncleDirection, side, 0, js::Max(pedicel * 2, config.peduncleLen * 0.3)}};
      for (size_t f = 0; f < forks.size(); f++) {
        const Fork fork = forks[f];
        flower(fork.at, fork.direction, fork.side, levels > 0 ? fork.level / levels : 0);
        if (fork.level >= levels) continue;
        // each pair turned a quarter from the last (decussate)
        const Vec3 forkSide = vector3::Norm(vector3::Cross(fork.direction, fork.side));
        for (double sign = -1; sign <= 1; sign += 2) {
          const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(fork.direction, js::Cos(spread)), vector3::Scale(fork.side, sign * js::Sin(spread))));
          const Vec3 end = vector3::AddScaled(fork.at, direction, fork.length);
          stalk(fork.at, end, radius, radius * 0.8, stalkColor, site.wind, site.order, site.occlusion, 0);
          forks.push_back({end, direction, forkSide, fork.level + 1, fork.length * CYME_FORK_SHORTENING});
        }
      }
      return;
    }
    // scorpioid: an axis curling ever tighter, its flowers alternating on its two flanks
    const Vec3 curlAxis = vector3::Norm(vector3::Cross(peduncleDirection, side));
    const double step = js::Max(pedicel * 0.8, config.peduncleLen * 0.6 / flowerCount);
    // (one stalk from its peduncle's foot, arched as a lone stalk is, through every flower's
    // place, ending, closed, at the youngest's: each of a cyme's axes ends in a flower)
    Vec3 at = headPosition, direction = peduncleDirection;
    std::vector<Vec3> axis;
    std::vector<double> radii;
    if (!site.hasCulm) {
      const double peduncleLength = vector3::Len(vector3::Sub(headPosition, site.position));
      const Vec3 control = vector3::Add(vector3::Lerp(site.position, headPosition, 0.5), {0, peduncleLength * peduncleArch, 0});
      for (double t = 0; t < 1; t += 0.25) {
        axis.push_back(vector3::Add(vector3::Add(vector3::Scale(site.position, (1 - t) * (1 - t)), vector3::Scale(control, 2 * t * (1 - t))), vector3::Scale(headPosition, t * t)));
        radii.push_back(Mix(solitaryPeduncleRadius(), radius, t));
      }
    }
    // (the axis made before the flowers on it, so they keep on it as it keeps inside bounds)
    struct CymeFlower {
      Vec3 at, direction, side;
      double share;
    };
    std::vector<CymeFlower> flowers;
    for (double k = 0; k < flowerCount; k++) {
      const double share = flowerCount > 1 ? k / (flowerCount - 1) : 0;
      const Vec3 flank = vector3::RotAxis(side, direction, JsMod(k, 2) < 1 ? CYME_FLANK : -CYME_FLANK);
      flowers.push_back({at, vector3::Norm(vector3::Add(flank, vector3::Scale(direction, 0.4))), vector3::Norm(vector3::Cross(direction, flank)), share});
      axis.push_back(at);
      radii.push_back(Mix(radius, radius * 0.5, share));
      at = vector3::AddScaled(at, direction, step);
      direction = vector3::RotAxis(direction, curlAxis, CYME_CURL * share);
    }
    stalkPath(axis, radii, stalkColor, site.wind, site.order, site.occlusion);
    for (const CymeFlower& each : flowers) flower(each.at, each.direction, each.side, each.share);
  }
  void buildScaffold(const Site& site, double bloom, double fruit, double ripe) {
    const InflorescenceLayout type = config.inflorescenceType;
    const Vec3 stalkColor = HexRgb(config.stalkColor.view());
    Vec3 peduncleDirection = vector3::Norm(vector3::Add(site.direction, vector3::Scale(grower.gravityDirection, grower.sensedGravity * config.peduncleGrav * 0.85)));
    if (!IsNull(config.peduncleBend)) {
      // the peduncle's top turns its head that far off the stalk's line, down toward gravity
      // (on a plumb stalk, to a side of its own)
      const Vec3 stalkLine = vector3::Norm(site.direction), down = vector3::Perp(grower.gravityDirection, stalkLine);
      const Vec3 turnTo = vector3::Len(down) > 0.05 ? vector3::Norm(down) : vector3::RotAxis(InitialNormal(stalkLine), stalkLine, Hash32(config.seed, siteSeed, 0x62656e64) / 4294967296.0 * js::PI * 2);
      const double bend = DegreesToRadians(Clamp(config.peduncleBend, 0, 180));
      peduncleDirection = vector3::Norm(vector3::Add(vector3::Scale(stalkLine, js::Cos(bend)), vector3::Scale(turnTo, js::Sin(bend))));
    }
    const Vec3 side = InitialNormal(peduncleDirection);
    const Sock siteSock = sockOf(site);
    if (config.spatheWrap > 0.08) {
      const double spatheLength = (IsNull(config.spatheLength) ? js::Max(0.08, config.petalLength * (3.2 / 1.65)) : config.spatheLength) * config.spatheWrap;
      const bool hasSpatheColor = !config.spatheColor.null && config.spatheColor.n > 0, hasSpatheTip = !config.spatheTipColor.null && config.spatheTipColor.n > 0;
      const Vec3 spatheRgb = hasSpatheColor ? HexRgb(config.spatheColor.view()) : petalRgb;
      const Vec3 spatheTipRgb = hasSpatheTip ? HexRgb(config.spatheTipColor.view()) : hasSpatheColor ? spatheRgb
                                                                                                     : Vec3{1, 1, 1};
      const double halfWidth = Clamp(config.spatheWidth, 0.1, 1.5) * 0.5;
      auto build = [&]() { emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, halfWidth, spatheRgb, spatheTipRgb, {0, 0, 0}, 0, 1, 0.42); };
      // several bracts stand evenly round the stalk's top (a bougainvillea's three)
      const double spatheCount = Clamp(js::Round(config.spatheCount), 1, 12);
      for (double k = 0; k < spatheCount; k++) {
        const Vec3 spatheSide = k == 0 ? side : vector3::RotAxis(side, peduncleDirection, k / spatheCount * js::PI * 2);
        const Vec3 spatheDirection = IsNull(config.spatheSpread) ? vector3::Norm(vector3::Add(peduncleDirection, vector3::Scale(spatheSide, 0.28)))
                                                                 : vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, js::Cos(DegreesToRadians(config.spatheSpread))),
                                                                                              vector3::Scale(spatheSide, js::Sin(DegreesToRadians(config.spatheSpread)))));
        const auto frame = petalFrame(spatheDirection, vector3::Norm(vector3::Cross(peduncleDirection, spatheSide)), spatheLength);
        organInstance(Spathe, 0, 0, build, site.position, frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, siteSock, false);
      }
    }
    if (type == InflorescenceLayout::Solitary || type == InflorescenceLayout::Strobilus) {
      const bool isRest = type == InflorescenceLayout::Solitary && config.prostrate > 0.35 && config.fruitScale > 0.08;
      const double peduncleRadius = solitaryPeduncleRadius(), peduncleReach = type == InflorescenceLayout::Strobilus ? 0.05 : config.peduncleLen * 0.55;
      const Vec3 heldPeduncle = heldOffGround(site.position, peduncleDirection, peduncleReach, peduncleRadius);
      const Vec3 headPosition = site.hasCulm || isRest ? site.position : vector3::AddScaled(site.position, heldPeduncle, peduncleReach);
      if (!site.hasCulm && !isRest)
        stalk(site.position, headPosition, peduncleRadius, peduncleRadius * 0.8, type == InflorescenceLayout::Strobilus ? HexRgb(config.barkColor.view()) : stalkColor, site.wind,
              site.order, site.occlusion, 0.06);
      const Vec3 unitDirection = vector3::Norm(vector3::Add(vector3::Scale(heldPeduncle, 0.42), vector3::Scale(grower.gravityDirection, grower.sensedGravity * config.fruitGrav * 0.88)));
      emitUnit({headPosition, unitDirection, side, site.wind, site.order, site.occlusion}, type == InflorescenceLayout::Strobilus ? 0 : bloom,
               type == InflorescenceLayout::Strobilus ? js::Max(0.5, fruit) : fruit, ripe);
      return;
    }
    if (type == InflorescenceLayout::Cyme) {
      buildCyme(site, peduncleDirection, side, stalkColor, bloom, fruit, ripe);
      return;
    }
    if (type == InflorescenceLayout::Capitulum) {
      const double capitulumRadius = config.capitulumRadius;
      const bool hasCap = !IsNull(capitulumRadius);
      const double headScale = hasCap ? capitulumRadius / 0.055 : Clamp(js::Max(0.55, grower.effectiveLeafSize * 1.4), 0.55, 1.8);
      Vec3 headPosition = site.hasCulm ? site.position : vector3::AddScaled(site.position, peduncleDirection, 0.08 * headScale);
      if (hasCap && !site.hasCulm && site.stem) {
        const double neck = js::Max(0.08 * headScale, config.peduncleLen);
        const Grower::Stem& stem = *site.stem;
        const Vec3 controlPoint = vector3::AddScaled(stem.position, stem.direction, neck * 0.7);
        headPosition = vector3::AddScaled(controlPoint, peduncleDirection, neck * 0.6);
        stalk(stem.position, headPosition, stem.radius, js::Max(stem.radius, capitulumRadius * 0.12), stalkColor, site.wind, site.order, site.occlusion, 0, controlPoint, 10);
      } else if (!site.hasCulm)
        stalk(site.position, headPosition, 0.005 * headScale, 0.004 * headScale, stalkColor, site.wind, site.order, site.occlusion);
      {
        const double discRadius = hasCap ? capitulumRadius : 0.055 * headScale, discDepth = hasCap ? 0.4 : 0.026 / 0.055;
        const Vec3 discSide = InitialNormal(peduncleDirection), discBinormal = vector3::Cross(peduncleDirection, discSide);
        const Vec3 discRgb = HexRgb(config.discColor.view());
        auto build = [&]() { emitSphereAxis({0, 0, 0}, {0, 0, 1}, 1, discDepth, discRgb, {0, 0, 0}, 0, 1, hasCap ? 5 : 4, hasCap ? 16 : 6); };
        // the involucre: bracts round the receptacle's back, in overlapping series, the outer the
        // longest and the most spread (template units: the disc's radius 1, facing +Z)
        const double bractCount = js::Round(Clamp(config.involucreBracts, 0, 120));
        auto buildHead = [&]() {
          MeshBuffer& mesh = reproduction();
          const size_t firstVertex = mesh.positions.size() / 3;
          build();
          const Vec3 calyxRgb = HexRgb(config.calyxColor.view());
          // the involucre's receptacle: its back the bracts' green, from just behind the rim
          if (bractCount > 0)
            for (size_t v = firstVertex; v < mesh.positions.size() / 3; v++) {
              const double behind = Clamp(-mesh.positions[v * 3 + 2] / (discDepth * INVOLUCRE_BACK_BLEND), 0, 1);
              for (int c = 0; c < 3; c++) mesh.colors[v * 3 + c] = static_cast<float>(Mix(mesh.colors[v * 3 + c], calyxRgb[c], behind));
            }
          const double bractLength = Clamp(config.involucreBractLength, 0.05, 1.5);
          for (double k = 0; k < bractCount; k++) {
            const double series = JsMod(k, INVOLUCRE_SERIES), inward = series / (INVOLUCRE_SERIES - 1);
            const double azimuth = k * GOLDEN_ANGLE, reach = Mix(0.97, 0.6, inward);
            const Vec3 radial = {js::Cos(azimuth), js::Sin(azimuth), 0};
            const Vec3 foot = {radial[0] * reach, radial[1] * reach, -discDepth * js::Sqrt(js::Max(0, 1 - reach * reach)) * 0.92};
            const double back = Mix(0.35, 0.75, inward);
            const Vec3 direction = vector3::Norm({radial[0] * js::Cos(back), radial[1] * js::Cos(back), -js::Sin(back)});
            const double length = bractLength * (1 - INVOLUCRE_SERIES_SHORTENING * inward);
            emitPetal(foot, direction, vector3::Norm(vector3::Cross({0, 0, 1}, radial)), length, length * INVOLUCRE_WIDTH, vector3::Scale(calyxRgb, 0.9), vector3::Scale(calyxRgb, 1.1), {0, 0, 0}, 0, 1,
                      0.12);
          }
        };
        const Vec3 discX = vector3::Scale(discSide, discRadius), discY = vector3::Scale(discBinormal, discRadius), discZ = vector3::Scale(peduncleDirection, discRadius);
        const double floretPitch = config.discPitch;
        if (IsNull(floretPitch))
          organInstance(Disc, hasCap ? 0 : 1, 0, buildHead, headPosition, discX, discY, discZ, NO_BEND, stalkTimeline, siteSock, false);
        else {
          // the disc florets (achenes as it ripens) in a Vogel spiral over the receptacle's dome,
          // in template units (the disc's radius 1)
          const bool hasOpenFlorets = !config.openFloretColor.null && config.openFloretColor.n > 0;
          const Vec3 openRgb = hasOpenFlorets ? HexRgb(config.openFloretColor.view()) : discRgb;
          const double openFrom = 1 - Clamp(config.openFloretShare, 0, 1);
          auto buildFlorets = [&]() {
            buildHead();
            const double pitch = Clamp(floretPitch, 0.001, 0.02) / discRadius;
            const double floretCount = js::Round(js::PI * DISC_FLORET_REACH * DISC_FLORET_REACH / (pitch * pitch));
            for (double k = 0; k < floretCount; k++) {
              const double reach = DISC_FLORET_REACH * js::Sqrt((k + 0.5) / floretCount), turn = k * GOLDEN_ANGLE;
              const double x = reach * js::Cos(turn), y = reach * js::Sin(turn), z = discDepth * js::Sqrt(js::Max(0, 1 - reach * reach));
              const Vec3 surfaceNormal = vector3::Norm({x, y, z / (discDepth * discDepth)});
              const double shade = 1 + DISC_FLORET_SHADE_SPREAD * (static_cast<double>(Hash32(config.seed, 0x5eed, static_cast<uint32_t>(k)) % 1000) / 500 - 1);
              const double open = hasOpenFlorets ? Clamp((reach / DISC_FLORET_REACH - openFrom) / OPEN_FLORET_EDGE, 0, 1) : 0;
              emitSunkSeed({x, y, z}, surfaceNormal, pitch * 0.5, pitch * 0.5 * DISC_FLORET_RISE, 0.5, vector3::Scale(vector3::Lerp(discRgb, openRgb, open), shade), {0, 0, 0}, 0, 1, 2, 6);
            }
          };
          auto buildSmooth = [&]() {
            build();
            coarseSpan = 2;
          };
          organInstance(Disc, hasCap ? 0 : 1, 0, buildFlorets, buildSmooth, headPosition, discX, discY, discZ, NO_BEND, stalkTimeline, siteSock, false);
        }
      }
      const Vec3 rayRgb = HexRgb(config.rayColor.view());
      // the tips a lighter shade of the ray's own hue
      const Vec3 rayTipRgb = {js::Min(1, rayRgb[0] * RAY_TIP_LIGHTEN), js::Min(1, rayRgb[1] * RAY_TIP_LIGHTEN), js::Min(1, rayRgb[2] * RAY_TIP_LIGHTEN)};
      const double rayCount = js::Max(3, js::Round(config.rayCount));
      const double rayLength = hasCap ? capitulumRadius * config.rayLengthRatio : 0.12 * headScale;
      const double rayWidth = (hasCap ? js::Min(capitulumRadius * 0.5, (2 * js::PI * capitulumRadius / rayCount) * 1.4) : 0.028 * headScale) * Clamp(config.rayWidthRatio, 0.2, 3);
      // a double head: each inner series fewer, shorter, set further in and cupped up over the disc
      const double series = Clamp(js::Round(config.rayWhorls), 1, 12);
      for (double whorl = 0; whorl < series; whorl++) {
        const double inward = whorl / series, whorlCount = js::Max(3, js::Round(rayCount * (1 - RAY_SERIES_THINNING * inward)));
        const double whorlLength = rayLength * (1 - RAY_SERIES_SHORTENING * inward), cup = inward * DegreesToRadians(Clamp(config.rayInnerCupDeg, 0, 170));
        const double rayJitter = Clamp(js::OrElse(config.petalJitter, 0), 0, 1);
        for (double ray = 0; ray < whorlCount; ray++) {
          auto rayDraw = [&](uint32_t i) { return rayJitter > 0 ? Hash32(config.seed, 0x7a15, static_cast<uint32_t>(whorl * 997 + ray), i) / 4294967296.0 * 2 - 1 : 0.0; };
          const Vec3 radial = vector3::RotAxis(side, peduncleDirection, (ray / whorlCount + whorl * 0.38 + rayJitter * RAY_JITTER_PLACE * rayDraw(0) / whorlCount) * js::PI * 2);
          const double lean = cup + rayJitter * RAY_JITTER_LEAN * rayDraw(1);
          const Vec3 rayDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, js::Cos(lean)), vector3::Scale(peduncleDirection, js::Sin(lean))));
          const auto frame = petalFrame(rayDirection, vector3::Norm(vector3::Cross(peduncleDirection, radial)), whorlLength * (1 + rayJitter * RAY_JITTER_LENGTH * rayDraw(2)));
          auto build = [&]() {
            emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, rayWidth / rayLength, rayRgb, rayTipRgb, {0, 0, 0}, 0, 1, 0.14,
                      Clamp(js::OrElse(config.petalApexShape, 0), 0, 1), Clamp(js::OrElse(config.petalCurl, 0), 0, 1), PetalsPatterned(config) ? PETAL_U : 0, config.petalTeeth, config.petalToothDepth);
          };
          const Vec3 rayBase = vector3::AddScaled(vector3::AddScaled(headPosition, radial, 0.044 * headScale * (1 - inward)), peduncleDirection, hasCap ? capitulumRadius * 0.3 * inward : 0);
          organInstance(Ray, 0, 0, build, rayBase, frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, siteSock, false);
        }
      }
      // the head's fruit (achenes): from the receptacle, spread evenly over the cap of directions
      // within capitulumFruitSpreadDeg of its axis; up to 90 their feet spread over the disc's
      // face (a sunflower's), past it round the receptacle's dome (a dandelion's clock)
      const double headFruit = js::Round(Clamp(config.capitulumFruits, 0, 2000));
      if (headFruit > 0) {
        const double discRadius = hasCap ? capitulumRadius : 0.055 * headScale, discDepth = hasCap ? 0.4 : 0.026 / 0.055;
        const double spread = DegreesToRadians(Clamp(config.capitulumFruitSpread, 0, 180)), capCosine = js::Cos(spread), sink = Clamp(config.capitulumFruitSink, 0, 1) * fruitLength;
        const Vec3 discSide = InitialNormal(peduncleDirection);
        fruitOnly = true;
        for (double k = 0; k < headFruit; k++) {
          const double share = (k + 0.5) / headFruit, fromAxis = spread > 1e-3 ? js::Acos(1 - (1 - capCosine) * share) : 0;
          double reach = 0, rise = 0;
          if (spread <= js::PI / 2) {
            reach = spread > 1e-3 ? js::Sin(fromAxis) / js::Sin(spread) : js::Sqrt(share);
            rise = discDepth * js::Sqrt(js::Max(0, 1 - reach * reach));
          } else {
            reach = js::Sin(fromAxis);
            rise = discDepth * js::Cos(fromAxis);
          }
          const Vec3 radial = vector3::RotAxis(discSide, peduncleDirection, k * GOLDEN_ANGLE);
          const Vec3 fruitDirection = vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, js::Cos(fromAxis)), vector3::Scale(radial, js::Sin(fromAxis))));
          const Vec3 foot = vector3::AddScaled(vector3::Add(headPosition, vector3::Add(vector3::Scale(radial, reach * discRadius * DISC_FLORET_REACH), vector3::Scale(peduncleDirection, rise * discRadius))),
                                               fruitDirection, -sink);
          emitUnit({foot, fruitDirection, vector3::Norm(vector3::Cross(peduncleDirection, radial)), site.wind, site.order, site.occlusion}, 0, fruit, ripe);
        }
        fruitOnly = false;
      }
      return;
    }
    if (type == InflorescenceLayout::Umbel) {
      const Vec3 apex = vector3::AddScaled(site.position, peduncleDirection, config.peduncleLen);
      stalk(site.position, apex, 0.006, 0.004, stalkColor, site.wind, site.order, site.occlusion);
      const double unitCount = js::Max(1, js::Round(config.unitsPerTier));
      const double spokeLength = IsNull(config.umbelRayLength) ? js::Max(0.06, config.peduncleLen * 0.45) : config.umbelRayLength;
      const double clusterSize = Clamp(js::Round(config.panicleClusterSize), 1, UMBEL_CLUSTER_MAX);
      const double clusterPedicel = IsNull(config.umbelletRayLength) ? js::Max(0.006, config.petalLength * 1.5) : config.umbelletRayLength;
      if (!IsNull(config.umbelRaySpread)) {
        // rays spread evenly over the cap of that half angle about the peduncle (a papyrus's
        // globe), each umbellet facing along its ray
        const double capCosine = js::Cos(DegreesToRadians(Clamp(config.umbelRaySpread, 5, 175)));
        for (double k = 0; k < unitCount; k++) {
          const double fromAxis = js::Acos(1 - (1 - capCosine) * (k + 0.5) / unitCount);
          const Vec3 radial = vector3::RotAxis(side, peduncleDirection, k * GOLDEN_ANGLE);
          const Vec3 around = vector3::Norm(vector3::Cross(peduncleDirection, radial));
          const Vec3 spokeDirection = vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, js::Cos(fromAxis)), vector3::Scale(radial, js::Sin(fromAxis))));
          const Vec3 tip = vector3::AddScaled(apex, spokeDirection, spokeLength);
          stalk(apex, tip, UMBEL_RAY_RADIUS, UMBEL_RAY_RADIUS * 0.7, stalkColor, site.wind, site.order, site.occlusion, 0.05);
          if (clusterSize <= 1) {
            emitUnit({tip, spokeDirection, around, site.wind, site.order, site.occlusion}, bloom, fruit, ripe, 0.82);
            continue;
          }
          const Vec3 rayAround = vector3::Norm(vector3::Perp(around, spokeDirection));
          for (double flower = 0; flower < clusterSize; flower++) {
            const double spread = js::Sqrt((flower + 0.5) / clusterSize) * CLUSTER_SPREAD, azimuth = flower * GOLDEN_ANGLE;
            const Vec3 pedicelDirection = vector3::Norm(vector3::Add(vector3::Scale(spokeDirection, js::Cos(spread)), vector3::Scale(vector3::RotAxis(rayAround, spokeDirection, azimuth), js::Sin(spread))));
            const Vec3 flowerBase = vector3::AddScaled(tip, pedicelDirection, clusterPedicel);
            if (!IsNull(config.umbelletRayLength)) stalk(tip, flowerBase, UMBEL_RAY_RADIUS * 0.5, UMBEL_RAY_RADIUS * 0.4, stalkColor, site.wind, site.order, site.occlusion, 0);
            emitUnit({flowerBase, pedicelDirection, rayAround, site.wind, site.order, site.occlusion}, bloom, fruit, ripe, 0.82);
          }
        }
        return;
      }
      for (double k = 0; k < unitCount; k++) {
        const Vec3 radial = vector3::RotAxis(side, peduncleDirection, (k / unitCount) * js::PI * 2);
        const Vec3 around = vector3::Norm(vector3::Cross(peduncleDirection, radial));
        if (clusterSize <= 1) {
          const Vec3 spokeDirection = vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, 0.55), vector3::Scale(radial, 0.84)));
          const Vec3 tip = vector3::AddScaled(apex, spokeDirection, spokeLength);
          stalk(apex, tip, 0.003, 0.002, stalkColor, site.wind, site.order, site.occlusion, 0.05);
          emitUnit({tip, spokeDirection, around, site.wind, site.order, site.occlusion}, bloom, fruit, ripe, 0.82);
          continue;
        }
        // a compound head (an elder's cyme): spokes of three lengths, the shorter more upright,
        // so the clusters at their tips fill a flat top
        const double ring = JsMod(k, 3), reach = spokeLength * (1 - UMBEL_RING_STEP * ring);
        const Vec3 spokeDirection = vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, 0.4 + 0.3 * ring), vector3::Scale(radial, 0.84)));
        const Vec3 tip = vector3::AddScaled(apex, spokeDirection, reach);
        stalk(apex, tip, 0.002, 0.0015, stalkColor, site.wind, site.order, site.occlusion, 0.05);
        for (double flower = 0; flower < clusterSize; flower++) {
          const double spread = js::Sqrt((flower + 0.5) / clusterSize) * CLUSTER_SPREAD, azimuth = flower * GOLDEN_ANGLE;
          const Vec3 pedicelDirection = vector3::Norm(vector3::Add(vector3::Scale(peduncleDirection, js::Cos(spread)), vector3::Scale(vector3::RotAxis(around, peduncleDirection, azimuth), js::Sin(spread))));
          const Vec3 flowerBase = vector3::AddScaled(tip, pedicelDirection, clusterPedicel);
          if (!IsNull(config.umbelletRayLength)) stalk(tip, flowerBase, 0.001, 0.0008, stalkColor, site.wind, site.order, site.occlusion, 0);
          emitUnit({flowerBase, pedicelDirection, around, site.wind, site.order, site.occlusion}, bloom, fruit, ripe, 0.82);
        }
      }
      return;
    }
    const bool spikelets = type == InflorescenceLayout::Raceme && site.hasCulm && grower.meristem == MeristemLayout::CaespitoseTussock;
    const int steps = 9;
    // a spike on a scape stands on its top: no stalk of its own
    const bool onScape = type == InflorescenceLayout::Spike && site.hasCulm;
    double rachisLength = spikelets ? js::Max(0.28, grower.effectiveLeafSize * 0.32) : onScape ? 0
                                                                                               : config.peduncleLen;
    // a panicle or a raceme on a scape carries on from its top, as thick
    const double rachisRadius = !IsNull(config.rachisRadius)                           ? Clamp(config.rachisRadius, 0.0003, 0.05)
                                : type == InflorescenceLayout::TieredWhorl             ? 0.028
                                : type == InflorescenceLayout::Panicle && site.hasCulm ? config.scapeRadius * 0.5
                                : type == InflorescenceLayout::Panicle                 ? js::Max(0.007, config.fruitScale * 0.16)
                                : type == InflorescenceLayout::Spike                   ? js::Max(0.0008, config.spikeRadius * SPIKE_AXIS_RATIO * 1.2)
                                : site.hasCulm && !spikelets                           ? config.scapeRadius * 0.5
                                : type == InflorescenceLayout::Raceme && !spikelets    ? Clamp(config.petalLength * RACEME_RACHIS_RATIO, RACEME_RACHIS_MIN, RACEME_RACHIS_MAX)
                                                                                       : 0.007;
    std::vector<Vec3> points, directions, normals;
    auto layRachis = [&]() {
      Vec3 rachisPosition = site.position, rachisDirection = vector3::Norm(site.direction), rachisNormal = InitialNormal(rachisDirection);
      points = {rachisPosition};
      directions = {rachisDirection};
      normals = {rachisNormal};
      for (int s = 1; s <= steps; s++) {
        const double u = static_cast<double>(s) / steps;
        const Vec3 steer = vector3::Add(vector3::Scale(vector3::Perp(grower.gravityDirection, rachisDirection), grower.sensedGravity * config.peduncleGrav * (0.65 + u * 1.45) * 0.85),
                                        vector3::Scale(vector3::Perp(grower.lightToward(rachisPosition), rachisDirection), (1 - js::Abs(config.peduncleGrav) * Clamp(grower.sensedGravity, 0, 1)) * 0.25));
        const double steerSize = vector3::Len(steer);
        if (steerSize > 1e-5 && !onScape) {
          // (one carried on from its scape's top bends away from it by degrees)
          const double angle = js::Min(site.scape ? 0.45 * js::Min(1, s / SCAPE_AXIS_BEND_STEPS) : 0.45, steerSize);
          const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(rachisDirection, js::Cos(angle)), vector3::Scale(vector3::Scale(steer, 1 / steerSize), js::Sin(angle))));
          rachisNormal = Transport(rachisDirection, rachisNormal, nextDirection);
          rachisDirection = nextDirection;
        }
        const Vec3 heldDirection = heldOffGround(rachisPosition, rachisDirection, rachisLength / steps, rachisRadius);
        if (heldDirection != rachisDirection) {
          rachisNormal = Transport(rachisDirection, rachisNormal, heldDirection);
          rachisDirection = heldDirection;
        }
        rachisPosition = vector3::AddScaled(rachisPosition, rachisDirection, rachisLength / steps);
        points.push_back(rachisPosition);
        directions.push_back(rachisDirection);
        normals.push_back(rachisNormal);
      }
    };
    layRachis();
    struct RachisSample {
      Vec3 position, direction, normal;
    };
    auto sample = [&](double u) {
      const double stepPosition = Clamp(u, 0, 1) * steps;
      const int segment = static_cast<int>(js::Min(steps - 1, js::Floor(stepPosition)));
      const double t = stepPosition - segment;
      return RachisSample{vector3::Lerp(points[size_t(segment)], points[size_t(segment) + 1], t), vector3::Norm(vector3::Lerp(directions[size_t(segment)], directions[size_t(segment) + 1], t)),
                          vector3::Norm(vector3::Lerp(normals[size_t(segment)], normals[size_t(segment) + 1], t))};
    };
    const double tiers = js::Round(config.whorlTiers), unitsPerTier = js::Round(config.unitsPerTier);
    // a raceme's units: up its rachis on the golden angle, each on its pedicel, hanging as its
    // fruit's weight bends it
    // (or in whorls, flowersPerWhorl a node; or all to one side, over unitArcDeg)
    const double whorlSize = spikelets ? 1 : Clamp(js::Round(config.flowersPerWhorl), 1, 24), racemeWhorls = js::Max(1, tiers);
    const double racemeArc = DegreesToRadians(Clamp(config.unitArcDeg, 30, 360));
    const bool secund = !spikelets && racemeArc < 6.2;
    const double racemeUnits = spikelets ? 44 : whorlSize > 1 ? racemeWhorls * whorlSize
                                                              : js::Max(4, tiers * 2);
    const double secundTurn = Hash32(config.seed, siteSeed, 0x73636e64) / 4294967296.0 * js::PI * 2;
    double racemePedicel = js::Min(0.04, js::Max(0.006, config.petalLength * RACEME_PEDICEL_RATIO));
    struct RacemeUnit {
      double u, scale;
      RachisSample at;
      Vec3 radial, outDirection, stalkEnd, unitDirection;
    };
    auto racemeUnit = [&](double k) {
      const double node = whorlSize > 1 ? js::Floor(k / whorlSize) : k, nodes = whorlSize > 1 ? racemeWhorls : racemeUnits;
      const double u = Mix(0.10, 0.94, node / js::Max(1, nodes - 1));
      const RachisSample at = sample(u);
      Vec3 radial;
      if (!secund && whorlSize <= 1)
        radial = vector3::RotAxis(at.normal, at.direction, k * 2.39996);
      else {
        // a whorl's flowers evenly round the node, each whorl turned half a step from the last;
        // a secund raceme's over the arc centred on the side its rachis bows down to
        const double place = whorlSize > 1 ? (JsMod(k, whorlSize) + 0.5 * JsMod(node, 2)) / whorlSize : JsMod(k * 0.618034, 1);
        Vec3 facing = at.normal;
        if (secund) {
          const Vec3 chord = vector3::Sub(points.back(), points.front());
          const Vec3 bowed = vector3::Len(chord) > 1e-9 && grower.gravityScale > 0.05 ? vector3::Perp(grower.gravityDirection, vector3::Norm(chord)) : Vec3{0, 0, 0};
          facing = vector3::Len(bowed) > 0.05 ? vector3::Norm(vector3::Perp(bowed, at.direction)) : vector3::RotAxis(at.normal, at.direction, secundTurn);
        }
        radial = vector3::RotAxis(facing, at.direction, secund ? (place - 0.5) * racemeArc : place * js::PI * 2);
      }
      const Vec3 outDirection = heldOffGround(at.position, vector3::Norm(vector3::Add(vector3::Scale(radial, 0.7), vector3::Scale(at.direction, 0.7))), racemePedicel, 0);
      const Vec3 unitDirection = vector3::Norm(vector3::Add(outDirection, vector3::Scale(grower.gravityDirection, grower.sensedGravity * config.fruitGrav * 0.85)));
      return RacemeUnit{u, Mix(1, 0.72, u), at, radial, outDirection, vector3::AddScaled(at.position, outDirection, racemePedicel), unitDirection};
    };
    // A raceme's ripe fruit hang side by side, not one in another: while two (each its axis's
    // spheres of its radius) overlap, the pedicels lengthen (to the fruit's radius at most, as
    // crowded fruit bend theirs out) and the rachis past peduncleLen; a raceme that sets no fruit
    // keeps its flowers' spacing
    if (type == InflorescenceLayout::Raceme && !spikelets && config.fruitScale > 0 && config.fruitSet > 0) {
      const double elongation = js::Max(1, config.fruitElongation);
      auto overlaps = [&]() {
        std::vector<RacemeUnit> units;
        for (double k = 0; k < racemeUnits; k++) units.push_back(racemeUnit(k));
        for (size_t a = 0; a < units.size(); a++)
          for (size_t b = a + 1; b < units.size(); b++) {
            const double radiusA = config.fruitScale * units[a].scale, radiusB = config.fruitScale * units[b].scale;
            for (double i = 0; i < 3; i++)
              for (double j = 0; j < 3; j++) {
                const Vec3 pointA = vector3::AddScaled(units[a].stalkEnd, units[a].unitDirection, radiusA * (1 + (elongation - 1) * i));
                const Vec3 pointB = vector3::AddScaled(units[b].stalkEnd, units[b].unitDirection, radiusB * (1 + (elongation - 1) * j));
                if (vector3::Len(vector3::Sub(pointA, pointB)) < radiusA + radiusB) return true;
              }
          }
        return false;
      };
      const double laidLength = rachisLength, longestPedicel = js::Max(racemePedicel, config.fruitScale);
      while (rachisLength < laidLength * 8 && overlaps()) {
        racemePedicel = js::Min(longestPedicel, racemePedicel * 1.15);
        rachisLength *= 1.05;
        layRachis();
      }
    }
    // (a panicle's branches thinner than its axis)
    const double pedicelRadius = js::Min(js::Max(0.0025, config.fruitScale * 0.07), rachisRadius * 0.8);
    {
      // the rachis as one stalk; a raceme's (no organ at its tip) ends RACEME_APEX_RADII of its
      // radius past its last flower, tapering to a point: an indeterminate raceme's apex, a short
      // point among its youngest buds; every other layout's runs on to the organ at its tip
      double tipU = 1;
      if (type == InflorescenceLayout::Raceme && config.terminalOrgan == TerminalOrgan::None && rachisLength > 0) {
        const double lastU = racemeUnit(racemeUnits - 1).u;
        tipU = js::Min(1, lastU + RACEME_APEX_RADII * Mix(rachisRadius, rachisRadius * 0.45, lastU) / rachisLength);
      }
      std::vector<Vec3> rachis;
      std::vector<double> radii;
      for (int s = 0; s <= steps && static_cast<double>(s) / steps < tipU; s++) {
        rachis.push_back(points[size_t(s)]);
        radii.push_back(Mix(rachisRadius, rachisRadius * 0.45, static_cast<double>(s) / steps));
      }
      rachis.push_back(sample(tipU).position);
      radii.push_back(tipU < 1 ? 0 : rachisRadius * 0.45);
      stalkPath(rachis, radii, stalkColor, site.wind, site.order, site.occlusion);
    }
    if (type == InflorescenceLayout::TieredWhorl) {
      double tierStart = 0.2;
      if (grower.gravityScale > 0.05)
        for (int s = 1; s <= steps; s++)
          if (vector3::Dot(directions[size_t(s)], grower.gravityDirection) > 0.35) {
            tierStart = js::Max(0.2, js::Min(0.6, static_cast<double>(s) / steps));
            break;
          }
      for (double tier = 0; tier < tiers; tier++) {
        const RachisSample samplePoint = sample(Mix(tierStart, tierStart + 0.52 * (1 - tierStart) / 0.8, tiers > 1 ? tier / (tiers - 1) : 0.5));
        const double arc = DegreesToRadians(Clamp(config.unitArcDeg, 30, 360));
        const bool full = arc > 6.2;
        for (double k = 0; k < unitsPerTier; k++) {
          const double azimuth = tier * (full ? 1.15 : js::PI * 0.8) + (full ? (k / unitsPerTier) * arc : (k / js::Max(1, unitsPerTier - 1) - 0.5) * arc);
          const Vec3 radial = vector3::RotAxis(samplePoint.normal, samplePoint.direction, azimuth);
          const Vec3 outDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, config.unitSplay), vector3::Scale(samplePoint.direction, config.unitAlong)));
          emitUnit({vector3::AddScaled(samplePoint.position, radial, rachisRadius * 1.05), outDirection, vector3::Norm(vector3::Cross(samplePoint.direction, radial)), site.wind, site.order, site.occlusion}, bloom,
                   js::Max(0.35, fruit), ripe, Mix(1.06, 0.78, tier / js::Max(1, tiers)));
        }
      }
      const RachisSample tip = sample(1);
      terminalInstance(tip.position, tip.direction, rachisLength * 0.35, config.terminalOrgan, siteSock);
    } else if (type == InflorescenceLayout::Panicle) {
      const double clusterSize = Clamp(js::Round(config.panicleClusterSize), 1, 40), clusterPedicel = js::Max(0.008, config.petalLength * 0.8);
      for (double tier = 0; tier < tiers; tier++) {
        const double u = Mix(0.16, 0.94, tiers > 1 ? tier / (tiers - 1) : 0.5), envelope = Mix(1, 0.24, js::Pow(u, 0.85));
        const RachisSample samplePoint = sample(u);
        const double tierUnits = js::Max(2, js::Round(unitsPerTier * envelope)), lateralLength = rachisLength * 0.24 * envelope;
        for (double k = 0; k < tierUnits; k++) {
          const Vec3 radial = vector3::RotAxis(samplePoint.normal, samplePoint.direction, tier * 1.618 + (k / tierUnits) * js::PI * 2);
          const Vec3 lateralDirection = heldOffGround(samplePoint.position, vector3::Norm(vector3::Add(vector3::Scale(radial, 0.85), vector3::Scale(samplePoint.direction, 0.52))), lateralLength, pedicelRadius);
          const Vec3 stalkEnd = vector3::AddScaled(samplePoint.position, lateralDirection, lateralLength);
          // (a branch no thicker than the rachis where it leaves it)
          const double branchRadius = js::Min(pedicelRadius, 0.8 * Mix(rachisRadius, rachisRadius * 0.45, u));
          stalk(samplePoint.position, stalkEnd, branchRadius, branchRadius * 0.8, stalkColor, site.wind, site.order, site.occlusion, 0);
          const Vec3 unitDirection = vector3::Norm(vector3::Add(vector3::Scale(lateralDirection, 0.35), vector3::Scale(grower.gravityDirection, grower.sensedGravity * config.fruitGrav * 0.85)));
          const Vec3 side = vector3::Norm(vector3::Cross(samplePoint.direction, radial));
          if (clusterSize <= 1) {
            emitUnit({stalkEnd, unitDirection, side, site.wind, site.order, site.occlusion}, bloom, js::Max(0.4, fruit), ripe, Mix(1.05, 0.82, u));
            continue;
          }
          // an umbellate cluster: pedicels fanned out from the branch's tip, the outer ones the most spread
          for (double flower = 0; flower < clusterSize; flower++) {
            const double spread = js::Sqrt((flower + 0.5) / clusterSize) * CLUSTER_SPREAD, azimuth = flower * GOLDEN_ANGLE;
            const Vec3 around = vector3::RotAxis(side, unitDirection, azimuth);
            const Vec3 pedicelDirection = vector3::Norm(vector3::Add(vector3::Scale(unitDirection, js::Cos(spread)), vector3::Scale(around, js::Sin(spread))));
            const Vec3 &pedicelBase = stalkEnd, flowerBase = vector3::AddScaled(pedicelBase, pedicelDirection, clusterPedicel);
            stalk(pedicelBase, flowerBase, branchRadius * 0.5, branchRadius * 0.4, stalkColor, site.wind, site.order, site.occlusion, 0);
            emitUnit({flowerBase, pedicelDirection, around, site.wind, site.order, site.occlusion}, bloom, js::Max(0.4, fruit), ripe, Mix(1.05, 0.82, u));
          }
        }
      }
      const RachisSample tip = sample(1);
      emitUnit({tip.position, tip.direction, tip.normal, site.wind, site.order, site.occlusion}, bloom, js::Max(0.4, fruit), ripe, 0.85);
    } else if (type == InflorescenceLayout::Raceme) {
      for (double k = 0; k < racemeUnits; k++) {
        const RacemeUnit unit = racemeUnit(k);
        const double u = unit.u;
        const RachisSample& samplePoint = unit.at;
        const Vec3& radial = unit.radial;
        if (spikelets) {
          const double spikeletLength = 0.03 * js::Max(0.7, grower.effectiveLeafSize) * (1 - u * 0.35);
          const double branchLength = rachisLength * 0.16 * (1 - u) * JsMod(k * 0.618034, 1);
          const Vec3 spikeletPosition = vector3::AddScaled(samplePoint.position, radial, branchLength);
          const Vec3 spikeletDirection = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.3), vector3::Scale(samplePoint.direction, 0.95)));
          if (branchLength > 0.004) stalk(samplePoint.position, spikeletPosition, 0.0012, 0.001, stalkColor, site.wind, site.order, site.occlusion, 0);
          const auto frame = petalFrame(spikeletDirection, vector3::Norm(vector3::Cross(samplePoint.direction, radial)), spikeletLength);
          auto build = [&]() {
            const Vec3 spikeletColor = HexRgb(config.spikeletColor.view());
            emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, 0.32, Cat(spikeletColor, HexRgb(config.spikeletRipeColor.view())), vector3::Lerp(spikeletColor, {1, 1, 1}, 0.45),
                      {0, 0, 0}, 0, 1);
          };
          organInstance(Spikelet, 0, 1, build, spikeletPosition, frame[0], frame[1], frame[2], NO_BEND, spikeletTimeline, siteSock, false);
        } else {
          stalk(samplePoint.position, unit.stalkEnd, racemePedicel * 0.0625, racemePedicel * 0.05, stalkColor, site.wind, site.order, site.occlusion, 0);
          const double siteStage = siteShift;
          siteShift += (unit.u - 0.5) * js::Max(0, config.acropetalYears);
          emitUnit({unit.stalkEnd, unit.unitDirection, vector3::Norm(vector3::Cross(samplePoint.direction, radial)), site.wind, site.order, site.occlusion}, bloom, fruit, ripe, unit.scale);
          siteShift = siteStage;
        }
      }
      if (config.terminalOrgan != TerminalOrgan::None) {
        const RachisSample tip = sample(1);
        emitTermOrgan(tip.position, tip.direction, rachisLength * 0.32, config.terminalOrgan, site.wind, site.order, site.occlusion);
      }
    } else if (type == InflorescenceLayout::Spike) {
      const RachisSample tip = sample(1);
      spikeInstance(tip.position, tip.direction, tip.normal, siteSock);
    }
  }

  // the sites
  static int nearestIn(const std::vector<Node*>& nodes, const Vec3& point) {
    int bestIndex = 0;
    double bestDistance = js::POSITIVE_INFINITY;
    for (size_t i = 0; i < nodes.size(); i++) {
      const double distance = vector3::Len(vector3::Sub(nodes[i]->position, point));
      if (distance < bestDistance) {
        bestDistance = distance;
        bestIndex = static_cast<int>(i);
      }
    }
    return bestIndex;
  }
  // In bounds a site off its node (a tip's cap, a spur's, a cluster's twig) lies inside them:
  // drawn in toward its node (inside, as the wood is kept) as far as need be, else pressed in.
  void keepSiteInside(Site& site) const {
    if (!grower.support || !grower.support->bounded || grower.heightOf(site.position) < 0 || Inside(site.position, grower.support)) return;
    const Vec3 from = site.node ? Vec3(site.node->position) : site.position, at = site.position;
    if (site.node && Inside(from, grower.support))
      site.position = vector3::Lerp(from, at, LargestFit([&](double share) { return Inside(vector3::Lerp(from, at, share), grower.support); }));
    else
      KeepInside(site.position, grower.support, 0);
  }
  Site lastYearSite(const Site& site) const {
    if (site.lastYear) return *site.lastYear; // a site on a cluster: its template's
    const Node* node = site.node;
    const std::vector<Node*>* axisNodes = site.axisNodes;
    if (!node || !axisNodes || axisNodes->empty() || site.hasCulm) return site;
    auto indexOf = [&](const Node* target) {
      for (size_t i = 0; i < axisNodes->size(); i++)
        if ((*axisNodes)[i] == target) return static_cast<int>(i);
      return -1;
    };
    const Node* lastYearNode = nullptr;
    if (node->formedAt - (*axisNodes)[0]->formedAt >= 1.5)
      for (const Node* candidate : *axisNodes)
        if (candidate->formedAt <= node->formedAt - 0.5 && candidate->formedAt >= node->formedAt - 1.5 && (!lastYearNode || js::Abs(candidate->formedAt - node->formedAt + 1) < js::Abs(lastYearNode->formedAt - node->formedAt + 1))) lastYearNode = candidate;
    if (!lastYearNode) {
      const int i = indexOf(node);
      lastYearNode = i > 0 ? (*axisNodes)[size_t(i) - 1] : nullptr;
    }
    if (!lastYearNode) return site;
    for (int i = indexOf(lastYearNode); i > 0 && vector3::Len(vector3::Sub(lastYearNode->position, node->position)) < fruitLength * 1.1;) lastYearNode = (*axisNodes)[size_t(--i)];
    const Vec3 turnAxis = vector3::Cross(node->direction, lastYearNode->direction);
    const double sinTurn = vector3::Len(turnAxis), cosTurn = Clamp(vector3::Dot(node->direction, lastYearNode->direction), -1, 1);
    auto turn = [&](const Vec3& offset) {
      return vector3::RotAxis(sinTurn > 1e-9 ? vector3::RotAxis(offset, vector3::Scale(turnAxis, 1 / sinTurn), js::Atan2(sinTurn, cosTurn)) : offset, lastYearNode->direction, 2.39996);
    };
    const double k = lastYearNode->radius / js::Max(1e-9, node->radius);
    auto relocate = [&](const Vec3& point) { return vector3::Add(lastYearNode->position, vector3::Scale(turn(vector3::Sub(point, node->position)), k)); };
    Site moved = site;
    moved.position = relocate(site.position);
    moved.direction = vector3::Norm(turn(site.direction));
    moved.wind = lastYearNode->wind;
    moved.occlusion = lastYearNode->occlusion;
    if (site.stem) moved.stem = Grower::Stem{relocate(site.stem->position), vector3::Norm(turn(site.stem->direction)), site.stem->radius * k};
    return moved;
  }
  // what a site rides on: the node of its axis nearest it, or for a site on a twig
  // cluster the node the cluster grows from, moved as the cluster's base is
  std::map<const Branch*, int32_t> clusterCars;
  int32_t siteCarrier(const Site& site) {
    const Branch* branch = site.branch;
    if (!branch) return -1;
    if (branch->inCluster && grower.hasPlaced) {
      const Branch* root = branch->clusterRoot;
      if (!root->parentBranch) return -1;
      auto found = clusterCars.find(root);
      if (found == clusterCars.end()) found = clusterCars.emplace(root, grower.carAt(root->parentBranch->nodes[size_t(root->parentIndex)], root->cluster->base)).first;
      return found->second;
    }
    const Node* best = nullptr;
    double bestDistance = js::POSITIVE_INFINITY;
    for (const Node* node : branch->nodes) {
      const double distance = vector3::Len(vector3::Sub(node->position, site.position));
      if (distance < bestDistance) {
        bestDistance = distance;
        best = node;
      }
    }
    return best ? grower.carOf(best) : -1;
  }

  void run();
};

void ReproductionPass::run() {
  immatureColor = HexRgb(config.fruitImmatureColor.view());
  matureColor = HexRgb(config.fruitMatureColor.view());
  bractRgb = HexRgb(config.bractColor.view());
  petalRgb = HexRgb(config.petalColor.view());
  plantYear = ComputePlantYear(config);
  const double ripeTime = plantYear.ripeTime;
  auto atYear = [&](double fraction) { return plantYear.yr(fraction); };
  fallTime = !IsNull(config.fruitFallTime) ? js::Max(config.fruitFallTime, ripeTime) : ripeTime + 0.25;
  if (grower.isWeightless) fallTime = js::Max(fallTime, atYear(0.42) + 1); // nothing falls: the fruit stays till the next sets
  flowerTimeline = {atYear(0.08), atYear(0.34), atYear(0.34), atYear(0.60)};
  // full size about when the colour breaks: a fruit or cone keeps its unripe colour till then
  fruitTimeline = {atYear(0.42), atYear(0.77), atYear(0.82), fallTime};
  coneTimeline = {atYear(0.34), atYear(0.77), atYear(0.82), fallTime};
  spikeletTimeline = {atYear(0.08), atYear(0.34), ripeTime, fallTime};
  stalkTimeline = {atYear(0), atYear(0.08), fallTime, fallTime};
  double maxKeyTime = -js::POSITIVE_INFINITY, minKeyTime = js::POSITIVE_INFINITY;
  for (const Timeline* timeline : {&flowerTimeline, &fruitTimeline, &coneTimeline, &spikeletTimeline, &stalkTimeline})
    for (const double keyTime : *timeline) {
      maxKeyTime = js::Max(maxKeyTime, keyTime);
      minKeyTime = js::Min(minKeyTime, keyTime);
    }
  cycles = {0};
  if (maxKeyTime > 1) cycles.push_back(-1);
  if (minKeyTime < 0) cycles.push_back(1);
  templateFruitRadius = js::Max(FRUIT_RADIUS_MIN, config.fruitScale);
  fruitLength = PericarpLength(templateFruitRadius, config.fruitElongation) * (1 - Clamp(config.fruitTruncation, 0, 0.6));
  fruitRings = (js::Round(config.fruitRibCount) >= 8 || config.fruitPolarIndent > 0.15) ? 10 : (templateFruitRadius < 0.02 && config.fruitElongation < 1.8 ? 6 : 8);

  const bool isRibbed = config.crossSectionMode == CrossSection::Ribbed;
  const double ageYears = grower.ageYears, yearsToMaturity = grower.yearsToMaturity, age = grower.age;
  std::vector<Branch*>& branches = grower.branches;
  PRNG& siteRandom = grower.reproductionRandom;
  const Grower::SiteResponse& site = grower.site;
  // a plant weak in its rooting medium flowers on fewer sites, or not at all
  const double flowerOn = site.stunted ? Clamp((age - 0.45) / 0.25, 0, 1) * site.floweringShare : Clamp((age - 0.45) / 0.25, 0, 1);
  if (!(config.inflorescenceType != InflorescenceLayout::None && flowerOn > 0)) return;
  // the candidates point at the very sites later steps move and key, so they must not relocate
  std::deque<Site> store;
  std::vector<Site*> candidateSites;
  std::vector<Site*> sites;
  auto add = [&](const Site& site) {
    store.push_back(site);
    sites.push_back(&store.back());
  };
  if (grower.meristem == MeristemLayout::ApicalRosette && !branches.empty()) {
    Branch& trunk = *branches[0];
    Node* tip = trunk.nodes.back();
    if (config.inflPos == InflorescencePosition::Axillary) {
      const double inflorescenceCount = !IsNull(config.maxInflorescences) ? js::Max(0, js::Round(config.maxInflorescences)) : 4;
      Node* node = trunk.nodes[static_cast<size_t>(js::Max(0, static_cast<double>(trunk.nodes.size()) - 2))];
      const double startAzimuth = siteRandom.range(0, js::PI * 2);
      for (double k = 0; k < inflorescenceCount; k++) {
        const Vec3 radial = vector3::RotAxis(node->normal, node->direction, startAzimuth + (k / js::Max(1, inflorescenceCount)) * js::PI * 2 + siteRandom.nextSigned() * 0.3);
        Site site;
        site.position = vector3::AddScaled(node->position, radial, node->radius * 0.95);
        site.direction = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.9), vector3::Scale(node->direction, 0.15)));
        site.wind = node->wind;
        site.order = 1;
        site.occlusion = node->occlusion;
        site.node = node;
        site.axisNodes = &trunk.nodes;
        add(site);
      }
    } else {
      const Vec3 radial = vector3::RotAxis(tip->normal, tip->direction, siteRandom.range(0, js::PI * 2));
      Site site;
      site.position = vector3::AddScaled(tip->position, tip->direction, tip->radius * 0.6);
      site.direction = vector3::Norm(vector3::Add(tip->direction, vector3::Scale(radial, 0.35)));
      site.wind = tip->wind;
      site.order = 1;
      site.occlusion = tip->occlusion;
      site.node = tip;
      site.axisNodes = &trunk.nodes;
      add(site);
    }
    for (size_t k = 0; k < sites.size(); k++) {
      Site& site = *sites[k];
      site.key = Hash32(config.seed, static_cast<double>(k), 0x666b) / 4294967296.0;
      site.appear = (0.45 + 0.25 * site.key) * yearsToMaturity;
      site.tagIndex = static_cast<int>(k);
      if (trunk.tubeIndex >= 0) site.anchorTube = trunk.tubeIndex;
    }
  } else if (!branches.empty()) {
    const double maxSites = !IsNull(config.maxInflorescences) ? js::Max(0, js::Round(config.maxInflorescences))
                                                              : (config.inflorescenceType == InflorescenceLayout::Panicle ? 7 : (config.inflorescenceType == InflorescenceLayout::TieredWhorl ? 3 : 24));
    const bool hasHeightBias = !IsNull(config.inflHeightBias);
    const double restGap = config.inflorescenceType == InflorescenceLayout::Solitary && config.prostrate > 0.35 && config.fruitScale > 0.08
                               ? config.fruitScale * 2.3
                               : 0;
    const bool isRecording = grower.recording;
    const double siteLimit = hasHeightBias || restGap > 0 || isRecording ? js::POSITIVE_INFINITY : maxSites;
    const double targetOrder = js::Max(0, grower.effectiveMaxOrder - 1);
    auto siteCount = [&]() { return static_cast<double>(sites.size()); };
    for (Branch* matureBranch : grower.matureList) {
      Branch& branch = *matureBranch;
      const std::vector<Node*>& matureNodes = branch.matureNodes; // the mature plant's
      auto push = [&](Site site) {
        site.branch = matureBranch;
        site.axisNodes = &branch.matureNodes;
        add(site);
      };
      if (siteCount() >= siteLimit || matureNodes.size() < 2) continue;
      siteRandom.setState(Nz(Hash32(branch.seed, 0x666c77)));
      if (config.spurFlowerShare > 0 && config.inflPos == InflorescencePosition::Terminal) {
        // flowering spurs: the short shoots the foliage draws (its own draws, from the same
        // hashes), a cluster at the tip of a share of those on wood a year old
        const Params& settings = grower.orderSettings(Grower::settingsOrder(branch));
        const std::set<int> childNodes(branch.matureChildNodes.begin(), branch.matureChildNodes.end());
        const double flowerCount = js::Max(1, js::Round(config.flowersPerApex)), phi = DegreesToRadians(config.apexFlowerAngleDeg);
        PRNG spurRandom(1);
        for (size_t i = 1; settings.shortShootFraction > 0 && i + 1 < matureNodes.size(); i++) {
          Node* node = matureNodes[i];
          if (childNodes.contains(static_cast<int>(i)) || node->formedAt > yearsToMaturity - 1) continue;
          spurRandom.setState(Nz(Hash32(branch.seed, static_cast<double>(i), 0x737072)));
          for (size_t bud = 0; bud < grower.budsOf(*node).size() && siteCount() < siteLimit; bud++) {
            if (!(spurRandom.next() < settings.shortShootFraction)) continue;
            const uint32_t spurHash = Hash32(branch.seed, static_cast<double>(i), static_cast<double>(bud), 0x73706a);
            if (!(Hash32(spurHash, 0x666c73) / 4294967296.0 < config.spurFlowerShare)) continue;
            const Grower::SpurShape shape = Grower::spurShape(settings, *node, grower.budsOf(*node)[bud], spurHash);
            const double spurRadius = js::Max(0.0012, js::Min(node->radius * 0.45, shape.length * 0.12));
            const double startAzimuth = Hash32(spurHash, 0x617a) / 4294967296.0 * js::PI * 2;
            for (double flower = 0; flower < flowerCount && siteCount() < siteLimit; flower++) {
              const Vec3 radial = vector3::RotAxis(InitialNormal(shape.direction), shape.direction, startAzimuth + (flower / flowerCount) * js::PI * 2);
              Site site;
              site.position = vector3::AddScaled(shape.tip, radial, flowerCount > 1 ? spurRadius : 0);
              site.direction = flowerCount > 1 ? vector3::Norm(vector3::Add(vector3::Scale(shape.direction, js::Cos(phi)), vector3::Scale(radial, js::Sin(phi)))) : shape.direction;
              site.wind = node->wind;
              site.order = branch.order + 0.8;
              site.occlusion = node->occlusion;
              site.node = node;
              push(site);
            }
          }
        }
      }
      if (config.inflPos == InflorescencePosition::Cauliflorous && branch.order <= Clamp(js::Round(config.cauliflorousMaxOrder), 0, 8)) {
        // (null: every other node, about half of them)
        const bool everyNode = !IsNull(config.cauliflorousNodeShare);
        const double nodeShare = everyNode ? Clamp(config.cauliflorousNodeShare, 0, 1) : 0.48;
        for (size_t i = 2; i + 1 < matureNodes.size(); i += everyNode ? 1 : 2)
          if (siteCount() < siteLimit && siteRandom.next() < nodeShare) {
            Node* node = matureNodes[i];
            const Vec3 radial = vector3::RotAxis(node->normal, node->direction, siteRandom.range(0, 6.28));
            Site site;
            site.position = vector3::AddScaled(node->position, radial, node->radius * 0.95);
            site.direction = radial;
            site.wind = node->wind;
            site.order = branch.order + 0.8;
            site.occlusion = node->occlusion;
            site.node = node;
            push(site);
            // a fascicle: the rest beside it, turned either way round the stem
            const double clusterCount = Clamp(js::Round(config.cauliflorousCluster), 1, 12);
            for (double c = 1; c < clusterCount && siteCount() < siteLimit; c++) {
              const Vec3 beside = vector3::RotAxis(radial, node->direction, (JsMod(c, 2) < 1 ? -1 : 1) * js::Ceil(c / 2) * CAULIFLOROUS_CLUSTER_TURN);
              site.position = vector3::AddScaled(node->position, beside, node->radius * 0.95);
              site.direction = beside;
              push(site);
            }
          }
      } else if (config.inflPos == InflorescencePosition::Axillary) {
        const double probability = config.prostrate > 0.35 ? 0.55 : (config.inflorescenceType == InflorescenceLayout::Panicle ? 0.45 : 0.72);
        if (config.axillaryLeafNodes) {
          // in each leaf's axil, whether or not a branch grew there: toward its bud
          for (size_t i = 1; i + 1 < matureNodes.size(); i++) {
            Node* node = matureNodes[i];
            if (!node->hasBuds) continue;
            for (size_t bud = 0; bud < grower.budsOf(*node).size(); bud++)
              if (siteCount() < siteLimit && (siteRandom.next() < probability || isRecording)) {
                const Vec3 radial = vector3::RotAxis(node->normal, node->direction, grower.budsOf(*node)[bud]);
                Site site;
                site.position = vector3::AddScaled(node->position, radial, node->radius * 0.9);
                site.direction = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.75), vector3::Scale(node->direction, 0.25)));
                site.wind = node->wind;
                site.order = branch.order + 0.8;
                site.occlusion = node->occlusion;
                site.node = node;
                push(site);
              }
          }
        } else
          for (const int childIndex : branch.matureChildNodes)
            if (siteCount() < siteLimit && (siteRandom.next() < probability || isRecording)) {
              Node* node = matureNodes[size_t(childIndex)];
              const Vec3 radial = vector3::RotAxis(node->normal, node->direction, siteRandom.range(0, 6.28));
              Site site;
              site.position = vector3::AddScaled(node->position, radial, node->radius * 0.9);
              site.direction = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.75), vector3::Scale(node->direction, 0.25)));
              site.wind = node->wind;
              site.order = branch.order + 0.8;
              site.occlusion = node->occlusion;
              site.node = node;
              push(site);
            }
      } else if (branch.order >= js::Max(0, targetOrder - 1) && (siteRandom.next() < config.apexFlowerProb || isRecording)) {
        if (config.inflorescenceType == InflorescenceLayout::Strobilus) {
          Node* node = matureNodes[size_t(js::Floor(static_cast<double>(matureNodes.size()) * 0.68))];
          Site site;
          site.position = node->position;
          site.direction = node->direction;
          site.wind = node->wind;
          site.order = branch.order + 0.8;
          site.occlusion = node->occlusion;
          site.node = node;
          push(site);
          continue;
        }
        const double flowerCount = js::Max(1, js::Round(config.flowersPerApex));
        if (config.crossSectionMode == CrossSection::CladodeFlat && config.cladodeProfile > 0 && !branch.isAerial) {
          // a flat pad bears them along its upper rim, to either side of its tip
          const double endFraction = js::Max(1e-6, matureNodes.back()->axisFraction), perSide = js::Ceil(flowerCount / 2);
          for (double flower = 0; flower < flowerCount && siteCount() < siteLimit; flower++) {
            const double down = Clamp((js::Floor(flower / 2) + 0.5 + siteRandom.nextSigned() * 0.3) / perSide, 0, 1), along = Mix(PAD_RIM_TOP, PAD_RIM_LOW, down);
            Node* node = matureNodes.back();
            for (Node* candidate : matureNodes)
              if (js::Abs(candidate->axisFraction / endFraction - along) < js::Abs(node->axisFraction / endFraction - along)) node = candidate;
            const double halfWidth = grower.padAxes(node->radius * grower.cladodeScale(node->axisFraction / endFraction))[0], lean = DegreesToRadians(Mix(PAD_RIM_TOP_LEAN_DEG, PAD_RIM_LOW_LEAN_DEG, down));
            const Vec3 outward = vector3::Scale(node->normal, static_cast<int>(flower) % 2 ? -1 : 1);
            Site site;
            site.position = vector3::AddScaled(node->position, outward, halfWidth);
            site.direction = vector3::Norm(vector3::Add(vector3::Scale(node->direction, js::Cos(lean)), vector3::Scale(outward, js::Sin(lean))));
            site.wind = node->wind;
            site.order = branch.order + 0.8;
            site.occlusion = node->occlusion;
            site.node = node;
            push(site);
          }
          continue;
        }
        Node* node = matureNodes.back();
        const double capLength = node->radius * (isRibbed ? 0.95 : 0.65);
        if (flowerCount == 1) {
          Vec3 flowerDirection = node->direction;
          if (config.apexFlowerTiltDeg > 0) {
            const Vec3 tiltAxis = vector3::RotAxis(node->normal, node->direction, siteRandom.range(0, js::PI * 2));
            flowerDirection = vector3::Norm(vector3::RotAxis(node->direction, tiltAxis, DegreesToRadians(config.apexFlowerTiltDeg)));
          }
          Site site;
          site.position = vector3::AddScaled(node->position, node->direction, capLength);
          site.direction = flowerDirection;
          site.wind = node->wind;
          site.order = branch.order + 0.8;
          site.occlusion = node->occlusion;
          site.node = node;
          site.stem = Grower::Stem{node->position, node->direction, node->radius};
          push(site);
        } else {
          const double phi = DegreesToRadians(config.apexFlowerAngleDeg), startAzimuth = siteRandom.range(0, js::PI * 2);
          for (double flower = 0; flower < flowerCount && siteCount() < siteLimit; flower++) {
            double azimuth = startAzimuth + (flower / flowerCount) * js::PI * 2 + siteRandom.nextSigned() * (js::PI / flowerCount) * 0.5;
            if (isRibbed) azimuth = (js::Round((azimuth / (js::PI * 2)) * config.ribCount) / config.ribCount) * js::PI * 2;
            const Vec3 radial = vector3::RotAxis(node->normal, node->direction, azimuth);
            Site site;
            site.position = vector3::Add(vector3::AddScaled(node->position, node->direction, js::Cos(phi) * capLength), vector3::Scale(radial, js::Sin(phi) * node->radius));
            site.direction = vector3::Norm(vector3::Add(vector3::Scale(node->direction, js::Cos(phi)), vector3::Scale(radial, js::Sin(phi))));
            site.wind = node->wind;
            site.order = branch.order + 0.8;
            site.occlusion = node->occlusion;
            site.node = node;
            push(site);
          }
        }
      }
    }
    if (isRecording) {
      grower.hasSiteCandidates = true;
      std::vector<Site*> candidates;
      const std::set<const Branch*> shownBranches(branches.begin(), branches.end());
      for (Site* entry : sites) {
        const Site& site = *entry;
        const Branch* branch = site.branch;
        if (!branch || !branch->inCluster || !shownBranches.contains(branch)) continue;
        const std::vector<Node*>& matureNodes = branch->matureNodes;
        const int nearestIndex = nearestIn(matureNodes, site.position);
        if (matureNodes[size_t(nearestIndex)]->formedAt > ageYears && nearestIndex != static_cast<int>(matureNodes.size()) - 1) continue;
        const Node* tipNode = branch->nodes.back();
        if (matureNodes[size_t(nearestIndex)]->formedAt > ageYears) {
          Site tipSite = site;
          tipSite.position = vector3::Add(tipNode->position, vector3::Sub(site.position, matureNodes[size_t(nearestIndex)]->position));
          tipSite.occlusion = tipNode->occlusion;
          store.push_back(tipSite);
          candidates.push_back(&store.back());
        } else
          candidates.push_back(entry);
      }
      if (siteCount() > maxSites && !hasHeightBias && !(restGap > 0)) sites.resize(static_cast<size_t>(maxSites));
      candidateSites = candidates;
    }
    if (ageYears < yearsToMaturity - 1e-9) {
      const std::set<const Branch*> shownBranches(branches.begin(), branches.end());
      size_t writeIndex = 0;
      for (size_t k = 0; k < sites.size(); k++) {
        Site& site = *sites[k];
        const Branch* branch = site.branch;
        if (!branch || !shownBranches.contains(branch)) continue;
        const std::vector<Node*>& matureNodes = branch->matureNodes;
        const std::vector<Node*>& shownNodes = branch->nodes;
        const int nearestIndex = nearestIn(matureNodes, site.position);
        if (matureNodes[size_t(nearestIndex)]->formedAt > ageYears && nearestIndex != static_cast<int>(matureNodes.size()) - 1) continue;
        site.shownHeight = matureNodes[size_t(nearestIndex)]->formedAt > ageYears ? grower.heightOf(vector3::Add(shownNodes.back()->position, vector3::Sub(site.position, matureNodes[size_t(nearestIndex)]->position))) : grower.heightOf(site.position);
        sites[writeIndex++] = &site;
      }
      sites.resize(writeIndex);
    }
    auto siteHeight = [&](const Site& site) { return !IsUndef(site.shownHeight) ? site.shownHeight : grower.heightOf(site.position); };
    if (config.inflHeightMin > 0 && !sites.empty()) {
      double lowest = js::POSITIVE_INFINITY, highest = -js::POSITIVE_INFINITY;
      for (const Site* site : sites) {
        const double height = siteHeight(*site);
        lowest = js::Min(lowest, height);
        highest = js::Max(highest, height);
      }
      const double cut = lowest + Clamp(config.inflHeightMin, 0, 0.95) * (highest - lowest);
      std::vector<Site*> kept;
      for (Site* site : sites)
        if (siteHeight(*site) >= cut) kept.push_back(site);
      sites = kept;
    }
    if (hasHeightBias && siteCount() > maxSites) {
      double lowest = js::POSITIVE_INFINITY, highest = -js::POSITIVE_INFINITY;
      for (const Site* site : sites) {
        const double height = siteHeight(*site);
        lowest = js::Min(lowest, height);
        highest = js::Max(highest, height);
      }
      const double k = 4 * Clamp(config.inflHeightBias, -1, 1), span = js::Max(1e-6, highest - lowest);
      struct WeightedSite {
        size_t i;
        double key;
      };
      std::vector<WeightedSite> keyed;
      for (size_t i = 0; i < sites.size(); i++)
        keyed.push_back({i, js::Log(js::Max(1e-12, siteRandom.next())) / js::Exp(k * (siteHeight(*sites[i]) - lowest) / span)});
      std::sort(keyed.begin(), keyed.end(), [](const WeightedSite& a, const WeightedSite& b) { return a.key != b.key ? a.key > b.key : a.i < b.i; });
      keyed.resize(static_cast<size_t>(maxSites));
      std::sort(keyed.begin(), keyed.end(), [](const WeightedSite& a, const WeightedSite& b) { return a.i < b.i; });
      std::vector<Site*> kept;
      kept.reserve(keyed.size());
      for (const WeightedSite& entry : keyed) kept.push_back(sites[entry.i]);
      sites = kept;
    }
    if (restGap > 0) {
      struct HashedSite {
        size_t i;
        uint32_t key;
      };
      std::vector<HashedSite> order;
      for (size_t i = 0; i < sites.size(); i++) order.push_back({i, Hash32(config.seed, static_cast<double>(i), 0x72657374)});
      std::sort(order.begin(), order.end(), [](const HashedSite& a, const HashedSite& b) { return a.key != b.key ? a.key < b.key : a.i < b.i; });
      std::vector<Site*> keep;
      for (const HashedSite& entry : order) {
        if (static_cast<double>(keep.size()) >= maxSites) break;
        bool farEnough = true;
        for (const Site* keptSite : keep)
          if (!(vector3::Len(vector3::Sub(keptSite->position, sites[entry.i]->position)) > restGap)) {
            farEnough = false;
            break;
          }
        if (farEnough) keep.push_back(sites[entry.i]);
      }
      sites = keep;
    }
    const std::set<const Branch*> shownSet(branches.begin(), branches.end());
    std::map<std::pair<double, int>, int> sitesOnNode;
    size_t writeIndex = 0;
    for (size_t k = 0; k < sites.size(); k++) {
      Site& site = *sites[k];
      Branch* branch = site.branch;
      if (!branch || !shownSet.contains(branch)) continue;
      const std::vector<Node*>& matureNodes = branch->matureNodes;
      const int nearestIndex = nearestIn(matureNodes, site.position);
      if (matureNodes[size_t(nearestIndex)]->formedAt > ageYears) {
        if (nearestIndex != static_cast<int>(matureNodes.size()) - 1) continue;
        const Node* tipNode = branch->nodes.back();
        site.position = vector3::Add(tipNode->position, vector3::Sub(site.position, matureNodes[size_t(nearestIndex)]->position));
        site.occlusion = tipNode->occlusion;
      }
      const int nodeRank = sitesOnNode[{branch->seed, nearestIndex}]++;
      site.phenologyOffset = Hash32(branch->seed, nearestIndex, nodeRank, 0x7068) / 4294967296.0 * 2 - 1;
      site.hasUniqueId = true;
      site.uniqueId = Hash32(branch->seed, nearestIndex, nodeRank, 0x756e);
      site.key = Hash32(branch->seed, nearestIndex, nodeRank, 0x666b) / 4294967296.0;
      const bool apex = nearestIndex == static_cast<int>(matureNodes.size()) - 1 && !branch->inCluster && branch->tubeIndex >= 0;
      site.appear = js::Max(apex ? grower.axisInterval(*branch)[0] : grower.formedInterval(*matureNodes[size_t(nearestIndex)])[0], (0.45 + 0.25 * site.key) * yearsToMaturity);
      if (apex) site.anchorTube = branch->tubeIndex;
      site.matureNodeIndex = nearestIndex;
      sites[writeIndex++] = &site;
    }
    sites.resize(writeIndex);
  } else {
    const bool tussock = grower.meristem == MeristemLayout::CaespitoseTussock;
    const int culms = IsNull(config.scapeCount) ? (tussock ? 6 : (grower.waterY > 0.05 ? 3 : 1)) : static_cast<int>(Clamp(js::Round(config.scapeCount), 1, 80));
    for (int culm = 0; culm < culms; culm++) {
      const double azimuth = (static_cast<double>(culm) / culms) * js::PI * 2 + siteRandom.nextSigned() * 0.35;
      // an axillary scape rises from a leaf axil out among the leaves, leaning out (an echeveria's)
      const bool axillaryScape = config.inflPos == InflorescencePosition::Axillary && !tussock && grower.waterY <= 0.05;
      const double baseRadius = config.crownRadius * siteRandom.range(0.05, 0.55) + (axillaryScape ? grower.effectiveLeafSize * 0.3 : 0);
      const Vec3 radial = vector3::Add(vector3::Scale(grower.sideAxisX, js::Cos(azimuth)), vector3::Scale(grower.sideAxisZ, js::Sin(azimuth)));
      const Vec3 culmBase = vector3::AddScaled(vector3::Scale(radial, baseRadius), grower.upAxis, 0.01);
      double culmHeight = NAN;
      if (grower.waterY > 0.05) {
        culmHeight = !IsNull(config.scapeHeightRatio) ? grower.waterY + js::Max(SCAPE_FLOAT_RISE, grower.effectiveLeafSize * Clamp(config.scapeHeightRatio, 0, 5) * siteRandom.range(0.95, 1.32) / 1.135)
                                                      : grower.waterY + (config.buoyancy <= 0.2 ? grower.effectiveLeafSize * siteRandom.range(0.6, 0.95) : 0.36 + siteRandom.range(0, 0.18));
      } else {
        const double heightDraw = siteRandom.range(0.95, 1.32);
        culmHeight = grower.effectiveLeafSize * (IsNull(config.scapeHeightRatio) ? heightDraw : config.scapeHeightRatio * heightDraw / 1.135);
      }
      const double lean = culms > 1 ? siteRandom.range(0.14, 0.34) : axillaryScape ? 0.45
                                                                                   : 0.08;
      const Vec3 targetUp = grower.waterY > 0.05 ? Vec3{0, 1, 0} : grower.upAxis;
      const Vec3 culmTop = vector3::Add(culmBase, vector3::Add(vector3::Scale(targetUp, culmHeight), vector3::Scale(radial, culmHeight * lean)));
      const double phase = siteRandom.range(0, 6.28);
      // (the culm's top sways as its stalk does there, so the head stays on it; no flutter:
      // each stalk of the head would flutter from nothing at its base, and come apart)
      const Vec3 wind = {0.6 * vector3::Len(vector3::Sub(culmTop, culmBase)), 0, phase};
      const double onKey = Hash32(config.seed, culm, 0x636c6d) / 4294967296.0;
      if (onKey >= flowerOn) continue;
      reproduction().anchor = MeshBuffer::Anchor{culmBase, {0, 0, phase}, 0.6};
      stalkAppear = Clamp((0.45 + 0.25 * onKey) * grower.yearsToMaturity, 0, grower.ageYears);
      // the culm rises from its base before the bud and stands till its fruit falls, as a
      // stalk does: one for each year's cycle the season shows (last year's still standing);
      // one that carries its inflorescence's axis on is made with it, as one stalk
      const bool carriesAxis = axisOnScape();
      reproduction().newOrigin = culmBase;
      // (in bounds the culm is kept inside as a stalk is, and its head and leaves stand on it
      // where it ends)
      Vec3 keptTop = culmTop;
      for (const double cycle : carriesAxis ? std::vector<double>{} : cycles) {
        const Timeline culmTimeline = {stalkTimeline[0] + cycle, stalkTimeline[1] + cycle, stalkTimeline[2] + cycle, stalkTimeline[3] + cycle};
        if (culmTimeline[3] <= 0 || culmTimeline[0] >= 1) continue;
        reproduction().newTimeline = culmTimeline;
        siteMoves.clear();
        siteMoved = false;
        stalk(culmBase, culmTop, config.scapeRadius, config.scapeRadius * 0.5, vector3::Lerp(HexRgb(config.stalkColor.view()), {1, 1, 1}, 0.08), wind, 1.2, 0.92, 0.12, std::nullopt, 5);
        if (lastStalk >= 0 && grower.support && grower.support->bounded) keptTop = stalkSet->organs[size_t(lastStalk)].stalk->end; // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
        culmLeaves(culmBase, keptTop, 0.12, phase, culm, culmTimeline);
      }
      siteMoves.clear();
      siteMoved = false;
      reproduction().newTimeline.reset();
      reproduction().newOrigin.reset();
      reproduction().anchor.reset();
      Site site;
      site.position = keptTop;
      site.direction = vector3::Norm(vector3::Sub(keptTop, culmBase));
      if (carriesAxis) {
        // (as stalk() arches it; the axis goes on along its curve)
        const Vec3 control = vector3::Add(vector3::Lerp(culmBase, culmTop, 0.5), {0, vector3::Len(vector3::Sub(culmTop, culmBase)) * 0.12, 0});
        site.scape = Site::Scape{culmBase, control, culmTop, culm, phase};
        site.direction = vector3::Norm(vector3::Sub(culmTop, control));
      }
      site.wind = wind;
      site.order = 1.5;
      site.occlusion = 0.95;
      site.hasCulm = true;
      site.appear = (0.45 + 0.25 * onKey) * yearsToMaturity;
      add(site);
    }
  }
  if (site.tipDieback > 0) std::erase_if(sites, [](const Site* site) { return site->branch != nullptr && site->node != nullptr && site->node->axisFraction >= site->branch->deadFrom; });
  if (flowerOn < 1) {
    size_t writeIndex = 0;
    for (size_t k = 0; k < sites.size(); k++) {
      Site* site = sites[k];
      if (site->hasCulm) {
        sites[writeIndex++] = site;
        continue;
      }
      const double key = !IsUndef(site->key) ? site->key : Hash32(config.seed, static_cast<double>(writeIndex), 0x666b) / 4294967296.0;
      if (key < flowerOn) sites[writeIndex++] = site;
    }
    sites.resize(writeIndex);
  }
  for (Site* candidate : candidateSites) grower.siteCandidates.push_back({candidate->branch->clusterRoot, *candidate, lastYearSite(*candidate)});
  // A site on a twig that a cluster replaced goes on the nearest of that cluster's
  // template's sites (not yet taken), in the cluster's frame: so it hangs from wood that
  // is drawn. A template without one drops it.
  if (grower.hasPlaced)
    for (Site* entry : sites) {
      Site& site = *entry;
      const Branch* root = site.branch && site.branch->inCluster ? site.branch->clusterRoot : nullptr;
      auto found = root ? grower.clusterInstances.find(root) : grower.clusterInstances.end();
      if (found == grower.clusterInstances.end()) continue;
      Grower::ClusterInst& clusterInstance = found->second;
      const auto& templateSites = clusterInstance.clusterTemplate->sites;
      const Vec3 localPosition = clusterInstance.local(site.position);
      int best = -1;
      double bestDistance = js::POSITIVE_INFINITY;
      for (size_t i = 0; i < templateSites.size(); i++)
        if (static_cast<unsigned int>(clusterInstance.used.contains(static_cast<int>(i))) == 0u) {
          const double distance = vector3::Len(vector3::Sub(templateSites[i].site.position, localPosition));
          if (distance < bestDistance) {
            bestDistance = distance;
            best = static_cast<int>(i);
          }
        }
      if (best < 0) {
        site.drop = true;
        grower.clusterDiagnostics.sitesDropped++;
        continue;
      }
      clusterInstance.used.insert(best);
      grower.clusterDiagnostics.sitesMoved++;
      grower.clusterDiagnostics.siteMove.push_back(bestDistance * clusterInstance.scale);
      const Vec3 clusterWind = clusterInstance.wind0;
      auto put = [&](Site& target, const ClusterTemplate::LocalSite& source) {
        target.position = clusterInstance.world(source.position);
        target.direction = vector3::Norm(clusterInstance.direction(source.direction));
        target.wind = {clusterWind[0], source.wind[1], clusterWind[2]};
        target.order = source.order;
        target.occlusion = source.occlusion;
        if (source.stem) target.stem = Grower::Stem{clusterInstance.world(source.stem->position), vector3::Norm(clusterInstance.direction(source.stem->direction)), source.stem->radius * clusterInstance.scale};
      };
      put(site, templateSites[size_t(best)].site);
      site.node = nullptr;
      site.axisNodes = nullptr;
      store.push_back(Site{});
      put(store.back(), templateSites[size_t(best)].lastYear);
      site.lastYear = &store.back();
    }
  PRNG phenologyRandom(Hash32(config.seed, 0x7068656e));
  for (size_t siteIndex = 0; siteIndex < sites.size(); siteIndex++) {
    const Site& site = *sites[siteIndex];
    const double phenologyShift = config.phenologySpread > 0 ? (!IsUndef(site.phenologyOffset) ? site.phenologyOffset : phenologyRandom.nextSigned()) * config.phenologySpread : 0;
    if (site.drop) continue;
    grower.reproduction->anchor = MeshBuffer::Anchor{site.position, site.wind, 0.6};
    grower.wood.anchor = grower.reproduction->anchor;
    appearTime = Clamp(js::OrElse(site.appear, 0), 0, ageYears);
    // a stalk shows once the wood reaches it (an apex site's: the axis grown out)
    const double reached = site.branch && site.node ? grower.tubeReaches(*site.branch, *site.node) : js::NOT_A_NUMBER;
    stalkAppear = std::isfinite(reached) ? Clamp(js::Max(appearTime, reached), 0, ageYears) : appearTime;
    siteSeed = site.hasUniqueId ? site.uniqueId : Hash32(config.seed, static_cast<double>(siteIndex), 0x756e);
    unitSerial = 0;
    organSerial = 0;
    const double anchorTube = site.anchorTube >= 0 && !site.lastYear ? site.anchorTube : -1;
    for (const double cycle : cycles) {
      siteShift = plantYear.spread(phenologyShift) + cycle;
      const Timeline shiftedStalk = shifted(stalkTimeline);
      if (shiftedStalk[3] <= 0 || shiftedStalk[0] >= 1) continue;
      Site cycleSite = cycle < 0 ? lastYearSite(site) : site;
      keepSiteInside(cycleSite);
      anchorTime = cycle < 0 && site.tagIndex < 0 ? -1 : anchorTube;
      grower.reproduction->anchor = MeshBuffer::Anchor{cycleSite.position, cycleSite.wind, 0.6};
      grower.wood.anchor = grower.reproduction->anchor;
      siteAnchor = grower.reproduction->anchor;
      grower.reproduction->newTimeline = shiftedStalk;
      grower.reproduction->newOrigin = cycleSite.position;
      grower.setCar(siteCarrier(cycleSite));
      siteStalks = stalkSet ? stalkSet->organs.size() : 0;
      siteMoves.clear();
      siteMoved = false;
      scapeToJoin = cycleSite.scape ? &*cycleSite.scape : nullptr;
      buildScaffold(cycleSite, 1, 1, 0);
      if (scapeToJoin != nullptr) scapeStalk(*scapeToJoin, {}, {}, cycleSite.wind); // (no axis came: the scape alone)
      grower.setCar(-1);
      grower.reproduction->newTimeline.reset();
      grower.reproduction->newOrigin.reset();
    }
    siteShift = 0;
    siteAnchor.reset();
    grower.reproduction->anchor.reset();
    grower.wood.anchor.reset();
  }
}

// Optional subterranean storage organ: a taproot, a pericarp grown down
double Grower::taprootMaxRadius() const { return js::Max(0.055, config.fruitScale * 1.4) * site.lengthScale; }
// how far the taproot's top stands above the soil (habit.taprootExposed01): its rosette's height
double Grower::taprootShoulder() const {
  if (config.subterranean != SubterraneanOrgan::Taproot || !(config.taprootExposed > 0.005)) return 0;
  return Clamp(config.taprootExposed, 0, 0.8) * js::Max(0.004, taprootMaxRadius() * 2 * js::Max(1.2, config.fruitElongation));
}

void Grower::taproot() {
  if (config.subterranean != SubterraneanOrgan::Taproot) return;
  ReproductionPass reproductionPass(*this);
  reproductionPass.matureColor = HexRgb(config.fruitMatureColor.view());
  ReproductionPass::PericarpOptions options;
  options.maxRadius = taprootMaxRadius();
  options.elongation = js::Max(1.2, config.fruitElongation);
  options.peak = 0.22;
  options.taper = js::Max(0.65, config.fruitTaper);
  options.ribCount = js::Round(config.fruitRibCount);
  options.ribDepth = config.fruitRibDepth;
  options.gravityBend = 0.65;
  options.curvature = 0.12;
  options.noCalyx = true;
  // down with gravity; as it fades, along the planting axis and away from the light
  const Vec3 unguidedDirection = vector3::Lerp(vector3::Scale(upAxis, -1), vector3::Scale(lightToward({0, 0, 0}), -1), 0.5);
  const Vec3 rootDirection = gravityScale >= 1 ? gravityDirection : vector3::Norm(vector3::Lerp(unguidedDirection, gravityDirection, gravityCue));
  reproductionPass.emitPericarp(vector3::AddScaled({0, 0.01, 0}, rootDirection, -taprootShoulder()), rootDirection, options, reproductionPass.matureColor, {0, 0, 0}, 0, 0.75);
}

// A tuber's length at the age: it swells from its stolon's arrival to maturity, the first
// stolon's the largest; 0 while too small to draw
double Grower::tuberLength(int rank, double arrival) const {
  constexpr double SMALLEST_SHARE = 0.45, LEAST_GROWTH = 0.05; // (LEAST_GROWTH: InstanceSet.swells, api/PlantOutput.vdef)
  const double swelling = Clamp((ageYears - arrival) / js::Max(1e-6, yearsToMaturity - arrival), 0, 1), growth = swelling * swelling * (3 - 2 * swelling);
  if (growth < LEAST_GROWTH) return 0;
  const double sizeShare = rank == 0 ? 1 : Mix(SMALLEST_SHARE, 1, Hash32(config.seed, rank, 0x74756272) / 4294967296.0);
  return js::Max(0.01, config.tuberLength) * sizeShare * growth;
}

// Tubers (habit.subterraneanOrgan StolonTubers): the swollen tip of each stolon fully run,
// growing from its arrival to maturity; instances of a few lumpy variants, there all year
void Grower::tubers() {
  if (tuberSites.empty()) return;
  ReproductionPass reproductionPass(*this);
  const Color skinColor = HexRgb(config.tuberColor.view());
  const double elongation = tuberElongation();
  constexpr int VARIANT_COUNT = 3;
  constexpr double ASYMMETRY = 0.3, FLATNESS = 0.15;
  for (const TuberSite& site : tuberSites) {
    const double length = tuberLength(site.rank, site.arrival);
    if (!(length > 0)) continue;
    const int variant = site.rank % VARIANT_COUNT;
    ReproductionPass::OrganVariant lumps;
    lumps.variant = variant;
    lumps.fruit = true;
    lumps.asymmetry = ASYMMETRY * 0.25 * js::Abs(VariantDraw(variant, 0x7562, 0));
    lumps.lean = ASYMMETRY * 0.1 * VariantDraw(variant, 0x7562, 1);
    lumps.leanAzimuth = js::PI * VariantDraw(variant, 0x7562, 2);
    // the template one unit long, from its heel on the stolon along +Z
    auto build = [&]() {
      ReproductionPass::PericarpOptions options;
      options.maxRadius = 0.5 / elongation;
      options.elongation = elongation;
      options.flat = FLATNESS;
      options.noCalyx = true;
      options.endExponent = 0.5;
      options.ringCount = 12;
      options.sideCount = 16;
      reproductionPass.withVariant(&lumps, [&]() { reproductionPass.emitPericarp({0, 0, 0}, {0, 0, 1}, options, skinColor, {0, 0, 0}, 0, 1); });
    };
    const Vec3 direction = vector3::Norm(site.direction), side = InitialNormal(direction), binormal = vector3::Cross(direction, side);
    const ReproductionPass::Sock sock{site.position, direction, std::nullopt, {0, 0, 0}, 0, 0.6};
    reproductionPass.appearTime = site.arrival;
    reproductionPass.organInstance(Tuber, variant, 0, build, site.position, vector3::Scale(side, length), vector3::Scale(binormal, length), vector3::Scale(direction, length), NO_BEND, ALWAYS, sock, false);
    reproductionPass.findSet(Tuber, variant)->swells = true;
  }
}

void Grower::flowersAndFruit() {
  pass("flowers and fruit", 0.91);
  placeClusters();
  ReproductionPass(*this).run();
}

} // namespace verdant
