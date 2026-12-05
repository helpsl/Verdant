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
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Support.hpp"

namespace verdant {

inline constexpr double UNDEFINED_NUMBER = js::NOT_A_NUMBER;
inline bool IsUndef(double value) { return std::isnan(value); }

struct Branch;
struct Node;
// a rigid motion p -> rotation p + t
struct Rigid {
  Mat3 rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};
  Vec3 translation{};
};

// A twig cluster's shape description (cutClusters): its axes, size, base, frame, tilt of
// its mass against gravity, age and light
struct ClusterDesc {
  std::vector<Branch*> sub;
  double size, baseRadius;
  Vec3 base, right, upward, heading;
  double tilt, age, light;
  Vec3 dir0, wind0;
  int order;
};
// What a reference tree records of each axis: ranges in the meshes (and instance sets)
struct RecMark {
  uint32_t vertexCount = 0;
  size_t indexCount = 0;
  std::vector<size_t> leafSetSizes;
};
struct RecRange {
  RecMark from, until;
};
struct ClusterTemplate;
// record: this grower is the reference tree; pool: its clusters are replaced by the pool's templates
struct ClusterCtx {
  bool record = false;
  const std::vector<ClusterTemplate>* pool = nullptr;
};

// What a part rides on, for the crop's bend: a node, an axis (each part its nearest node),
// or a cluster's base (a node, and the point it stands at). Interned: MeshBuf's runs and
// instance sets keep ids (-1: none).
struct Car {
  const Node* node = nullptr;
  const Branch* branch = nullptr;
  bool hasAt = false;
  Vec3 basePoint{};
};

// PlantOutput.tubes
struct TubeSet {
  std::vector<float> tubes, points;
  bool hasOcclusionKeys = false;
  std::vector<float> occlusionKeys;
  double years = 0, age = 0;
  std::array<Vec3, 4> tintColors{};
  bool hasCropOffsets = false; // each point's further move under the full crop (3 a point)
  std::vector<float> cropOffsets;
};
inline constexpr int TUBE_KEYS = 6;
inline constexpr int TUBE_STRIDE = 8, TUBE_POINT_STRIDE = 6 + 2 * TUBE_KEYS + 5;
inline constexpr int TUBE_AO_K[4] = {1, 2, 4, 6};
inline constexpr int TUBE_CAP_NONE = 0, TUBE_CAP_FLAT = 1, TUBE_CAP_ROUND = 2;
inline constexpr double TUBE_KEY_TRY = 0.05;
inline constexpr int TUBE_KEY_SAMPLES = 16;
// TUBE_KEYS keys through the samples (times ascending); out: the times, then the radii
void FitKeys(const std::vector<double>& times, const std::vector<double>& radii, double* out);

struct Node {
  Vec3 pos{}, dir{}, normal{};
  double radius = 0, axisFraction = 0;
  Vec3 wind{};
  double occlusion = 1;
  double stemA = UNDEFINED_NUMBER;
  bool isNode = false;
  bool hasBuds = false; // only at a node: buds holds its bud azimuths
  std::vector<double> buds;
  bool supported = false;
  std::optional<Vec3> supN;
  double supR = js::POSITIVE_INFINITY;
  // set from PASS 1A on: formed at t (t0 in the history, th in playback, ts as shown), path
  // distance d, crown time, spurs shed (spurOff), the mature radius
  double formedAt = UNDEFINED_NUMBER, spurOff = UNDEFINED_NUMBER, pathDistance = UNDEFINED_NUMBER, shownFormedAt = UNDEFINED_NUMBER, playbackFormedAt = UNDEFINED_NUMBER, historyFormedAt = UNDEFINED_NUMBER, crownT = UNDEFINED_NUMBER, rMat = UNDEFINED_NUMBER;
  // an aerial root's: when it reached here, its radius before thickening, and the node it
  // hangs from (windSrc), whose sway it follows by windF; its first node shares windOf's wind
  double tApp = UNDEFINED_NUMBER, rUn = UNDEFINED_NUMBER, windF = UNDEFINED_NUMBER;
  const Node* windSrc = nullptr;
  const Node* windOf = nullptr;
  double sway = UNDEFINED_NUMBER; // PASS 2B
  // the crop's bend (PASS 6): this node's move as a rigid motion under the set past crops
  // left and under the full crop, and the summed turn
  bool hasCropMotion = false;
  Rigid fullCropMotion, setCropMotion;
  Vec3 cropTurn{};
};

