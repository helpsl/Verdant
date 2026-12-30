// The pipe model, preparePlayback and PASS 1A: dating, the shade checkpoints and shedding,
// the mature wood, the cut back to the age.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"

namespace verdant {

double Grower::rootFlare(double axisFraction) const { return 1 + (config.flare - 1) * js::Pow(js::Max(0, 1 - axisFraction * TRUNK_FLARE_FADE), 2); }

// the root flare and caudex, × the trunk's pipe radius
double Grower::trunkSwelling(double axisFraction) const {
  double swelling = rootFlare(axisFraction);
  if (config.caudexSwelling > 0.01) {
    const double peakDistance = (axisFraction - config.caudexPeak) / 0.30;
    swelling *= 1 + config.caudexSwelling * js::Exp(-peakDistance * peakDistance);
  }
  return swelling;
}

bool Grower::isSwellingTrunk(const Branch& branch) const {
  return branch.order == 0 && !branch.isAerial && (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) &&
         config.crossSectionMode == CrossSection::Circular;
}

// a pachycaul stem's radius floor (0: none)
double Grower::pachycaulRadius(const Branch& branch) const { return trunkRadius * Clamp(orderSettings(settingsOrder(branch)).minRadiusFraction, 0, 0.6); }

// the radius the pipe model starts an axis's tip from
double Grower::pipeTipRadius(const Branch& branch) const {
  const double tipFraction = orderSettings(settingsOrder(branch)).tipRadiusFraction;
  if (!IsNull(tipFraction)) return trunkRadius * tipFraction;
  if (config.pipeModel == PipeModel::LeafArea) return 0.003;
  if (branch.order == 0 && meristem == MeristemLayout::ApicalRosette) return branch.baseRadius * 0.58;
  const double baseTipRadius = config.crossSectionMode == CrossSection::Ribbed ? trunkRadius * 0.62 : js::Max(0.008, trunkRadius * 0.085);
  return baseTipRadius * js::Pow(0.78, branch.order);
}

// the pipe model (da Vinci's rule), for the mature plant
void Grower::pipeRadii(FnRef<std::vector<double>(const Branch&)> leafAreasOf) {
  auto pipeEnd = [&](const Branch& branch) { return js::Min(branch.death, yearsToMaturity); };
  const bool useLeafPipes = config.pipeModel == PipeModel::LeafArea;
  const double pipeExponent = Clamp(config.pipeExp, 1.8, 3.0);
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    Branch& branch = *branches[branchIndex];
    const double tipRadius = pipeTipRadius(branch);
    const double radiusFloor = pachycaulRadius(branch);
    double pipeSum = js::Pow(tipRadius, pipeExponent);
    std::vector<double> leafAreas;
    if (useLeafPipes) leafAreas = leafAreasOf(branch);
    double leafAreaSum = 0;
    for (size_t i = branch.nodes.size(); i-- > 0;) {
      for (const Child& child : branch.children)
        if (child.nodeIndex == static_cast<int>(i)) pipeSum += useLeafPipes ? child.branch->basePipeSum : js::Pow(child.branch->nodes[0]->radius, pipeExponent);
      double radius = NAN;
      if (useLeafPipes) {
        leafAreaSum += leafAreas[i];
        const double leafRadius = js::Sqrt(config.woodAreaPerLeafArea * leafAreaSum / js::PI);
        const double pipeTotal = pipeSum + js::Pow(leafRadius, pipeExponent);
        if (i == 0) branch.basePipeSum = pipeTotal;
        const double woodAge = js::Max(0, pipeEnd(branch) - js::OrElse(branch.nodes[i]->formedAt, 0));
        // (the disused share past linear in the wood's age: young upper wood holding fewer, so the bole tapers)
        const double ageExponent = Clamp(config.disusedPipesAgeExponent, 1, 4);
        const double disused = ageExponent == 1 ? woodAge : yearsToMaturity * js::Pow(woodAge / js::Max(1, yearsToMaturity), ageExponent);
        radius = js::Pow(pipeTotal, 1 / pipeExponent) * js::Sqrt(1 + config.disusedPipesPerYear * disused);
      } else {
        radius = js::Pow(pipeSum, 1 / pipeExponent);
      }
      // the floor is the stem's own: with leaf-area pipes the wood below still follows the leaves
      radius = js::Max(radius, radiusFloor);
      if (isSwellingTrunk(branch)) {
        radius *= trunkSwelling(branch.nodes[i]->axisFraction);
      }
      if (i == branch.nodes.size() - 1 && branch.children.empty() && config.crossSectionMode == CrossSection::Circular &&
          meristem != MeristemLayout::ApicalRosette) {
        radius *= orderSettings(settingsOrder(branch)).tipTaper;
      }
      branch.nodes[i]->radius = static_cast<float>(radius);
    }
  }
  if (config.radiusSmoothing > 0) {
    for (Branch* branch : branches) {
      const size_t nodeCount = branch->nodes.size();
      if (nodeCount < 4) continue;
      std::vector<double> arcLengths{0};
      for (size_t i = 1; i < nodeCount; i++) arcLengths.push_back(arcLengths[i - 1] + vector3::Len(vector3::Sub(branch->nodes[i]->position, branch->nodes[i - 1]->position)));
      std::vector<double> rawRadii;
      rawRadii.reserve(branch->nodes.size());
      for (const Node* node : branch->nodes) rawRadii.push_back(node->radius);
      for (size_t i = 1; i < nodeCount - 1; i++) {
        const double kernelWidth = js::Max(1e-4, config.radiusSmoothing * rawRadii[i]);
        double weightSum = 0, radiusSum = 0;
        for (size_t j = 0; j < nodeCount; j++) {
          const double distance = (arcLengths[j] - arcLengths[i]) / kernelWidth;
          if (distance * distance > 16) continue;
          const double weight = js::Exp(-0.5 * distance * distance);
          weightSum += weight;
          radiusSum += weight * rawRadii[j];
        }
        branch->nodes[i]->radius = static_cast<float>(radiusSum / weightSum);
      }
    }
  }
  // Junction cap, top-down once every radius is final
  for (Branch* branch : branches) {
    if (branch->order == 0 || !branch->parentBranch) continue;
    const double cap = branch->parentBranch->nodes[branch->parentIndex]->radius * orderSettings(settingsOrder(*branch)).junctionCap;
    for (Node* node : branch->nodes) node->radius = static_cast<float>(js::Min(node->radius, cap));
  }
}

