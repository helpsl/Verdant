// PASS 1B (aerial roots), PASS 2 (wood at the age) and PASS 2B (wind sway).
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Params.hpp"
#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

// PASS 1B: aerial roots (prop roots at 1 g, floating velamen at 0 g)
void Grower::roots() {
  pass("aerial roots", 0.58);
  auto rootT = [&](double draw, double tNode) { return js::Max(tNode + 0.05 * yearsToMaturity, yearsToMaturity * (0.35 + 0.35 * draw)); };
  rootGrowT = js::Max(js::Min(1, yearsToMaturity), 0.1 * yearsToMaturity);
  if (!(config.aerialRootDensity > 0.02)) return;
  struct Origin {
    Vec3 position;
    std::optional<Vec3> direction;
    double radius;
    Vec3 wind;
    const Node* windNode; // a prop root's: the node whose wind it shares
    double occlusion;
    bool isEpiphyte;
    double seed, grow, thick, startTime;
    int rootPlanIndex;
  };
  std::vector<Origin> rootOrigins;
  if (!rootPlan.empty() || !branches.empty()) {
    for (size_t k = 0; k < rootPlan.size(); k++) {
      const RootPlan& plan = rootPlan[k];
      const double startTime = rootT(plan.randomDraw, !IsUndef(plan.node->historyFormedAt) ? plan.node->historyFormedAt : plan.node->formedAt);
      if (ageYears <= startTime || plan.branch->death <= ageYears || plan.nodeIndex >= static_cast<int>(plan.branch->nodes.size()) - 1) continue;
      const Node* node = plan.node;
      rootOrigins.push_back({node->position, std::nullopt, js::Max(0.012, node->matureRadius * 0.42), node->wind, node, Clamp(lightAt(node->position), 0.15, 1), false,
                             static_cast<double>(Hash32(plan.branch->seed, plan.nodeIndex, 0x72746b)), Clamp((ageYears - startTime) / rootGrowT, 0, 1),
                             Clamp((ageYears - startTime) / js::Max(1e-6, yearsToMaturity - startTime), 0, 1), startTime, static_cast<int>(k)});
    }
  } else {
    // Epiphytic basal aerial roots (orchids / bromeliads)
    const double rCnt = js::Round(10 * config.aerialRootDensity);
    for (int k = 0; k < rCnt; k++) {
      const double azimuth = (k / js::Max(1, rCnt)) * js::PI * 2 + random.nextSigned() * 0.3;
      const Vec3 radSub = vector3::Add(vector3::Scale(sideAxisX, js::Cos(azimuth)), vector3::Scale(sideAxisZ, js::Sin(azimuth)));
      const double startTime = rootT(Hash32(config.seed, k, 0x657069) / 4294967296.0, 0);
      if (ageYears <= startTime) continue;
      rootOrigins.push_back({vector3::Scale(radSub, config.crownRadius * 0.8 + 0.015), vector3::Norm(vector3::Add(vector3::Scale(radSub, 0.85), vector3::Scale(upAxis, -0.52))), 0.0045, {0.1, 0.3, azimuth}, nullptr, 0.85, true, static_cast<double>(Hash32(config.seed, k, 0x72746b)), Clamp((ageYears - startTime) / rootGrowT, 0, 1), Clamp((ageYears - startTime) / js::Max(1e-6, yearsToMaturity - startTime), 0, 1), startTime, -1});
    }
  }
  const size_t maxRoots = std::min<size_t>(28, rootOrigins.size());
  for (size_t rIdx = 0; rIdx < maxRoots; rIdx++) {
    Origin& orig = rootOrigins[rIdx];
    PRNG rng(orig.seed);
    std::vector<Node*> rNodes;
    Vec3 position = orig.position;
    Vec3 direction;
    if (orig.direction)
      direction = *orig.direction;
    else {
      const double x = rng.nextSigned() * 0.35, z = rng.nextSigned() * 0.35;
      direction = vector3::Norm(vector3::Add(vector3::Scale(gravityDirection, gravityScale > 0.05 ? 0.9 : 0.2), {x, -0.35, z}));
    }
    Vec3 normal = InitNormal(direction);
    const double sg01 = Clamp(gravityScale, 0, 1), hOrig = heightOf(orig.position);
    const double maxLen = orig.isEpiphyte ? config.leafSize * rng.range(0.55, 1.15) : Mix(Clamp(hOrig * 0.35, 0.4, 1.5), js::Max(1.0, hOrig * 1.25), sg01);
    const int segs = orig.isEpiphyte ? 16 : 12;
    const double segmentLength = maxLen / segs, segsNow = orig.grow * segs;
    orig.radius *= Mix(0.4, 1, orig.thick);
    bool anchored = false;
    {
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = orig.radius;
      node->axisFraction = 0;
      node->wind = orig.wind;
      node->windOf = orig.windNode;
      node->occlusion = orig.occlusion;
      node->arrivalTime = orig.startTime;
      rNodes.push_back(node);
    }
    for (int segment = 1; segment <= segs; segment++) {
      if (segment > segsNow + 1) break;
      const double fraction = static_cast<double>(segment) / segs;
      const Vec3 gravityForce = vector3::Scale(vector3::Perp(gravityDirection, direction), sensedGravity * (orig.isEpiphyte ? 0.9 : 3.2) * segmentLength);
      const Vec3 binormal = vector3::Cross(direction, normal);
      const double wan = orig.isEpiphyte ? 3.2 : 0.45;
      const double normalWander = rng.nextSigned() * wan * segmentLength;
      const double binormalWander = rng.nextSigned() * wan * segmentLength;
      const Vec3 wanderForce = vector3::Add(vector3::Scale(normal, normalWander), vector3::Scale(binormal, binormalWander));
      const Vec3 fAway = vector3::Scale(vector3::Perp(vector3::Scale(lightDirection, -1), direction), (1 - sg01) * 0.6 * segmentLength);
      const Vec3 totalForce = vector3::Add(vector3::Add(gravityForce, wanderForce), fAway);
      const double forceMagnitude = vector3::Len(totalForce);
      if (forceMagnitude > 1e-5) {
        const double ang = js::Min(0.45, forceMagnitude);
        const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(ang)), vector3::Scale(vector3::Scale(totalForce, 1 / forceMagnitude), js::Sin(ang))));
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
      const double part = js::Min(1, segsNow - (segment - 1));
      if (part < 1e-3) break;
      position = vector3::AddS(position, direction, segmentLength * part);
      if (!orig.isEpiphyte && heightOf(position) <= 0.0) {
        position = liftTo(position, 0.0);
        anchored = true;
      }
      if (orig.isEpiphyte && heightOf(position) < orig.radius) {
        position = liftTo(position, orig.radius);
        const Vec3 nextDirection = alongSubstrate(direction, 0);
        normal = Transport(direction, normal, nextDirection);
        direction = nextDirection;
      }
      const double windF = 1 - fraction * (anchored ? 1 : 0.2);
      Node* node = newNode();
      node->position = position;
      node->direction = direction;
      node->normal = normal;
      node->radius = orig.radius * (anchored ? 1.15 : Mix(1.0, 0.55, fraction));
      node->axisFraction = fraction;
      node->wind = {orig.wind[0] * windF, orig.wind[1], orig.wind[2]};
      node->windSrc = orig.isEpiphyte ? nullptr : orig.windNode;
      node->windShare = windF;
      node->occlusion = orig.occlusion;
      node->arrivalTime = part < 1 ? ageYears : orig.startTime + rootGrowT * segment / segs;
      rNodes.push_back(node);
      if (anchored) break;
    }
    for (Node* rootNode : rNodes) rootNode->rUn = orig.radius * (rootNode->axisFraction > 0 ? Mix(1.0, 0.55, rootNode->axisFraction) : 1);
    if (anchored)
      for (size_t idx = 0; idx < rNodes.size(); idx++)
        rNodes[idx]->radius = orig.radius * Mix(0.85, 1.45, static_cast<double>(idx) / js::Max(1, static_cast<double>(rNodes.size()) - 1));
    Branch* aerialRoot = newBranch();
    aerialRoot->order = 1;
    aerialRoot->settingsOrder = 1;
    aerialRoot->nodes = std::move(rNodes);
    aerialRoot->isAerial = true;
    aerialRoot->isEpiphyte = orig.isEpiphyte;
    aerialRoot->rootStart = orig.startTime;
    aerialRoot->rootPlanIndex = orig.rootPlanIndex;
    aerialRoot->thickA = Mix(0.4, 1, orig.thick);
    aerialRoot->tAnchor = anchored ? aerialRoot->nodes.back()->arrivalTime : js::POSITIVE_INFINITY;
    aerialRoots.push_back(aerialRoot);
  }
}