struct Child {
  Branch* branch;
  int nodeIdx;
};

struct Sucker {
  double emergence, sizeFraction;
};

struct Branch {
  int order = 0, cfgOrder = 0;
  std::vector<Node*> nodes;
  std::vector<Child> children;
  Branch* parentBr = nullptr;
  int parentIdx = -1;
  double baseR = 0, seed = 0, length = 0, birth = 0, bareFrom = js::POSITIVE_INFINITY, death = js::POSITIVE_INFINITY;
  bool early = false;
  double stepLength = 0, internode = 0;
  int nMature = 0;
  bool hasLeafAreas = false;
  std::vector<double> leafAreas;
  std::optional<Sucker> sucker;
  double renewFrom = UNDEFINED_NUMBER;
  bool isAerial = false, inCluster = false;
  // from PASS 1A on: shown dates (tsMap), leaf areas at a time and carried, the pipe
  // model's, playback's
  bool hasTsMap = false;
  double tsB = 0, tsT0 = 0, tsK = 0, tsLate = 0;
  double tsMap(double yearTime) const { return yearTime >= tsLate || !std::isfinite(yearTime) ? yearTime : js::Min(yearTime, tsB + js::Max(0, yearTime - tsT0) * tsK); }
  double renewFrom0 = UNDEFINED_NUMBER, death0 = UNDEFINED_NUMBER, deathX = UNDEFINED_NUMBER;
  int8_t canLeaf = -1;
  bool lostShoots = false;
  bool hasLeafAreasAt = false;
  std::vector<double> leafAreasAt;
  double carried = UNDEFINED_NUMBER, carriedAtStep = UNDEFINED_NUMBER, pipeS0 = UNDEFINED_NUMBER, rTipMat = UNDEFINED_NUMBER;
  std::vector<double> carriedMax;
  std::map<int, std::vector<Branch*>> kidsAt;
  std::vector<int32_t> crownIdx;
  bool hasBfGrid = false;
  double bfA = 0;
  std::vector<double> bfV;
  bool hasNodesAll = false, hasNodesM = false;
  std::vector<Node*> nodesAll, nodesM;
  std::vector<int> childrenM; // each child's nodeIdx
  // an aerial root's
  bool isEpiphyte = false;
  double rootStart = 0, thickA = 1, tAnchor = js::POSITIVE_INFINITY;
  int parPlan = -1; // its origin's index in rootPlan, or -1
  // twig clusters
  Branch* clusterRoot = nullptr;
  std::optional<ClusterDesc> cluster;
  std::vector<RecRange> recW, recF;
  int tubeI = -1;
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
  Vec3 startPos{}, startDir{}, refDir{};
  double length{}, baseR{};
  Branch* parentBr{};
  int parentIdx{};
  double baseWind{}, seed{};
  std::optional<Vec3> startNormal;
  std::optional<int> cfgOrder;
};
struct QueuedAxis {
  Branch* parent{};
  int nodeIdx{};
  AxisArgs args;
};

struct GrowHooks {
  FnRef<void(const char*, double)> onPass;
  // a pool just baked: a host can keep it and hand it to another module (adoptPool)
  FnRef<void(uint64_t, const std::vector<ClusterTemplate>&)> onClusterPool;
};

