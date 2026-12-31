// The twig-cluster cut, the recorders, and the wood as tubes.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "ParamEnums.hpp"
#include "Pool.hpp"

namespace verdant {

constexpr int COLLAR_SAMPLES = 16;        // of a stem's collar radius over a root's life
constexpr double WIND_PHASE_STEPS = 4096; // a tube's sway phase from its axis's seed

void FitKeys(const std::vector<double>& times, const std::vector<double>& radii, double* out) {
  constexpr int K = TUBE_KEYS;
  int count = static_cast<int>(times.size());
  while (count > 2 && js::Abs(radii[count - 2] - radii[count - 1]) <= 1e-4 * radii[count - 1]) count--;
  auto worst = [&](const std::vector<int>& keep, double stop) {
    double worstError = 0;
    size_t segment = 0;
    for (int j = 1; j < count - 1; j++) {
      while (segment + 2 < keep.size() && keep[segment + 1] <= j) segment++;
      const int startKey = keep[segment], endKey = keep[segment + 1];
      if (j == startKey || j == endKey) continue;
      const double span = times[endKey] - times[startKey], interpolated = span > 1e-12 ? radii[startKey] + (radii[endKey] - radii[startKey]) * (times[j] - times[startKey]) / span : radii[endKey];
      worstError = js::Max(worstError, js::Abs(interpolated - radii[j]) / js::Max(radii[j], 1e-6));
      if (worstError >= stop) return worstError;
    }
    return worstError;
  };
  std::vector<int> keep{0, count - 1};
  auto fitAt = [&](double time) {
    size_t segment = 0;
    while (segment + 2 < keep.size() && times[keep[segment + 1]] <= time) segment++;
    const int startKey = keep[segment], endKey = keep[segment + 1];
    const double span = times[endKey] - times[startKey];
    return span > 1e-12 ? radii[startKey] + (radii[endKey] - radii[startKey]) * (time - times[startKey]) / span : radii[endKey];
  };
  while (static_cast<int>(keep.size()) < K) {
    double worstError = 0;
    int worstIndex = -1;
    for (int j = 1; j < count - 1; j++) {
      const double error = js::Abs(fitAt(times[j]) - radii[j]) / js::Max(radii[j], 1e-6);
      if (error > worstError) {
        worstError = error;
        worstIndex = j;
      }
    }
    if (worstIndex < 0 || worstError < 1e-4) break;
    keep.push_back(worstIndex);
    std::sort(keep.begin(), keep.end(), [](int a, int b) { return a < b; });
  }
  if (static_cast<int>(keep.size()) == K) {
    double best = worst(keep, js::POSITIVE_INFINITY);
    for (int round = 0; round < 3 && best > TUBE_KEY_TRY; round++) {
      bool moved = false;
      for (int keyIndex = 1; keyIndex < K - 1; keyIndex++) {
        int bestIndex = keep[keyIndex];
        for (int j = keep[keyIndex - 1] + 1; j < keep[keyIndex + 1]; j++) {
          if (j == bestIndex) continue;
          keep[keyIndex] = j;
          const double error = worst(keep, best);
          if (error < best) {
            best = error;
            bestIndex = j;
            moved = true;
          }
        }
        keep[keyIndex] = bestIndex;
      }
      if (!moved) break;
    }
  }
  while (static_cast<int>(keep.size()) < K) keep.push_back(count - 1);
  for (int k = 0; k < K; k++) {
    out[k] = times[keep[k]];
    out[K + k] = radii[keep[k]];
  }
}

FoliageLight Grower::fieldShown(double atAge) {
  const std::vector<Branch*> live = branches;
  const std::vector<Branch*>& all = hasTubeAxes ? tubeAxes : live;
  // each axis's nodes and birth as they were, moved aside (not copied: a tall tree's run to
  // millions), and its nodes' dates (single precision, as a node holds them)
  std::vector<std::pair<std::vector<Node*>, double>> keptNodes;
  std::vector<float> keptFormedDates;
  keptNodes.reserve(all.size());
  const double blendWeight = 1 - atAge / yearsToMaturity;
  auto blend = [blendWeight](double date, double shownDate) { return std::isfinite(date) ? date - (date - shownDate) * blendWeight : date; };
  branches.clear();
  for (Branch* branch : all) {
    branches.push_back(branch);
    keptNodes.emplace_back(std::vector<Node*>{}, branch->birth);
    if (branch->hasNodesAll) {
      keptNodes.back().first = std::move(branch->nodes);
      branch->nodes = branch->nodesAll;
    }
    Room(keptFormedDates, branch->nodes.size());
    for (Node* node : branch->nodes) {
      keptFormedDates.push_back(node->formedAt);
      if (!IsUndef(node->shownFormedAt)) node->formedAt = static_cast<float>(blend(!IsUndef(node->historyFormedAt) ? node->historyFormedAt : node->formedAt, node->shownFormedAt));
    }
    branch->birth = branch->nodes[0]->formedAt;
  }
  FoliageLight field = foliageAt(atAge);
  size_t keptIndex = 0;
  for (size_t k = 0; k < all.size(); k++) {
    Branch* branch = all[k];
    for (Node* node : branch->nodes) node->formedAt = keptFormedDates[keptIndex++];
    if (branch->hasNodesAll) branch->nodes = std::move(keptNodes[k].first);
    branch->birth = keptNodes[k].second;
  }
  branches = live;
  return field;
}

const FoliageLight& Grower::shownField(int k) {
  if (k >= 8) return foliage;
  auto& field = shownFields[k];
  if (!field) field = fieldShown(ageYears * k / 8);
  return *field;
}

// twig clusters: the cut
std::vector<Branch*> Grower::cutClusters() {
  const std::set<const Branch*> live(branches.begin(), branches.end());
  auto arc = [](const Branch& branch) {
    double length = 0;
    for (size_t i = 1; i < branch.nodes.size(); i++) length += vector3::Len(vector3::Sub(branch.nodes[i]->position, branch.nodes[i - 1]->position));
    return length;
  };
  auto kids = [&](const Branch& branch) {
    std::vector<Branch*> k;
    for (const Child& child : branch.children)
      if (live.contains(child.branch)) k.push_back(child.branch);
    return k;
  };
  std::map<const Branch*, double> size;
  auto sizeOf = [&](auto& self, const Branch& branch) -> double {
    auto found = size.find(&branch);
    if (found != size.end()) return found->second;
    double total = arc(branch);
    for (const Branch* kid : kids(branch)) total += self(self, *kid);
    size[&branch] = total;
    return total;
  };
  std::vector<Branch*> trunks;
  for (Branch* branch : branches)
    if (!branch->parentBranch) trunks.push_back(branch);
  double maxArc = 1e-6;
  for (const Branch* trunk : trunks) maxArc = js::Max(maxArc, arc(*trunk));
  const double maxClusterSize = config.clusterSizeRatio * maxArc;
  std::vector<Branch*> roots;
  auto walk = [&](auto& self, Branch& branch) -> void {
    if (branch.order >= 1 && branch.nodes.size() >= 2 && sizeOf(sizeOf, branch) <= maxClusterSize) {
      roots.push_back(&branch);
      return;
    }
    for (Branch* kid : kids(branch)) self(self, *kid);
  };
  for (Branch* trunk : trunks) walk(walk, *trunk);
  const Vec3 side0 = vector3::Norm(vector3::Cross(upAxis, {0, 0, 1}));
  for (Branch* root : roots) {
    std::vector<Branch*> clusterBranches;
    auto collect = [&](auto& self, Branch& branch) -> void {
      branch.inCluster = true;
      branch.clusterRoot = root;
      clusterBranches.push_back(&branch);
      for (Branch* k : kids(branch)) self(self, *k);
    };
    collect(collect, *root);
    const Vec3 base = root->nodes[0]->position;
    Vec3 centroid{0, 0, 0};
    double count = 0, light = 0;
    for (const Branch* branch : clusterBranches)
      for (const Node* node : branch->nodes) {
        centroid = vector3::Add(centroid, node->position);
        light += node->occlusion;
        count++;
      }
    centroid = vector3::Sub(vector3::Scale(centroid, 1 / count), base);
    const double along = vector3::Dot(centroid, upAxis);
    const Vec3 horizontal = vector3::Sub(centroid, vector3::Scale(upAxis, along));
    const double horizontalLength = vector3::Len(horizontal);
    const Vec3 heading = horizontalLength > 1e-9 ? vector3::Scale(horizontal, 1 / horizontalLength) : side0;
    const Vec3 right = vector3::Norm(vector3::Cross(upAxis, heading));
    root->cluster = std::make_unique<ClusterDesc>(ClusterDesc{clusterBranches, sizeOf(sizeOf, *root), root->nodes[0]->radius, base, right, upAxis, heading, js::Atan2(along, horizontalLength) / (js::PI / 2),
                                                              Clamp((ageYears - root->birth) / js::Max(1, yearsToMaturity), 0, 1), light / count, root->nodes[0]->direction, root->nodes[0]->wind, root->order});
  }
  return roots;
}

RecordMark Grower::recordMark(bool isWood) const {
  RecordMark mark;
  if (isWood) {
    mark.vertexCount = wood.count;
    mark.indexCount = wood.indices.size();
  } else {
    mark.vertexCount = leaves->count;
    mark.indexCount = leaves->indices.size();
    mark.leafSetSizes = leafSetCounts();
  }
  return mark;
}
void Grower::record(Recorder& recorder, Branch* branch) const {
  if (!recording) return;
  const RecordMark now = recordMark(recorder.wood);
  if (Branch* branch = recorder.currentBranch) {
    if (!branch->record) branch->record = std::make_unique<Branch::Record>();
    (recorder.wood ? branch->record->wood : branch->record->foliage).push_back({recorder.startMark, now});
  }
  recorder.currentBranch = branch;
  if (branch) recorder.startMark = now;
}

void Grower::clustersAndTubes() {
  if (clusterContext) {
    hasClusterRoots = true;
    clusterRoots = cutClusters();
  }
  recording = (clusterContext != nullptr) && clusterContext->record;
  if (recording) {
    templateClusters = PickClusterTemplates(clusterRoots, static_cast<int>(js::Max(1, js::Round(config.clusterTemplates))));
    for (const size_t i : templateClusters) templateRoots.push_back(clusterRoots[i]);
    std::sort(templateRoots.begin(), templateRoots.end());
  }
  if (recording) {
    tubes = TubeSet{};
    tubes.years = yearsToMaturity;
    tubes.age = ageYears;
  } else
    tubes = collectTubes();
}

// when a branch's tube grows to a node of it (its point's first key); NaN: no tube there
double Grower::tubeReaches(const Branch& branch, const Node& node) const {
  const auto found = tubeNodePoints.find(&branch);
  if (found == tubeNodePoints.end()) return js::NOT_A_NUMBER;
  const std::vector<Node*>& nodes = branch.hasNodesAll ? branch.nodesAll : branch.nodes;
  const auto at = std::find(nodes.begin(), nodes.end(), &node);
  const auto nodeIndex = static_cast<size_t>(at - nodes.begin());
  if (at == nodes.end() || nodeIndex >= found->second.size()) return js::NOT_A_NUMBER;
  return tubeNodeFormed.at(&branch)[nodeIndex];
}

// a short shoot (a spur) as a tube of its own from a node of a branch's tube: its points
// formed when that point is, its radius tapering from base to tip
void Grower::addShootTube(const Branch& branch, const Node& node, const std::vector<Vec3>& path, double baseRadius, double tipRadius, double occlusion) {
  auto found = tubeNodePoints.find(&branch);
  if (recording || branch.tubeIndex < 0 || found == tubeNodePoints.end() || path.size() < 2) return;
  const std::vector<Node*>& nodes = branch.hasNodesAll ? branch.nodesAll : branch.nodes;
  const auto at = std::find(nodes.begin(), nodes.end(), &node);
  const auto nodeIndex = static_cast<size_t>(at - nodes.begin());
  if (at == nodes.end() || nodeIndex >= found->second.size()) return;
  const size_t parentPoint = found->second[nodeIndex], parentTube = static_cast<size_t>(branch.tubeIndex);
  const float formed = tubeNodeFormed.at(&branch)[nodeIndex];
  const std::vector<float> parent(tubes.points.begin() + static_cast<std::ptrdiff_t>(parentPoint * TUBE_POINT_STRIDE), tubes.points.begin() + static_cast<std::ptrdiff_t>((parentPoint + 1) * TUBE_POINT_STRIDE));
  const size_t firstPoint = tubes.points.size() / TUBE_POINT_STRIDE;
  const auto first = static_cast<float>(firstPoint);
  const Vec3 frameNormal = InitialNormal(vector3::Norm(vector3::Sub(path.back(), path.front())));
  Room(tubes.points, path.size() * TUBE_POINT_STRIDE);
  Room(tubePointNode, path.size());
  for (size_t j = 0; j < path.size(); j++) {
    const double radius = Mix(baseRadius, tipRadius, static_cast<double>(j) / static_cast<double>(path.size() - 1));
    tubePointNode.push_back(&node);
    tubes.points.insert(tubes.points.end(), {static_cast<float>(path[j][0]), static_cast<float>(path[j][1]), static_cast<float>(path[j][2]), static_cast<float>(frameNormal[0]),
                                             static_cast<float>(frameNormal[1]), static_cast<float>(frameNormal[2])});
    // (a node left out on a straight run has the point before it: the spur waits for the tip to reach its own node)
    for (int k = 0; k < TUBE_KEYS; k++) tubes.points.push_back(static_cast<float>(js::Max(parent[6 + k], formed)));
    for (int k = 0; k < TUBE_KEYS; k++) tubes.points.push_back(static_cast<float>(radius));
    // (a spur is stiff: it turns only as its node does)
    tubes.points.insert(tubes.points.end(), {static_cast<float>(occlusion), parent[6 + 2 * TUBE_KEYS + 1], 0, parent[6 + 2 * TUBE_KEYS + 3], 0});
    if (tubes.hasOcclusionKeys)
      for (const int field : TUBE_AO_K) tubes.occlusionKeys.push_back(static_cast<float>(Clamp(lightIn(shownField(field), path[j]), 0.15, 1.0)));
  }
  const float* record = &tubes.tubes[parentTube * TUBE_STRIDE];
  tubes.wind.insert(tubes.wind.end(), {0, 0});
  tubes.tubes.insert(tubes.tubes.end(), {first, static_cast<float>(path.size()), static_cast<float>(parentTube), static_cast<float>(parentPoint) - record[0], record[4], static_cast<float>(branch.order + 1),
                                         static_cast<float>(TUBE_CAP_NONE), static_cast<float>(TUBE_CAP_ROUND)});
}

// tubes: the wood as curves (PlantOutput.tubes)
TubeSet Grower::collectTubes() {
  auto shownAt = [&](double date, double shownDate) {
    const double denominator = yearsToMaturity - date + shownDate;
    return js::Max(0, denominator > 1e-9 ? shownDate * yearsToMaturity / denominator : date);
  };
  auto appear = [&](const Node& node) {
    const double date = !IsUndef(node.historyFormedAt) ? node.historyFormedAt : node.formedAt;
    return shownAt(date, !IsUndef(node.shownFormedAt) ? node.shownFormedAt : date);
  };
  std::map<const Branch*, size_t> tubeIndex;
  // the points as the output holds them (single precision), with what is read back of
  // them at full precision kept apart: each point's place and last radius key (its light,
  // the trunk's radius at breast height), and whether the tube being collected has grown old wood
  // (in blocks: a tall tree's run to millions, and a growing vector is briefly held twice)
  std::vector<double> tubeRecords, windRecords;
  BlockList<Vec3> pointPlaces;
  BlockList<double> pointOuterRadius;
  std::vector<float> pointRecords;
  auto record = [&](std::initializer_list<double> values) { Append(pointRecords, values); };
  bool tubeGrownOld = false;
  constexpr int CAP_GRID = 64;
  struct CapGrid {
    double start{}, end{};
    std::vector<double> radii;
  };
  std::map<const Branch*, CapGrid> capGrid;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  auto radiusAt = [&](const Branch& branch, int i, double atAge, const WoodRule& rule) {
    const double radius = woodRuleRadius(rule, atAge);
    auto found = capGrid.find(&branch);
    if (found == capGrid.end()) return radius;
    const CapGrid& grid = found->second;
    const double gridPosition = Clamp((atAge - grid.start) / js::Max(1e-12, grid.end - grid.start), 0, 1) * CAP_GRID, cell = js::Min(CAP_GRID - 1, js::Floor(gridPosition));
    (void)i;
    return js::Min(radius, Mix(grid.radii[static_cast<size_t>(cell)], grid.radii[static_cast<size_t>(cell) + 1], gridPosition - cell));
  };
  auto makeCap = [&](const Branch& branch, double start, double end) {
    if (branch.order == 0 || !branch.parentBranch) return;
    const double k = junctionCapOf(branch);
    std::vector<double> capRadii(CAP_GRID + 1);
    const WoodRule parentRule = woodRule(*branch.parentBranch, *nodesOf(*branch.parentBranch)[branch.parentIndex]);
    for (int cell = 0; cell <= CAP_GRID; cell++) capRadii[cell] = radiusAt(*branch.parentBranch, branch.parentIndex, start + (end - start) * cell / CAP_GRID, parentRule) * k;
    capGrid[&branch] = {start, end, std::move(capRadii)};
  };
  constexpr int S = TUBE_KEY_SAMPLES, LA_TIMES = 20;
  std::vector<double> times, radii;
  // a point's (time, radius) keys: a node's radius from when the point forms to xEnd; a
  // point not formed by xEnd holds the radius it would start with
  auto fitRadiusKeys = [&](const Branch& branch, int nodeIndex, double formedTime, double xEnd, const WoodRule& rule, double* keys) {
    if (formedTime > xEnd) {
      const double radius = radiusAt(branch, nodeIndex, xEnd, rule);
      for (int k = 0; k < TUBE_KEYS; k++) {
        keys[k] = formedTime;
        keys[TUBE_KEYS + k] = radius;
      }
      return;
    }
    times.clear();
    for (int sample = 0; sample <= S; sample++) {
      const double fraction = static_cast<double>(sample) / S;
      times.push_back(formedTime + (xEnd - formedTime) * fraction * fraction);
    }
    for (int step = 1; step < LA_TIMES; step++) {
      const double time = yearsToMaturity * step / LA_TIMES;
      if (time > formedTime && time < xEnd) times.push_back(time);
    }
    if (xEnd > formedTime)
      for (double& time : times) time = formedTime + js::Round((time - formedTime) / (xEnd - formedTime) * 255) / 255 * (xEnd - formedTime);
    std::sort(times.begin(), times.end(), [](double a, double b) { return a < b; });
    radii.resize(times.size());
    for (size_t sample = 0; sample < times.size(); sample++) radii[sample] = radiusAt(branch, nodeIndex, times[sample], rule);
    FitKeys(times, radii, keys);
  };
  const Vec3 barkColor = HexRgb(config.barkColor.view());
  auto tintOf = [&](const Branch& branch, const Node& node) -> double {
    if (branch.isAerial) return branch.isEpiphyte || branch.isStolon || branch.bareRoot == Branch::BareRoot::Pale ? 1 : (branch.bareRoot == Branch::BareRoot::Dry ? 0 : 1.0 / 3);
    const Params& settings = orderSettings(settingsOrder(branch));
    if (settings.dieback > 0.02 && branch.deadFrom > 1 && diedBack(settings, branch, node.axisFraction)) return 0;
    const double green = stemGreenShare(settings, branch, node.axisFraction);
    // a dead plant's green stem dries to the dead bark's colour
    const double live = Mix((1 + green) / 3, 0, driedStem(green));
    if (!(site.diebackShare > 0)) return live;
    // the tint runs dead bark, bark, green: a rotted foot is bark's, a dying tip turns through it to dead
    const MediumDamage damage = mediumDamage(branch, node.axisFraction);
    return Mix(Mix(live, 1.0 / 3, damage.rotted), 0, damage.dead);
  };
  auto pointAt = [&](Node* node, const Vec3& position, const double* keys, double radiusScale, double tint, double occlusion) {
    tubePointNode.push_back(node);
    pointPlaces.pushBack(position);
    record({position[0], position[1], position[2], node->normal[0], node->normal[1], node->normal[2]});
    Room(pointRecords, 2 * TUBE_KEYS + 5);
    for (int k = 0; k < TUBE_KEYS; k++) pointRecords.push_back(static_cast<float>(keys[k]));
    for (int k = 0; k < TUBE_KEYS; k++) {
      const double radius = keys[TUBE_KEYS + k] * radiusScale;
      tubeGrownOld = tubeGrownOld || radius >= config.oldWoodOnsetRadius;
      pointRecords.push_back(static_cast<float>(radius));
    }
    pointOuterRadius.pushBack(keys[2 * TUBE_KEYS - 1] * radiusScale);
    record({occlusion, tint, node->windTurn, node->windFree, 0});
  };
  auto point = [&](Node* node, const double* keys, double tint, double occlusion) { pointAt(node, node->position, keys, 1, tint, occlusion); };
  std::map<const Branch*, std::vector<size_t>>& nodePoints = tubeNodePoints;
  nodePoints.clear();
  tubeNodeFormed.clear();
  const bool isRibbed = config.crossSectionMode == CrossSection::Ribbed, isCladode = config.crossSectionMode == CrossSection::CladodeFlat;
  const bool hasPadOutline = isCladode && config.cladodeProfile > 0;
  // a ring swells the stem at each node, between shoulders; a waist narrows it midway
  // between two nodes
  const bool hasNodalRing = config.nodalRingBulge > 0.01, hasWaist = config.internodeConstriction > 0.01;
  const double ringScale = 1.0 + config.nodalRingBulge, waistScale = js::Max(0.12, 1.0 - config.internodeConstriction);
  const bool hasButtress = config.buttressCount > 0 && config.buttressReach > 0.02;
  // a polygonal stem's corners, an order's own (orders[].stemCornerCount, null the plant's)
  auto cornersOf = [&](const Branch& branch) { return branch.isAerial ? 0.0 : js::Round(orderSettings(settingsOrder(branch)).orderStemCorners); };
  std::vector<float> tubeCorners;
  // old wood's flutes, lumps and lobes under limbs, on axes grown past the onset radius
  const bool hasFlutes = js::Round(config.fluteCount) >= 2 && config.fluteDepth > 0;
  const bool hasOldWood = config.oldWoodFullRadius > 0 && (hasFlutes || config.lumpDepth > 0 || config.limbLobe > 0);
  const std::set<const Branch*> live(branches.begin(), branches.end());
  const std::vector<Branch*> list = hasTubeAxes ? tubeAxes : branches;
  // A point on a straight run is left out: one no axis or root leaves from, within STRAIGHT_RUN_TOLERANCE of its radius (half a millimetre at least) of the
  // line between the points kept either side, its radius and the time it forms within
  // STRAIGHT_RUN_TOLERANCE of the line's.
  constexpr double STRAIGHT_RUN_TOLERANCE = 0.08;
  const bool thinsStraightRuns = !hasNodalRing && !hasWaist && !hasPadOutline && !isRibbed && !isCladode;
  std::set<std::pair<const Branch*, size_t>> junctions;
  if (thinsStraightRuns) {
    for (const Branch* axis : list)
      if (axis->parentBranch) junctions.insert({axis->parentBranch, static_cast<size_t>(axis->parentIndex)});
    for (const Branch* aerialRoot : aerialRoots)
      if (aerialRoot->rootPlanIndex >= 0) junctions.insert({rootPlan[aerialRoot->rootPlanIndex].branch, static_cast<size_t>(rootPlan[aerialRoot->rootPlanIndex].nodeIndex)});
  }
  for (Branch* tubeAxis : list) {
    Branch& branch = *tubeAxis;
    if (skipCluster(branch)) continue;
    if (branch.parentBranch) {
      auto found = tubeIndex.find(branch.parentBranch);
      if (!(found != tubeIndex.end() && static_cast<size_t>(branch.parentIndex) < nodePoints[branch.parentBranch].size())) continue;
    }
    const std::vector<Node*>& nodes = nodesOf(branch);
    if (appear(*nodes[0]) > ageYears + 1e-9) continue;
    const double deathTime = !IsUndef(branch.death0) ? branch.death0 : branch.death;
    double death = std::isfinite(deathTime) ? shownAt(deathTime, branch.hasShownTime ? branch.shownTime(deathTime) : deathTime) : js::POSITIVE_INFINITY;
    const double parentFalls = branch.parentBranch ? tubeRecords[tubeIndex[branch.parentBranch] * TUBE_STRIDE + 4] : js::POSITIVE_INFINITY;
    death = js::Min(death, parentFalls);
    const double woodDeath = death; // its wood grows no more from here; it falls at `death`
    const auto first = static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE;
    tubeGrownOld = false;
    std::optional<double> inheritedOcclusion;
    if (static_cast<unsigned int>(live.contains(&branch)) == 0u)
      inheritedOcclusion = branch.parentBranch ? pointRecords[nodePoints[branch.parentBranch][static_cast<size_t>(branch.parentIndex)] * TUBE_POINT_STRIDE + 6 + 2 * TUBE_KEYS] : 1;
    const double xEnd = js::Max(appear(*nodes[0]), js::Min(ageYears, woodDeath));
    makeCap(branch, appear(*nodes[0]), xEnd);
    if (branch.diedShaded && config.deadBranchYears > 0 && std::isfinite(woodDeath)) {
      const double baseDiameterCm = radiusAt(branch, 0, xEnd, woodRule(branch, *nodes[0])) * 200;
      branch.deadStandYears = static_cast<float>(config.deadBranchYears * baseDiameterCm);
      death = js::Min(woodDeath + branch.deadStandYears, parentFalls);
    }
    const bool standsDead = woodDeath <= ageYears && death > ageYears;
    size_t liveNodeCount = 0;
    if (!inheritedOcclusion)
      while (liveNodeCount < branch.nodes.size() && branch.nodes[liveNodeCount] == nodes[liveNodeCount]) liveNodeCount++;
    double appearTime = 0, previousTint = 0, previousOcclusion = 0;
    WoodRule previousRule{};
    // the last point kept and the nodes left out since: (index, time formed, radius at xEnd)
    struct RunNode {
      size_t index;
      double formed, radius;
    };
    RunNode keptNode{};
    std::vector<RunNode> leftOut;
    auto onStraightRun = [&](const RunNode& candidate, const RunNode& next) {
      const Vec3& from = nodes[keptNode.index]->position;
      const Vec3 run = vector3::Sub(nodes[next.index]->position, from);
      const double runSquared = vector3::Dot(run, run);
      if (!(runSquared > 1e-12)) return false;
      auto fits = [&](const RunNode& runNode) {
        const Vec3 offset = vector3::Sub(nodes[runNode.index]->position, from);
        const double along = vector3::Dot(offset, run) / runSquared;
        if (!(along > 0 && along < 1)) return false;
        const double off = vector3::Len(vector3::Sub(offset, vector3::Scale(run, along)));
        return off <= js::Max(0.0005, STRAIGHT_RUN_TOLERANCE * runNode.radius) &&
               js::Abs(runNode.radius - Mix(keptNode.radius, next.radius, along)) <= STRAIGHT_RUN_TOLERANCE * runNode.radius &&
               js::Abs(runNode.formed - Mix(keptNode.formed, next.formed, along)) <= STRAIGHT_RUN_TOLERANCE * js::Max(1e-9, next.formed - keptNode.formed);
      };
      for (const RunNode& runNode : leftOut)
        if (!fits(runNode)) return false;
      return fits(candidate);
    };
    for (size_t i = 0; i < nodes.size(); i++) {
      Node* node = nodes[i];
      const double previousAppearTime = appearTime;
      appearTime = js::Max(appearTime, appear(*node));
      double keys[2 * TUBE_KEYS];
      const WoodRule rule = woodRule(branch, *node);
      const double tint = standsDead ? 0 : tintOf(branch, *node), occlusion = inheritedOcclusion.value_or(nodes[std::min(i, liveNodeCount > 0 ? liveNodeCount - 1 : 0)]->occlusion);
      tubeNodeFormed[&branch].push_back(static_cast<float>(appearTime));
      if (thinsStraightRuns) {
        const RunNode runNode{i, appearTime, radiusAt(branch, static_cast<int>(i), xEnd, rule)};
        bool leaveOut = i > 0 && i + 1 < nodes.size() && tint == previousTint && static_cast<unsigned int>(junctions.contains({&branch, i})) == 0u;
        if (leaveOut) {
          const double nextFormed = js::Max(appearTime, appear(*nodes[i + 1]));
          leaveOut = nextFormed <= xEnd && onStraightRun(runNode, {i + 1, nextFormed, radiusAt(branch, static_cast<int>(i) + 1, xEnd, woodRule(branch, *nodes[i + 1]))});
        }
        if (leaveOut) {
          leftOut.push_back(runNode);
          nodePoints[&branch].push_back(pointRecords.size() / TUBE_POINT_STRIDE - 1);
          continue;
        }
        keptNode = runNode;
        leftOut.clear();
      }
      // the radius profile along a ribbed or flat stem, its node rings and its waists
      double radiusScale = 1;
      if ((isRibbed || isCladode) && branch.order > 0 && i == 0) radiusScale = 1 - config.jointConstriction;
      if (isCladode) radiusScale *= cladodeScale(node->axisFraction / js::Max(1e-6, nodes.back()->axisFraction));
      if (drying.stem > 0 && !branch.isAerial) radiusScale *= 1 - DRIED_STEM_THINNING * driedStem(stemGreenShare(orderSettings(settingsOrder(branch)), branch, node->axisFraction));
      if (hasWaist && i > 0) {
        // the waist forms as the tip passes it, halfway in time from the node below to this one
        const double waistFormed = (previousAppearTime + appearTime) / 2;
        double waistKeys[2 * TUBE_KEYS];
        fitRadiusKeys(branch, static_cast<int>(i) - 1, waistFormed, xEnd, previousRule, waistKeys);
        pointAt(nodes[i - 1], vector3::Lerp(nodes[i - 1]->position, node->position, 0.5), waistKeys, radiusScale * waistScale, previousTint, previousOcclusion);
        if (waistFormed > xEnd) break;
      }
      if (hasPadOutline && i > 0) {
        // the pad's curved outline between nodes, and its round end
        double outlineKeys[2 * TUBE_KEYS];
        fitRadiusKeys(branch, static_cast<int>(i) - 1, previousAppearTime, xEnd, previousRule, outlineKeys);
        const double padEnd = js::Max(1e-6, nodes.back()->axisFraction);
        auto outlinePoint = [&](double along) {
          pointAt(nodes[i - 1], vector3::Lerp(nodes[i - 1]->position, node->position, along), outlineKeys, cladodeScale(Mix(nodes[i - 1]->axisFraction, node->axisFraction, along) / padEnd), previousTint, previousOcclusion);
        };
        if (i + 1 < nodes.size())
          outlinePoint(0.5);
        else
          for (const double along : PAD_END_POINTS) outlinePoint(along);
      }
      fitRadiusKeys(branch, static_cast<int>(i), appearTime, xEnd, rule, keys);
      // an axis carried on past a fork starts as thick as its parent ends
      if (i == 0 && branch.carriesAxis && branch.parentBranch) {
        const size_t parentRecord = nodePoints[branch.parentBranch][static_cast<size_t>(branch.parentIndex)] * TUBE_POINT_STRIDE + 6;
        for (int k = 0; k < 2 * TUBE_KEYS; k++) keys[k] = pointRecords[parentRecord + static_cast<size_t>(k)];
      }
      previousRule = rule;
      previousTint = tint;
      previousOcclusion = occlusion;
      if (hasNodalRing && i > 0 && i + 1 < nodes.size()) {
        pointAt(node, vector3::Lerp(nodes[i - 1]->position, node->position, 0.88), keys, radiusScale, tint, occlusion);
        nodePoints[&branch].push_back(pointRecords.size() / TUBE_POINT_STRIDE);
        pointAt(node, node->position, keys, radiusScale * ringScale, tint, occlusion);
        pointAt(node, vector3::Lerp(node->position, nodes[i + 1]->position, 0.12), keys, radiusScale, tint, occlusion);
      } else {
        nodePoints[&branch].push_back(pointRecords.size() / TUBE_POINT_STRIDE);
        pointAt(node, node->position, keys, radiusScale, tint, occlusion);
      }
      if (appearTime > xEnd) break;
    }
    tubeIndex[&branch] = tubeRecords.size() / TUBE_STRIDE;
    branch.tubeIndex = static_cast<int>(tubeRecords.size() / TUBE_STRIDE);
    const double parentPoint = branch.parentBranch ? static_cast<double>(nodePoints[branch.parentBranch][static_cast<size_t>(branch.parentIndex)]) - tubeRecords[tubeIndex[branch.parentBranch] * TUBE_STRIDE] : 0;
    bool grownOld = false;
    if (hasOldWood) grownOld = tubeGrownOld;
    const double corners = cornersOf(branch) >= 3 ? js::Min(cornersOf(branch), 255.0) : 0;
    const bool profiled = isRibbed || isCladode || (hasButtress && branch.order == 0) || grownOld || corners > 0;
    tubeCorners.resize(tubeRecords.size() / TUBE_STRIDE, 0);
    tubeCorners.push_back(static_cast<float>(corners));
    windRecords.insert(windRecords.end(), {branch.windFrequency, std::fmod(branch.seed, WIND_PHASE_STEPS) / WIND_PHASE_STEPS * 2 * js::PI});
    // (a stem whose foot stands above the soil line, as a creeping stem's held off the ground,
    // rounded there: its open end would show)
    const auto startCap = static_cast<double>(!branch.parentBranch && soilHeightOf(nodes[0]->position) > 0 ? TUBE_CAP_ROUND : TUBE_CAP_NONE);
    tubeRecords.insert(tubeRecords.end(), {first, static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE - first, branch.parentBranch ? static_cast<double>(tubeIndex[branch.parentBranch]) : -1,
                                           parentPoint, death, static_cast<double>(branch.order), startCap, static_cast<double>(TUBE_CAP_ROUND | (profiled ? TUBE_PROFILED : 0))});
  }
  for (Branch* aerialRoot : aerialRoots) {
    const RootPlan* origin = aerialRoot->rootPlanIndex >= 0 ? &rootPlan[aerialRoot->rootPlanIndex] : nullptr;
    double parentTube = -1, originPoint = 0;
    if (origin) {
      auto found = tubeIndex.find(origin->branch);
      if (found == tubeIndex.end() || static_cast<size_t>(origin->nodeIndex) >= nodePoints[origin->branch].size()) continue;
      parentTube = static_cast<double>(found->second);
      originPoint = static_cast<double>(nodePoints[origin->branch][static_cast<size_t>(origin->nodeIndex)]) - tubeRecords[found->second * TUBE_STRIDE];
    } else if (aerialRoot->rootStem) {
      // (a lateral root: from its stem's base, so it joins the stem as a branch does)
      auto found = tubeIndex.find(aerialRoot->rootStem);
      if (found != tubeIndex.end()) parentTube = static_cast<double>(found->second);
    }
    // roots.belowGround false: a root in soil ends at the first point under the surface by
    // more than its radius, and one that starts there is left out
    size_t shownNodes = aerialRoot->nodes.size();
    if (!config.rootsBelowGround && !aerialRoot->isStolon && !aerialRoot->isRhizome && !bareRootForm()) {
      size_t buried = 0;
      while (buried < shownNodes && !(soilHeightOf(aerialRoot->nodes[buried]->position) < -aerialRoot->nodes[buried]->radius)) buried++;
      if (buried == 0) continue;
      shownNodes = std::min(shownNodes, buried + 1);
    }
    const auto first = static_cast<double>(pointRecords.size()) / TUBE_POINT_STRIDE;
    auto thick = [&](double atAge) { return Mix(0.4, 1, Clamp((atAge - aerialRoot->rootStart) / js::Max(1e-6, yearsToMaturity - aerialRoot->rootStart), 0, 1)); };
    for (size_t nodeIndex = 0; nodeIndex < shownNodes; nodeIndex++) {
      Node* node = aerialRoot->nodes[nodeIndex];
      const double appearTime = js::Min(ageYears, rootOf(*node).arrivalTime), k = 1 / aerialRoot->thicknessScale, thinRadius = rootOf(*node).unthickenedRadius * k, pillarRadius = node->radius * k;
      const double anchorTime = ageYears > appearTime ? appearTime + js::Round((js::Max(appearTime, aerialRoot->anchoredAt) - appearTime) / (ageYears - appearTime) * 255) / 255 * (ageYears - appearTime) : appearTime;
      double keys[2 * TUBE_KEYS];
      if (aerialRoot->collarStem && ageYears > appearTime) {
        // as thick a share of its stem's collar at every age as at this one
        const Branch& stem = *aerialRoot->collarStem;
        const double shareOfCollar = node->radius / woodRadius(stem, *stem.nodes[0], ageYears);
        std::vector<double> times, radii;
        for (int sample = 0; sample <= COLLAR_SAMPLES; sample++) {
          times.push_back(Mix(appearTime, ageYears, static_cast<double>(sample) / COLLAR_SAMPLES));
          radii.push_back(shareOfCollar * woodRadius(stem, *stem.nodes[0], times.back()));
        }
        FitKeys(times, radii, keys);
        point(node, keys, tintOf(*aerialRoot, *node), node->occlusion);
        continue;
      }
      std::vector<std::array<double, 2>> radiusKeys;
      if (anchorTime < ageYears)
        radiusKeys = {{appearTime, (anchorTime > appearTime ? thinRadius : pillarRadius) * thick(appearTime)}, {anchorTime, thinRadius * thick(anchorTime)}, {anchorTime, pillarRadius * thick(anchorTime)}, {ageYears, node->radius}};
      else
        radiusKeys = {{appearTime, thinRadius * thick(appearTime)}, {ageYears, node->radius}};
      while (radiusKeys.size() < TUBE_KEYS) radiusKeys.push_back(radiusKeys.back());
      for (int key = 0; key < TUBE_KEYS; key++) {
        keys[key] = radiusKeys[key][0];
        keys[TUBE_KEYS + key] = radiusKeys[key][1];
      }
      point(node, keys, tintOf(*aerialRoot, *node), node->occlusion);
    }
    windRecords.insert(windRecords.end(), {0, 0});
    // (a rhizome a stem with both ends rounded: its base may lie on the ground)
    const auto startCap = static_cast<double>(aerialRoot->isRhizome ? TUBE_CAP_ROUND : TUBE_CAP_NONE);
    const auto endCap = static_cast<double>(aerialRoot->isRhizome ? TUBE_CAP_ROUND : TUBE_CAP_ROUND | TUBE_ROOT);
    tubeRecords.insert(tubeRecords.end(), {first, static_cast<double>(shownNodes), parentTube, originPoint,
                                           parentTube >= 0 ? tubeRecords[static_cast<size_t>(parentTube) * TUBE_STRIDE + 4] : js::POSITIVE_INFINITY, static_cast<double>(aerialRoot->order),
                                           startCap, endCap});
  }
  TubeSet out;
  if (hasFoliageAt && ageYears > 0) {
    const size_t pointCount = pointRecords.size() / TUBE_POINT_STRIDE;
    out.hasOcclusionKeys = true;
    out.occlusionKeys.assign(pointCount * 4, 0.0f);
    for (int fieldIndex = 0; fieldIndex < 4; fieldIndex++) {
      const FoliageLight& field = shownField(TUBE_AO_K[fieldIndex]);
      for (size_t j = 0; j < pointCount; j++) {
        out.occlusionKeys[j * 4 + fieldIndex] = static_cast<float>(Clamp(lightIn(field, pointPlaces[j]), 0.15, 1.0));
      }
    }
  }
  out.tubes.assign(tubeRecords.begin(), tubeRecords.end());
  out.points = std::move(pointRecords);
  out.wind.assign(windRecords.begin(), windRecords.end());
  out.years = yearsToMaturity;
  out.age = ageYears;
  out.junctionSwell = config.branchCollar + JUNCTION_FILLET * config.junctionBlend;
  out.rootJunctionSwell = JUNCTION_FILLET * config.junctionBlend;
  out.barkRidge = config.branchBarkRidge;
  out.collarWrinkles = config.collarWrinkles;
  if (isRibbed) {
    out.ribCount = js::Round(config.ribCount);
    out.ribDepth = config.ribDepth;
  }
  if (isCladode) {
    out.padWidth = config.cladodeWidth;
    out.padThickness = config.cladodeThickness;
    padAxes(0); // (finds the thinnest shoot's radius)
    const double thinnestShoot = minShootRadius.value_or(0);
    out.padRadius = std::isfinite(thinnestShoot) ? thinnestShoot : 0;
  }
  if (hasButtress) {
    out.buttressCount = js::Round(config.buttressCount);
    out.buttressReach = config.buttressReach;
  }
  tubeCorners.resize(tubeRecords.size() / TUBE_STRIDE, 0);
  if (std::any_of(tubeCorners.begin(), tubeCorners.end(), [](float corners) { return corners > 0; })) {
    out.tubeCorners = std::move(tubeCorners);
    out.cornerRounding = Clamp(config.stemCornerRounding, 0, 1);
    if (config.stemCornerRoundRadius > 0) {
      out.cornerRoundRadius[0] = config.stemCornerRoundRadius / 2;
      out.cornerRoundRadius[1] = config.stemCornerRoundRadius;
    }
  }
  if (hasOldWood) {
    // the trunk's radius at breast height (1.3 m up it, or a quarter of a shorter one's length): the
    // scale of the flutes' twist and the lumps' length
    double breastRadius = 0;
    auto gap = [&](size_t a, size_t b) {
      const Vec3& from = pointPlaces[a];
      const Vec3& to = pointPlaces[b];
      return js::Hypot(to[0] - from[0], to[1] - from[1], to[2] - from[2]);
    };
    for (size_t tube = 0; tube < tubeRecords.size() / TUBE_STRIDE; tube++) {
      const double* record = &tubeRecords[tube * TUBE_STRIDE];
      if (record[5] != 0 || (static_cast<int>(record[7]) & TUBE_ROOT) != 0 || record[1] < 1) continue;
      const auto first = static_cast<size_t>(record[0]), count = static_cast<size_t>(record[1]);
      double length = 0;
      for (size_t j = first + 1; j < first + count; j++) length += gap(j - 1, j);
      const double height = js::Min(1.3, length / 4);
      double along = 0;
      size_t j = first;
      while (j + 1 < first + count && along < height) {
        along += gap(j, j + 1);
        j++;
      }
      breastRadius = js::Max(breastRadius, pointOuterRadius[j]);
    }
    breastRadius = js::Max(breastRadius, config.oldWoodOnsetRadius);
    if (hasFlutes) {
      out.fluteCount = js::Round(config.fluteCount);
      out.fluteDepth = config.fluteDepth;
      out.fluteTwist = js::Tan(DegreesToRadians(config.fluteTwist)) / breastRadius;
    }
    out.lumpDepth = config.lumpDepth;
    out.lumpLength = config.lumpLength * breastRadius;
    out.limbLobe = config.limbLobe;
    out.limbLobeLength = config.limbLobeLength;
    out.oldWoodOnset = config.oldWoodOnsetRadius;
    out.oldWoodFull = js::Max(config.oldWoodFullRadius, config.oldWoodOnsetRadius * 1.01);
  }
  if (!IsNull(config.shootDieDownTime)) out.dieDown = {config.shootDieDownTime, config.shootDieDownTime + SHOOT_DIE_DOWN_SPAN};
  out.tintColors = {HexRgb(config.deadBarkColor.view()), barkColor, HexRgb(config.stemGreenColor.view()), paleRootColor()};
  return out;
}

} // namespace verdant