void Grower::preparePlayback() {
  for (Branch* branch : branches) {
    for (Node* node : branch->nodes) node->playbackFormedAt = !IsUndef(node->historyFormedAt) ? node->historyFormedAt : node->formedAt;
    const size_t nodeCount = branch->nodes.size();
    std::vector<bool> has(nodeCount, false);
    std::vector<int32_t> crownIndex(nodeCount, -1);
    branch->kidsAt.clear();
    for (const Child& child : branch->children) {
      has[child.nodeIndex] = true;
      branch->kidsAt[child.nodeIndex].push_back(child.branch);
    }
    for (int i = static_cast<int>(nodeCount) - 1, nextChild = -1; i >= 0; i--) {
      if (has[i]) nextChild = i;
      crownIndex[i] = nextChild;
    }
    for (int i = 0, previousChild = -1; i < static_cast<int>(nodeCount); i++) {
      if (has[i]) previousChild = i;
      if (crownIndex[i] < 0) crownIndex[i] = previousChild;
    }
    branch->crownIndices = crownIndex;
    const double deathTime = !IsUndef(branch->death0) ? branch->death0 : branch->death;
    branch->deathX = std::isfinite(deathTime) ? shownAtX(deathTime, branch->hasShownTime ? branch->shownTime(deathTime) : deathTime) : js::POSITIVE_INFINITY;
    if (branch->parentBranch && !IsUndef(branch->parentBranch->deathX)) branch->deathX = js::Min(branch->deathX, branch->parentBranch->deathX);
  }
  std::vector<Branch*> early;
  for (Branch* branch : branches)
    if (branch->early) early.push_back(branch);
  if (early.empty()) return;
  std::vector<std::vector<double>> keptFormedDates;
  std::vector<std::array<double, 3>> keptBranchDates;
  for (const Branch* branch : branches) {
    std::vector<double> formedDates;
    formedDates.reserve(branch->nodes.size());
    for (const Node* node : branch->nodes) formedDates.push_back(node->formedAt);
    keptFormedDates.push_back(std::move(formedDates));
    keptBranchDates.push_back({branch->birth, branch->renewFrom, branch->bareFrom});
  }
  for (Branch* branch : early) {
    branch->hasBareGrid = true;
    branch->bareGridAge = ageYears;
    branch->bareGrid.assign(PB_GRID + 1, 0.0);
  }
  for (int step = 0; step <= PB_GRID; step++) {
    const double gridAge = ageYears * step / PB_GRID, keep = 1 - gridAge / yearsToMaturity;
    auto blend = [keep](double date, double shownDate) { return std::isfinite(date) ? date - (date - shownDate) * keep : date; };
    for (Branch* branch : branches) {
      for (Node* node : branch->nodes) node->formedAt = static_cast<float>(!IsUndef(node->shownFormedAt) ? blend(node->playbackFormedAt, node->shownFormedAt) : node->playbackFormedAt);
      branch->birth = branch->nodes[0]->formedAt;
      if (branch->early && branch->hasShownTime && !IsUndef(branch->renewFrom0)) branch->renewFrom = blend(branch->renewFrom0, branch->shownTime(branch->renewFrom0));
    }
    earlyBare();
    for (Branch* branch : early) branch->bareGrid[step] = branch->bareFrom;
  }
  for (size_t k = 0; k < branches.size(); k++) {
    Branch* branch = branches[k];
    for (size_t i = 0; i < branch->nodes.size(); i++) branch->nodes[i]->formedAt = static_cast<float>(keptFormedDates[k][i]);
    branch->birth = keptBranchDates[k][0];
    branch->renewFrom = keptBranchDates[k][1];
    branch->bareFrom = keptBranchDates[k][2];
  }
}

void Grower::shownDates(Branch& branch) const {
  std::vector<Node*>& nodes = branch.nodes;
  if (!branch.parentBranch) {
    for (Node* node : nodes) node->shownFormedAt = node->formedAt;
    return;
  }
  const std::vector<Node*>& parentNodes = branch.parentBranch->nodes;
  const double shownBirth = js::Min(nodes[0]->formedAt, parentNodes[std::min(static_cast<size_t>(branch.parentIndex), parentNodes.size() - 1)]->shownFormedAt), ownBirth = nodes[0]->formedAt,
               k = yearsToMaturity - ownBirth > 1e-9 ? (yearsToMaturity - shownBirth) / (yearsToMaturity - ownBirth) : 0;
  branch.hasShownTime = true;
  branch.shownBirth = shownBirth;
  branch.ownBirth = ownBirth;
  branch.shownRate = k;
  branch.shownMapEnd = yearsToMaturity - foliageYears;
  for (Node* node : nodes) node->shownFormedAt = static_cast<float>(branch.shownTime(node->formedAt));
}