// PASS 2: wood at the age
Grower::WoodRule Grower::woodRule(const Branch& branch, const Node& node) const {
  const double end = js::Min(yearsToMaturity, !IsUndef(branch.death0) ? branch.death0 : branch.death);
  const double formedTime = !IsUndef(node.historyFormedAt) ? node.historyFormedAt : node.formedAt;
  const double startLeafArea = leafAreaMax(branch, formedTime), endLeafArea = leafAreaMax(branch, end);
  return {&branch, end, formedTime, startLeafArea, endLeafArea, js::Min({branch.matureTipRadius, node.matureRadius, meristem == MeristemLayout::ApicalRosette ? js::POSITIVE_INFINITY : freshShootR}), node.matureRadius,
          end - formedTime > 1e-9 && endLeafArea - startLeafArea > 1e-12, branch.order == 0 && config.caudexSwelling > 0.01};
}
double Grower::woodRAt(const WoodRule& rule, double atAge) const {
  const double fTime = atAge >= rule.end ? 1 : Clamp((atAge - rule.start) / js::Max(1e-9, rule.end - rule.start), 0, 1);
  const double fraction = rule.byLeaves ? Clamp((leafAreaMax(*rule.branch, atAge) - rule.startLeafArea) / (rule.endLeafArea - rule.startLeafArea), 0, 1) : fTime;
  const double startRadius = rule.startRadius;
  double radius = js::Sqrt(startRadius * startRadius + (rule.matureRadius * rule.matureRadius - startRadius * startRadius) * fraction);
  if (rule.caudex) radius = Mix(radius, startRadius + (rule.matureRadius - startRadius) * fTime, Clamp(config.caudexSwelling, 0, 1));
  return radius * gravimorphRadius;
}

