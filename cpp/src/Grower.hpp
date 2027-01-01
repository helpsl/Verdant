// Grower grows a plant in passes, one member function each; its members are the state the
// passes share. Nodes and axes are shared (an axis's nodes and nodesAll hold the same nodes;
// children point at axes), so they live in arenas and are referred to by pointer.
//
// A node or axis field no pass has set yet is NaN (UNDEFINED_NUMBER): comparisons with it are false.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "Pack.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Pool.hpp"
#include "Support.hpp"
#include "WoodSpace.hpp"

namespace verdant {

inline constexpr double UNDEFINED_NUMBER = js::NOT_A_NUMBER;
// a leaf set's instance row: base, width, normal and length axes, bend (3), normal bias,
// brightness, order, light, wind (3)
inline constexpr int LEAF_INST_STRIDE = 22;
inline bool IsUndef(double value) { return std::isnan(value); }
// In bounds: the largest share of its size (0 .. 1) at which a part fits, by halving (within a
// thousandth); 1 where it fits whole.
template <typename Fits>
double LargestFit(const Fits& fits) {
  constexpr int FIT_STEPS = 10;
  if (fits(1.0)) return 1.0;
  double low = 0, high = 1;
  for (int k = 0; k < FIT_STEPS; k++) (fits((low + high) / 2) ? low : high) = (low + high) / 2;
  return low;
}

struct Branch;
struct Node;
struct AttachIndex;
// a rigid motion p -> rotation p + t
struct Rigid {
  Mat3 rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};
  Vec3 translation{};
};

// A twig cluster's shape description (cutClusters): its axes, size, base, frame, tilt of
// its mass against gravity, age and light
struct ClusterDesc {
  std::vector<Branch*> branches;
  double size, baseRadius;
  Vec3 base, right, upward, heading;
  double tilt, age, light;
  Vec3 baseDirection, wind0;
  int order;
};
// What a reference tree records of each axis: ranges in the meshes (and instance sets)
struct RecordMark {
  uint32_t vertexCount = 0;
  size_t indexCount = 0;
  std::vector<size_t> leafSetSizes;
};
struct RecordRange {
  RecordMark from, until;
};
struct ClusterTemplate;
// record: this grower is the reference tree; pool: its clusters are replaced by the pool's templates
struct ClusterContext {
  bool record = false;
  const std::vector<ClusterTemplate>* pool = nullptr;
};

// What a part rides on, for the crop's bend: a node, an axis (each part its nearest node),
// or a cluster's base (a node, and the point it stands at). Interned: MeshBuffer's runs and
// instance sets keep ids (-1: none).
struct Carrier {
  const Node* node = nullptr;
  const Branch* branch = nullptr;
  bool hasAt = false;
  Vec3 basePoint{};
};

// PlantOutput.tubes
struct TubeSet {
  std::vector<float> tubes, points;
  // each tube's sway (WindRig): its frequency (Hz; 0 none of its own) and phase (radians)
  std::vector<float> wind;
  bool hasOcclusionKeys = false;
  std::vector<float> occlusionKeys;
  double years = 0, age = 0;
  double junctionSwell = 0, rootJunctionSwell = 0; // a branch's radius gain where it leaves its parent's bark (the collar and its fillet), a root's (the fillet)
  double barkRidge = 0, collarWrinkles = 0;        // the branch bark ridge in a joint's crotch, the folds ringing its collar
  std::array<Vec3, 4> tintColors{};
  std::optional<std::array<double, 2>> dieDown; // the span of the year a herbaceous plant's green stems turn dead over
  // a profiled tube's cross-section (its record's bit 5): ribs, a flattened pad, a trunk's buttresses
  double ribCount = 0, ribDepth = 0, padWidth = 1, padThickness = 1, padRadius = 0, buttressCount = 0, buttressReach = 0;
  // and old wood's: flutes (fluteTwist radians round a metre along), lumps (their phase a radian a
  // lumpLength), the lobes under limbs (× a limb's radius, fading over limbLobeLength of the stem's
  // diameter), grown in over the stem radii oldWoodOnset .. oldWoodFull (0: none)
  std::vector<float> tubeCorners;                           // a polygonal stem's corners, a tube (empty: none)
  double cornerRounding = 0, cornerRoundRadius[2] = {0, 0}; // the corners' radius × r; the stem radii they round off over
  double fluteCount = 0, fluteDepth = 0, fluteTwist = 0, lumpDepth = 0, lumpLength = 0, limbLobe = 0, limbLobeLength = 0, oldWoodOnset = 0, oldWoodFull = 0;
  bool hasCropOffsets = false; // each point's further move under the full crop (3 a point)
  std::vector<float> cropOffsets;
};
inline constexpr int TUBE_KEYS = 6;
inline constexpr int TUBE_STRIDE = 8, TUBE_POINT_STRIDE = 6 + 2 * TUBE_KEYS + 5;
inline constexpr int TUBE_AO_K[4] = {1, 2, 4, 6};
inline constexpr int TUBE_CAP_NONE = 0, TUBE_CAP_FLAT = 1, TUBE_CAP_ROUND = 2;
inline constexpr double TUBE_ROUND_CAP_RADII = 0.65; // a round cap's length past its tube's end, × its radius (a ribbed stem's 0.95)
inline constexpr int TUBE_ROOT = 16;                 // with a tube's end cap: it is a root
inline constexpr int TUBE_PROFILED = 32;             // with a tube's end cap: it takes TubeSet's cross-section
inline constexpr double TUBE_KEY_TRY = 0.05;
// the band young bark gives way to bark over, × wood.youngBarkToRadiusM (YoungBark.bandFromRatio, bandToRatio)
inline constexpr double YOUNG_BARK_BAND_FROM = 0.8, YOUNG_BARK_BAND_TO = 1.25;
inline constexpr double PAD_END_POINTS[] = {0.4, 0.7, 0.9}; // where an oval pad's last internode takes extra points, for its round end
inline constexpr double TRUNK_FLARE_FADE = 4.5;
inline constexpr double COLLAR_LENGTH_RADII = 1.5; // a branch collar's reach beyond its parent's bark, × the branch's radius
inline constexpr double JUNCTION_FILLET = 0.35;    // the swelling a junction's fillet adds at the bark, at junction blend 1
inline constexpr double RIB_FADE_REACH = 2.5;      // base radii of a branch, along its ribbed parent, in which the parent's ribs fade round it
inline constexpr double BURIED_BUD_RADII = 1.0;    // nodes nearer a limb's base than this × its parent's radius lie inside the parent's wood and bear no buds
// a plant this long to mature has woody, structural roots; quicker ones, fibrous
inline constexpr double WOODY_MATURITY_YEARS = 3; // the root flare is gone by 1/4.5 of the trunk's length
inline constexpr int TUBE_KEY_SAMPLES = 16;
// TUBE_KEYS keys through the samples (times ascending); out: the times, then the radii
void FitKeys(const std::vector<double>& times, const std::vector<double>& radii, double* out);

// where a support's surface meets a node: held still by it, the surface's normal and radius
struct NodeSupport {
  bool supported = false;
  std::optional<Vec3> normal;
  double radius = js::POSITIVE_INFINITY;
};
// a root's node: when it reached here, its radius before thickening, and (an aerial root's) the
// node it hangs from (windSource), whose sway it follows by windShare; its first node shares sharedWindNode's wind
struct RootNode {
  double arrivalTime = UNDEFINED_NUMBER, unthickenedRadius = UNDEFINED_NUMBER, windShare = UNDEFINED_NUMBER;
  const Node* windSource = nullptr;
  const Node* sharedWindNode = nullptr;
};
// a node's bud azimuths (radians), held in Grower's bud arena
class BudAzimuths {
public:
  BudAzimuths() = default;
  BudAzimuths(const double* first, uint32_t count) : first(first), count(count) {}
  size_t size() const { return count; }
  bool empty() const { return count == 0; }
  double operator[](size_t i) const { return first[i]; }
  const double* begin() const { return first; }
  const double* end() const { return first + count; }
  void clear() { count = 0; }

private:
  const double* first = nullptr;
  uint32_t count = 0;
};
// A vector kept in single precision (a node's: millions are held at once), read and written as a Vec3
struct Float3 {
  std::array<float, 3> values{};
  Float3() = default;
  Float3(const Vec3& vector) : values{static_cast<float>(vector[0]), static_cast<float>(vector[1]), static_cast<float>(vector[2])} {} // NOLINT(google-explicit-constructor): stands for a Vec3
  operator Vec3() const { return {values[0], values[1], values[2]}; }                                                                 // NOLINT(google-explicit-constructor): stands for a Vec3
  Float3& operator=(const Vec3& vector) { return *this = Float3(vector); }
  float& operator[](size_t i) { return values[i]; }
  double operator[](size_t i) const { return values[i]; }
  const float* begin() const { return values.data(); }
  const float* end() const { return values.data() + 3; }
};