void Grower::earlyBare() {
  constexpr int M = 20;
  std::array<double, M + 1> ownLeafAreas{};
  {
    auto own = [&](double yearTime) {
      double leafArea = 0;
      for (const Branch* branch : branches) {
        if (branch->early || !(branch->birth <= yearTime)) continue;
        const std::vector<double> nodeAreas = nodeLeafAreas(*branch, yearTime, Mix(0.38, 1.0, yearTime / yearsToMaturity));
        for (const double area : nodeAreas) leafArea += area;
      }
      return leafArea;
    };
    for (int step = 1; step <= M; step++) ownLeafAreas[step] = js::Max(ownLeafAreas[step - 1], own((yearsToMaturity * step) / M));
  }
  auto crownFillTime = [&](double fraction) {
    const double want = fraction * ownLeafAreas[M];
    for (int step = 1; step <= M; step++)
      if (ownLeafAreas[step] >= want) return (yearsToMaturity * (step - 1 + (want - ownLeafAreas[step - 1]) / js::Max(1e-12, ownLeafAreas[step] - ownLeafAreas[step - 1]))) / M;
    return yearsToMaturity;
  };
  for (Branch* branch : branches) {
    if (!branch->early) continue;
    const std::vector<Node*>& parentNodes = branch->parentBranch->nodes;
    const double baseDistance = parentNodes[0]->pathDistance, budDistance = parentNodes[branch->parentIndex]->pathDistance - baseDistance;
    const double spawnFraction = orderSettings(settingsOrder(*branch->parentBranch)).spawnStart * Mix(1.0, 1.3, Hash32(branch->seed, 0x6c6966) / 4294967296.0);
    double lift = parentNodes.back()->formedAt;
    for (size_t j = branch->parentIndex; j < parentNodes.size(); j++)
      if ((parentNodes[j]->pathDistance - baseDistance) * spawnFraction >= budDistance) {
        lift = parentNodes[j]->formedAt;
        break;
      }
    branch->bareFrom = js::Max({branch->birth + foliageYears, lift, crownFillTime(Mix(0.25, 0.75, Hash32(branch->seed, 0x63726e) / 4294967296.0))});
    if (branch->parentBranch->early) branch->bareFrom = js::Min(branch->bareFrom, js::Max(branch->birth, branch->parentBranch->bareFrom));
  }
}

void Grower::setCrownTimes() {
  for (Branch* branch : branches) {
    std::vector<Node*>& nodes = branch->nodes;
    std::vector<double> childBirth(nodes.size(), js::POSITIVE_INFINITY);
    for (const Child& child : branch->children) childBirth[child.nodeIndex] = js::Min(childBirth[child.nodeIndex], child.branch->birth);
    double nextBirth = js::POSITIVE_INFINITY;
    for (size_t i = nodes.size(); i-- > 0;) {
      if (childBirth[i] < js::POSITIVE_INFINITY) nextBirth = childBirth[i];
      nodes[i]->crownTime = static_cast<float>(nextBirth);
    }
    double previousBirth = js::POSITIVE_INFINITY;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (childBirth[i] < js::POSITIVE_INFINITY) previousBirth = childBirth[i];
      if (nodes[i]->crownTime == js::POSITIVE_INFINITY) nodes[i]->crownTime = static_cast<float>(previousBirth);
    }
  }
}

bool Grower::canLeaf(Branch& branch) {
  if (branch.canLeaf >= 0) return branch.canLeaf != 0;
  const Params& settings = orderSettings(settingsOrder(branch));
  bool leafy = false;
  if (settings.leafyWhenYoung && settings.leafComplexity != LeafComplexity::SpineCluster && !(settings.stemChlorophyll > 0.5)) {
    const double foliageStart = js::Max(1, js::Floor(branch.matureNodeCount * settings.foliageStart));
    for (auto i = static_cast<size_t>(foliageStart); i < branch.nodes.size() && !leafy; i++)
      if (branch.nodes[i]->isNode || settings.leafComplexity == LeafComplexity::Needle) leafy = true;
  }
  for (const Child& child : branch.children)
    if (canLeaf(*child.branch)) leafy = true;
  branch.canLeaf = leafy ? 1 : 0;
  return leafy;
}

void Grower::deposit(FoliageLight& field, double yearTime, double multiplier, bool keepAreas) {
  const double woodPerLeafArea = js::Max(1e-6, config.woodAreaPerLeafArea);
  // (not kept: each axis's leaf areas summed now and worked out again as it is laid in the
  // field, so they are never all held at once; a tall tree's nodes run to millions)
  std::vector<double> ownTotals;
  if (!keepAreas) ownTotals.assign(branches.size(), 0.0);
  for (size_t branchIndex = 0; branchIndex < branches.size(); branchIndex++) {
    Branch* branch = branches[branchIndex];
    branch->hasLeafAreasAt = branch->birth <= yearTime && branch->death > yearTime;
    if (branch->hasLeafAreasAt)
      branch->leafAreasAt = nodeLeafAreas(*branch, yearTime, multiplier);
    else
      branch->leafAreasAt.clear();
    if (!keepAreas) {
      for (const double area : branch->leafAreasAt) ownTotals[branchIndex] += area;
      std::vector<double>().swap(branch->leafAreasAt);
    }
  }
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    Branch* branch = branches[branchIndex];
    double total = 0;
    if (branch->hasLeafAreasAt) {
      if (keepAreas)
        for (const double area : branch->leafAreasAt) total += area;
      else
        total = ownTotals[branchIndex];
      for (const Child& child : branch->children) total += js::OrElse(child.branch->carried, 0);
    }
    branch->carried = total;
  }
  for (Branch* branch : branches) {
    if (!branch->hasLeafAreasAt) continue;
    if (!keepAreas) branch->leafAreasAt = nodeLeafAreas(*branch, yearTime, multiplier);
    const double clumping = Clamp(orderSettings(settingsOrder(*branch)).clumpingIndex, 0.05, 1);
    const bool byLeaves = canLeaf(*branch);
    const std::vector<Node*>& nodes = branch->nodes;
    std::vector<double> beyond(nodes.size(), 0.0), childAreas(nodes.size(), 0.0);
    for (const Child& child : branch->children) childAreas[child.nodeIndex] += js::OrElse(child.branch->carried, 0);
    double runningTotal = 0;
    for (size_t i = nodes.size(); i-- > 0;) {
      runningTotal += branch->leafAreasAt[i] + childAreas[i];
      beyond[i] = runningTotal;
    }
    for (size_t i = 0; i < nodes.size(); i++) {
      const Node& node = *nodes[i];
      if (node.formedAt > yearTime) break;
      if (node.stemArea > 0) {
        if (!byLeaves)
          field.add(node.position, node.stemArea);
        else if (i > 0 && beyond[i] > 0)
          field.add(node.position, 2 * js::Sqrt(beyond[i] * woodPerLeafArea / js::PI) * vector3::Len(vector3::Sub(node.position, nodes[i - 1]->position)));
      }
      if (branch->leafAreasAt[i] > 0) field.add(node.position, branch->leafAreasAt[i] * clumping);
    }
    if (!keepAreas) std::vector<double>().swap(branch->leafAreasAt);
  }
}

