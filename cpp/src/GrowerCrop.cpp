// PASS 6, the crop's weight, and finish(). Every hanging fruit at full size pulls down with
// m g at its place; each segment bends by its moment over the beam's stiffness and every
// point beyond turns with it. The set past crops left is built into the shape; the further
// move under the full crop is kept (lo) for the live bend.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

namespace verdant {

namespace {

constexpr double CROP_SET_MAX = 0.5, CROP_SET_YEARS = 3;
constexpr int LEAF_INST_STRIDE = 22;

// motion after a turn d (axis times angle, radians) about x
Rigid TurnAbout(const Rigid& motion, const Vec3& turn, const Vec3& pivot) {
  const double angle = vector3::Len(turn);
  if (angle < 1e-12) return motion;
  const Vec3 k = vector3::Scale(turn, 1 / angle);
  const double cosine = js::Cos(angle), sine = js::Sin(angle), versine = 1 - cosine;
  const Mat3 turnRotation = {cosine + k[0] * k[0] * versine, k[0] * k[1] * versine - k[2] * sine, k[0] * k[2] * versine + k[1] * sine,
                             k[1] * k[0] * versine + k[2] * sine, cosine + k[1] * k[1] * versine, k[1] * k[2] * versine - k[0] * sine,
                             k[2] * k[0] * versine - k[1] * sine, k[2] * k[1] * versine + k[0] * sine, cosine + k[2] * k[2] * versine};
  const Mat3& rotation = motion.rotation;
  Rigid out;
  for (int row = 0; row < 3; row++)
    for (int column = 0; column < 3; column++)
      out.rotation[size_t(row * 3 + column)] = rotation[size_t(row * 3)] * turnRotation[size_t(column)] + rotation[size_t(row * 3 + 1)] * turnRotation[size_t(3 + column)] + rotation[size_t(row * 3 + 2)] * turnRotation[size_t(6 + column)];
  const Vec3 pivotOffset = vector3::Sub(pivot, ApplyRotation(turnRotation, pivot));
  out.translation = vector3::Add(ApplyRotation(rotation, pivotOffset), motion.translation);
  return out;
}

// where a point lies along a branch: its segment's two nodes and the share between
struct SegmentPoint {
  const Node* startNode = nullptr;
  const Node* endNode = nullptr;
  double fraction = 0;
  int j = -1; // -1: none
  bool edge = false;
};

} // namespace

std::array<double, 4> LeafSeasonKeys(const Params& config) {
  // (full summer colour by the time autumn's starts)
  return {0, js::Min(config.leafAutumnTime * (1 / 2.2) / 0.42, config.leafAutumnTime), config.leafAutumnTime, config.leafAutumnTime + Grower::LEAF_AUTUMN_SPAN};
}

void Grower::cropBend() {
  if (loads.empty() || !(config.gravity > 0)) return;
  // the fruit's force and moment about the origin at each node
  struct ForceMoment {
    Vec3 moment{}, force{};
  };
  std::map<const void*, ForceMoment> fruitAt;
  for (const Load& load : loads) {
    const Carrier& car = cars[size_t(load.car)];
    const Vec3 force = vector3::Scale(gravityDirection, load.mass * config.gravity);
    const void* key = car.hasAt ? static_cast<const void*>(car.node) : car.node ? static_cast<const void*>(car.node)
                                                                                : static_cast<const void*>(car.branch);
    ForceMoment& fruitSum = fruitAt[key];
    fruitSum.moment = vector3::Add(fruitSum.moment, vector3::Cross(load.position, force));
    fruitSum.force = vector3::Add(fruitSum.force, force);
  }
  // each axis's sums from each node out (the fruit beyond it, on it and on its axes)
  struct Sums {
    std::vector<Vec3> moments, forces;
  };
  std::map<const Branch*, Sums> sums;
  const std::set<const Branch*> live(branches.begin(), branches.end());
  for (size_t branchIndex = branches.size(); branchIndex-- > 0;) {
    const Branch* branch = branches[branchIndex];
    const int nodeCount = static_cast<int>(branch->nodes.size());
    Sums axisSums{std::vector<Vec3>(size_t(nodeCount)), std::vector<Vec3>(size_t(nodeCount))};
    std::map<int, ForceMoment> kids;
    for (const Child& child : branch->children) {
      if (!live.contains(child.branch)) continue;
      auto childSums = sums.find(child.branch);
      if (childSums == sums.end()) continue;
      const int i = static_cast<int>(js::Min(nodeCount - 1, child.nodeIndex));
      ForceMoment& kidSum = kids[i];
      kidSum.moment = vector3::Add(kidSum.moment, childSums->second.moments[0]);
      kidSum.force = vector3::Add(kidSum.force, childSums->second.forces[0]);
    }
    Vec3 momentSum{}, forceSum{};
    for (int i = nodeCount - 1; i >= 0; i--) {
      auto fruitHere = fruitAt.find(branch->nodes[size_t(i)]);
      auto kidsHere = kids.find(i);
      if (fruitHere != fruitAt.end()) {
        momentSum = vector3::Add(momentSum, fruitHere->second.moment);
        forceSum = vector3::Add(forceSum, fruitHere->second.force);
      }
      if (kidsHere != kids.end()) {
        momentSum = vector3::Add(momentSum, kidsHere->second.moment);
        forceSum = vector3::Add(forceSum, kidsHere->second.force);
      }
      axisSums.moments[size_t(i)] = momentSum;
      axisSums.forces[size_t(i)] = forceSum;
    }
    sums[branch] = std::move(axisSums);
  }
  // the share of each segment's turn the past crops set in its wood
  auto setShare = [&](const Node* node) {
    const double loadedYears = js::Max(0, ageYears - js::Max(js::OrElse(node->formedAt, 0), 0.45 * yearsToMaturity));
    return CROP_SET_MAX * (1 - js::Exp(-loadedYears / CROP_SET_YEARS));
  };
  const Rigid identity;
  double maxTurn = 0;
  for (Branch* branch : branches) {
    const Params& settings = orderSettings(settingsOrder(*branch));
    const double elasticModulus = js::Max(1e6, settings.stemModulusGPa * 1e9 * gravimorphStiffness);
    const Sums& axisSums = sums[branch];
    Vec3 summedTurn{};
    Rigid fullMotion = identity, permanentMotion = identity;
    if (branch->parentBranch && branch->parentBranch->nodes[size_t(branch->parentIndex)]->hasCropMotion) {
      const Node* parentNode = branch->parentBranch->nodes[size_t(branch->parentIndex)];
      summedTurn = parentNode->cropTurn;
      fullMotion = parentNode->fullCropMotion;
      permanentMotion = parentNode->setCropMotion;
    }
    for (size_t i = 0; i < branch->nodes.size(); i++) {
      Node* node = branch->nodes[i];
      if (node->supported) {
        summedTurn = {0, 0, 0};
        fullMotion = identity;
        permanentMotion = identity;
      }
      node->hasCropMotion = true;
      node->fullCropMotion = fullMotion;
      node->setCropMotion = permanentMotion;
      node->cropTurn = summedTurn;
      if (i + 1 >= branch->nodes.size()) break;
      // the segment to the next node carries everything from that node on
      const Vec3 position = node->position, moment = vector3::Sub(axisSums.moments[i + 1], vector3::Cross(position, axisSums.forces[i + 1]));
      const Vec3 bendingMoment = vector3::Sub(moment, vector3::Scale(node->direction, vector3::Dot(moment, node->direction))); // twist left out
      const double radius = js::Max(1e-4, node->radius), segmentLength = vector3::Len(vector3::Sub(branch->nodes[i + 1]->position, position));
      Vec3 turn = vector3::Scale(bendingMoment, segmentLength / (elasticModulus * js::PI * radius * radius * radius * radius / 4));
      const double now = vector3::Len(summedTurn), turnLength = vector3::Len(turn);
      if (now + turnLength > 0.6) turn = vector3::Scale(turn, js::Max(0, 0.6 - now) / js::Max(1e-12, turnLength));
      summedTurn = vector3::Add(summedTurn, turn);
      const double share = setShare(node);
      permanentMotion = TurnAbout(permanentMotion, vector3::Scale(turn, share), position);
      fullMotion = TurnAbout(fullMotion, vector3::Scale(turn, 1 + share), position);
      maxTurn = js::Max(maxTurn, vector3::Len(summedTurn));
    }
  }
  hasLoadBend = true;
  cropMaxTurn = maxTurn;

  // A point along a branch moves as the wood there does: between its segment's two
  // nodes' moves by where it lies along it. A carrier node stands for its branch near it.
  struct NodeLocation {
    const Branch* branch;
    int i;
  };
  std::map<const Node*, NodeLocation> nodeAt;
  for (const Branch* branch : branches)
    for (size_t i = 0; i < branch->nodes.size(); i++) nodeAt[branch->nodes[i]] = {branch, static_cast<int>(i)};
  auto alongBranch = [&](const Branch* branch, int fromIndex, int toIndex, const Vec3& point) -> std::optional<SegmentPoint> {
    const std::vector<Node*>& nodes = branch->nodes;
    const int nodeCount = static_cast<int>(nodes.size());
    if (nodeCount < 2) return SegmentPoint{nodes[0], nodes[0], 0, -1, false};
    std::optional<SegmentPoint> best;
    double bestSquaredDistance = js::POSITIVE_INFINITY;
    int bestIndex = -1;
    const int startIndex = static_cast<int>(js::Max(0, fromIndex)), endIndex = static_cast<int>(js::Min(nodeCount - 1, toIndex));
    for (int j = startIndex; j < endIndex; j++) {
      const Vec3& startPosition = nodes[size_t(j)]->position;
      const Vec3& endPosition = nodes[size_t(j + 1)]->position;
      const double edgeX = endPosition[0] - startPosition[0], edgeY = endPosition[1] - startPosition[1], edgeZ = endPosition[2] - startPosition[2];
      const double edgeLengthSquared = edgeX * edgeX + edgeY * edgeY + edgeZ * edgeZ, offsetX = point[0] - startPosition[0], offsetY = point[1] - startPosition[1], offsetZ = point[2] - startPosition[2];
      const double fraction = edgeLengthSquared > 0 ? Clamp((offsetX * edgeX + offsetY * edgeY + offsetZ * edgeZ) / edgeLengthSquared, 0, 1) : 0;
      const double gapX = offsetX - edgeX * fraction, gapY = offsetY - edgeY * fraction, gapZ = offsetZ - edgeZ * fraction, squaredDistance = gapX * gapX + gapY * gapY + gapZ * gapZ;
      if (squaredDistance < bestSquaredDistance) {
        bestSquaredDistance = squaredDistance;
        bestIndex = j;
        best = SegmentPoint{nodes[size_t(j)], nodes[size_t(j + 1)], fraction, -1, false};
      }
    }
    if (best) {
      best->j = bestIndex;
      best->edge = (bestIndex == startIndex && best->fraction == 0 && startIndex > 0) || (bestIndex == endIndex - 1 && best->fraction == 1 && endIndex < nodeCount - 1);
    }
    return best;
  };
  // foliage on a branch: looked for first near the last one's segment, and along the whole
  // branch when that lands on the window's edge
  std::map<const Branch*, int> lastSegment;
  auto onBranch = [&](const Branch* branch, const Vec3& point) -> std::optional<SegmentPoint> {
    auto lastFound = lastSegment.find(branch);
    std::optional<SegmentPoint> segment;
    if (lastFound != lastSegment.end()) segment = alongBranch(branch, lastFound->second - 2, lastFound->second + 3, point);
    if (!segment || segment->edge) segment = alongBranch(branch, 0, static_cast<int>(branch->nodes.size()), point);
    if (segment) {
      if (segment->j >= 0)
        lastSegment[branch] = segment->j;
      else
        lastSegment.erase(branch);
    }
    return segment;
  };
  // stops where its path meets the ground, or the floor
  auto held = [&](const Vec3& start, const Vec3& end, double floor) -> Vec3 {
    const double startHeight = heightOf(start), endHeight = heightOf(end);
    return endHeight < floor && startHeight >= floor ? vector3::Add(start, vector3::Scale(vector3::Sub(end, start), (startHeight - floor) / (startHeight - endHeight))) : end;
  };
  struct Bend {
    Vec3 setPosition, cropOffset;
  };
  auto bendOf = [&](int32_t carId, const Vec3& point, double floor) -> std::optional<Bend> {
    if (carId < 0) return std::nullopt;
    const Carrier& car = cars[size_t(carId)];
    std::optional<SegmentPoint> segment;
    if (car.hasAt) {
      if (car.node->hasCropMotion) segment = SegmentPoint{car.node, car.node, 0, -1, false};
    } else if (car.branch)
      segment = onBranch(car.branch, point);
    else {
      auto nodeFound = nodeAt.find(car.node);
      if (nodeFound != nodeAt.end()) segment = alongBranch(nodeFound->second.branch, nodeFound->second.i - 1, nodeFound->second.i + 1, point);
    }
    if (!segment || !segment->startNode->hasCropMotion) return std::nullopt;
    const Vec3 anchor = car.hasAt ? car.basePoint : point;
    const double anchorX = anchor[0], anchorY = anchor[1], anchorZ = anchor[2], endWeight = segment->fraction, startWeight = 1 - endWeight;
    auto moved = [&](const Rigid& startMotion, const Rigid& endMotion) -> Vec3 {
      const Mat3 &startRotation = startMotion.rotation, &endRotation = endMotion.rotation;
      const Vec3 &startTranslation = startMotion.translation, &endTranslation = endMotion.translation;
      return {point[0] + startWeight * (startRotation[0] * anchorX + startRotation[1] * anchorY + startRotation[2] * anchorZ + startTranslation[0]) + endWeight * (endRotation[0] * anchorX + endRotation[1] * anchorY + endRotation[2] * anchorZ + endTranslation[0]) - anchorX,
              point[1] + startWeight * (startRotation[3] * anchorX + startRotation[4] * anchorY + startRotation[5] * anchorZ + startTranslation[1]) + endWeight * (endRotation[3] * anchorX + endRotation[4] * anchorY + endRotation[5] * anchorZ + endTranslation[1]) - anchorY,
              point[2] + startWeight * (startRotation[6] * anchorX + startRotation[7] * anchorY + startRotation[8] * anchorZ + startTranslation[2]) + endWeight * (endRotation[6] * anchorX + endRotation[7] * anchorY + endRotation[8] * anchorZ + endTranslation[2]) - anchorZ};
    };
    const Vec3 setPosition = held(point, moved(segment->startNode->setCropMotion, segment->endNode->setCropMotion), floor), fullPosition = held(point, moved(segment->startNode->fullCropMotion, segment->endNode->fullCropMotion), floor);
    return Bend{setPosition, {fullPosition[0] - setPosition[0], fullPosition[1] - setPosition[1], fullPosition[2] - setPosition[2]}};
  };
  auto vectorAt = [](const std::vector<double>& values, uint32_t vertex) { return Vec3{values[vertex * 3], values[vertex * 3 + 1], values[vertex * 3 + 2]}; };

  // the meshes: every vertex by its carrier (a growth origin by its own place)
  for (MeshBuffer* mesh : {&wood, leaves, reproduction}) {
    const std::vector<MeshBuffer::CarrierRun>& runs = mesh->carRuns;
    std::vector<double> offsets(size_t(mesh->count) * 3, 0.0);
    for (size_t runIndex = 0; runIndex < runs.size(); runIndex++) {
      const uint32_t end = runIndex + 1 < runs.size() ? runs[runIndex + 1].firstVertex : mesh->count;
      if (runs[runIndex].car < 0) continue;
      for (uint32_t vertex = runs[runIndex].firstVertex; vertex < end; vertex++) {
        const auto bend = bendOf(runs[runIndex].car, vectorAt(mesh->positions, vertex), 0);
        const auto originBend = mesh->hasOrigins ? bendOf(runs[runIndex].car, vectorAt(mesh->origins, vertex), 0) : std::nullopt;
        if (bend)
          for (int axis = 0; axis < 3; axis++) {
            mesh->positions[vertex * 3 + axis] = bend->setPosition[size_t(axis)];
            offsets[vertex * 3 + axis] = bend->cropOffset[size_t(axis)];
          }
        if (originBend)
          for (int axis = 0; axis < 3; axis++) mesh->origins[vertex * 3 + axis] = originBend->setPosition[size_t(axis)];
      }
    }
    mesh->cropOffsets = std::move(offsets);
    mesh->hasCropOffsets = true;
  }
  // the tubes: a point moves as its node
  {
    std::vector<float>& points = tubes.points;
    std::vector<float> offsets(tubePointNode.size() * 3, 0.0f);
    bool any = false;
    auto apply = [](const Rigid& motion, const Vec3& point) -> Vec3 {
      return {motion.rotation[0] * point[0] + motion.rotation[1] * point[1] + motion.rotation[2] * point[2] + motion.translation[0], motion.rotation[3] * point[0] + motion.rotation[4] * point[1] + motion.rotation[5] * point[2] + motion.translation[1],
              motion.rotation[6] * point[0] + motion.rotation[7] * point[1] + motion.rotation[8] * point[2] + motion.translation[2]};
    };
    for (size_t j = 0; j < tubePointNode.size(); j++) {
      const Node* node = tubePointNode[j];
      if (!node || !node->hasCropMotion) continue;
      const size_t pointStart = j * TUBE_POINT_STRIDE;
      const Vec3 position{points[pointStart], points[pointStart + 1], points[pointStart + 2]}, normal{points[pointStart + 3], points[pointStart + 4], points[pointStart + 5]};
      const Vec3 setPosition = held(position, apply(node->setCropMotion, position), 0), fullPosition = held(position, apply(node->fullCropMotion, position), 0);
      const Mat3& rotation = node->setCropMotion.rotation;
      const Vec3 rotatedNormal = vector3::Norm({rotation[0] * normal[0] + rotation[1] * normal[1] + rotation[2] * normal[2], rotation[3] * normal[0] + rotation[4] * normal[1] + rotation[5] * normal[2], rotation[6] * normal[0] + rotation[7] * normal[1] + rotation[8] * normal[2]});
      for (size_t axis = 0; axis < 3; axis++) {
        points[pointStart + axis] = static_cast<float>(setPosition[axis]);
        points[pointStart + 3 + axis] = static_cast<float>(rotatedNormal[axis]);
        offsets[j * 3 + axis] = static_cast<float>(fullPosition[axis] - setPosition[axis]);
        if (offsets[j * 3 + axis] != 0) any = true;
      }
    }
    if (any) {
      tubes.cropOffsets = std::move(offsets);
      tubes.hasCropOffsets = true;
    }
  }
  // the instance sets: an instance only moves, so its origin stops where its lowest point
  // would meet the ground (the corners of its shape's box, through its axes)
  auto bendSet = [&](const MeshBuffer* templateMesh, int count, std::vector<double>& instances, const std::vector<double>& life,
                     const std::vector<int32_t>& car, std::vector<double>& cropOffsets) {
    cropOffsets.assign(size_t(count) * 3, 0.0);
    const std::vector<double>* shapePositions = templateMesh ? &templateMesh->positions : nullptr;
    Vec3 boxMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boxMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    if (shapePositions)
      for (size_t i = 0; i < shapePositions->size(); i += 3)
        for (size_t axis = 0; axis < 3; axis++) {
          boxMin[axis] = js::Min(boxMin[axis], (*shapePositions)[i + axis]);
          boxMax[axis] = js::Max(boxMax[axis], (*shapePositions)[i + axis]);
        }
    for (int j = 0; j < count; j++) {
      const size_t instanceStart = size_t(j) * LEAF_INST_STRIDE;
      const Vec3 position{instances[instanceStart], instances[instanceStart + 1], instances[instanceStart + 2]};
      double floor = 0;
      if (shapePositions && !shapePositions->empty()) {
        const double heightX = heightOf({instances[instanceStart + 3], instances[instanceStart + 4], instances[instanceStart + 5]}), heightY = heightOf({instances[instanceStart + 6], instances[instanceStart + 7], instances[instanceStart + 8]}),
                     heightZ = heightOf({instances[instanceStart + 9], instances[instanceStart + 10], instances[instanceStart + 11]});
        const double reach = js::Min(heightX * boxMin[0], heightX * boxMax[0]) + js::Min(heightY * boxMin[1], heightY * boxMax[1]) + js::Min(heightZ * boxMin[2], heightZ * boxMax[2]);
        floor = Clamp(-reach, 0, js::Max(0, heightOf(position)));
      }
      // one gone by the age isn't bent, nor does it move the carrier search
      if (car.empty() || (!life.empty() && life[size_t(2 * j + 1)] <= ageYears)) continue;
      const auto bend = bendOf(car[size_t(j)], position, floor);
      if (bend)
        for (size_t axis = 0; axis < 3; axis++) {
          instances[instanceStart + axis] = bend->setPosition[axis];
          cropOffsets[size_t(j) * 3 + axis] = bend->cropOffset[axis];
        }
    }
  };
  for (LeafSet& leafSet : leafSets) {
    bendSet(leafSet.lods.empty() ? nullptr : leafSet.lods.data(), leafSet.instanceCount, leafSet.instances, leafSet.life, leafSet.car, leafSet.cropOffsets);
    leafSet.hasCropOffsets = true;
  }
  for (ReproductionSet& reproductionSet : reproductionSets) {
    bendSet(&reproductionSet.templateMesh, reproductionSet.instanceCount, reproductionSet.instances, reproductionSet.life, reproductionSet.car, reproductionSet.cropOffsets);
    reproductionSet.hasCropOffsets = true;
  }
  for (ClusterSet& clusterSet : clusterSets) { // a cluster template has no position of its own: no floor
    bendSet(nullptr, clusterSet.instanceCount, clusterSet.instances, clusterSet.life, clusterSet.car, clusterSet.cropOffsets);
    clusterSet.hasCropOffsets = true;
  }
  // axis organs (leaves, tendrils; not one gone by the age): their base's segment and its
  // nodes' transforms round it, for BendMesh
  auto nodeBend = [](const Node* node, std::vector<double>& out) {
    out.insert(out.end(), node->position.begin(), node->position.end());
    if (node->hasCropMotion) {
      out.insert(out.end(), node->setCropMotion.rotation.begin(), node->setCropMotion.rotation.end());
      out.insert(out.end(), node->setCropMotion.translation.begin(), node->setCropMotion.translation.end());
      out.insert(out.end(), node->fullCropMotion.rotation.begin(), node->fullCropMotion.rotation.end());
      out.insert(out.end(), node->fullCropMotion.translation.begin(), node->fullCropMotion.translation.end());
    } else
      out.insert(out.end(), 24, js::NOT_A_NUMBER);
  };
  for (const auto& organSetOwner : bladeOrgans) {
    OrganSet& organSet = *organSetOwner;
    if (!organSet.axis && organSet.kind != OrganKind::Stalk) continue;
    for (Organ& organ : organSet.organs) {
      if (organ.car < 0) continue;
      const Carrier& car = cars[size_t(organ.car)];
      if (!car.branch || car.hasAt || (organ.life && (*organ.life)[1] <= ageYears)) continue;
      const Vec3 basePosition = organSet.kind == OrganKind::Tendril ? organ.position : organ.stalk       ? organ.stalk->start
                                                                                   : organ.hasRadiusKeys ? OrganBase(organSet, organ, age)
                                                                                                         : organ.base[0];
      const auto segment = onBranch(car.branch, basePosition);
      if (!segment || !segment->startNode->hasCropMotion) continue;
      const std::vector<Node*>& nodes = car.branch->nodes;
      const int firstIndex = static_cast<int>(js::Max(0, segment->j - 2)), lastIndex = static_cast<int>(js::Min(static_cast<int>(nodes.size()) - 1, segment->j + 3));
      organ.bend.clear();
      organ.hasBend = true;
      for (int j = firstIndex; j <= lastIndex; j++) nodeBend(nodes[size_t(j)], organ.bend);
    }
  }
}

} // namespace verdant