// (single precision: a 30 m tree's nodes to a few micrometres, its dates to minutes; 132
// bytes, with no pointer in it: a tall tree holds 15 million)
struct Node {
  Float3 position, direction, normal;
  float radius = 0, axisFraction = 0;
  Float3 wind;
  float occlusion = 1;
  float stemArea = UNDEFINED_NUMBER;
  int32_t extra = -1; // in Grower::nodeExtras: its support's and root's places (Grower::supportOf, rootOf); -1 neither
  // the crop's bend (PASS 6): this node's move as a rigid motion under the set past crops
  // left and under the full crop, and the summed turn
  int32_t cropMotion = -1; // in Grower::cropMotions; -1 none
  // set where instances are attached (Grower::attachIndex): the node's tube point, and the first
  // axis that holds the node (in Grower::nodeAxes, Grower::axisOf)
  static constexpr uint32_t NO_POINT = UINT32_MAX, NO_AXIS = UINT32_MAX;
  uint32_t tubePoint = NO_POINT;
  uint32_t axisAt = NO_AXIS;
  uint32_t budsAt = 0; // its bud azimuths: budCount of them in Grower's bud arena (Grower::budsOf)
  // set from PASS 1A on: formed at t (t0 in the history, th in playback, ts as shown), path
  // distance d, crown time, spurs shed (spurOff), the mature radius
  float formedAt = UNDEFINED_NUMBER, spurOff = UNDEFINED_NUMBER, pathDistance = UNDEFINED_NUMBER, shownFormedAt = UNDEFINED_NUMBER, playbackFormedAt = UNDEFINED_NUMBER, historyFormedAt = UNDEFINED_NUMBER, crownTime = UNDEFINED_NUMBER, matureRadius = UNDEFINED_NUMBER;
  float sway = UNDEFINED_NUMBER; // PASS 2B
  // PASS 2B: the axis's own turn here from its base under the reference wind (radians), and
  // 0 where a support holds the node still (WindRig)
  float windTurn = 0, windFree = 1;
  bool isNode : 1 = false;
  bool hasBuds : 1 = false;    // only at a node: buds holds its bud azimuths
  bool inWood : 1 = false;     // inside the mature wood of a much thicker axis
  bool isJuvenile : 1 = false; // among its axis's first juvenileNodeCount nodes
  uint8_t budCount = 0;
  bool hasCropMotion() const { return cropMotion >= 0; }
};
static_assert(sizeof(Node) <= 132);

struct Child {
  Branch* branch;
  int nodeIndex;
};

struct Sucker {
  double emergence, sizeFraction;
};

// (fields grouped by size: a beech holds 320,000)
struct Branch {
  double clonalEmergence = 0; // a clonal stand's stem (and its laterals): its emergence, × the time to maturity
  double baseRadius = 0, seed = 0, length = 0, birth = 0, bareFrom = js::POSITIVE_INFINITY, death = js::POSITIVE_INFINITY;
  double windFrequency = 0; // PASS 2B: its first bending mode with what it carries (Hz; 0 none)
  double stepLength = 0, internode = 0;
  double renewFrom = UNDEFINED_NUMBER;
  double deadFrom = js::POSITIVE_INFINITY; // the axis fraction its rooting medium kills it from (0: the whole axis)
  double rottedTo = 0;                     // the axis fraction its foot has rotted to in a wet medium
  // from PASS 1A on: shown dates (shownTime), leaf areas at a time and carried, the pipe
  // model's, playback's
  double shownBirth = 0, ownBirth = 0, shownRate = 0, shownMapEnd = 0;
  double shownTime(double yearTime) const { return yearTime >= shownMapEnd || !std::isfinite(yearTime) ? yearTime : js::Min(yearTime, shownBirth + js::Max(0, yearTime - ownBirth) * shownRate); }
  double renewFrom0 = UNDEFINED_NUMBER, death0 = UNDEFINED_NUMBER, deathX = UNDEFINED_NUMBER;
  double carried = UNDEFINED_NUMBER, carriedAtStep = UNDEFINED_NUMBER, basePipeSum = UNDEFINED_NUMBER, matureTipRadius = UNDEFINED_NUMBER;
  double bareGridAge = 0;
  // a root's
  double rootStart = 0, thicknessScale = 1, anchoredAt = js::POSITIVE_INFINITY;
  std::optional<Sucker> sucker;

  std::vector<Node*> nodes;
  std::vector<Child> children;
  Branch* parentBranch = nullptr;
  std::vector<double> leafAreasAt, carriedMax;
  std::map<int, std::vector<Branch*>> kidsAt;
  std::vector<int32_t> crownIndices;
  std::vector<double> bareGrid;
  std::vector<Node*> nodesAll, matureNodes;
  std::vector<int> matureChildNodes;  // each child's nodeIndex
  const Branch* rootStem = nullptr;   // a lateral root's stem
  const Branch* collarStem = nullptr; // the stem whose collar a lateral root or its fork thickens with
  // twig clusters
  Branch* clusterRoot = nullptr;
  std::unique_ptr<ClusterDesc> cluster; // a cluster root's
  // the reference tree's: this axis's ranges in its wood mesh and in its leaves'
  struct Record {
    std::vector<RecordRange> wood, foliage;
  };
  std::unique_ptr<Record> record;
  const std::vector<RecordRange>& recordRanges(bool wood) const {
    static const std::vector<RecordRange> NONE;
    return record ? (wood ? record->wood : record->foliage) : NONE;
  }

  int order = 0, settingsOrder = 0;
  int parentIndex = -1;
  int matureNodeCount = 0;
  int rootPlanIndex = -1; // its origin's index in rootPlan, or -1
  int woodSides = 0;      // of its sweep in the reference tree's wood mesh (rings of woodSides + 1 vertices)
  int tubeIndex = -1;
  float deadStandYears = 0; // how long its dead wood stands before it falls (wood.deadBranchYearsPerCm; from the tubes on)
  int8_t canLeaf = -1;
  bool early = false;
  bool carriesAxis = false; // a fork's one shoot: the axis carried on past its spent apex, as thick
  bool isAerial = false, inCluster = false;
  bool hasShownTime = false;
  bool lostShoots = false;
  bool renewsFoliage = false; // a lateral axis's nodes keep foliage growth.foliageRenewalYears past foliageSeasons
  bool diedShaded = false;    // its leaves shaded out, it died standing: its wood may stand on dead
  bool hasLeafAreasAt = false;
  bool hasBareGrid = false;
  bool hasNodesAll = false, hasMatureNodes = false;
  // an aerial root's
  bool isEpiphyte = false;
  bool isStolon = false;  // a tuber's stolon, under the soil
  bool isRhizome = false; // a basal rosette's rhizome (rosette.rhizomeLengthM): a stem the leaves rise from
  // a root out of soil: pale in water or mist, dry with no medium
  enum class BareRoot : uint8_t { No,
                                  Pale,
                                  Dry };
  BareRoot bareRoot = BareRoot::No;
};

// An aerial root's origin (PASS 1A, grown in PASS 1B)
struct RootPlan {
  Branch* branch;
  int nodeIndex;
  Node* node;
  double randomDraw;
};

// An axis's growBranch arguments (queued until its turn)
struct AxisArgs {
  int order{};
  Vec3 startPosition{}, startDirection{}, referenceDirection{};
  double length{}, baseRadius{};
  Branch* parentBranch{};
  int parentIndex{};
  double baseWind{}, seed{};
  std::optional<Vec3> startNormal;
  std::optional<int> settingsOrder;
  bool carriesAxis = false;
};
struct QueuedAxis {
  Branch* parent{};
  int nodeIndex{};
  AxisArgs args;
};

struct GrowHooks {
  FnRef<void(const char*, double)> onPass;
  // a pool just baked: a host can keep it and hand it to another module (adoptPool)
  FnRef<void(uint64_t, const std::vector<ClusterTemplate>&)> onClusterPool;
};