double Grower::leafAreaMax(const Branch& branch, double yearTime) const {
  constexpr int M = 20;
  const std::vector<double>& carriedArea = branch.carriedMax;
  const double gridTime = Clamp(yearTime / yearsToMaturity, 0, 1) * M, gridStep = js::Min(M - 1, js::Floor(gridTime));
  return Mix(carriedArea[static_cast<size_t>(gridStep)], carriedArea[static_cast<size_t>(gridStep) + 1], gridTime - gridStep);
}

FoliageLight Grower::foliageAt(double yearTime) {
  std::vector<std::pair<std::vector<double>, double>> keep;
  std::vector<bool> keepHas;
  // (moved aside, not copied: deposit sets every axis's afresh)
  for (Branch* branch : branches) {
    keep.emplace_back(std::move(branch->leafAreasAt), branch->carried);
    keepHas.push_back(branch->hasLeafAreasAt);
  }
  FoliageLight field(fieldExtent, foliageResolution);
  deposit(field, yearTime, Mix(0.38, 1.0, Clamp(yearTime / yearsToMaturity, 0, 1)), false);
  for (size_t i = 0; i < branches.size(); i++) {
    branches[i]->leafAreasAt = std::move(keep[i].first);
    branches[i]->carried = keep[i].second;
    branches[i]->hasLeafAreasAt = keepHas[i];
  }
  return field;
}

// PASS 1A: self-shading shed, then the cut back to the age
// A shoot starts at its parent's pith, and the plant is laid out as slender axes. As an axis
// thickens it closes over the base of each shoot on it, and over whatever else lies within
// its girth: a shoot mostly covered, or with its tip covered, dies when the last of that is
// reached; the rest bear no leaves inside the wood. Only an axis much thicker than the shoot
// covers it, so limbs of a fork do not cover one another.
void Grower::engulf() {
  constexpr double CELL_SIZE = 0.5, LEAST_COVERING_RADIUS = 0.02, COVERING_RADIUS_RATIO = 3, DEAD_COVERED_SHARE = 0.5;
  constexpr double LEAST_SPUR_BURYING_RADIUS = 0.04, SPUR_BURYING_RADIUS_RATIO = 1.5;
  constexpr int DATE_STEPS = 12;
  struct Segment {
    const Branch* branch;
    const Node *from, *to;
    double fromRadius, toRadius;
  };
  std::vector<Segment> segments;
  std::map<std::array<int, 3>, std::vector<size_t>> cells;
  auto cellOf = [](double coordinate) { return static_cast<int>(js::Floor(coordinate / CELL_SIZE)); };
  for (const Branch* branch : branches) {
    if (branch->isAerial || branch->death <= yearsToMaturity) continue;
    for (size_t i = 0; i + 1 < branch->nodes.size(); i++) {
      const Node &from = *branch->nodes[i], &to = *branch->nodes[i + 1];
      const double fromRadius = woodRadius(*branch, from, yearsToMaturity), toRadius = woodRadius(*branch, to, yearsToMaturity), reach = js::Max(fromRadius, toRadius);
      if (reach < LEAST_COVERING_RADIUS) continue;
      segments.push_back({branch, &from, &to, fromRadius, toRadius});
      std::array<int, 3> low{}, high{};
      for (size_t axis = 0; axis < 3; axis++) {
        low[axis] = cellOf(js::Min(from.position[axis], to.position[axis]) - reach);
        high[axis] = cellOf(js::Max(from.position[axis], to.position[axis]) + reach);
      }
      for (int x = low[0]; x <= high[0]; x++)
        for (int y = low[1]; y <= high[1]; y++)
          for (int z = low[2]; z <= high[2]; z++) cells[{x, y, z}].push_back(segments.size() - 1);
    }
  }
  // how deep the point lies in the segment's wood at the age, as a share of its radius there (above 0: inside)
  auto depthIn = [&](const Segment& segment, const Vec3& point, double atAge) {
    const Vec3 along = vector3::Sub(segment.to->position, segment.from->position);
    const double t = Clamp(vector3::Dot(vector3::Sub(point, segment.from->position), along) / js::Max(1e-12, vector3::Dot(along, along)), 0, 1);
    const double radius = atAge >= yearsToMaturity ? Mix(segment.fromRadius, segment.toRadius, t) : Mix(woodRadius(*segment.branch, *segment.from, atAge), woodRadius(*segment.branch, *segment.to, atAge), t);
    return radius > 0 ? 1 - vector3::Len(vector3::Sub(point, vector3::AddScaled(segment.from->position, along, t))) / radius : -1;
  };
  for (Branch* branch : branches) {
    if (branch->parentBranch == nullptr || branch->isAerial || branch->death <= branch->birth) continue;
    std::vector<const Segment*> covering(branch->nodes.size(), nullptr);
    double coveredLength = 0, length = 0;
    for (size_t i = 0; i < branch->nodes.size(); i++) {
      Node& node = *branch->nodes[i];
      const double ownRadius = woodRadius(*branch, node, yearsToMaturity);
      const auto cell = cells.find({cellOf(node.position[0]), cellOf(node.position[1]), cellOf(node.position[2])});
      if (cell != cells.end()) {
        double deepest = 0;
        for (const size_t index : cell->second) {
          const Segment& segment = segments[index];
          if (segment.branch == branch || js::Max(segment.fromRadius, segment.toRadius) < ownRadius * COVERING_RADIUS_RATIO) continue;
          const double depth = depthIn(segment, node.position, yearsToMaturity);
          if (depth > deepest) {
            deepest = depth;
            covering[i] = &segment;
          }
        }
      }
      node.inWood = covering[i] != nullptr;
      if (i > 0) {
        const double step = vector3::Len(vector3::Sub(node.position, branch->nodes[i - 1]->position));
        length += step;
        if (node.inWood && branch->nodes[i - 1]->inWood) coveredLength += step;
      }
    }
    if (!(branch->nodes.back()->inWood || coveredLength >= length * DEAD_COVERED_SHARE)) continue;
    auto covered = [&](double atAge) {
      for (size_t i = 0; i < branch->nodes.size(); i++)
        if (covering[i] != nullptr && branch->nodes[i]->formedAt <= atAge && !(depthIn(*covering[i], branch->nodes[i]->position, atAge) > 0)) return false;
      return true;
    };
    double clearAt = branch->birth, coveredAt = yearsToMaturity;
    for (int step = 0; step < DATE_STEPS; step++) {
      const double middle = (clearAt + coveredAt) / 2;
      (covered(middle) ? coveredAt : clearAt) = middle;
    }
    std::vector<Branch*> dying{branch};
    while (!dying.empty()) {
      Branch* dead = dying.back();
      dying.pop_back();
      if (dead->death <= coveredAt) continue;
      dead->death = coveredAt;
      dead->diedShaded = false;
      for (const Child& child : dead->children) dying.push_back(child.branch);
    }
  }
  // a short shoot lengthens little: the bark of thickening wood closes over it
  for (Branch* branch : branches) {
    const Params& settings = orderSettings(settingsOrder(*branch));
    if (!(settings.shortShootFraction > 0)) continue;
    const double buriedRadius = js::Max(LEAST_SPUR_BURYING_RADIUS, settings.leafSize * settings.shortShootLengthFrac * SPUR_BURYING_RADIUS_RATIO);
    for (Node* node : branch->nodes) {
      if (!node->isNode || woodRadius(*branch, *node, yearsToMaturity) < buriedRadius) continue;
      double clearAt = node->formedAt, buriedAt = yearsToMaturity;
      for (int step = 0; step < DATE_STEPS; step++) {
        const double middle = (clearAt + buriedAt) / 2;
        (woodRadius(*branch, *node, middle) < buriedRadius ? clearAt : buriedAt) = middle;
      }
      buriedAt = js::Max(buriedAt, node->formedAt + foliageYearsOf(*branch));
      if (IsUndef(node->spurOff) || node->spurOff > buriedAt) node->spurOff = static_cast<float>(buriedAt);
    }
  }
}

