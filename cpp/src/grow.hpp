// growPlant (src/verdant-core.js), split at its passes into member functions of Grower,
// whose members are growPlant's locals: a closure there is a method here, a `let` a
// member. Nodes and axes are shared objects in the JavaScript (an axis's nodes and
// nodesAll hold the same nodes; children point at axes), so they live in arenas and are
// referred to by pointer.
//
// Undefined numbers: a node or axis field the JavaScript leaves undefined until a pass sets
// it is NaN here (kUndef), which compares and computes as undefined does (false, NaN).
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "field.hpp"
#include "fnref.hpp"
#include "mesh.hpp"
#include "organset.hpp"
#include "params.hpp"
#include "support.hpp"

namespace verdant {

inline constexpr double kUndef = js::NaN;
inline bool isUndef(double v) { return std::isnan(v); }

struct Branch;
struct Node;

// A twig cluster's shape description (cutClusters): its axes, size, base, frame, tilt of
// its mass against gravity, age and light
struct ClusterDesc {
  std::vector<Branch*> sub;
  double S, r0;
  Vec3 p0, R, U, F;
  double tilt, age, light;
  Vec3 dir0, wind0;
  int order;
};
// What a reference tree records of each axis: ranges in the meshes (and instance sets)
struct RecMark {
  uint32_t v = 0;
  size_t i = 0;
  std::vector<size_t> s;
};
struct RecRange {
  RecMark from, to;
};
struct ClusterTemplate;
// clusterCtx: none; record (the reference tree); a pool (clusters replaced by its templates)
struct ClusterCtx {
  bool record = false;
  const std::vector<ClusterTemplate>* pool = nullptr;
};

// What a part rides on, for the crop's bend: a node, an axis (each part its nearest node),
// or a cluster's base (a node, and the point it stands at). Interned: MeshBuf's runs and
// instance sets keep ids (-1: none).
struct Car {
  const Node* nd = nullptr;
  const Branch* br = nullptr;
  bool hasAt = false;
  Vec3 at{};
};

// PlantOutput.tubes
struct TubeSet {
  std::vector<float> tubes, points;
  bool hasAoK = false;
  std::vector<float> aoK;
  double years = 0, age = 0;
  std::array<Vec3, 4> tintColors{};
};
inline constexpr int TUBE_KEYS = 6;
inline constexpr int TUBE_STRIDE = 8, TUBE_POINT_STRIDE = 6 + 2 * TUBE_KEYS + 5;
inline constexpr int TUBE_AO_K[4] = {1, 2, 4, 6};
inline constexpr int TUBE_CAP_NONE = 0, TUBE_CAP_FLAT = 1, TUBE_CAP_ROUND = 2;
inline constexpr double TUBE_KEY_TRY = 0.05;
inline constexpr int TUBE_KEY_SAMPLES = 16;
// TUBE_KEYS keys through samples (xs ascending, rs); out: the times, then the radii
void fitKeys(const std::vector<double>& xs, const std::vector<double>& rs, double* out);

struct Node {
  Vec3 pos, dir, normal;
  double radius = 0, u = 0;
  Vec3 wind{};
  double ao = 1;
  double stemA = kUndef;
  bool isNode = false;
  bool hasBuds = false;  // buds: the bud azimuths at a node (null elsewhere)
  std::vector<double> buds;
  bool supported = false;
  std::optional<Vec3> supN;
  double supR = js::Infinity;
  // dates (PASS 1A on): formed (t; t0 the history's, th playback's, ts shown), path
  // distance d, crown time, spurs shed; the mature radius
  double t = kUndef, spurOff = kUndef, d = kUndef, ts = kUndef, th = kUndef, t0 = kUndef, crownT = kUndef, rMat = kUndef;
  // an aerial root's: when it reached here, its radius before thickening, and the node it
  // hangs from, whose sway it follows by windF (windSrc; windOf: its first node shares
  // that node's wind)
  double tApp = kUndef, rUn = kUndef, windF = kUndef;
  const Node* windSrc = nullptr;
  const Node* windOf = nullptr;
  double sway = kUndef;  // PASS 2B
};

struct Child {
  Branch* branch;
  int nodeIdx;
};

struct Sucker {
  double e, f;
};

struct Branch {
  int order = 0, cfgOrder = 0;
  std::vector<Node*> nodes;
  std::vector<Child> children;
  Branch* parentBr = nullptr;
  int parentIdx = -1;
  double baseR = 0, seed = 0, L = 0, birth = 0, bareFrom = js::Infinity, death = js::Infinity;
  bool early = false;
  double ds = 0, internode = 0;
  int nMature = 0;
  bool hasLA = false;
  std::vector<double> LA;
  std::optional<Sucker> sucker;
  double renewFrom = kUndef;
  bool isAerial = false, inCluster = false;
  // PASS 1A: shown dates (tsMap), leaf areas at a time (LAt) and carried, the most it
  // carried (LAc), the pipe model's, playback's
  bool hasTsMap = false;
  double tsB = 0, tsT0 = 0, tsK = 0, tsLate = 0;
  double tsMap(double T) const { return T >= tsLate || !std::isfinite(T) ? T : js::min(T, tsB + js::max(0, T - tsT0) * tsK); }
  double renewFrom0 = kUndef, death0 = kUndef, deathX = kUndef;
  int8_t canLeaf = -1;
  bool lostShoots = false;
  bool hasLAt = false;
  std::vector<double> LAt;
  double carried = kUndef, LAnow = kUndef, pipeS0 = kUndef, rTipMat = kUndef;
  std::vector<double> LAc;
  std::map<int, std::vector<Branch*>> kidsAt;
  std::vector<int32_t> crownIdx;
  bool hasBfGrid = false;
  double bfA = 0;
  std::vector<double> bfV;
  bool hasNodesAll = false, hasNodesM = false;
  std::vector<Node*> nodesAll, nodesM;
  std::vector<int> childrenM;  // each child's nodeIdx
  // an aerial root's
  bool isEpiphyte = false;
  double tb = 0, thickA = 1, tAnchor = js::Infinity;
  int parPlan = -1;  // its origin in rootPlan (par), or -1
  // twig clusters
  Branch* clusterRoot = nullptr;
  std::optional<ClusterDesc> cluster;
  std::vector<RecRange> recW, recF;
  int tubeI = -1;
};

// An aerial root's origin (PASS 1A, grown in PASS 1B)
struct RootPlan {
  Branch* br;
  int i;
  Node* nd;
  double u;
};

// An axis's growBranch arguments (queued until its turn)
struct AxisArgs {
  int order;
  Vec3 startPos, startDir, refDir;
  double length, baseR;
  Branch* parentBr;
  int parentIdx;
  double baseWind, seed;
  std::optional<Vec3> startNormal;
  std::optional<int> cfgOrder;
};
struct QueuedAxis {
  Branch* parent;
  int nodeIdx;
  AxisArgs args;
};

struct GrowHooks {
  FnRef<void(const char*, double)> onPass;
};

class Grower {
 public:
  Grower(const PlantParams& pp, const GrowHooks* hooks, const ClusterCtx* clusterCtx = nullptr);