class Grower {
public:
  Grower(const PlantParams& inputParams, const GrowHooks* inputHooks, const ClusterContext* inputClusterContext = nullptr);

  // the passes, in order
  void skeleton(); // PASS 1
  void shed();     // PASS 1A
  void engulf();   // shoots that thickening wood has closed over die; the rest bear no leaves inside it
  void roots();    // PASS 1B
  // a basal rosette's rhizome (rosette.rhizomeLengthM) at a share of the time to maturity: its
  // base, axis, length and radius then; absent for none
  struct Rhizome {
    Vec3 base{}, axis{};
    double length = 0, radius = 0;
  };
  [[nodiscard]] std::optional<Rhizome> rhizomeAt(double ageFraction) const;
  void rhizome(); // its tube
  void lateralRoots();
  void stolons();
  // how far the roots reach from the plant's axis along the soil and below it (m), each node's
  // radius added: what a medium sized by them holds (PlantOutput.medium)
  struct RootReach {
    double spread = 0, depth = 0;
  };
  [[nodiscard]] RootReach rootReach() const;
  void woodAtAge();        // PASS 2
  void windSway();         // PASS 2B
  void clustersAndTubes(); // the cluster cut, the tubes
  double tubeReaches(const Branch& branch, const Node& node) const;
  void addShootTube(const Branch& branch, const Node& node, const std::vector<Vec3>& path, double baseRadius, double tipRadius, double occlusion);
  void woodMesh();        // PASS 3
  void foliarOrgans();    // PASS 4
  void flowersAndFruit(); // PASS 5
  // each node's move under the set past crops and under the full crop, and the summed turn
  // (PASS 6; Node::cropMotion, shared by the nodes along an axis that move alike)
  struct CropMotion {
    Rigid full, set;
    Vec3 turn{};
  };
  std::vector<CropMotion> cropMotions;
  const CropMotion& cropOf(const Node& node) const { return cropMotions[size_t(node.cropMotion)]; }
  void cropBend(); // PASS 6: the crop's weight
  void finish();   // the taproot, the collider, the instances gone by the age, the crop's year
  // the bounds (environment.bounds, a pod) above the ground: every instance grown smaller about
  // its base till it fits, every organ shorter, every vertex built outside them pressed in
  void keepInBounds();
  // a point above the ground moved in to keep a ball `radius` round it inside the bounds (the
  // ground none: a point nearer it tested as up off it by radius); as it was without bounds,
  // below the ground, or where it can't be
  Vec3 keptInBounds(const Vec3& position, double radius) const;
  template <typename Inside, typename Fit>
  void keepCropInBounds(const Inside& inside, const Fit& fit);
  // in bounds: the past crops' set sag (cropBend) each instance row's place and mesh vertex was
  // moved by (3 floats each), by the rows' or the positions' vector
  std::map<const std::vector<float>*, std::vector<float>> setMoves;
  template <typename Inside, typename Fit>
  void keepSetCropInBounds(const Inside& inside, const Fit& fit);
  // as packing starts: the nodes and axes go (and what refers to them), leaving the tubes,
  // organs, templates, instance streams and the plant's totals
  void releaseAxes();
  // the room the instance streams grew into, given back (not the tubes': their copy, the
  // largest stream, would be made above all else, raising the wasm heap more than it saves)
  void trimStreams();
  // each instance's tube point (InstanceSet.attachPoint), its own sway left beyond it
  AttachIndex attachIndex(); // (and each node's tubePoint and axis)
  double attachPointOf(const AttachIndex& index, const Vec3& position, int32_t carrierIndex) const;
  void attachInstances(const AttachIndex& index, std::vector<float>& instances, int instanceCount, const std::vector<int32_t>& carriers, std::vector<double>& attach) const;
  void attachStalks(const AttachIndex& index);
  void grow(); // every pass, in order
  // twig clusters placed (a pool's plant): each cluster an instance of its nearest template,
  // in its frame, scaled by sc
  void placeClusters();
  struct ClusterInst {
    const ClusterTemplate* clusterTemplate = nullptr;
    double scale = 1;
    Vec3 wind0{}, base{}, right{}, upward{}, heading{};
    std::set<int> used; // the template's sites taken
    Vec3 local(const Vec3& p) const;
    Vec3 world(const Vec3& localPoint) const;
    Vec3 direction(const Vec3& localDirection) const;
  };
  std::map<const Branch*, ClusterInst> clusterInstances;
  struct ClusterSet {
    int templateIndex = 0; // index into the pool
    std::vector<float> instances, life, cropOffsets;
    std::vector<double> attach;
    std::vector<int32_t> car, windCar;
    bool hasCropOffsets = false;
    int instanceCount = 0;
    std::vector<Branch*> roots;
  };
  bool hasPlaced = false;
  std::vector<ClusterSet> clusterSets;
  struct ClusterDiagnostics {
    double count = 0, sitesMoved = 0, sitesDropped = 0;
    std::vector<double> scale, radius, tilt, lean, siteMove;
  } clusterDiagnostics;
  void taproot();
  double taprootMaxRadius() const;
  double taprootShoulder() const;
  void tubers();
  double tuberLength(int rank, double arrival) const;
  double tuberElongation() const { return Clamp(config.tuberElongation, 0.6, 4); }
  // the output's parts (PlantOutput)
  struct Collider {
    bool capsule = false;
    double radius = 0, height = 0;
  } collider;
  std::vector<int> outLeafSets, goneLeafSets, outReproductionSets; // (indices into leafSets, reproductionSets)
  double instanceTriangles = 0;
  bool hasCropLoad = false;
  std::vector<double> cropLoad;
  double cropMassKg = 0;
  std::array<double, 4> seasonKeys{};
  struct Stats {
    double tris = 0, branches = 0, leaves = 0, woodAxes = 0;
  } stats;
  double cropMaxTurn = 0;
  bool hasLoadBend = false;

  const PlantParams& plantParams;
  Params config;
  const GrowHooks* hooks;
  const ClusterContext* clusterContext;
  bool clusterRecord; // growing the cluster reference tree
  void pass(const char* name, double fraction) const {
    if (hooks && hooks->onPass) hooks->onPass(name, fraction);
  }

  // what only some nodes have, apart so every node is smaller
  std::vector<NodeSupport> nodeSupports;
  std::vector<RootNode> nodeRoots;
  // (each node that has either: its support's place in nodeSupports, its root's in nodeRoots; -1 none)
  std::vector<std::array<int32_t, 2>> nodeExtras;
  std::array<int32_t, 2>& extraOf(Node& node) {
    if (node.extra < 0) {
      node.extra = int32_t(nodeExtras.size());
      nodeExtras.push_back({-1, -1});
    }
    return nodeExtras[size_t(node.extra)];
  }
  const NodeSupport& supportOf(const Node& node) const {
    static const NodeSupport NONE;
    const int32_t at = node.extra < 0 ? -1 : nodeExtras[size_t(node.extra)][0];
    return at < 0 ? NONE : nodeSupports[size_t(at)];
  }
  const RootNode& rootOf(const Node& node) const {
    static const RootNode NONE;
    const int32_t at = node.extra < 0 ? -1 : nodeExtras[size_t(node.extra)][1];
    return at < 0 ? NONE : nodeRoots[size_t(at)];
  }
  RootNode& rootOf(Node& node) {
    std::array<int32_t, 2>& extra = extraOf(node);
    if (extra[1] < 0) {
      extra[1] = int32_t(nodeRoots.size());
      nodeRoots.emplace_back();
    }
    return nodeRoots[size_t(extra[1])];
  }
  // the first axis that holds a node (set where instances are attached); nullptr none
  std::vector<const Branch*> nodeAxes;
  const Branch* axisOf(const Node& node) const { return node.axisAt == Node::NO_AXIS ? nullptr : nodeAxes[node.axisAt]; }
  // the axes, their nodes and the nodes' bud azimuths, in chunks of about 10 MB, freed
  // together once the plant is packed (releaseAxes)
  Pool<double> budPool{1 << 20};
  Pool<Node> nodePool{1 << 16};
  Pool<Branch> branchPool{1 << 14};
  void keepBuds(Node& node, const std::vector<double>& azimuths) {
    node.budsAt = 0;
    node.budCount = 0;
    if (azimuths.empty()) return;
    const size_t at = budPool.takeRunAt(azimuths.size());
    std::copy(azimuths.begin(), azimuths.end(), budPool.at(at));
    node.budsAt = uint32_t(at);
    node.budCount = uint8_t(azimuths.size());
  }
  BudAzimuths budsOf(const Node& node) const { return node.budCount == 0 ? BudAzimuths{} : BudAzimuths{budPool.at(node.budsAt), node.budCount}; }
  Node* newNode() { return nodePool.make(); }
  Branch* newBranch() { return branchPool.make(); }