void Grower::woodAtAge() {
  pass("wood at the age", 0.6);
  for (Branch* branch : branches)
    for (Node* node : branch->nodes) {
      node->radius = woodR(*branch, *node, ageYears);
      node->occlusion = Clamp(lightAt(node->position), 0.15, 1.0);
    }
  for (Branch* branch : branches) {
    if (branch->order == 0 || !branch->parentBranch) continue;
    const double cap = branch->parentBranch->nodes[branch->parentIndex]->radius * orderSettings(settingsOrder(*branch)).junctionCap;
    for (Node* node : branch->nodes) node->radius = js::Min(node->radius, cap);
  }
}

// PASS 2B: wind sway from beam mechanics
void Grower::windSway() {
  pass("wind mechanics", 0.62);
  const double dynamicPressure = 0.5 * 1.2 * config.windRefSpeed * config.windRefSpeed;
  struct Mech {
    double force{};
    Vec3 center{};
    std::vector<double> moments;
  };
  std::map<const Branch*, Mech> mech;
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    const Branch& branch = *branches[branchIndex];
    const size_t nodeCount = branch.nodes.size();
    const std::vector<double> leafAreas = nodeLeafAreas(branch, ageYears, leafAgeScale);
    std::vector<double> nodeForces(nodeCount, 0.0);
    std::vector<Vec3> positions;
    positions.reserve(branch.nodes.size());
    for (const Node* node : branch.nodes) positions.push_back(node->position);
    for (size_t i = 1; i < nodeCount; i++) {
      const double segL = vector3::Len(vector3::Sub(positions[i], positions[i - 1]));
      nodeForces[i] = dynamicPressure * (1.0 * 2 * branch.nodes[i]->radius * segL);
      nodeForces[i] += dynamicPressure * 0.3 * leafAreas[i];
    }
    struct ChildLoad {
      size_t nodeIndex;
      double force;
      Vec3 position;
    };
    std::vector<ChildLoad> extra;
    for (const Child& child : branch.children) {
      auto found = mech.find(child.branch);
      if (found != mech.end()) extra.push_back({static_cast<size_t>(child.nodeIndex), found->second.force, found->second.center});
    }
    std::vector<double> moments(nodeCount, 0.0);
    double totalForce = 0, sumX = 0, sumY = 0, sumZ = 0;
    for (size_t i = 0; i < nodeCount; i++) {
      double moment = 0;
      for (size_t j = i + 1; j < nodeCount; j++) moment += nodeForces[j] * vector3::Len(vector3::Sub(positions[j], positions[i]));
      for (const ChildLoad& childLoad : extra)
        if (childLoad.nodeIndex >= i) moment += childLoad.force * vector3::Len(vector3::Sub(childLoad.position, positions[i]));
      moments[i] = moment;
      totalForce += nodeForces[i];
      sumX += nodeForces[i] * positions[i][0];
      sumY += nodeForces[i] * positions[i][1];
      sumZ += nodeForces[i] * positions[i][2];
    }
    for (const ChildLoad& childLoad : extra) {
      totalForce += childLoad.force;
      sumX += childLoad.force * childLoad.position[0];
      sumY += childLoad.force * childLoad.position[1];
      sumZ += childLoad.force * childLoad.position[2];
    }
    mech[&branch] = {totalForce, totalForce > 0 ? Vec3{sumX / totalForce, sumY / totalForce, sumZ / totalForce} : positions[nodeCount - 1], std::move(moments)};
  }
  std::map<const Branch*, std::vector<double>> slope;
  for (Branch* branch : branches) {
    const Params& settings = orderSettings(settingsOrder(*branch));
    const double elasticModulus = js::Max(1e6, settings.stemModulusGPa * 1e9 * gravimorphStiffness);
    const std::vector<double>& moments = mech[branch].moments;
    double disp = 0, angle = 0;
    if (branch->parentBranch) {
      disp = js::OrElse(branch->parentBranch->nodes[branch->parentIndex]->sway, 0);
      angle = slope[branch->parentBranch][branch->parentIndex];
    }
    std::vector<double> thA(branch->nodes.size(), 0.0);
    for (size_t i = 0; i < branch->nodes.size(); i++) {
      Node& node = *branch->nodes[i];
      if (node.supported) {
        disp = 0;
        angle = 0;
      }
      node.sway = disp;
      thA[i] = angle;
      node.wind[0] = Clamp(disp / 0.22, 0, 6);
      if (i + 1 < branch->nodes.size()) {
        const double segL = vector3::Len(vector3::Sub(branch->nodes[i + 1]->position, node.position)), radius = js::Max(1e-4, node.radius);
        const double cosine = js::Cos(angle);
        angle = js::Min(1.2, angle + moments[i] / (elasticModulus * js::PI * radius * radius * radius * radius / 4) * segL * cosine * cosine);
        disp += js::Sin(angle) * segL;
      }
    }
    slope[branch] = std::move(thA);
  }
  for (Branch* aerialRoot : aerialRoots)
    for (Node* rootNode : aerialRoot->nodes) {
      if (rootNode->windOf) rootNode->wind = rootNode->windOf->wind;
      if (rootNode->windSrc) rootNode->wind[0] = rootNode->windSrc->wind[0] * rootNode->windShare;
    }
}

} // namespace verdant
