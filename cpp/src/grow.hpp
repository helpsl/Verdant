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
  // dates (PASS 1A on)
  double t = kUndef, spurOff = kUndef;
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
  Grower(const PlantParams& pp, const GrowHooks* hooks);

  // the passes, in order
  void skeleton();  // PASS 1

  // ---- inputs ----
  const PlantParams& pp;
  Params cfg;
  const GrowHooks* hooks;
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
};

}  // namespace verdant