  PRNG random, leafRandom, reproductionRandom;
  MeshBuffer wood, leavesOwn, reproductionOwn;
  MeshBuffer* leaves = &leavesOwn;             // redirected only while leaf templates are built
  MeshBuffer* reproduction = &reproductionOwn; // redirected only while flower and fruit templates are built

  Vec3 gravityDirection{0, -1, 0};
  double gravityScale, sensedGravity;
  // What grades with gravity below 1 g (docs/gravity.md), each exactly its Earth value from 1 g up:
  // the sensed share 0 .. 1, an organ's weight as a share of its weight on Earth, nutation's
  // amplitude, how far a lateral's insertion opens toward a right angle, and the share left
  // of the phototropism gravity masks
  double gravityCue, weightShare, nutationGain, lateralSpread, unmaskedPhototropism;
  bool isWeightless;                                                                     // nothing hangs or falls
  static constexpr double NUTATION_GAIN_AT_ZERO_G = 0.5, LATERAL_SPREAD_AT_ZERO_G = 0.8; // our fits
  static constexpr double PHOTOTROPISM_MASKED_FROM_G = 0.3;                              // our fit to Kiss et al. 2012
  double lowGravityInsertion(double insertionAngle) const { return lateralSpread > 0 ? Mix(insertionAngle, js::PI / 2, lateralSpread) : insertionAngle; }
  double gravimorphLength, gravimorphRadius, gravimorphStiffness, gravimorphSag;
  // what sets a plant's vigor on its site
  enum class SiteLimit : uint8_t { None,
                                   RootMedium,
                                   CoolSummer,
                                   HotSummer,
                                   Frost,
                                   MildWinter,
                                   Drought,
                                   Waterlogging,
                                   ThinSoil,
                                   PoorSoil,
                                   AcidSoil,
                                   LimySoil };
  // What limits a plant on its site (docs/site.md): each 0 (within the plant's tolerance, or
  // the site's value not given) .. 1 (at or past the limit it cannot live beyond)
  struct SiteStress {
    double coolSummer = 0, hotSummer = 0, frost = 0, mildWinter = 0;
    double drought = 0, waterlogging = 0;
    double thinSoil = 0, poorSoil = 0, acidSoil = 0, limySoil = 0;
  };
  static SiteStress siteStress(const Params& params);
  // How the plant answers its rooting medium (docs/root-media.md) and its site (docs/site.md),
  // from its vigor there (0 cannot live there .. 1 thrives): the least of its vigor in the
  // medium and of 1 - each stress. In soil at vigor 1 on a site within its tolerance every
  // value is neutral and no rule below acts.
  struct SiteResponse {
    RootMedium medium = RootMedium::Soil;
    SiteStress stress;
    double vigor = 1;
    SiteLimit limitedBy = SiteLimit::None;                 // what sets the vigor
    bool stunted = false;                                  // vigor below 1
    double lengthScale = 1, leafScale = 1, girthScale = 1; // axes, leaves and stems against their full size
    double floweringShare = 1;                             // the flower sites kept, the tubers set
    double diebackShare = 0;                               // how far it is dying: 0 not, 1 dead
    double tipDieback = 0;                                 // the distal share of every axis that is dead: less with stored water
    double basalRot = 0;                                   // the share of a main stem, from its foot, that has rotted: stored water in a wet medium
    double growthShare = 1;                                // the share of its age it grew for before it began to die
    double chlorosis = 0, browning = 0;                    // the leaves' turn to yellow, then to their senescent colour
    double rootExtent = 1;                                 // the roots' reach against a thriving plant's
    double rootDipScale = 1;                               // how steeply roots in soil run down: shallow on thin or sodden soil, deep on dry
    double leafCountScale = 1;                             // the leaves kept in drought
    double flaggingGain = 0;                               // added wind flagging: a tree dwarfed by cool summers is trained by the wind
    bool inSoil() const { return medium == RootMedium::Soil; }
  };
  static SiteResponse siteResponse(const Params& params);
  SiteResponse site;
  static constexpr double STUNTED_LENGTH = 0.35, STUNTED_LEAF = 0.6, STUNTED_GIRTH = 0.6; // at vigor 0 (our judgement, as the thresholds)
  static constexpr double FLOWERS_FROM_VIGOR = 0.4, DIEBACK_BELOW_VIGOR = 0.6;
  static constexpr double SEEDLING_GROWTH_SHARE = 0.15;                  // at vigor 0 it grows on its seed's reserves, then dies
  static constexpr double DEAD_LEAVES_KEPT = 0.25;                       // the share of a dead shoot's nodes that keep their dead leaves
  static constexpr double BASAL_ROT_REACH = 0.5, SHRIVELLED_GIRTH = 0.3; // of a succulent stem, wholly dying: the rotted share; the girth lost dry
  static constexpr double LEAST_TIP_DIEBACK = 0.05;                      // less than this share and no tip dies: an axis borne at a tip would die whole
  static constexpr double SHOOT_DIE_DOWN_SPAN = 0.08;                    // of the year
  // how far a herbaceous plant's green stems have died down at the season
  double diedDownAt(double season) const { return IsNull(config.shootDieDownTime) ? 0 : SmoothStep(config.shootDieDownTime, config.shootDieDownTime + SHOOT_DIE_DOWN_SPAN, season); }
  static constexpr double DYING_MARGIN = 0.12; // the axis fraction live tissue turns to dead over
  // how dead the stem's surface is by its medium, 0 live .. 1 dead: toward its dead tip, and (rotted) toward a rotting foot
  struct MediumDamage {
    double dead = 0, rotted = 0;
  };
  static MediumDamage mediumDamage(const Branch& branch, double axisFraction) {
    MediumDamage damage;
    if (branch.deadFrom < 1) damage.dead = SmoothStep(branch.deadFrom - DYING_MARGIN, branch.deadFrom, axisFraction);
    if (branch.rottedTo > 0) damage.rotted = 1 - SmoothStep(branch.rottedTo, branch.rottedTo + DYING_MARGIN, axisFraction);
    return damage;
  }
  // the parameters a plant of this vigor grows by: smaller, wilting, its greens turned
  void stuntBySite(Params& settings) const;
  // A plant dead for environment.deadForYears: how dry each tissue is (0 fresh .. 1 air-dry),
  // and the share of its leaves and fruit that have broken off since it died. All 0 alive.
  struct Drying {
    double years = 0;
    double leaf = 0, stem = 0, fruit = 0;
    double leavesFallen = 0, fruitFallen = 0;
    bool isDead() const { return years > 0; }
  };
  static Drying dryingOf(const Params& params);
  Drying drying;
  static constexpr double LEAF_DRYING_YEARS = 0.02, STEM_DRYING_YEARS = 0.06, FRUIT_DRYING_YEARS = 0.15; // the times to 1 - 1/e dry
  static constexpr double DRIED_LEAVES_HELD = 0.35, DRIED_LEAF_HOLD_YEARS = 0.5;                         // the dried leaves that stay for good, and how fast the rest break off
  static constexpr double DRIED_FRUIT_HELD = 0.15, DRIED_FRUIT_HOLD_YEARS = 0.3;                         // fruit: most falls or rots within the year (our judgement)
  static constexpr double DRIED_STEM_THINNING = 0.35;                                                    // of a green stem's radius, air-dry (our estimate: herbaceous stems are 80 .. 90% water)
  // the leaf parameters a dried leaf is drawn by: brown, narrower, folded, curled
  void dryLeaves(Params& settings) const;
  // a leaf at this base that has broken off its dead plant, and how long ago (years); none alive
  bool driedLeafFell(const Vec3& base, double* fellYearsAgo = nullptr) const;
  // a green stem's share of its colour that is chlorophyll's (0 bark .. 1 green)
  static double stemGreenShare(const Params& settings, const Branch& branch, double axisFraction) {
    return settings.stemChlorophyll * Clamp(0.35 + axisFraction * 0.65 + branch.order * 0.25, 0, 1);
  }
  // how far a stem with this green share has dried: 0 alive or woody
  double driedStem(double greenShare) const { return drying.stem * Clamp(greenShare / DRIED_STEM_GREEN_FULL, 0, 1); }
  static constexpr double DRIED_STEM_GREEN_FULL = 0.25; // a stem this green or more is herbaceous through: dries whole
  // an axis is dead past the fraction its medium kills it from (Branch::deadFrom), and at a last order's crown dieback
  bool diedBack(const Params& settings, const Branch& branch, double axisFraction) const {
    return axisFraction >= branch.deadFrom || (settings.dieback > 0.02 && branch.order >= effectiveMaxOrder - 1 && axisFraction > (1 - settings.dieback * 0.85));
  }
  // a node on dead wood that keeps its dead leaves
  static bool keepsDeadLeaves(const Branch& branch, double nodeKey) { return Hash32(branch.seed, nodeKey, 0x646c66) / 4294967296.0 < DEAD_LEAVES_KEPT; }
  std::optional<Support> support;
  std::optional<double> minShootRadius;
  Vec3 windDirection{};
  Lighting lighting; // environment.lights, over their paths
  // where the light at a point comes from (unit)
  Vec3 lightToward(const Vec3& point) const { return LightToward(point, lighting.sun, lighting.samples); }
  double skyFraction;
  std::vector<Vec3> skyDirections;
  double waterY, substrateTilt;
  Vec3 upAxis{}, sideAxisX{}, sideAxisZ{0, 0, 1};
  Vec3 soilAxis{}, soilSideX{}, soilSideZ{}; // the roots' ground: its normal and two axes in it (level: the three above)
  double photoZeroBoost, age, yearsToMaturity, ageYears, leafAgeScale;
  static constexpr double GROWTH_CURVE_RATE = 2.5, GROWTH_CURVE_POWER = 1.5;
  static constexpr double MAX_GROUND_SLOPE_DEG = 60;
  double foliageYears, juvenileYears;
  double foliageYearsOf(const Branch& branch) const { return branch.renewsFoliage ? foliageYears + renewalYears : foliageYears; }
  double renewalYears = 0;
  MeristemLayout meristem;
  int maxOrders, effectiveMaxOrder;
  double effectiveProstration;
  bool isGroundRosette;
  double fieldExtent;
  LightField3D lightField;
  std::optional<WoodSpace> woodSpace; // the axes grown so far, for those after to grow around
  int foliageResolution;
  FoliageLight foliage;
  double lightExtinction;