namespace verdant {

namespace {
// a fruit's size (0..1) at phase ph of the year, from its timeline
double FruitSize(const Timeline& timeline, double phase) {
  auto ramp = [&](double a, double b) { return b > a ? Clamp((phase - a) / (b - a), 0, 1) : (phase >= a ? 1.0 : 0.0); };
  return phase >= timeline[3] ? 0 : ramp(timeline[0], timeline[1]);
}
} // namespace

// Where instances attach (attachInstances): each tube node's point, each node's axis, and the
// points not on roots by a grid (cells of CELL_M)
struct AttachIndex {
  static constexpr double CELL_M = 0.25;
  std::map<const Node*, size_t> pointOf;
  std::map<const Node*, std::pair<const Branch*, size_t>> axisOf;
  std::map<std::array<int64_t, 3>, std::vector<size_t>> grid;
  static std::array<int64_t, 3> cellOf(const Vec3& position) {
    return {static_cast<int64_t>(std::floor(position[0] / CELL_M)), static_cast<int64_t>(std::floor(position[1] / CELL_M)), static_cast<int64_t>(std::floor(position[2] / CELL_M))};
  }
};

AttachIndex Grower::attachIndex() const {
  AttachIndex index;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  for (const auto& [branch, points] : tubeNodePoints) {
    const std::vector<Node*>& nodes = nodesOf(*branch);
    for (size_t i = 0; i < points.size() && i < nodes.size(); i++) index.pointOf.emplace(nodes[i], points[i]);
  }
  for (const std::vector<Branch*>* list : {&branches, &tubeAxes})
    for (const Branch* branch : *list) {
      for (size_t i = 0; i < branch->nodes.size(); i++) index.axisOf.emplace(branch->nodes[i], std::pair{branch, i});
      if (branch->hasNodesAll)
        for (size_t i = 0; i < branch->nodesAll.size(); i++) index.axisOf.emplace(branch->nodesAll[i], std::pair{branch, i});
    }
  for (size_t tube = 0; tube * TUBE_STRIDE < tubes.tubes.size(); tube++) {
    const float* record = &tubes.tubes[tube * TUBE_STRIDE];
    if (static_cast<int>(record[7]) & TUBE_ROOT) continue;
    const auto first = static_cast<size_t>(record[0]), count = static_cast<size_t>(record[1]);
    for (size_t point = first; point < first + count; point++) {
      const size_t offset = point * TUBE_POINT_STRIDE;
      index.grid[AttachIndex::cellOf({tubes.points[offset], tubes.points[offset + 1], tubes.points[offset + 2]})].push_back(point);
    }
  }
  return index;
}

// An instance moves with the tube point of the node that carries it (a carrier that is a
// whole axis: its node nearest the instance); a node on an axis without a tube, with the
// node its axis leaves from; one with no carrier, with the nearest point not on a root
// (within NEAREST_RINGS cells). Its sway is left as its own beyond that point's.
// The tube point a part at position moves with: its carrier's node's point (a carrier that is
// a whole axis: its node nearest the part); a node on an axis without a tube, the point of
// the node its axis leaves from; with no carrier, the nearest point not on a root (within
// NEAREST_RINGS cells). -1: none.
double Grower::attachPointOf(const AttachIndex& index, const Vec3& position, int32_t carrierIndex) const {
  constexpr int64_t NEAREST_RINGS = 2;
  if (tubeNodePoints.empty()) return -1;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  const Node* node = nullptr;
  if (carrierIndex >= 0) {
    const Carrier& carrier = cars[size_t(carrierIndex)];
    node = carrier.node;
    if (!node && carrier.branch) {
      double nearest = js::POSITIVE_INFINITY;
      for (const Node* candidate : nodesOf(*carrier.branch)) {
        const double distance = vector3::Len(vector3::Sub(candidate->position, position));
        if (distance < nearest) {
          nearest = distance;
          node = candidate;
        }
      }
    }
  }
  for (int depth = 0; node && depth < 64; depth++) {
    auto found = index.pointOf.find(node);
    if (found != index.pointOf.end()) return static_cast<double>(found->second);
    auto axis = index.axisOf.find(node);
    if (axis == index.axisOf.end() || axis->second.first->parentBranch == nullptr) break;
    const Branch& parent = *axis->second.first->parentBranch;
    const auto parentIndex = static_cast<size_t>(axis->second.first->parentIndex);
    node = parentIndex < nodesOf(parent).size() ? nodesOf(parent)[parentIndex] : nullptr;
  }
  double attach = -1;
  const auto cell = AttachIndex::cellOf(position);
  double nearest = js::POSITIVE_INFINITY;
  for (int64_t dx = -NEAREST_RINGS; dx <= NEAREST_RINGS; dx++)
    for (int64_t dy = -NEAREST_RINGS; dy <= NEAREST_RINGS; dy++)
      for (int64_t dz = -NEAREST_RINGS; dz <= NEAREST_RINGS; dz++) {
        auto found = index.grid.find({cell[0] + dx, cell[1] + dy, cell[2] + dz});
        if (found == index.grid.end()) continue;
        for (const size_t point : found->second) {
          const size_t offset = point * TUBE_POINT_STRIDE;
          const double distance = vector3::Len(vector3::Sub({tubes.points[offset], tubes.points[offset + 1], tubes.points[offset + 2]}, position));
          if (distance < nearest) {
            nearest = distance;
            attach = static_cast<double>(point);
          }
        }
      }
  return attach;
}

// Each instance moves with its attachPointOf; its sway is left as its own beyond that point's.
void Grower::attachInstances(const AttachIndex& index, std::vector<double>& instances, int instanceCount, const std::vector<int32_t>& carriers, std::vector<double>& attach) const {
  attach.assign(size_t(instanceCount), -1);
  if (tubeNodePoints.empty()) return;
  for (int j = 0; j < instanceCount; j++) {
    const auto instanceIndex = size_t(j);
    const size_t rowStart = instanceIndex * LEAF_INST_STRIDE;
    const Vec3 position{instances[rowStart], instances[rowStart + 1], instances[rowStart + 2]};
    attach[instanceIndex] = attachPointOf(index, position, instanceIndex < carriers.size() ? carriers[instanceIndex] : -1);
    if (attach[instanceIndex] >= 0 && size_t(attach[instanceIndex]) < tubePointNode.size())
      instances[rowStart + 19] = js::Max(0, instances[rowStart + 19] - tubePointNode[size_t(attach[instanceIndex])]->wind[0]);
  }
}

// A flower or fruit stalk on the wood moves with the tube point of the node it stands on, as
// its flower does, its sway its own beyond that point's.
void Grower::attachStalks(const AttachIndex& index) {
  for (const auto& organSet : bladeOrgans) {
    if (organSet->kind != OrganKind::Stalk) continue;
    for (Organ& organ : organSet->organs) {
      if (!organ.stalk || organ.car < 0) continue;
      const double point = attachPointOf(index, organ.stalk->start, organ.car);
      if (point < 0) continue;
      organ.attachPoint = point;
      if (size_t(point) < tubePointNode.size() && organ.stalk->anchor) organ.stalk->anchor->wind[0] = js::Max(0, organ.stalk->anchor->wind[0] - tubePointNode[size_t(point)]->wind[0]);
    }
  }
}

void Grower::finish() {
  taproot();
  tubers();
  // a simple trunk or bounding collider
  double maxY = 0.5, maxRadius = 0.2;
  for (size_t i = 0; i < tubes.points.size(); i += TUBE_POINT_STRIDE) {
    maxY = js::Max(maxY, tubes.points[i + 1]);
    maxRadius = js::Max(maxRadius, js::Hypot(tubes.points[i], tubes.points[i + 2]));
  }
  for (const ClusterSet& clusterSet : clusterSets) {
    const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
    for (int j = 0; j < clusterSet.instanceCount; j++) {
      const size_t instanceStart = size_t(j) * LEAF_INST_STRIDE;
      const std::vector<double>& instances = clusterSet.instances;
      const double extent = js::Hypot(instances[instanceStart + 3], instances[instanceStart + 4], instances[instanceStart + 5]) * clusterTemplate.bound;
      maxY = js::Max(maxY, instances[instanceStart + 1] + extent);
      maxRadius = js::Max(maxRadius, js::Hypot(instances[instanceStart], instances[instanceStart + 2]) + extent);
    }
  }
  if (tubes.points.empty())
    for (size_t i = 0; i < leaves->positions.size(); i += 3) {
      maxY = js::Max(maxY, leaves->positions[i + 1]);
      maxRadius = js::Max(maxRadius, js::Hypot(leaves->positions[i], leaves->positions[i + 2]));
    }
  const bool hasOneStem = meristem == MeristemLayout::ApicalRosette || config.stemCount == 1; // (an apical rosette's stemCount is not read)
  const bool isTrunkCap = !branches.empty() && hasOneStem && effectiveProstration < 0.2;
  collider = isTrunkCap ? Collider{true, js::Max(0.12, effectiveRadius * 1.15), js::Min(maxY, effectiveHeight * 0.85)}
                        : Collider{false, js::Max(0.25, maxRadius * 0.85), maxY};

  const AttachIndex windIndex = attachIndex();
  for (LeafSet& leafSet : leafSets) attachInstances(windIndex, leafSet.instances, leafSet.instanceCount, leafSet.windCar, leafSet.attach);
  for (ClusterSet& clusterSet : clusterSets) attachInstances(windIndex, clusterSet.instances, clusterSet.instanceCount, clusterSet.windCar, clusterSet.attach);
  for (ReproductionSet& reproductionSet : reproductionSets) attachInstances(windIndex, reproductionSet.instances, reproductionSet.instanceCount, reproductionSet.windCar, reproductionSet.attach);
  attachStalks(windIndex);
  // Playback: the instances gone by the age move apart (st.gone), so the set itself is
  // the plant at the age
  for (LeafSet& leafSet : leafSets) {
    const std::vector<double>& lifetimes = leafSet.life;
    if (lifetimes.empty() || !leafSet.instanceCount) continue;
    int goneCount = 0;
    for (int j = 0; j < leafSet.instanceCount; j++)
      if (lifetimes[size_t(2 * j + 1)] <= ageYears) goneCount++;
    if (!goneCount) continue;
    LeafSet::Gone keep, gone;
    std::vector<int32_t> keepCar;
    keep.hasCropOffsets = gone.hasCropOffsets = leafSet.hasCropOffsets;
    for (int j = 0; j < leafSet.instanceCount; j++) {
      const auto instanceIndex = size_t(j);
      LeafSet::Gone& destination = lifetimes[2 * instanceIndex + 1] <= ageYears ? gone : keep;
      destination.instances.insert(destination.instances.end(), leafSet.instances.begin() + long(instanceIndex * LEAF_INST_STRIDE), leafSet.instances.begin() + long((instanceIndex + 1) * LEAF_INST_STRIDE));
      destination.timeline.insert(destination.timeline.end(), leafSet.timeline.begin() + long(instanceIndex * 4), leafSet.timeline.begin() + long(instanceIndex * 4 + 4));
      destination.life.insert(destination.life.end(), {lifetimes[2 * instanceIndex], lifetimes[2 * instanceIndex + 1]});
      if (destination.hasCropOffsets) destination.cropOffsets.insert(destination.cropOffsets.end(), leafSet.cropOffsets.begin() + long(instanceIndex * 3), leafSet.cropOffsets.begin() + long(instanceIndex * 3 + 3));
      destination.attach.push_back(leafSet.attach[instanceIndex]);
      if (&destination == &keep && !leafSet.car.empty()) keepCar.push_back(leafSet.car[instanceIndex]);
      destination.instanceCount++;
    }
    leafSet.instances = std::move(keep.instances);
    leafSet.timeline = std::move(keep.timeline);
    leafSet.life = std::move(keep.life);
    if (leafSet.hasCropOffsets) leafSet.cropOffsets = std::move(keep.cropOffsets);
    leafSet.attach = std::move(keep.attach);
    leafSet.car = std::move(keepCar);
    leafSet.instanceCount = keep.instanceCount;
    leafSet.gone = std::move(gone);
  }
  outLeafSets.clear();
  goneLeafSets.clear();
  outReproductionSets.clear();
  for (size_t i = 0; i < leafSets.size(); i++) {
    const LeafSet& leafSet = leafSets[i];
    if (leafSet.instanceCount > 0)
      outLeafSets.push_back(int(i));
    else if (leafSet.gone && leafSet.gone->instanceCount > 0)
      goneLeafSets.push_back(int(i));
  }
  instanceTriangles = 0;
  for (const int i : outLeafSets) instanceTriangles += (double(leafSets[size_t(i)].lods[0].indices.size()) / 3) * leafSets[size_t(i)].instanceCount;
  for (size_t i = 0; i < reproductionSets.size(); i++)
    if (reproductionSets[i].instanceCount > 0 && reproductionSets[i].templateMesh.count > 0) outReproductionSets.push_back(int(i));
  for (const ClusterSet& clusterSet : clusterSets) {
    const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
    instanceTriangles += (double(clusterTemplate.wood.indices.size() + clusterTemplate.levels[0].indices.size()) / 3) * clusterSet.instanceCount;
  }
  for (const int i : outReproductionSets) {
    ReproductionSet& reproductionSet = reproductionSets[size_t(i)];
    if (reproductionSet.kind != 1) continue;
    FruitLevels levels = CoarseFruit(reproductionSet.templateMesh);
    reproductionSet.coarseLevels.clear();
    reproductionSet.coarseLevels.push_back(std::move(levels.hull));
    reproductionSet.coarseLevels.push_back(std::move(levels.octahedron));
    reproductionSet.lodSize = levels.length;
  }
  for (const int i : outReproductionSets) instanceTriangles += (double(reproductionSets[size_t(i)].templateMesh.indices.size()) / 3) * reproductionSets[size_t(i)].instanceCount;
  // the crop's weight over the year (64 steps, 0 .. 1 of its full mass): each fruit's mass
  // grows as its size cubed and goes when it falls
  if (hasLoadBend) {
    // kept from the bend; vertices and instances added since don't move
    for (MeshBuffer* mesh : {&wood, leaves, reproduction}) {
      mesh->cropOffsets.resize(std::max(mesh->cropOffsets.size(), size_t(mesh->count) * 3), 0.0);
      mesh->hasCropOffsets = true;
    }
    for (const int i : outLeafSets) {
      LeafSet& leafSet = leafSets[size_t(i)];
      leafSet.cropOffsets.resize(std::max(leafSet.cropOffsets.size(), size_t(leafSet.instanceCount) * 3), 0.0);
      leafSet.hasCropOffsets = true;
    }
    for (ClusterSet& clusterSet : clusterSets) {
      clusterSet.cropOffsets.resize(std::max(clusterSet.cropOffsets.size(), size_t(clusterSet.instanceCount) * 3), 0.0);
      clusterSet.hasCropOffsets = true;
    }
    for (const int i : outReproductionSets) {
      ReproductionSet& reproductionSet = reproductionSets[size_t(i)];
      reproductionSet.cropOffsets.resize(std::max(reproductionSet.cropOffsets.size(), size_t(reproductionSet.instanceCount) * 3), 0.0);
      reproductionSet.hasCropOffsets = true;
    }
    double total = 0;
    for (const Load& load : loads) total += load.mass;
    cropLoad.clear();
    for (int k = 0; k < 64; k++) {
      const double phase = k / 64.0;
      double weight = 0;
      for (const Load& load : loads) {
        const double size = FruitSize(load.timeline, phase);
        weight += load.mass * size * size * size;
      }
      cropLoad.push_back(total > 0 ? weight / total : 0);
    }
    hasCropLoad = true;
    cropMassKg = 0;
    for (const Load& load : loads) cropMassKg += load.mass;
  }
  seasonKeys = LeafSeasonKeys(config);
  double woodAxes = 0;
  for (const Branch* branch : branches)
    if (!skipCluster(*branch)) woodAxes++;
  for (const Branch* branch : aerialRoots)
    if (!skipCluster(*branch)) woodAxes++;
  stats = {double(wood.indices.size() + leaves->indices.size() + reproduction->indices.size()) / 3 + instanceTriangles + organTris, double(branches.size()), leafCount, woodAxes};
  // what no organ set or instance took (a palmate crown, a taproot) is a still organ set:
  // a linear one that does not move with age
  if (!config.organsAsMesh)
    for (MeshBuffer* mesh : {leaves, reproduction}) {
      if (!mesh->count) continue;
      auto still = std::make_unique<OrganSet>();
      still->kind = OrganKind::Linear;
      still->reproductive = mesh == reproduction;
      still->years = yearsToMaturity;
      still->age = age;
      still->rate.assign(size_t(mesh->count) * 3, 0);
      still->mesh = std::move(*mesh);
      *mesh = MeshBuffer{};
      bladeOrgans.push_back(std::move(still));
    }
}

} // namespace verdant