class Grower {
public:
  Grower(const PlantParams& inputParams, const GrowHooks* hooks, const ClusterCtx* clusterCtx = nullptr);

  // the passes, in order
  void skeleton();         // PASS 1
  void shed();             // PASS 1A
  void roots();            // PASS 1B
  void woodAtAge();        // PASS 2
  void windSway();         // PASS 2B
  void clustersAndTubes(); // the cluster cut, the tubes
  void woodMesh();         // PASS 3
  void foliarOrgans();     // PASS 4
  void flowersAndFruit();  // PASS 5
  void cropBend();         // PASS 6: the crop's weight
  void finish();           // the taproot, the collider, the instances gone by the age, the crop's year
  void grow();             // every pass, in order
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
    Vec3 dir(const Vec3& localDirection) const;
  };
  std::map<const Branch*, ClusterInst> clusterInst;
  struct ClusterSet {
    int tmpl = 0; // index into the pool
    std::vector<double> inst, life, cropOffsets;
    std::vector<int32_t> car;
    bool hasCropOffsets = false;
    int instanceCount = 0;
    std::vector<Branch*> roots;
  };
  bool hasPlaced = false;
  std::vector<ClusterSet> clusterSets;
  struct ClusterDiag {
    double count = 0, sitesMoved = 0, sitesDropped = 0;
    std::vector<double> scale, radius, tilt, lean, siteMove;
  } clusterDiag;
  void taproot();
  // the output's parts (PlantOutput)
  struct Collider {
    bool capsule = false;
    double radius = 0, height = 0;
  } collider;
  std::vector<int> outLeafSets, goneLeafSets, outReproSets; // (indices into leafSets, reproSets)
  double instTris = 0;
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
  Params cfg;
  const GrowHooks* hooks;
  const ClusterCtx* clusterCtx;
  bool clusterRecord; // growing the cluster reference tree
  void pass(const char* name, double fraction) const {
    if (hooks && hooks->onPass) hooks->onPass(name, fraction);
  }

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

  PRNG rng, leafRNG, reproRNG;
  MeshBuf wood, leavesOwn, reproOwn;
  MeshBuf* leaves = &leavesOwn; // redirected only while leaf templates are built
  MeshBuf* repro = &reproOwn;   // redirected only while flower and fruit templates are built

  Vec3 gravDir{0, -1, 0};
  double gravityScale, sensedGravity;
  double gmLen, gmR, gmE, gmSag;
  std::optional<Support> support;
  std::optional<double> padR0;
  Vec3 lightDir{}, windDir{};
  double skyF;
  std::vector<Vec3> skyDirs;
  double waterY, subTiltRad;
  Vec3 upAxis{}, sideAxisX{}, sideAxisZ{0, 0, 1};
  double photoZeroBoost, age, yearsToMaturity, ageYears, leafMulA;
  static constexpr double GROWTH_CURVE_RATE = 2.5, GROWTH_CURVE_POWER = 1.5;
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
  double twigSp = js::POSITIVE_INFINITY;
  int maxBranches;
  std::vector<Params> orderCfgs;

  // PASS 1's queues
  std::vector<QueuedAxis> growQueue, earlyQueue;
  size_t growNext = 0;
  bool growingEarly = false;
  int earlyCount = 0;

  double effH, effR, trunkRadius, effLeafSz;

  // PASS 1A's
  std::vector<RootPlan> rootPlan;
  double freshShootR = js::POSITIVE_INFINITY;
  bool hasTubeAxes = false;
  std::vector<Branch*> tubeAxes;
  std::vector<Branch*> matureList;
  bool hasFoliageAt = false;
  static constexpr int PB_GRID = 24;
  // PASS 1B's
  std::vector<Branch*> aerialRoots;
  double rootGrowT = 0;
  // the fields at age k / 8 (fieldAtK), made as needed
  std::array<std::optional<FoliageLight>, 8> shownFields;
  // the cluster cut, the recorders, the tubes
  bool hasClusterRoots = false;
  std::vector<Branch*> clusterRoots;
  bool recOn = false;
  struct Recorder {
    bool wood; // records into recW, else recF
    Branch* cur = nullptr;
    RecMark startMark;
  };
  Recorder recWoodR{true}, recFoliageR{false};
  std::vector<Node*> tubePointNode;
  TubeSet tubes;
  std::vector<Car> cars;
  std::map<const void*, int32_t> carIds;
  int32_t carNow = -1;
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
    std::vector<MeshBuf> lods;
    bool bladeLods = false;            // lods use BLADE_LOD_ROWS (a blade's)
    double lodSize = UNDEFINED_NUMBER; // a compound leaf's longest leaflet
    double needleW = UNDEFINED_NUMBER; // a needle shoot's
    int perInst = 0;                   // a needle shoot's needles
    std::vector<double> inst, timeline, life;
    std::vector<int32_t> car;
    int instanceCount = 0;
    std::vector<double> cropOffsets;
    bool hasCropOffsets = false;
    // the instances gone by the age (playback): the same streams, apart
    struct Gone {
      std::vector<double> inst, timeline, life, cropOffsets;
      bool hasCropOffsets = false;
      int instanceCount = 0;
    };
    std::optional<Gone> gone;
  };
  using Span = std::array<double, 2>;
  static constexpr double LEAF_FLOOR = 0.004; // leaves rest this far above the substrate plane
  std::vector<LeafSet> leafSets;
  std::vector<std::unique_ptr<OrganSet>> bladeOrgans;
  std::vector<std::unique_ptr<LightKeys>> lightKeysOwn;
  double organTris = 0, leafCount = 0;
  std::array<std::optional<FoliageLight>, 9> pbFields;
  bool playbackOn = true, axisOrgans = true;
  // the instances' origin tag and the organs placed under it (an organ's key)
  InstTag instTag;
  int placeSeq = 0;
  void tagInst(char kind, std::initializer_list<double> values, bool spur = false) {
    instTag = InstTag{kind, static_cast<uint8_t>(values.size()), spur, {}};
    std::copy(values.begin(), values.end(), instTag.values.begin());
    placeSeq = 0;
  }
  // the leaf being built: its order's settings and what they derive
  const Params* leafSettings = nullptr;
  Col springCol, summerCol, autumnCol, varCol, baseLeafCol, abaxCol;
  double peakPow = 1, vFoldRad = 0, vernCoil = 0;
  double leafAgeNow = 1, leafFurl = 0, leafWilt = 0;
  Timeline instLife = ALWAYS;
  std::optional<Span> instSpan;
  bool pbNow = true;
  int bladeLod = 0;
  DrawSource leafSrc; // where leaf draws come from: leafRNG live, a replay, or a fixed value
  double bladeLenMaxV = 0;
  std::map<const Params*, std::map<std::optional<double>, std::vector<int>>> leafTmplOf;
  // bladeX's closures
  struct FHeight {
    const Grower* grower;
    double operator()(const Vec3& point) const { return grower->heightOf(point); }
  };
  struct FLight {
    const Grower* grower;
    double operator()(const Vec3& point) const { return grower->lightAt(point); }
  };
  struct FLift {
    const Grower* grower;
    Vec3 operator()(const Vec3& point, double floor) const { return grower->liftTo(point, floor); }
  };
  struct FAlong {
    const Grower* grower;
    Vec3 operator()(const Vec3& direction, double lift) const { return grower->alongSubstrate(direction, lift); }
  };
  struct FCount {
    Grower* grower;
    void operator()() const { grower->leafCount++; }
  };
  FHeight fHeight{this};
  FLight fLight{this};
  FLift fLift{this};
  FAlong fAlong{this};
  FCount fCount{this};
  LeafCtx bladeContext; // bladeX() fills it but for onBlade, onPinna, coilRows and bladeLenMax, which callers set
  LeafCtx& bladeX();
  void useLeafCfg(const Params* settings, bool force = false);
  std::optional<Timeline> leafLife(double draw) const;
  double lightInst(const Vec3& p);
  // playback's intervals
  static Span below(double intercept, double slope) {
    if (js::Abs(slope) < 1e-12) return intercept < 0 ? Span{-js::POSITIVE_INFINITY, js::POSITIVE_INFINITY} : Span{js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    return slope > 0 ? Span{-js::POSITIVE_INFINITY, -intercept / slope} : Span{-intercept / slope, js::POSITIVE_INFINITY};
  }
  static Span cutI(const Span& a, const Span& b) { return {js::Max(a[0], b[0]), js::Min(a[1], b[1])}; }
  static constexpr Span NONE = {js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  static Span joinI(const Span& a, const Span& b) {
    if (!(a[0] < a[1])) return b;
    if (!(b[0] < b[1])) return a;
    if (a[0] <= b[1] && b[0] <= a[1]) return {js::Min(a[0], b[0]), js::Max(a[1], b[1])};
    return a[0] < b[0] ? a : b;
  }
  Span dateL(const Node& node) const;
  Span formedI(const Node& node) const {
    const Span dateLine = dateL(node);
    return below(dateLine[0], dateLine[1] - 1);
  }
  Span axisI(const Branch& br) const;
  static Span bareCut(const Branch& br, Span interval);
  Span leafI(const Branch& br, const Node& node, bool spur) const;
  Span juvI(const Branch& br, int i, const Node& node, double juvenileShare) const;
  double dateAt(const Node& node, double atAge) const {
    const Span dateLine = dateL(node);
    return dateLine[0] + dateLine[1] * atAge;
  }
  Span tipI(const Branch& br, const Node& prevNode, const Node& nextNode, double fraction) const;
  Span beforeKids(const Branch& br, int i, Span interval) const;
  std::optional<Span> pbLife(const Span& interval, bool now) const;
  double pbR(const Branch& branch, const Node& node, const Span& life) const { return woodR(branch, node, (life[0] + js::Min(life[1], ageYears)) / 2); }
  // the organ meshes
  void emitHeadLeaf(const Vec3& base, const Vec3& rad0, double headFraction, double headRadius, double elong, double wrapRad, double peel,
                    const Col& col, const Vec3& wind, double occlusion) const;
  void emitFoliarOrgan(const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double size, const Vec3& windW, double ord,
                       std::optional<double> archOverride = std::nullopt, double colTint = 1.0);
  void emitFoliarOrganBody(const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double size, const Vec3& windW,
                           double ord, std::optional<double> archOverride, double colTint);
  static void emitStalk(const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Col& col, const Vec3& w, double ord, double occlusion,
                        double archY, const std::optional<Vec3>& ctrl, int segs, MeshBuf& buf);
  std::vector<int> leafTemplates(const Params* settings, std::optional<double> coil = std::nullopt);
  void addLeafInstance(LeafSet& set, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double len,
                       const Vec3& windW, double ord);
  static std::vector<NodeFrame> frames(const std::vector<Node*>& nodes);
  void basalRosette();
  void apicalRosette();
  void axisFoliage();

  // PASS 5: flowers and fruit
  // an instance set of a flower or fruit part's template (name: which part, var: its variant)
  struct ReproSet {
    int name = 0, var = 0;
    int kind = 0; // 0 flower, 1 fruit
    MeshBuf tmpl;
    std::vector<double> inst, timeline, life, anchor;
    std::vector<int32_t> car;
    int instanceCount = 0;
    bool hasCollider = false;
    double colR = 0, colH = 0, massKg = 0;
    double len = UNDEFINED_NUMBER, tipZ = UNDEFINED_NUMBER;
    std::vector<double> cropOffsets;
    bool hasCropOffsets = false;
  };
  std::vector<ReproSet> reproSets;
  struct Load {
    Vec3 position;
    double mass;
    int32_t car;
    Timeline timeline;
  };
  std::vector<Load> loads;
  // a flower site (its stem: a sized head's neck)
  struct Stem {
    Vec3 pos, dir;
    double radius;
  };
  struct Site {
    Vec3 pos{}, dir{}, wind{};
    double order = 0, occlusion = 1;
    Node* node = nullptr;
    const std::vector<Node*>* axisN = nullptr;
    Branch* branch = nullptr;
    bool hasCulm = false, drop = false, hasUid = false;
    std::optional<Stem> stem;
    double key = UNDEFINED_NUMBER, appear = UNDEFINED_NUMBER, phenologyOffset = UNDEFINED_NUMBER, shownHeight = UNDEFINED_NUMBER;
    uint32_t uid = 0;
    int anchorTube = -1, matureNodeIndex = -1, tagK = -1;
    const Site* lastYear = nullptr; // a site moved onto a cluster's template: its place last year
  };
  // the reference tree's candidate sites on its clusters
  struct SiteCand {
    Branch* root{};
    Site site, lastYear;
  };
  bool hasSiteCands = false;
  std::vector<SiteCand> siteCands;

  static double ginv(double fraction) { return -js::Log(1 - js::Pow(fraction, 1 / GROWTH_CURVE_POWER) * (1 - js::Exp(-GROWTH_CURVE_RATE))) / GROWTH_CURVE_RATE; }
  double cladodeK(double axisFraction) const;
  std::array<double, 2> padAxes(double r);
  double heightOf(const Vec3& point) const { return vector3::Dot(point, upAxis); }
  Vec3 liftTo(const Vec3& point, double floor) const { return vector3::AddS(point, upAxis, floor - heightOf(point)); }
  Vec3 alongSubstrate(const Vec3& direction, double lift) const { return vector3::Norm(vector3::AddS(direction, upAxis, lift - vector3::Dot(direction, upAxis))); }
  int leafState(const Branch& br, const Node& node, double yearTime) const;
  double lightIn(const FoliageLight& foliageLight, const Vec3& p) const;
  double lightAt(const Vec3& point) const { return lightIn(foliage, point); }
  const Params& orderSettings(double order) const { return orderCfgs[static_cast<size_t>(Clamp(js::Floor(order), 0, static_cast<double>(orderCfgs.size()) - 1))]; }
  static int settingsOrder(const Branch& branch) { return branch.cfgOrder; }
  // yearTime: NaN while growing
  std::vector<double> nodeLeafAreas(const Branch& br, double yearTime = js::NOT_A_NUMBER, double mul = 1, bool young = false) const;

  size_t pendingAxes() const { return growingEarly ? 0 : branches.size() + growQueue.size() - growNext; }
  void queueEarly(Branch* parent, int nodeIdx, const AxisArgs& args);
  void queueAxis(Branch* parent, int nodeIdx, const AxisArgs& args);
  void growEarly();
  void growQueued();
  Branch* growBranch(const AxisArgs& a);

  // the pipe model
  void pipeRadii(FnRef<std::vector<double>(const Branch&)> leafAreasOf);
  double shownAtX(double yearTime, double shownDate) const {
    const double den = yearsToMaturity - yearTime + shownDate;
    return js::Max(0, den > 1e-9 ? shownDate * yearsToMaturity / den : yearTime);
  }
  void playbackPrep();
  // PASS 1A's
  void shownDates(Branch& br) const;
  void earlyBare();
  void setCrownT();
  bool canLeaf(Branch& br);
  void deposit(FoliageLight& field, double yearTime, double mul);
  double leafAreaMax(const Branch& br, double yearTime) const;
  FoliageLight foliageAt(double yearTime);
  // PASS 2's: a node's radius at age x
  struct WoodRule {
    const Branch* branch;
    double end, start, startLeafArea, endLeafArea, startRadius, rMat;
    bool byLeaves, caudex;
  };
  WoodRule woodRule(const Branch& br, const Node& node) const;
  double woodRAt(const WoodRule& rule, double atAge) const;
  double woodR(const Branch& branch, const Node& node, double atAge) const { return woodRAt(woodRule(branch, node), atAge); }
  FoliageLight fieldShown(double atAge);
  const FoliageLight& fieldAtK(int k);
  bool skipCluster(const Branch& branch) const { return (clusterCtx != nullptr) && (clusterCtx->pool != nullptr) && branch.inCluster; }
  std::vector<Branch*> cutClusters();
  RecMark recMark(bool wood) const;
  std::vector<size_t> leafSetCounts() const {
    std::vector<size_t> counts;
    counts.reserve(leafSets.size());
    for (const LeafSet& leafSet : leafSets) counts.push_back(leafSet.inst.size());
    return counts;
  }
  void record(Recorder& r, Branch* br) const;
  TubeSet collectTubes();
};

// A twig cluster baked into its frame (BakeCluster): origin at its base, X right, Y up, Z
// its heading, 1 its size. Its wood, its foliage at each level of detail, its flower and
// fruit sites (each with last year's place), and its description for the match.
struct ClusterTemplate {
  MeshBuf wood;
  std::vector<MeshBuf> levels;
  bool needles = false; // levels are needle shoots, else blade rows
  double bound = 0, lodSize = 0, size = 0, baseRadius = 0;
  std::array<double, 8> desc{};
  Vec3 dir0{};
  struct SiteL {
    Vec3 pos{}, dir{}, wind{};
    double order = 0, occlusion = 1;
    std::optional<Grower::Stem> stem;
  };
  struct SitePair {
    SiteL site, lastYear;
  };
  std::vector<SitePair> sites;
};
std::array<double, 8> DescribeCluster(const ClusterDesc& c);
// a leaf template's vertex (position, normal) bent along its length (th: the curl)
std::array<double, 6> BendLeafVertex(double positionX, double positionY, double positionZ, double normalX, double normalY, double normalZ, double bendX, double bendY, double curl);
// The pool: count of the reference tree's clusters spread over their descriptions
std::vector<ClusterTemplate> BakeClusterPool(const Grower& ref, int count);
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
  PlantParams plantParams, refPP;
  ClusterCtx refCtx, ctx;
  const std::vector<ClusterTemplate>* pool = nullptr;
  std::unique_ptr<Grower> grower;
};