  std::vector<Branch*> branches;
  std::map<double, Sucker> suckerOf;
  std::map<double, double> clonalEmergenceOf;
  double shortestInternode = js::POSITIVE_INFINITY;
  int maxBranches;
  std::vector<Params> orderConfigs;
  std::vector<Params> juvenileConfigs;  // orderConfigs' with the juvenile nodes' phyllotaxis and leaf (heteroblasty)
  std::vector<Params> submergedConfigs; // orderConfigs' with the submerged leaf form (heterophylly)

  // PASS 1's queues
  std::vector<QueuedAxis> growQueue, earlyQueue;
  size_t growNext = 0;
  // axesThinnedEvenly: the queue's end as the order growing began (the axes queued after it, the
  // next order's, are thinned to what fits as it begins), and the draw below which they are kept
  size_t generationEnd = 0;
  double keepBelow = 1;
  bool growingEarly = false;
  int earlyCount = 0;

  double effectiveHeight, effectiveRadius, trunkRadius, effectiveLeafSize;

  // PASS 1A's
  std::vector<RootPlan> rootPlan;
  double freshShootRadius = js::POSITIVE_INFINITY;
  bool hasTubeAxes = false;
  std::vector<Branch*> tubeAxes;
  std::vector<Branch*> matureList;
  bool hasFoliageAt = false;
  static constexpr int PB_GRID = 24;
  // PASS 1B's
  std::vector<Branch*> aerialRoots;
  std::map<const Branch*, std::vector<Vec3>> lateralRootBearings; // per woody stem, each main lateral root's horizontal direction from it
  double rootGrowTime = 0;
  // how roots and stolons in the soil answer gravity (docs/gravity.md): the share of their dip
  // or depth they keep, their wander and how hard they seek their depth
  struct SoilGravitropism {
    bool earthGravity;
    double dipGain, wander, depthSeeking;
    double levelling; // the slope it takes per metre off its target height
    bool outOfSoil;   // it hangs free: depthSeeking is its pull plumb, and it holds no depth
  };
  SoilGravitropism soilGravitropism() const;
  // The roots a plant makes out of soil, against its roots in soil: how many, how long and
  // how thick, the dip they leave the collar at, their wander, their pull plumb, their surface
  struct BareRootForm {
    double countScale, reachScale, radiusScale, dipDeg, wanderShare, plumbPull;
    Branch::BareRoot surface;
  };
  const BareRootForm* bareRootForm() const; // nullptr in soil
  // the colour of velamen, stolons and pale bare roots: out of soil, a plant with neither velamen nor stolons has cream roots
  Vec3 paleRootColor() const;
  SoilGravitropism bareRootGravitropism(const BareRootForm& form) const;
  struct SoilAxisTip {
    Vec3 position, direction, normal;
  };
  void advanceInSoil(SoilAxisTip& tip, double targetHeight, double segmentLength, double radius, const SoilGravitropism& response, PRNG& axisRandom) const;
  // a stolon's tip once fully run, where its tuber swells
  struct TuberSite {
    Vec3 position, direction;
    double arrival; // (years)
    int rank;       // the stolon's index: 0 bears the largest tuber
  };
  std::vector<TuberSite> tuberSites;
  // the fields at age k / 8 (shownField), made as needed
  std::array<std::optional<FoliageLight>, 8> shownFields;
  // the cluster cut, the recorders, the tubes
  bool hasClusterRoots = false;
  std::vector<Branch*> clusterRoots;
  // the reference tree's: the clusters its templates are baked from (in clusterRoots), and their
  // roots sorted, the only clusters whose wood it meshes
  std::vector<size_t> templateClusters;
  std::vector<const Branch*> templateRoots;
  bool recording = false;
  struct Recorder {
    bool wood = false; // records into the axis's wood ranges, else its foliage ranges
    Branch* currentBranch = nullptr;
    RecordMark startMark;
  };
  Recorder woodRecorder{true}, foliageRecorder{false};
  std::vector<const Node*> tubePointNode;
  // each tube's point at each node of its axis (node rings add points between; a node left
  // out on a straight run has the point before it), and when the tube grows to each node
  std::map<const Branch*, std::vector<size_t>> tubeNodePoints;
  std::map<const Branch*, std::vector<float>> tubeNodeFormed;
  TubeSet tubes;
  std::vector<Carrier> cars;
  std::map<const void*, int32_t> carIds;
  int32_t carNow = -1;
  int32_t windCarNow = -1; // the carrier an instance sways with: carNow's, or a shed axis's (which takes no crop bend)
  int32_t carOf(const Node* node);
  int32_t carOf(const Branch* br);
  int32_t carAt(const Node* node, const Vec3& basePoint) {
    cars.push_back({node, nullptr, true, basePoint});
    return static_cast<int32_t>(cars.size() - 1);
  }
  void setCar(int32_t car);