  // the passes, in order
  void skeleton();  // PASS 1
  void shed();      // PASS 1A
  void roots();     // PASS 1B
  void woodAtAge(); // PASS 2
  void windSway();  // PASS 2B
  void clustersAndTubes();  // the cluster cut, the tubes
  void woodMesh();          // PASS 3

  // ---- inputs ----
  const PlantParams& pp;
  Params cfg;
  const GrowHooks* hooks;
  const ClusterCtx* clusterCtx;
  bool clusterRecord;  // clusterCtx.record: the cluster reference tree
  void pass(const char* name, double fraction) {
    if (hooks && hooks->onPass) hooks->onPass(name, fraction);
  }

  // ---- arenas ----
  std::vector<std::unique_ptr<Node>> nodePool;
  std::vector<std::unique_ptr<Branch>> branchPool;
  Node* newNode() {
    nodePool.push_back(std::make_unique<Node>());
    return nodePool.back().get();
  }
  Branch* newBranch() {
    branchPool.push_back(std::make_unique<Branch>());
    return branchPool.back().get();
  }

  // ---- growPlant's locals ----
  PRNG rng, leafRNG, reproRNG;
  MeshBuf wood, leavesOwn, reproOwn;
  MeshBuf* leaves = &leavesOwn;  // redirected only while leaf templates are built
  MeshBuf* repro = &reproOwn;    // redirected only while flower and fruit templates are built

  Vec3 gravDir{0, -1, 0};
  double s_g, s_gSense;
  double gmLen, gmR, gmE, gmSag;
  std::optional<Support> SUP;
  std::optional<double> padR0;
  Vec3 lightDir, windDir;
  double skyF;
  std::vector<Vec3> skyDirs;
  double waterY, subTiltRad;
  Vec3 upAxis, sideAxisX, sideAxisZ{0, 0, 1};
  double photoZeroBoost, age, Y, A, leafMulA;
  static constexpr double kG = 2.5, pG = 1.5;
  double foliageYrs, juvYrs;
  MeristemLayout meristem;
  int maxOrders, effMaxOrd;
  double effProst;
  bool isGroundRosette;
  double fieldExtent;
  LightField3D lightField;
  int lightRes;
  FoliageLight foliage;
  double kExt;

  std::vector<Branch*> branches;
  std::map<double, Sucker> suckerOf;
  double twigSp = js::Infinity;
  int MAX_BRANCHES;
  std::vector<Params> orderCfgs;