// The last few cluster pools (ClusterPool.cpp)
inline constexpr int CLUSTER_POOLS_KEPT = 3;
// a pool's key: the reference tree's parameters, hashed (FNV-1a 64 over every field)
uint64_t ClusterPoolKey(const PlantParams& ref);
// the pool kept under key (made the newest), or nullptr
const std::vector<ClusterTemplate>* FindClusterPool(uint64_t key);
// keeps a pool (the oldest past CLUSTER_POOLS_KEPT let go); returns it where kept
const std::vector<ClusterTemplate>* KeepClusterPool(uint64_t key, std::vector<ClusterTemplate>&& pool);
void ClearClusterPools();
// a pool as bytes (for a host to keep) and back; false: not a pool of this build
void WriteClusterPool(const std::vector<ClusterTemplate>& pool, std::vector<uint8_t>& out);
[[nodiscard]] bool ReadClusterPool(std::span<const uint8_t> bytes, std::vector<ClusterTemplate>& out);

// One leaf instance (instances from o) of template t into out; frame (optional) maps the
// placed positions and normals into a cluster's frame; its timeline is timelines from to
void ExpandLeafInstance(MeshBuf& out, const MeshBuf& leafTemplate, const std::vector<double>& instances, size_t o, const ClusterDesc* frame,
                        const std::vector<double>* timelines, size_t timelineOffset);

} // namespace verdant