  // PASS 4: foliage
  // a leaf kind's template (lods[0]) and its instances (LEAF_INST_STRIDE a leaf)
  struct LeafSet {
    std::vector<MeshBuffer> lods;
    bool bladeLods = false;                // lods use BLADE_LOD_ROWS (a blade's)
    double lodSize = UNDEFINED_NUMBER;     // a compound leaf's longest leaflet
    double needleWidth = UNDEFINED_NUMBER; // a needle shoot's
    bool isWood = false;                   // spines, knots: drawn as wood
    int needlesPerInstance = 0;            // a needle shoot's needles
    double lengthMax = 0;                  // its longest instance (metres a template unit)
    // HostOptions.outlineToleranceM: lods' first levels, one a tolerance, each full; how far
    // each lies from the blade's shape (m; Template.lodDeviationM). Empty: lods[0] alone full.
    std::vector<double> lodDeviation;
    bool heldOffGround = false; // its instances kept off the ground (heldOffGround): leaves, needles, catkins
    double reach = -1;          // lods[0]'s farthest vertex from its origin, once asked (heldOffGround)
    std::vector<float> instances, timeline, life;
    std::vector<int32_t> car, windCar;
    int instanceCount = 0;
    std::vector<float> cropOffsets;
    bool hasCropOffsets = false;
    std::vector<double> attach; // each instance's tube point in tubes.points (-1 none)
    // the instances gone by the age (playback), apart: as GoneRows, with the other
    // streams (attach as int32), and those on the ground at the age (litter: LITTER_STRIDE)
    struct Gone {
      GoneRows rows;
      std::vector<float> cropOffsets, litter;
      std::vector<int32_t> attach, windCar; // (windCar until attached)
      bool hasCropOffsets = false;
      int instanceCount = 0;
    };
    // a gone leaf on the ground: its base, length axis, order, light, and when it fell
    static constexpr size_t LITTER_STRIDE = 9;
    std::optional<Gone> gone;
    int madeCount() const { return instanceCount + (gone ? gone->instanceCount : 0); }
  };
  using Span = std::array<double, 2>;
  static constexpr double LEAF_FLOOR = 0.004;      // leaves rest this far above the substrate plane
  static constexpr double LEAF_AUTUMN_SPAN = 0.36; // leaves take this long to turn fully
  std::vector<LeafSet> leafSets;
  std::vector<std::unique_ptr<OrganSet>> bladeOrgans;
  std::vector<std::unique_ptr<LightKeys>> lightKeysOwn;
  double organTris = 0, leafCount = 0;
  std::array<std::optional<FoliageLight>, 9> playbackFields;
  bool playbackOn = true, axisOrgans = true;
  // the instances' origin tag and the organs placed under it (an organ's key)
  InstTag instanceTag;
  int nextPlaceIndex = 0;
  void tagInstances(char kind, std::initializer_list<double> values, bool spur = false) {
    instanceTag = InstTag{kind, static_cast<uint8_t>(values.size()), spur, {}};
    std::copy(values.begin(), values.end(), instanceTag.values.begin());
    nextPlaceIndex = 0;
  }
  // the leaf being built: its order's settings and what they derive
  const Params* leafSettings = nullptr;
  Color springColor, summerColor, autumnColor, variegationColor, baseLeafColor, abaxialColor;
  double peakPow = 1, vFoldAngle = 0, vernationCoil = 0;
  double leafAgeNow = 1, leafFurl = 0, leafWilt = 0;
  Timeline instanceTimeline = ALWAYS;
  std::optional<Span> instanceSpan;
  bool shownNow = true;
  int bladeLod = 0;
  int meshBladeLod = 0;               // the level meshed blades are built at (bladeLod outside templates)
  double outlineTolerance = 0;        // a blade's greatest distance from its outline at the full level (its units; 0: none)
  double* outlineDeviation = nullptr; // while a full level is measured: its blades' greatest distance from their shape (its units)
  DrawSource leafSource;              // where leaf draws come from: leafRandom live, a replay, or a fixed value
  double bladeLengthMaxValue = 0;
  double bladeFeatureDropped = 0; // PlantOutput.bladeFeatureDroppedM (m)
  std::map<const Params*, std::map<std::optional<double>, std::vector<int>>> leafTemplateCache;
  // bladeX's closures
  struct HeightFunction {
    const Grower* grower;
    double operator()(const Vec3& point) const { return grower->heightOf(point); }
  };
  struct LightFunction {
    const Grower* grower;
    double operator()(const Vec3& point) const { return grower->lightAt(point); }
  };
  struct LiftFunction {
    const Grower* grower;
    Vec3 operator()(const Vec3& point, double floor) const { return grower->liftTo(point, floor); }
  };
  struct AlongSubstrateFunction {
    const Grower* grower;
    Vec3 operator()(const Vec3& direction, double lift) const { return grower->alongSubstrate(direction, lift); }
  };
  struct LeafCounter {
    Grower* grower;
    void operator()() const { grower->leafCount++; }
  };
  HeightFunction heightFunction{this};
  LightFunction lightFunction{this};
  LiftFunction liftFunction{this};
  AlongSubstrateFunction alongFunction{this};
  LeafCounter countFunction{this};
  // bladeX() fills it but for onBlade, onPinna, coilRows and bladeLengthMax, which callers set
  // (featureDroppedMax: only while building into the plant's own leaves)
  LeafContext bladeContext;
  LeafContext& bladeX();
  void useLeafSettings(const Params* settings, bool force = false);
  std::optional<Timeline> leafLife(double draw) const;
  double instanceLight(const Vec3& p);
  // playback's intervals
  static Span below(double intercept, double slope) {
    if (js::Abs(slope) < 1e-12) return intercept < 0 ? Span{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY} : Span{js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    return slope > 0 ? Span{-js::POSITIVE_INFINITY, -intercept / slope} : Span{-intercept / slope, js::POSITIVE_INFINITY};
  }
  static Span intersectIntervals(const Span& a, const Span& b) { return {js::Max(a[0], b[0]), js::Min(a[1], b[1])}; }
  static constexpr Span NONE = {js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  static Span joinIntervals(const Span& a, const Span& b) {
    if (!(a[0] < a[1])) return b;
    if (!(b[0] < b[1])) return a;
    if (a[0] <= b[1] && b[0] <= a[1]) return {js::Min(a[0], b[0]), js::Max(a[1], b[1])};
    return a[0] < b[0] ? a : b;
  }
  Span dateLineOf(const Node& node) const;
  Span formedInterval(const Node& node) const {
    const Span dateLine = dateLineOf(node);
    return below(dateLine[0], dateLine[1] - 1);
  }
  Span axisInterval(const Branch& br) const;
  static Span bareCut(const Branch& br, Span interval);
  Span leafingInterval(const Branch& br, const Node& node, bool spur) const;
  Span juvenileInterval(const Branch& br, int i, const Node& node, double juvenileShare) const;
  double dateAt(const Node& node, double atAge) const {
    const Span dateLine = dateLineOf(node);
    return dateLine[0] + dateLine[1] * atAge;
  }
  Span tipInterval(const Branch& br, const Node& previousNode, const Node& nextNode, double fraction) const;
  Span beforeKids(const Branch& br, int i, Span interval) const;
  std::optional<Span> playbackLife(const Span& interval, bool now) const;
  double playbackRadius(const Branch& branch, const Node& node, const Span& life) const { return woodRadius(branch, node, (life[0] + js::Min(life[1], ageYears)) / 2); }
  // the organ meshes
  void emitHeadLeaf(const Vec3& base, const Vec3& axis, const Vec3& radial, double headFraction, double headRadius, double elongation, double fullWrapAngle, double peel,
                    const Color& color, const Vec3& wind, double occlusion) const;
  void emitFoliarOrgan(const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind, double order,
                       std::optional<double> archOverride = std::nullopt, double colorTint = 1.0);
  void emitFoliarOrganBody(const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind,
                           double order, std::optional<double> archOverride, double colorTint);
  std::vector<int> leafTemplates(const Params* settings, std::optional<double> coil = std::nullopt);
  // HostOptions.outlineToleranceM: each blade template's full level made again, its rows fitted
  // to the outline at its longest instance (after the plant has grown: nothing else changes)
  void fitLeafOutlines();
  MeshBuffer leafTemplateLevel(int lod); // the leaf being set up as a template's level, in its frame
  // a leaf set's instance row (LEAF_INST_STRIDE values) as it is made: one gone by the age,
  // playback's history, kept compact at once (LeafSet::Gone; not in the cluster reference
  // tree, whose cut finds rows by their place)
  void keepLeafRow(LeafSet& set, std::initializer_list<double> values, const Timeline& timeline, const Span& life);
  void holdRowOffGround(LeafSet& set, std::array<float, LEAF_INST_STRIDE>& row) const;
  // set's gone rows, made on first use over a box holding every node
  LeafSet::Gone& goneOf(LeafSet& set);
  std::optional<std::array<std::array<float, 3>, 2>> goneBox; // (its least corner, its span)
  // the live leaf instances turned about their bases, each younger one as little as clears the
  // older ones it cut through
  void keepLeavesApart();
  void addLeafInstance(LeafSet& set, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double length,
                       const Vec3& wind, double order);
  static std::vector<NodeFrame> frames(const std::vector<Node*>& nodes);
  void basalRosette();
  void apicalRosette();
  void emitCatkins(const Branch& onBranch, const std::vector<Node*>& onNodes, bool onShed);
  int catkinTemplate = -1;
  void axisFoliage();

  // PASS 5: flowers and fruit
  // an instance set of a flower or fruit part's template (name: which part, var: its variant)
  struct ReproductionSet {
    int name = 0, variant = 0;
    int kind = 0;              // 0 flower, 1 fruit
    bool leafMaterial = false; // a culm leaf: drawn in the leaves material
    MeshBuffer templateMesh;
    // HostOptions.outlineToleranceM: its full levels, one a tolerance, drawn within it (an
    // empty one: not coarser than the one before), in place of templateMesh; and how far each
    // lies from the fruit's shape (m; Template.lodDeviationM). Empty: templateMesh alone.
    std::vector<MeshBuffer> fullLevels;
    std::vector<double> lodDeviation;
    // the levels after templateMesh, coarser each (a fruit's hull and octahedron: CoarseFruit;
    // a flower's corolla cone); an empty one: none there. lodSize: the length a viewer
    // picks a level by
    std::vector<MeshBuffer> coarseLevels;
    double lodSize = 0;
    std::vector<float> instances, timeline, life, anchor;
    std::vector<double> attach;
    std::vector<int32_t> car, windCar;
    int instanceCount = 0;
    bool hasCollider = false;
    bool onGround = false; // its instances rest on the ground still on their stalks (not to fall)
    bool swells = false;   // its instances swell from the year each appears to maturity (tubers)
    double ripeNod = 0;    // radians its instances tilt by at full ripeness (InstanceSet.ripeNod)
    double sizeAtSet = 0;  // its instances' size as they set (InstanceSet.sizeAtSet)
    bool dehisces = false; // its instances split open when ripe (the open fruit another set's): none falls closed
    double colliderRadius = 0, colliderHeight = 0, massKg = 0;
    double length = UNDEFINED_NUMBER, tipZ = UNDEFINED_NUMBER;
    double reach = 0; // the farthest a vertex of its template lies from the template's origin (template units)
    std::vector<float> cropOffsets;
    // each instance's further turn under the full crop (3 an instance: axis times radians)
    std::vector<float> cropTurns;
    bool hasCropOffsets = false;
  };
  std::vector<ReproductionSet> reproductionSets;
  struct Load {
    Vec3 position;
    double mass;
    int32_t car;
    Timeline timeline;
  };
  std::vector<Load> loads;
  // a flower site (its stem: a sized head's neck)
  struct Stem {
    Vec3 position, direction;
    double radius;
  };
  struct Site {
    Vec3 position{}, direction{}, wind{};
    double order = 0, occlusion = 1;
    Node* node = nullptr;
    const std::vector<Node*>* axisNodes = nullptr;
    Branch* branch = nullptr;
    bool hasCulm = false, drop = false, hasUniqueId = false;
    std::optional<Stem> stem;
    double key = UNDEFINED_NUMBER, appear = UNDEFINED_NUMBER, phenologyOffset = UNDEFINED_NUMBER, shownHeight = UNDEFINED_NUMBER;
    uint32_t uniqueId = 0;
    int anchorTube = -1, matureNodeIndex = -1, tagIndex = -1;
    const Site* lastYear = nullptr; // a site moved onto a cluster's template: its place last year
    // a scape that carries its inflorescence's axis on as one stalk (made with the axis): its
    // curve's base, control point and top, its culm's index and its sway's phase
    struct Scape {
      Vec3 base, control, top;
      int culm = 0;
      double phase = 0;
    };
    std::optional<Scape> scape;
  };
  // the reference tree's candidate sites on its clusters
  struct SiteCandidate {
    Branch* root{};
    Site site, lastYear;
  };
  bool hasSiteCandidates = false;
  std::vector<SiteCandidate> siteCandidates;

  static double inverseGrowth(double fraction) { return -js::Log(1 - js::Pow(fraction, 1 / GROWTH_CURVE_POWER) * (1 - js::Exp(-GROWTH_CURVE_RATE))) / GROWTH_CURVE_RATE; }
  double cladodeScale(double axisFraction) const;
  // where a pad borne at this node is seated: out toward the rim of the oval pad it grows from
  Vec3 padRimSeat(const Node& node, const Vec3& radial, double tipRadiusFraction) const;
  std::array<double, 2> padAxes(double r);
  double heightOf(const Vec3& point) const { return vector3::Dot(point, upAxis); }
  // an organ's place: its base and its template's axes (scaled)
  struct Placement {
    Vec3 position;
    std::array<Vec3, 3> axes;
  };
  static constexpr int GROUND_HOLD_STEPS = 16; // an organ reaching under the ground is turned toward plumb in this many steps
  // placement turned up about its base (its `along`, the template's direction from its base,
  // toward plumb), in steps, till none of drawn (template points) lies under LEAF_FLOOR; one
  // whose base is too near the ground to clear so, turned to where it comes nearest and lifted
  // the rest. One that clears is returned as it is.
  [[nodiscard]] Placement heldOffGround(const Placement& placement, const Vec3& along, const std::vector<Vec3>& drawn) const;
  Vec3 liftTo(const Vec3& point, double floor) const { return vector3::AddScaled(point, upAxis, floor - heightOf(point)); }
  double soilHeightOf(const Vec3& point) const { return vector3::Dot(point, soilAxis); }
  Vec3 liftToSoil(const Vec3& point, double floor) const { return vector3::AddScaled(point, soilAxis, floor - soilHeightOf(point)); }
  // where a stem's roots leave it: its base, or in soil the soil under it where the base is set above the soil (a prostrate stem's)
  Vec3 rootCollar(const Vec3& stemBase) const { return site.inSoil() && soilHeightOf(stemBase) > 0 ? liftToSoil(stemBase, 0) : stemBase; }
  Vec3 alongSubstrate(const Vec3& direction, double lift) const { return vector3::Norm(vector3::AddScaled(direction, upAxis, lift - vector3::Dot(direction, upAxis))); }
  int leafState(const Branch& br, const Node& node, double yearTime) const;
  double lightIn(const FoliageLight& foliageLight, const Vec3& p) const;
  Vec3 setOutToward(const Vec3& base, const Vec3& direction) const;
  double lightAt(const Vec3& point) const { return lightIn(foliage, point); }
  const Params& orderSettings(double order) const { return orderConfigs[static_cast<size_t>(Clamp(js::Floor(order), 0, static_cast<double>(orderConfigs.size()) - 1))]; }
  const Params& nodeSettings(double order, const Node& node) const {
    // a node in the lower submergedLeafShare01 of the water's depth bears the submerged form
    const auto index = static_cast<size_t>(Clamp(js::Floor(order), 0, static_cast<double>(juvenileConfigs.size()) - 1));
    if (waterY > 0.02 && orderConfigs[index].submergedLeafShare01 > 0 && node.position[1] < waterY * orderConfigs[index].submergedLeafShare01) return submergedConfigs[index];
    return node.isJuvenile ? juvenileConfigs[index] : orderSettings(order);
  }
  static int settingsOrder(const Branch& branch) { return branch.settingsOrder; }
  // a lateral's base radius at most this share of its parent's there (an axis carried on: all of it)
  double junctionCapOf(const Branch& branch) const { return branch.carriesAxis ? 1.0 : orderSettings(settingsOrder(branch)).junctionCap; }
  // yearTime: NaN while growing
  std::vector<double> nodeLeafAreas(const Branch& br, double yearTime = js::NOT_A_NUMBER, double multiplier = 1, bool young = false) const;
  // A short shoot's base, direction and tip, from its own hash, so a flowering spur's cluster
  // (inflorescence.spurFlowerShare01) and the spur drawn agree.
  struct SpurShape {
    Vec3 base{}, direction{}, tip{};
    double length = 0;
  };
  static SpurShape spurShape(const Params& settings, const Node& node, double budAzimuth, uint32_t spurHash) {
    PRNG random(Hash32(spurHash, 0x73686170));
    const Vec3 radial = vector3::RotAxis(node.normal, node.direction, budAzimuth);
    const double shootAngle = DegreesToRadians(settings.shortShootAngleDeg) + random.nextSigned() * 0.15;
    SpurShape shape;
    shape.direction = vector3::Norm(vector3::Add(vector3::Scale(radial, js::Sin(shootAngle)), vector3::Scale(node.direction, js::Cos(shootAngle))));
    shape.length = settings.leafSize * settings.shortShootLengthFrac * random.range(0.7, 1.3);
    shape.base = vector3::AddScaled(node.position, radial, node.radius * 0.85);
    shape.tip = vector3::AddScaled(shape.base, shape.direction, shape.length);
    return shape;
  }

  size_t pendingAxes() const { return growingEarly ? 0 : branches.size() + (config.axesThinnedEvenly ? std::max(generationEnd, growNext) : growQueue.size()) - growNext; }
  // axesThinnedEvenly: a queued axis's draw, and the next order's axes thinned to what fits
  static double thinningDraw(const QueuedAxis& queued) { return Hash32(queued.args.seed, 0x746869) / 4294967296.0; }
  void thinQueued(size_t from, size_t keep);
  void queueEarly(Branch* parent, int nodeIndex, const AxisArgs& args);
  void queueAxis(Branch* parent, int nodeIndex, const AxisArgs& args);
  void growEarly();
  void growQueued();
  Branch* growBranch(const AxisArgs& a);

  // the pipe model
  void pipeRadii(FnRef<std::vector<double>(const Branch&)> leafAreasOf);
  double pipeTipRadius(const Branch& branch) const;
  double pachycaulRadius(const Branch& branch) const;
  double rootFlare(double axisFraction) const;
  double trunkSwelling(double axisFraction) const;
  bool isSwellingTrunk(const Branch& branch) const;
  double shownAtX(double yearTime, double shownDate) const {
    const double denominator = yearsToMaturity - yearTime + shownDate;
    return js::Max(0, denominator > 1e-9 ? shownDate * yearsToMaturity / denominator : yearTime);
  }
  void preparePlayback();
  // PASS 1A's
  void shownDates(Branch& br) const;
  void earlyBare();
  void setCrownTimes();
  bool canLeaf(Branch& br);
  // keepAreas: each axis keeps the leaf areas laid in (leafAreasAt); else they are let go
  void deposit(FoliageLight& field, double yearTime, double multiplier, bool keepAreas = true);
  double leafAreaMax(const Branch& br, double yearTime) const;
  FoliageLight foliageAt(double yearTime);
  // PASS 2's: a node's radius at age x
  struct WoodRule {
    const Branch* branch;
    double end, start, startLeafArea, endLeafArea, startRadius, matureRadius;
    bool byLeaves, caudex;
  };
  WoodRule woodRule(const Branch& br, const Node& node) const;
  double woodRuleRadius(const WoodRule& rule, double atAge) const;
  double woodRadius(const Branch& branch, const Node& node, double atAge) const { return woodRuleRadius(woodRule(branch, node), atAge); }
  FoliageLight fieldShown(double atAge);
  const FoliageLight& shownField(int k);
  bool skipCluster(const Branch& branch) const { return (clusterContext != nullptr) && (clusterContext->pool != nullptr) && branch.inCluster; }
  std::vector<Branch*> cutClusters();
  RecordMark recordMark(bool isWood) const;
  std::vector<size_t> leafSetCounts() const {
    std::vector<size_t> counts;
    counts.reserve(leafSets.size());
    for (const LeafSet& leafSet : leafSets) counts.push_back(leafSet.instances.size());
    return counts;
  }
  void record(Recorder& r, Branch* br) const;
  TubeSet collectTubes();
};

// A twig cluster baked into its frame (BakeCluster): origin at its base, X right, Y up, Z
// its heading, 1 its size. Its wood, its foliage at each level of detail, its flower and
// fruit sites (each with last year's place), and its description for the match.
struct ClusterTemplate {
  MeshBuffer wood;
  // the wood at the foliage's levels 1 on (an empty one: as the level before)
  std::vector<MeshBuffer> woodLevels;
  std::vector<MeshBuffer> levels;
  bool needles = false; // levels are needle shoots, else blade rows
  double bound = 0, lodSize = 0, size = 0, baseRadius = 0;
  std::array<double, 8> description{};
  Vec3 baseDirection{};
  struct LocalSite {
    Vec3 position{}, direction{}, wind{};
    double order = 0, occlusion = 1;
    std::optional<Grower::Stem> stem;
  };
  struct SitePair {
    LocalSite site, lastYear;
  };
  std::vector<SitePair> sites;
  // its leaves, for the litter they leave (growth.leafLitterYears): FALLEN_STRIDE floats each,
  // its place in the cluster's frame (x, y, z), its length (cluster units), when in the year it
  // falls (season units; -1: an evergreen's, not by season), its light and its leaf set (an
  // index in fallenSources, each a LeafSetKey: the plant's own sets are found by it)
  static constexpr size_t FALLEN_STRIDE = 7;
  std::vector<float> fallen;
  std::vector<uint64_t> fallenSources;
};
// a leaf set's template, as a key: equal for the same leaf in two growers of the same settings
uint64_t LeafSetKey(const Grower::LeafSet& leafSet);
std::array<double, 8> DescribeCluster(const ClusterDesc& c);
// a leaf template's vertex (position, normal) bent along its length (th: the curl)
std::array<double, 6> BendLeafVertex(double positionX, double positionY, double positionZ, double normalX, double normalY, double normalZ, double bendX, double bendY, double curl);
// The pool: count of the reference tree's clusters spread over their descriptions
// the clusterTemplates of roots most unlike each other, the most typical first (their indices)
std::vector<size_t> PickClusterTemplates(const std::vector<Branch*>& roots, int count);
std::vector<ClusterTemplate> BakeClusterPool(const Grower& referenceTree);
// A plant: a tree cut into twig clusters first grows its reference tree (CLUSTER_REF_SEED,
// its age rounded to clusterAgeStep, season 0) and bakes the pool from it, or takes a kept
// one; then the plant itself, its clusters drawn from the pool. g->grow() grows it.
// Not movable: the grower keeps the parameters and the pool by address. A pool stays
// while a Plant uses it: keep no other Plant alive while one is made.
struct Plant {
  Plant(const PlantParams& params, const GrowHooks* hooks);
  Plant(const Plant&) = delete;
  Plant& operator=(const Plant&) = delete;
  Plant(Plant&&) = delete;
  Plant& operator=(Plant&&) = delete;
  ~Plant() = default;
  PlantParams plantParams, referenceParams;
  ClusterContext referenceContext, clusterContext;
  const std::vector<ClusterTemplate>* pool = nullptr;
  std::unique_ptr<Grower> grower;
};

// The last few cluster pools (ClusterPool.cpp)
inline constexpr int CLUSTER_POOLS_KEPT = 3;
// a pool's key: the reference tree's parameters, hashed (FNV-1a 64 over every field)
uint64_t ClusterPoolKey(const PlantParams& referenceParams);
// the pool kept under key (made the newest), or nullptr
const std::vector<ClusterTemplate>* FindClusterPool(uint64_t key);
// keeps a pool (the oldest past CLUSTER_POOLS_KEPT let go); returns it where kept
const std::vector<ClusterTemplate>* KeepClusterPool(uint64_t key, std::vector<ClusterTemplate>&& pool);
void ClearClusterPools();
// a pool as bytes (for a host to keep) and back; false: not a pool of this build
void WriteClusterPool(const std::vector<ClusterTemplate>& pool, std::vector<uint8_t>& out);
[[nodiscard]] bool ReadClusterPool(std::span<const uint8_t> bytes, std::vector<ClusterTemplate>& out);

// One leaf instance (instances from o) of template t into out; frame (optional) maps the
// placed positions and normals into a cluster's frame (its origin at frameBase); its timeline is timelines from to;
// tone (optional) gives the leaf its own pigment, at pigmentShare of the spread;
// trueNormals: its normals not leant toward up by its row's bias
struct LeafTone;
void ExpandLeafInstance(MeshBuffer& out, const MeshBuffer& leafTemplate, const std::vector<float>& instances, size_t o, const ClusterDesc* frame, const Vec3& frameBase,
                        const std::vector<float>* timelines, size_t timelineOffset, const LeafTone* tone = nullptr, double pigmentShare = 1,
                        bool trueNormals = false);

// the leaves' colour keys over the year (PlantOutput.seasonKeys): spring to summer, summer to autumn
std::array<double, 4> LeafSeasonKeys(const Params& config);

} // namespace verdant