void Grower::shed() {
  pass("shading history", 0.18);
  auto ownKidsEmpty = [](const Branch& branch) { return std::ranges::all_of(branch.children, [](const Child& child) { return child.branch->early; }); };
  // Dating: a growth front moves out along every path from the base
  std::map<const Branch*, std::vector<double>> tipDistances;
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    const Branch& branch = *branches[branchIndex];
    const std::vector<Node*>& nodes = branch.nodes;
    if (branch.early) continue;
    std::vector<double> tipDistance(nodes.size(), 0.0);
    std::map<int, double> childTipDistances;
    auto isTwig = [&](const Branch& candidate) {
      return candidate.order > 0 && ownKidsEmpty(candidate) && candidate.parentIndex < static_cast<int>(candidate.parentBranch->nodes.size()) - 1;
    };
    for (const Child& child : branch.children) {
      if (child.branch->early) continue;
      auto childTips = tipDistances.find(child.branch);
      if (childTips != tipDistances.end() && !isTwig(*child.branch)) {
        auto known = childTipDistances.find(child.nodeIndex);
        childTipDistances[child.nodeIndex] = js::Max(known != childTipDistances.end() ? js::OrElse(known->second, 0) : 0, childTips->second[0]);
      }
    }
    for (size_t i = nodes.size(); i-- > 0;) {
      const double viaAxis = i + 1 < nodes.size() ? tipDistance[i + 1] + vector3::Len(vector3::Sub(nodes[i + 1]->position, nodes[i]->position)) : 0;
      auto known = childTipDistances.find(static_cast<int>(i));
      tipDistance[i] = js::Max(viaAxis, known != childTipDistances.end() ? js::OrElse(known->second, 0) : 0);
    }
    tipDistances[&branch] = std::move(tipDistance);
  }
  // a lateral axis renews its foliage from its buds (growth.foliageRenewalYears)
  if (renewalYears > 0)
    for (Branch* branch : branches) branch->renewsFoliage = branch->order > 0 && !branch->early;
  auto dateAxis = [&](auto& self, Branch& branch, double startDistance) -> void {
    std::vector<Node*>& nodes = branch.nodes;
    const std::vector<double>& tipDistance = tipDistances[&branch];
    double distance = startDistance;
    for (size_t i = 0; i < nodes.size(); i++) {
      if (i > 0) distance += vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
      nodes[i]->formedAt = static_cast<float>(distance + tipDistance[i] > 1e-9 ? yearsToMaturity * inverseGrowth(distance / (distance + tipDistance[i])) : 0);
      nodes[i]->pathDistance = static_cast<float>(distance);
    }
    // a clonal stem's subtree: the plant's timeline, after the stem's emergence
    if (branch.clonalEmergence > 0)
      for (Node* node : nodes) node->formedAt = static_cast<float>(branch.clonalEmergence * yearsToMaturity + (1 - branch.clonalEmergence) * node->formedAt);
    if (branch.sucker) {
      const double trunkPathLength = js::Max(1e-9, tipDistances[branches[0]][0]), emergeTime = branch.sucker->emergence * yearsToMaturity;
      for (Node* node : nodes) node->formedAt = static_cast<float>(js::Min(yearsToMaturity, emergeTime + yearsToMaturity * inverseGrowth(Clamp(node->pathDistance / trunkPathLength, 0, 1))));
    }
    if (branch.order > 0 && ownKidsEmpty(branch) && nodes.size() > 1 && branch.parentIndex < static_cast<int>(branch.parentBranch->nodes.size()) - 1) {
      const double startTime = branch.parentBranch ? branch.parentBranch->nodes[branch.parentIndex]->formedAt : nodes[0]->formedAt;
      // (a fine twig: laid down over its years of extension, growth.twigExtensionYears)
      const double growthSpan = js::Min(js::Max(1, config.twigExtensionYears), yearsToMaturity - startTime), axisLength = js::Max(1e-9, nodes.back()->pathDistance - nodes[0]->pathDistance);
      for (size_t i = 0; i < nodes.size(); i++) nodes[i]->formedAt = static_cast<float>(startTime + growthSpan * inverseGrowth(Clamp((nodes[i]->pathDistance - nodes[0]->pathDistance) / axisLength, 0, 1)));
    }
    shownDates(branch);
    branch.birth = nodes[0]->formedAt;
    for (const Child& child : branch.children) {
      child.branch->clonalEmergence = branch.clonalEmergence;
      if (!child.branch->early) self(self, *child.branch, nodes[child.nodeIndex]->pathDistance);
    }
  };
  {
    const std::vector<Branch*> roots = branches; // dateAxis does not change the list
    for (Branch* branch : roots)
      if (!branch->parentBranch) dateAxis(dateAxis, *branch, 0);
  }
  // Early shoots: each grows from its bud as the front would
  {
    double longestPath = 0;
    for (const Branch* branch : branches)
      if (!branch->parentBranch) {
        auto tips = tipDistances.find(branch);
        if (tips != tipDistances.end()) longestPath = js::Max(longestPath, tips->second[0]);
      }
    auto forwardGrowth = [](double fraction) { return js::Pow((1 - js::Exp(-GROWTH_CURVE_RATE * fraction)) / (1 - js::Exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
    for (Branch* branch : branches) {
      if (!branch->early) continue;
      std::vector<Node*>& nodes = branch->nodes;
      const double startTime = branch->parentBranch->nodes[branch->parentIndex]->formedAt, startProgress = forwardGrowth(Clamp(startTime / yearsToMaturity, 0, 1));
      double distance = 0;
      for (size_t i = 0; i < nodes.size(); i++) {
        if (i > 0) distance += vector3::Len(vector3::Sub(nodes[i]->position, nodes[i - 1]->position));
        nodes[i]->formedAt = static_cast<float>(js::Max(startTime, yearsToMaturity * inverseGrowth(Clamp(startProgress + distance / js::Max(1e-9, longestPath), 0, 1))));
        nodes[i]->pathDistance = static_cast<float>(branch->parentBranch->nodes[branch->parentIndex]->pathDistance + distance);
      }
      branch->birth = nodes[0]->formedAt;
      branch->renewFrom = branch->renewFrom0 = nodes.back()->formedAt - foliageYears;
      shownDates(*branch);
    }
    tipDistances.clear();
    earlyBare();
  }
  setCrownTimes();

  constexpr int K = 4;
  auto randomFraction = [](const Branch& branch, double j) { return Hash32(branch.seed, j, 0x736864) / 4294967296.0; };
  auto kill = [](auto& self, Branch& branch, double deathTime) -> void {
    if (branch.death <= deathTime) return;
    branch.death = deathTime;
    branch.diedShaded = true;
    for (const Child& child : branch.children) self(self, *child.branch, deathTime);
  };
  auto clumpingOf = [&](const Branch& branch) { return Clamp(orderSettings(settingsOrder(branch)).clumpingIndex, 0.05, 1); };
  auto totalLeafArea = [](const Branch& branch) {
    double total = 0;
    if (branch.hasLeafAreasAt)
      for (const double area : branch.leafAreasAt) total += area;
    return total;
  };
  for (int j = 1; j <= K; j++) {
    const double checkTime = (yearsToMaturity * j) / K, lastCheckTime = (yearsToMaturity * (j - 1)) / K;
    foliage = FoliageLight(fieldExtent, foliageResolution);
    deposit(foliage, checkTime, Mix(0.38, 1.0, static_cast<double>(j) / K));
    for (int sweep = 0; sweep < 6; sweep++) {
      std::vector<Branch*> doomed;
      for (Branch* branch : branches) {
        if (!branch->hasLeafAreasAt || branch->order == 0) continue;
        const double shadeTolerance = orderSettings(settingsOrder(*branch)).shadeTol;
        if (shadeTolerance >= 1) continue;
        const double leafArea = totalLeafArea(*branch);
        if (leafArea <= 0) continue;
        std::vector<size_t> leafy;
        for (size_t i = 0; i < branch->nodes.size(); i++)
          if (branch->leafAreasAt[i] > 0) leafy.push_back(i);
        const auto sampleStep = static_cast<size_t>(js::Max(1, js::Ceil(static_cast<double>(leafy.size()) / 6)));
        double lit = 0, weight = 0;
        for (size_t q = 0; q < leafy.size(); q += sampleStep) {
          const size_t i = leafy[q];
          lit += branch->leafAreasAt[i] * lightAt(branch->nodes[i]->position);
          weight += branch->leafAreasAt[i];
        }
        if (lit / weight < (1 - shadeTolerance) * 0.32) doomed.push_back(branch);
      }
      if (doomed.empty()) break;
      for (Branch* branch : doomed) {
        for (size_t i = 0; i < branch->nodes.size(); i++)
          if (branch->leafAreasAt[i] > 0) foliage.add(branch->nodes[i]->position, -branch->leafAreasAt[i] * clumpingOf(*branch));
        std::fill(branch->leafAreasAt.begin(), branch->leafAreasAt.end(), 0.0);
        branch->bareFrom = js::Max(branch->birth, Mix(lastCheckTime, checkTime, randomFraction(*branch, j)));
        for (Branch* ancestor = branch; ancestor; ancestor = ancestor->parentBranch) ancestor->lostShoots = true;
      }
    }
    // Spurs on older wood in too deep a shade for their order shed
    for (Branch* branch : branches) {
      if (!branch->hasLeafAreasAt) continue;
      const Params& settings = orderSettings(settingsOrder(*branch));
      if (!(settings.shortShootFraction > 0) || settings.shadeTol >= 1) continue;
      const double shadeThreshold = (1 - settings.shadeTol) * 0.32;
      for (size_t i = 0; i < branch->nodes.size(); i++) {
        Node& node = *branch->nodes[i];
        if (!(branch->leafAreasAt[i] > 0) || leafState(*branch, node, checkTime) != 1 || lightAt(node.position) >= shadeThreshold) continue;
        node.spurOff = static_cast<float>(js::Max(node.formedAt + foliageYearsOf(*branch), Mix(lastCheckTime, checkTime, Hash32(branch->seed, i, j, 0x7370) / 4294967296.0)));
        foliage.add(node.position, -branch->leafAreasAt[i] * clumpingOf(*branch));
        branch->leafAreasAt[i] = 0;
      }
    }
    auto living = [&](auto& self, Branch& branch) -> bool {
      if (!branch.hasLeafAreasAt) return false;
      bool alive = totalLeafArea(branch) > 0;
      for (const Child& child : branch.children)
        if (self(self, *child.branch)) alive = true;
      const bool mayDie = branch.order > 0 && (canLeaf(branch) || branch.lostShoots);
      const Params& settings = orderSettings(settingsOrder(branch));
      const double last = branch.nodes.back()->formedAt;
      double leafEnd = last + foliageYearsOf(branch);
      if (settings.shortShootFraction > 0)
        for (const Node* node : branch.nodes)
          if (node->isNode) leafEnd = js::Max(leafEnd, IsUndef(node->spurOff) ? js::POSITIVE_INFINITY : node->spurOff);
      if (branch.early) leafEnd = js::POSITIVE_INFINITY;
      leafEnd = js::Min(branch.bareFrom, leafEnd);
      if (!alive && mayDie && leafEnd <= checkTime) {
        kill(kill, branch, Clamp(Mix(lastCheckTime, checkTime, randomFraction(branch, j + 7)), js::Max(branch.birth, leafEnd), checkTime));
        return false;
      }
      if (leafEnd > checkTime && branch.order > 0) alive = true;
      return alive || !mayDie;
    };
    for (Branch* branch : branches)
      if (branch->order == 0) living(living, *branch);
  }
  // The leaf area each axis carries through the plant's life, at 20 times, as a running maximum
  {
    constexpr int M = 20;
    for (Branch* branch : branches) branch->carriedMax.assign(M + 1, 0.0);
    for (int step = 1; step <= M; step++) {
      const double sampleTime = (yearsToMaturity * step) / M;
      for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
        Branch* branch = branches[branchIndex];
        double leafArea = 0;
        if (branch->birth <= sampleTime && branch->death > sampleTime) {
          const std::vector<double> nodeAreas = nodeLeafAreas(*branch, sampleTime, Mix(0.38, 1.0, static_cast<double>(step) / M));
          for (const double area : nodeAreas) leafArea += area;
          for (const Child& child : branch->children) leafArea += js::OrElse(child.branch->carriedAtStep, 0);
        }
        branch->carriedAtStep = leafArea;
        branch->carriedMax[step] = js::Max(branch->carriedMax[step - 1], leafArea);
      }
    }
  }
  // Mature wood: the pipe model on everything ever grown, then on the plant at maturity
  {
    auto leafAreasOf = [&](const Branch& branch) { return nodeLeafAreas(branch, js::NOT_A_NUMBER, 1, branch.early); };
    pipeRadii(leafAreasOf);
  }
  for (Branch* branch : branches)
    for (Node* node : branch->nodes) node->matureRadius = node->radius;
  {
    const std::vector<Branch*> all = branches;
    std::vector<Branch*> mature;
    std::vector<std::pair<Branch*, std::vector<Child>>> keep;
    for (Branch* branch : all)
      if (branch->death > yearsToMaturity) mature.push_back(branch);
    for (Branch* branch : mature) {
      keep.emplace_back(branch, branch->children);
      std::vector<Child> kept;
      for (const Child& child : branch->children)
        if (child.branch->death > yearsToMaturity) kept.push_back(child);
      branch->children = std::move(kept);
    }
    branches = mature;
    auto leafAreasOf = [&](const Branch& branch) { return nodeLeafAreas(branch, yearsToMaturity, 1); };
    pipeRadii(leafAreasOf);
    for (Branch* branch : mature)
      for (Node* node : branch->nodes) node->matureRadius = node->radius;
    branches = all;
    for (auto& [br, ch] : keep) br->children = std::move(ch);
  }
  for (Branch* branch : branches) branch->matureTipRadius = branch->nodes.back()->matureRadius;
  {
    std::vector<double> tipRadii;
    for (const Branch* branch : branches)
      if (!branch->isAerial && branch->children.empty()) tipRadii.push_back(branch->matureTipRadius);
    std::sort(tipRadii.begin(), tipRadii.end(), [](double a, double b) { return a < b; });
    freshShootRadius = config.crossSectionMode == CrossSection::Ribbed || config.crossSectionMode == CrossSection::CladodeFlat || tipRadii.empty()
                           ? js::POSITIVE_INFINITY
                           : tipRadii[(tipRadii.size() - 1) / 2];
  }

  // Aerial root origins, chosen once on the mature plant
  if (config.aerialRootDensity > 0.02) {
    for (Branch* branch : branches) {
      if (branch->death <= yearsToMaturity || (branch->order < 1 && effectiveMaxOrder > 1)) continue;
      for (size_t i = 1; i + 1 < branch->nodes.size(); i++) {
        Node* node = branch->nodes[i];
        if (heightOf(node->position) > 0.45 && Hash32(branch->seed, i, 0x726f6f) / 4294967296.0 < config.aerialRootDensity * 0.28)
          rootPlan.push_back({branch, static_cast<int>(i), node, Hash32(branch->seed, i, 0x72736c) / 4294967296.0});
      }
    }
    if (!IsNull(config.aerialRootSpread) && rootPlan.size() > 28) {
      const Vec3 trunkBase = branches[0]->nodes[0]->position;
      auto distanceOf = [&](const Vec3& point) {
        const Vec3 offset = vector3::Sub(point, trunkBase);
        return vector3::Len(vector3::Sub(offset, vector3::Scale(upAxis, vector3::Dot(offset, upAxis))));
      };
      double maxDistance = 1e-6;
      for (const RootPlan& plan : rootPlan) maxDistance = js::Max(maxDistance, distanceOf(plan.node->position));
      const double k = 5 * Clamp(config.aerialRootSpread, 0, 1);
      struct Keyed {
        size_t planIndex;
        double key;
      };
      std::vector<Keyed> keyed;
      for (size_t planIndex = 0; planIndex < rootPlan.size(); planIndex++)
        keyed.push_back({planIndex, js::Log(js::Max(1e-12, rootPlan[planIndex].randomDraw)) / js::Exp(k * distanceOf(rootPlan[planIndex].node->position) / maxDistance)});
      std::sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) { return b.key < a.key || (a.key == b.key && a.planIndex < b.planIndex); });
      keyed.resize(28);
      std::sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) { return a.planIndex < b.planIndex; });
      std::vector<RootPlan> kept;
      kept.reserve(keyed.size());
      for (const Keyed& entry : keyed) kept.push_back(rootPlan[entry.planIndex]);
      rootPlan = std::move(kept);
    }
    if (rootPlan.size() > 28) rootPlan.resize(28);
  }

  engulf();
  for (Branch* branch : branches)
    if (branch->death > yearsToMaturity) {
      matureList.push_back(branch);
      branch->hasMatureNodes = true;
      branch->matureNodes = branch->nodes;
      branch->matureChildNodes.clear();
      for (const Child& child : branch->children) branch->matureChildNodes.push_back(child.nodeIndex);
    }

  // A plant younger than mature shows its side shoots by their shown dates
  if (ageYears < yearsToMaturity - 1e-9) {
    const double keep = 1 - ageYears / yearsToMaturity;
    auto blend = [keep](double date, double shownDate) { return std::isfinite(date) ? date - (date - shownDate) * keep : date; };
    for (Branch* branch : branches) {
      branch->death0 = branch->death;
      for (Node* node : branch->nodes) {
        node->historyFormedAt = node->formedAt;
        if (!IsUndef(node->shownFormedAt)) node->formedAt = static_cast<float>(blend(node->formedAt, node->shownFormedAt));
      }
      branch->birth = branch->nodes[0]->formedAt;
    }
    for (Branch* branch : branches)
      if (branch->early && branch->hasShownTime) branch->renewFrom = blend(branch->renewFrom, branch->shownTime(branch->renewFrom));
    earlyBare();
    for (Branch* branch : branches) {
      if (branch->hasShownTime) branch->death = blend(branch->death, branch->shownTime(branch->death));
      if (branch->parentBranch) branch->death = js::Min(branch->death, branch->parentBranch->death);
    }
    setCrownTimes();
  }

  for (Branch* branch : branches) {
    branch->hasNodesAll = true;
    branch->nodesAll = branch->nodes;
  }
  hasTubeAxes = true;
  tubeAxes = branches;
  if (!clusterRecord) preparePlayback();

  // the plant at the age: axes born and not yet dead, each cut back to what had grown
  auto shown = [&](const Branch& branch) { return (ageYears - branch.birth > 1e-6 || branch.nodes.back()->formedAt <= ageYears) && branch.death > ageYears; };
  for (Branch* branch : branches) {
    if (!shown(*branch)) continue;
    std::vector<Node*>& nodes = branch->nodes;
    size_t k = nodes.size();
    while (k > 1 && nodes[k - 1]->formedAt > ageYears) k--;
    if (k < nodes.size()) {
      const Node *keptNode = nodes[k - 1], *cutNode = nodes[k];
      const double fraction = Clamp((ageYears - keptNode->formedAt) / js::Max(1e-9, cutNode->formedAt - keptNode->formedAt), 0, 1);
      nodes.resize(k);
      if (fraction > 1e-3 || k < 2) {
        Node* node = newNode();
        *node = *cutNode;
        node->position = vector3::Lerp(keptNode->position, cutNode->position, js::Max(fraction, 1e-3));
        node->isNode = false;
        node->hasBuds = false;
        node->budCount = 0;
        node->formedAt = static_cast<float>(ageYears);
        nodes.push_back(node);
      }
    }
  }
  for (Branch* branch : branches) {
    std::vector<Child> kept;
    for (const Child& child : branch->children)
      if (shown(*child.branch) && child.nodeIndex < static_cast<int>(branch->nodes.size())) kept.push_back(child);
    branch->children = std::move(kept);
  }
  std::erase_if(branches, [&](const Branch* branch) { return !shown(*branch); });
  foliage = FoliageLight(fieldExtent, foliageResolution);
  deposit(foliage, ageYears, leafAgeScale);
  hasFoliageAt = true;
  // an axis shed before the age is kept for playback, which reads its dates and nodesAll
  std::vector<const Branch*> shownAxes(branches.begin(), branches.end());
  std::sort(shownAxes.begin(), shownAxes.end());
  auto release = [](auto& list) { std::remove_reference_t<decltype(list)>().swap(list); };
  branchPool.forEach([&](Branch& shedAxis) {
    if (std::binary_search(shownAxes.begin(), shownAxes.end(), &shedAxis)) return;
    if (shedAxis.hasNodesAll) release(shedAxis.nodes);
    release(shedAxis.children);
    release(shedAxis.leafAreasAt);
    release(shedAxis.matureNodes);
    release(shedAxis.matureChildNodes);
  });
}

} // namespace verdant