  // PASS 1's queues
  std::vector<QueuedAxis> growQueue, earlyQueue;
  size_t growNext = 0;
  bool growingEarly = false;
  int earlyCount = 0;

  double effH, effR, R0, effLeafSz;

  // PASS 1A's
  std::vector<RootPlan> rootPlan;
  double freshShootR = js::Infinity;
  bool hasTubeAxes = false;
  std::vector<Branch*> tubeAxes;
  std::vector<Branch*> matureList;
  bool hasFoliageAt = false;
  static constexpr int PB_GRID = 24;
  // PASS 1B's
  std::vector<Branch*> aerialRoots;
  double rootGrowT = 0;
  // the fields at A k / 8 (fieldAtK), made as needed
  std::array<std::optional<FoliageLight>, 8> shownFields;
  // the cluster cut, the recorders, the tubes
  bool hasClusterRoots = false;
  std::vector<Branch*> clusterRoots;
  bool recOn = false;
  struct Recorder {
    bool wood;  // recW (wood) or recF (foliage)
    Branch* cur = nullptr;
    RecMark at;
  };
  Recorder recWoodR{true}, recFoliageR{false};
  std::vector<Node*> tubePointNode;
  TubeSet tubes;
  // cars
  std::vector<Car> cars;
  std::map<const void*, int32_t> carIds;
  int32_t carNow = -1;
  int32_t carOf(const Node* nd);
  int32_t carOf(const Branch* br);
  int32_t carAt(const Node* nd, const Vec3& at) {
    cars.push_back({nd, nullptr, true, at});
    return static_cast<int32_t>(cars.size() - 1);
  }
  void setCar(int32_t car);

  // ---- growPlant's closures ----
  double ginv(double u) const { return -js::log(1 - js::pow(u, 1 / pG) * (1 - js::exp(-kG))) / kG; }
  double cladodeK(double u) const;
  std::array<double, 2> padAxes(double r);
  double heightOf(const Vec3& p) const { return V3::dot(p, upAxis); }
  Vec3 liftTo(const Vec3& p, double floor) const { return V3::addS(p, upAxis, floor - heightOf(p)); }
  Vec3 alongSubstrate(const Vec3& d, double lift) const { return V3::norm(V3::addS(d, upAxis, lift - V3::dot(d, upAxis))); }
  int leafState(const Branch& br, const Node& nd, double T) const;
  double lightIn(const FoliageLight& fl, const Vec3& p) const;
  double lightAt(const Vec3& p) const { return lightIn(foliage, p); }
  const Params& OC(double k) const { return orderCfgs[static_cast<size_t>(clamp(js::floor(k), 0, static_cast<double>(orderCfgs.size()) - 1))]; }
  static int SO(const Branch& br) { return br.cfgOrder; }
  // T: NaN (null) while growing
  std::vector<double> nodeLeafAreas(const Branch& br, double T = js::NaN, double mul = 1, bool young = false) const;

  size_t pendingAxes() const { return growingEarly ? 0 : branches.size() + growQueue.size() - growNext; }
  void queueEarly(Branch* parent, int nodeIdx, const AxisArgs& args);
  void queueAxis(Branch* parent, int nodeIdx, const AxisArgs& args);
  void growEarly();
  void growQueued();
  Branch* growBranch(const AxisArgs& a);

  // the pipe model; LAof: an axis's leaf areas
  void pipeRadii(FnRef<std::vector<double>(const Branch&)> LAof);
  double shownAtX(double T, double s) const {
    const double den = Y - T + s;
    return js::max(0, den > 1e-9 ? s * Y / den : T);
  }
  void playbackPrep();
  // PASS 1A's closures
  void shownDates(Branch& br);
  void earlyBare();
  void setCrownT();
  bool canLeaf(Branch& br);
  void deposit(FoliageLight& fl, double T, double mul);
  double leafAreaMax(const Branch& br, double t) const;
  FoliageLight foliageAt(double T);
  // PASS 2's: a node's radius at age x (woodRule, woodRAt)
  struct WoodRule {
    const Branch* br;
    double end, t, c0, c1, r0, rMat;
    bool byLeaves, caudex;
  };
  WoodRule woodRule(const Branch& br, const Node& nd) const;
  double woodRAt(const WoodRule& w, double x) const;
  double woodR(const Branch& br, const Node& nd, double x) const { return woodRAt(woodRule(br, nd), x); }
  FoliageLight fieldShown(double x);
  const FoliageLight& fieldAtK(int k);
  bool skipCluster(const Branch& br) const { return clusterCtx && clusterCtx->pool && br.inCluster; }
  std::vector<Branch*> cutClusters();
  RecMark recMark(bool wood) const;
  std::vector<size_t> leafSetCounts() const { return {}; }  // (each leaf set's instances: PASS 4 fills the sets)
  void record(Recorder& r, Branch* br);
  TubeSet collectTubes();
};

}  // namespace verdant
