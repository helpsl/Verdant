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
#include "LeafTone.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "ParamEnums.hpp"
#include "Support.hpp"

namespace verdant {

namespace {

constexpr double CROP_SET_MAX = 0.5, CROP_SET_YEARS = 3;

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

// the further turn (axis times radians) of motion full beyond set
Vec3 FurtherTurn(const Rigid& set, const Rigid& full) {
  Mat3 turn{};
  for (size_t row = 0; row < 3; row++)
    for (size_t column = 0; column < 3; column++)
      turn[row * 3 + column] = full.rotation[row * 3] * set.rotation[column * 3] + full.rotation[row * 3 + 1] * set.rotation[column * 3 + 1] + full.rotation[row * 3 + 2] * set.rotation[column * 3 + 2];
  const Vec3 sineAxis{(turn[7] - turn[5]) / 2, (turn[2] - turn[6]) / 2, (turn[3] - turn[1]) / 2};
  const double sine = vector3::Len(sineAxis);
  if (!(sine > 1e-12)) return {0, 0, 0};
  return vector3::Scale(sineAxis, js::Atan2(sine, (turn[0] + turn[4] + turn[8] - 1) / 2) / sine);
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
  auto sameMotion = [](const CropMotion& a, const CropMotion& b) {
    return SameBits(a.full.rotation, b.full.rotation) && SameBits(a.full.translation, b.full.translation) && SameBits(a.set.rotation, b.set.rotation) &&
           SameBits(a.set.translation, b.set.translation) && SameBits(a.turn, b.turn);
  };
  double maxTurn = 0;
  for (Branch* branch : branches) {
    const Params& settings = orderSettings(settingsOrder(*branch));
    const double elasticModulus = js::Max(1e6, settings.stemModulusGPa * 1e9 * gravimorphStiffness);
    const Sums& axisSums = sums[branch];
    Vec3 summedTurn{};
    Rigid fullMotion = identity, permanentMotion = identity;
    int32_t shared = -1; // the motion the node before had: a node that moves just as it did shares it
    if (branch->parentBranch && branch->parentBranch->nodes[size_t(branch->parentIndex)]->hasCropMotion()) {
      const Node* parentNode = branch->parentBranch->nodes[size_t(branch->parentIndex)];
      summedTurn = cropOf(*parentNode).turn;
      fullMotion = cropOf(*parentNode).full;
      permanentMotion = cropOf(*parentNode).set;
      shared = parentNode->cropMotion;
    }
    for (size_t i = 0; i < branch->nodes.size(); i++) {
      Node* node = branch->nodes[i];
      if (supportOf(*node).supported) {
        summedTurn = {0, 0, 0};
        fullMotion = identity;
        permanentMotion = identity;
      }
      const CropMotion motion{fullMotion, permanentMotion, summedTurn};
      if (shared < 0 || !sameMotion(cropMotions[size_t(shared)], motion)) {
        shared = int32_t(cropMotions.size());
        cropMotions.push_back(motion);
      }
      node->cropMotion = shared;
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
    Vec3 setPosition, cropOffset, cropTurn;
  };
  auto bendOf = [&](int32_t carId, const Vec3& point, double floor) -> std::optional<Bend> {
    if (carId < 0) return std::nullopt;
    const Carrier& car = cars[size_t(carId)];
    std::optional<SegmentPoint> segment;
    if (car.hasAt) {
      if (car.node->hasCropMotion()) segment = SegmentPoint{car.node, car.node, 0, -1, false};
    } else if (car.branch)
      segment = onBranch(car.branch, point);
    else {
      auto nodeFound = nodeAt.find(car.node);
      if (nodeFound != nodeAt.end()) segment = alongBranch(nodeFound->second.branch, nodeFound->second.i - 1, nodeFound->second.i + 1, point);
    }
    if (!segment || !segment->startNode->hasCropMotion()) return std::nullopt;
    // (a part on a site moves as its site's wood: turned and moved with it, as its stalk)
    const double anchorX = point[0], anchorY = point[1], anchorZ = point[2], endWeight = segment->fraction, startWeight = 1 - endWeight;
    auto moved = [&](const Rigid& startMotion, const Rigid& endMotion) -> Vec3 {
      const Mat3 &startRotation = startMotion.rotation, &endRotation = endMotion.rotation;
      const Vec3 &startTranslation = startMotion.translation, &endTranslation = endMotion.translation;
      return {point[0] + startWeight * (startRotation[0] * anchorX + startRotation[1] * anchorY + startRotation[2] * anchorZ + startTranslation[0]) + endWeight * (endRotation[0] * anchorX + endRotation[1] * anchorY + endRotation[2] * anchorZ + endTranslation[0]) - anchorX,
              point[1] + startWeight * (startRotation[3] * anchorX + startRotation[4] * anchorY + startRotation[5] * anchorZ + startTranslation[1]) + endWeight * (endRotation[3] * anchorX + endRotation[4] * anchorY + endRotation[5] * anchorZ + endTranslation[1]) - anchorY,
              point[2] + startWeight * (startRotation[6] * anchorX + startRotation[7] * anchorY + startRotation[8] * anchorZ + startTranslation[2]) + endWeight * (endRotation[6] * anchorX + endRotation[7] * anchorY + endRotation[8] * anchorZ + endTranslation[2]) - anchorZ};
    };
    const Vec3 setPosition = held(point, moved(cropOf(*segment->startNode).set, cropOf(*segment->endNode).set), floor), fullPosition = held(point, moved(cropOf(*segment->startNode).full, cropOf(*segment->endNode).full), floor);
    const Vec3 startTurn = FurtherTurn(cropOf(*segment->startNode).set, cropOf(*segment->startNode).full), endTurn = FurtherTurn(cropOf(*segment->endNode).set, cropOf(*segment->endNode).full);
    return Bend{setPosition, {fullPosition[0] - setPosition[0], fullPosition[1] - setPosition[1], fullPosition[2] - setPosition[2]}, vector3::Add(vector3::Scale(startTurn, startWeight), vector3::Scale(endTurn, endWeight))};
  };
  auto vectorAt = [](const auto& values, uint32_t vertex) { return Vec3{values[vertex * 3], values[vertex * 3 + 1], values[vertex * 3 + 2]}; };

  // the meshes: every vertex by its carrier (a growth origin by its own place)
  const bool bounded = support && support->bounded;
  for (MeshBuffer* mesh : {&wood, leaves, reproduction}) {
    const std::vector<MeshBuffer::CarrierRun>& runs = mesh->carRuns;
    std::vector<float> offsets(size_t(mesh->count) * 3, 0.0F);
    std::vector<float>* moves = bounded ? &setMoves[&mesh->positions] : nullptr;
    if (moves) moves->assign(size_t(mesh->count) * 3, 0.0F);
    for (size_t runIndex = 0; runIndex < runs.size(); runIndex++) {
      const uint32_t end = runIndex + 1 < runs.size() ? runs[runIndex + 1].firstVertex : mesh->count;
      if (runs[runIndex].car < 0) continue;
      for (uint32_t vertex = runs[runIndex].firstVertex; vertex < end; vertex++) {
        const auto bend = bendOf(runs[runIndex].car, vectorAt(mesh->positions, vertex), 0);
        const auto originBend = mesh->hasOrigins ? bendOf(runs[runIndex].car, vectorAt(mesh->origins, vertex), 0) : std::nullopt;
        if (bend)
          for (int axis = 0; axis < 3; axis++) {
            if (moves) (*moves)[vertex * 3 + axis] = float(bend->setPosition[size_t(axis)]) - mesh->positions[vertex * 3 + axis];
            mesh->positions[vertex * 3 + axis] = float(bend->setPosition[size_t(axis)]);
            offsets[vertex * 3 + axis] = float(bend->cropOffset[size_t(axis)]);
          }
        if (originBend)
          for (int axis = 0; axis < 3; axis++) mesh->origins[vertex * 3 + axis] = float(originBend->setPosition[size_t(axis)]);
      }
    }
    mesh->cropOffsets = std::move(offsets);
    mesh->hasCropOffsets = true;
  }
  // a tube point bent: no further from a support than its reach, and out of a Given one
  // (FLOAT_SLACK_M: a point held at the reach, as the tubes' floats keep it)
  constexpr double FLOAT_SLACK_M = 1e-5;
  auto bySupport = [&](const Vec3& rest, Vec3 bent, double radius) {
    if (!support) return bent;
    if (std::isfinite(support->reach)) {
      const std::optional<Surface> nearest = QuerySurface(bent, support), restNearest = QuerySurface(rest, support);
      if (nearest && restNearest && nearest->distance > support->reach && restNearest->distance <= support->reach + FLOAT_SLACK_M) bent = vector3::AddScaled(nearest->closest, nearest->normal, support->reach);
    }
    if (!KeepOut(bent, support, radius)) bent = rest;
    return bent;
  };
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
      if (!node || !node->hasCropMotion()) continue;
      const size_t pointStart = j * TUBE_POINT_STRIDE;
      const Vec3 position{points[pointStart], points[pointStart + 1], points[pointStart + 2]}, normal{points[pointStart + 3], points[pointStart + 4], points[pointStart + 5]};
      const Vec3 setPosition = bySupport(position, held(position, apply(cropOf(*node).set, position), 0), node->radius), fullPosition = bySupport(position, held(position, apply(cropOf(*node).full, position), 0), node->radius);
      const Mat3& rotation = cropOf(*node).set.rotation;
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
  // the instance sets: an instance moves (a flower or fruit also turns, cropTurns, about its
  // origin), and its origin stops where its lowest point would meet the ground (the corners
  // of its shape's box, through its axes; a cluster's, from its template's every vertex: shapePoints)
  auto bendSet = [&](const MeshBuffer* templateMesh, int count, std::vector<float>& instances, const std::vector<float>& life,
                     const std::vector<int32_t>& car, std::vector<float>& cropOffsets, std::vector<float>* cropTurns,
                     const std::vector<Vec3>* shapePoints = nullptr) {
    cropOffsets.assign(size_t(count) * 3, 0.0F);
    if (cropTurns) cropTurns->assign(size_t(count) * 3, 0.0F);
    std::vector<float>* moves = bounded ? &setMoves[&instances] : nullptr;
    if (moves) moves->assign(size_t(count) * 3, 0.0F);
    const std::vector<float>* shapePositions = templateMesh ? &templateMesh->positions : nullptr;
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
      if (shapePoints && !shapePoints->empty()) {
        const double heightX = heightOf({instances[instanceStart + 3], instances[instanceStart + 4], instances[instanceStart + 5]}), heightY = heightOf({instances[instanceStart + 6], instances[instanceStart + 7], instances[instanceStart + 8]}),
                     heightZ = heightOf({instances[instanceStart + 9], instances[instanceStart + 10], instances[instanceStart + 11]});
        double reach = js::POSITIVE_INFINITY;
        for (const Vec3& point : *shapePoints) reach = js::Min(reach, point[0] * heightX + point[1] * heightY + point[2] * heightZ);
        floor = Clamp(LEAF_FLOOR - reach, 0, js::Max(0, heightOf(position))); // (as placed: placeClusters)
      }
      // one gone by the age isn't bent, nor does it move the carrier search
      if (car.empty() || (!life.empty() && life[size_t(2 * j + 1)] <= ageYears)) continue;
      const auto bend = bendOf(car[size_t(j)], position, floor);
      if (bend)
        for (size_t axis = 0; axis < 3; axis++) {
          if (moves) (*moves)[size_t(j) * 3 + axis] = static_cast<float>(bend->setPosition[axis]) - instances[instanceStart + axis];
          instances[instanceStart + axis] = static_cast<float>(bend->setPosition[axis]);
          cropOffsets[size_t(j) * 3 + axis] = static_cast<float>(bend->cropOffset[axis]);
          if (cropTurns) (*cropTurns)[size_t(j) * 3 + axis] = static_cast<float>(bend->cropTurn[axis]);
        }
    }
  };
  for (LeafSet& leafSet : leafSets) {
    bendSet(leafSet.lods.empty() ? nullptr : leafSet.lods.data(), leafSet.instanceCount, leafSet.instances, leafSet.life, leafSet.car, leafSet.cropOffsets, nullptr);
    leafSet.hasCropOffsets = true;
  }
  for (ReproductionSet& reproductionSet : reproductionSets) {
    bendSet(&reproductionSet.templateMesh, reproductionSet.instanceCount, reproductionSet.instances, reproductionSet.life, reproductionSet.car, reproductionSet.cropOffsets, &reproductionSet.cropTurns);
    reproductionSet.hasCropOffsets = true;
  }
  for (ClusterSet& clusterSet : clusterSets) {
    std::vector<Vec3> shapePoints;
    if (clusterContext && clusterContext->pool && clusterSet.templateIndex >= 0) {
      const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
      for (const MeshBuffer* mesh : {&clusterTemplate.wood, clusterTemplate.levels.empty() ? nullptr : clusterTemplate.levels.data()})
        if (mesh)
          for (size_t k = 0; k + 2 < mesh->positions.size(); k += 3) shapePoints.push_back({mesh->positions[k], mesh->positions[k + 1], mesh->positions[k + 2]});
    }
    bendSet(nullptr, clusterSet.instanceCount, clusterSet.instances, clusterSet.life, clusterSet.car, clusterSet.cropOffsets, nullptr, &shapePoints);
    clusterSet.hasCropOffsets = true;
  }
  // axis organs (leaves, tendrils; not one gone by the age): their base's segment and its
  // nodes' transforms round it, for BendMesh
  auto nodeBend = [this](const Node* node, std::vector<double>& out) {
    out.insert(out.end(), node->position.begin(), node->position.end());
    if (node->hasCropMotion()) {
      out.insert(out.end(), cropOf(*node).set.rotation.begin(), cropOf(*node).set.rotation.end());
      out.insert(out.end(), cropOf(*node).set.translation.begin(), cropOf(*node).set.translation.end());
      out.insert(out.end(), cropOf(*node).full.rotation.begin(), cropOf(*node).full.rotation.end());
      out.insert(out.end(), cropOf(*node).full.translation.begin(), cropOf(*node).full.translation.end());
    } else
      out.insert(out.end(), 24, js::NOT_A_NUMBER);
  };
  for (const auto& organSetOwner : bladeOrgans) {
    OrganSet& organSet = *organSetOwner;
    if (!organSet.axis && organSet.kind != OrganKind::Stalk) continue;
    for (Organ& organ : organSet.organs) {
      if (organ.car < 0) continue;
      const Carrier& car = cars[size_t(organ.car)];
      if (organ.stalk && (car.hasAt || !car.branch)) {
        // on a node or a site: moved as bendOf moves its flower or fruit, by its node's
        // segments, or with its site's wood as one (two nodes at the site, each its motion)
        std::vector<double>& stalkBend = organ.bend;
        stalkBend.clear();
        if (car.hasAt && car.node->hasCropMotion()) {
          for (int node = 0; node < 2; node++) nodeBend(car.node, stalkBend);
        } else if (!car.hasAt) {
          const auto nodeFound = nodeAt.find(car.node);
          if (nodeFound != nodeAt.end()) {
            const std::vector<Node*>& nodes = nodeFound->second.branch->nodes;
            const int nodeIndex = nodeFound->second.i;
            for (int j = static_cast<int>(js::Max(0, nodeIndex - 1)); j <= static_cast<int>(js::Min(static_cast<int>(nodes.size()) - 1, nodeIndex + 1)); j++) nodeBend(nodes[size_t(j)], stalkBend);
          }
        }
        organ.hasBend = !stalkBend.empty();
        continue;
      }
      if (!car.branch || car.hasAt || (organ.life && (*organ.life)[1] <= ageYears)) continue;
      const Vec3 basePosition = organSet.kind == OrganKind::Tendril ? organ.position : organ.stalk       ? organ.stalk->start
                                                                                   : organ.hasRadiusKeys ? OrganBase(organSet, organ, age)
                                                                                                         : organ.base[0];
      const auto segment = onBranch(car.branch, basePosition);
      if (!segment || !segment->startNode->hasCropMotion()) continue;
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
  std::map<std::array<int64_t, 3>, std::vector<size_t>> grid;
  static std::array<int64_t, 3> cellOf(const Vec3& position) {
    return {static_cast<int64_t>(std::floor(position[0] / CELL_M)), static_cast<int64_t>(std::floor(position[1] / CELL_M)), static_cast<int64_t>(std::floor(position[2] / CELL_M))};
  }
};

AttachIndex Grower::attachIndex() {
  AttachIndex index;
  auto nodesOf = [](const Branch& branch) -> const std::vector<Node*>& { return branch.hasNodesAll ? branch.nodesAll : branch.nodes; };
  // (a node on more than one list keeps what it was given first)
  for (const auto& [branch, points] : tubeNodePoints) {
    const std::vector<Node*>& nodes = nodesOf(*branch);
    for (size_t i = 0; i < points.size() && i < nodes.size(); i++)
      if (nodes[i]->tubePoint == Node::NO_POINT) nodes[i]->tubePoint = uint32_t(points[i]);
  }
  for (const std::vector<Branch*>* list : {&branches, &tubeAxes})
    for (const Branch* branch : *list) {
      // (the axis's place in nodeAxes, taken when a node first needs it)
      uint32_t axisAt = Node::NO_AXIS;
      auto take = [&](Node* node) {
        if (node->axisAt != Node::NO_AXIS) return;
        if (axisAt == Node::NO_AXIS) {
          axisAt = uint32_t(nodeAxes.size());
          nodeAxes.push_back(branch);
        }
        node->axisAt = axisAt;
      };
      for (Node* node : branch->nodes) take(node);
      if (branch->hasNodesAll)
        for (Node* node : branch->nodesAll) take(node);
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
    if (node->tubePoint != Node::NO_POINT) return static_cast<double>(node->tubePoint);
    const Branch* axis = axisOf(*node);
    if (!axis || axis->parentBranch == nullptr) break;
    const Branch& parent = *axis->parentBranch;
    const auto parentIndex = static_cast<size_t>(axis->parentIndex);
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
void Grower::attachInstances(const AttachIndex& index, std::vector<float>& instances, int instanceCount, const std::vector<int32_t>& carriers, std::vector<double>& attach) const {
  attach.assign(size_t(instanceCount), -1);
  if (tubeNodePoints.empty()) return;
  for (int j = 0; j < instanceCount; j++) {
    const auto instanceIndex = size_t(j);
    const size_t rowStart = instanceIndex * LEAF_INST_STRIDE;
    const Vec3 position{instances[rowStart], instances[rowStart + 1], instances[rowStart + 2]};
    attach[instanceIndex] = attachPointOf(index, position, instanceIndex < carriers.size() ? carriers[instanceIndex] : -1);
    if (attach[instanceIndex] >= 0 && size_t(attach[instanceIndex]) < tubePointNode.size())
      instances[rowStart + 19] = static_cast<float>(js::Max(0, instances[rowStart + 19] - tubePointNode[size_t(attach[instanceIndex])]->wind[0]));
  }
}

// A flower or fruit stalk, or a tendril, on the wood moves with the tube point of the node it
// stands on (as a stalk's flower does), its sway its own beyond that point's.
void Grower::attachStalks(const AttachIndex& index) {
  for (const auto& organSet : bladeOrgans) {
    const bool tendrils = organSet->kind == OrganKind::Tendril;
    if (organSet->kind != OrganKind::Stalk && !tendrils) continue;
    for (Organ& organ : organSet->organs) {
      if ((!tendrils && !organ.stalk) || organ.car < 0) continue;
      const double point = attachPointOf(index, tendrils ? organ.position : organ.stalk->start, organ.car); // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
      if (point < 0) continue;
      organ.attachPoint = point;
      if (size_t(point) >= tubePointNode.size()) continue;
      const double pointSway = tubePointNode[size_t(point)]->wind[0];
      if (tendrils)
        organ.wind[0] = js::Max(0, organ.wind[0] - pointSway);
      else if (organ.stalk->anchor)
        organ.stalk->anchor->wind[0] = js::Max(0, organ.stalk->anchor->wind[0] - pointSway);
    }
  }
}

void Grower::releaseAxes() {
  branches = {};
  tubeAxes = {};
  matureList = {};
  aerialRoots = {};
  clusterRoots = {};
  tubePointNode = {};
  tubeNodePoints = {};
  clusterInstances = {};
  lateralRootBearings = {};
  cropMotions = {};
  nodeSupports = {};
  nodeRoots = {};
  cars = {};
  branchPool.clear();
  nodePool.clear();
  budPool.clear();
  for (LeafSet& leafSet : leafSets) leafSet.car = leafSet.windCar = {};
  for (ClusterSet& clusterSet : clusterSets) clusterSet.car = clusterSet.windCar = {};
  for (ReproductionSet& reproductionSet : reproductionSets) reproductionSet.car = reproductionSet.windCar = {};
}

// (an organ drawn so small stands for its base; its base moved in so many times at most)
constexpr double ORGAN_LEAST_SCALE = 1e-3;
constexpr int ORGAN_BASE_PASSES = 3;
void Grower::keepInBounds() {
  if (!support || !support->bounded) return;
  auto inside = [&](const Vec3& p) { return heightOf(p) < 0 || Inside(p, support); };
  auto fit = [&](const auto& fits) { return LargestFit(fits); };
  keepSetCropInBounds(inside, fit);
  setMoves.clear();
  // an instance row's base and axes (x, y, z of its template): grown smaller about the base
  auto fitRows = [&](std::vector<float>& rows, int count, const std::vector<const std::vector<float>*>& templates) {
    if (count <= 0) return;
    const size_t stride = rows.size() / size_t(count);
    for (int j = 0; j < count; j++) {
      float* row = &rows[size_t(j) * stride];
      Vec3 base = {row[0], row[1], row[2]};
      if (!inside(base) && KeepOut(base, support, 0))
        for (size_t k = 0; k < 3; k++) row[k] = static_cast<float>(base[k]);
      auto fits = [&](double scale) {
        for (const std::vector<float>* positions : templates)
          for (size_t i = 0; i + 2 < positions->size(); i += 3) {
            Vec3 world = base;
            for (size_t k = 0; k < 3; k++) world = vector3::AddScaled(world, {row[3 + 3 * k], row[4 + 3 * k], row[5 + 3 * k]}, scale * (*positions)[i + k]);
            if (!inside(world)) return false;
          }
        return true;
      };
      const double scale = fit(fits);
      for (size_t k = 3; k < 12; k++) row[k] = static_cast<float>(row[k] * scale);
    }
  };
  for (LeafSet& leafSet : leafSets)
    if (!leafSet.lods.empty()) fitRows(leafSet.instances, leafSet.instanceCount, {&leafSet.lods[0].positions});
  for (ReproductionSet& reproductionSet : reproductionSets) fitRows(reproductionSet.instances, reproductionSet.instanceCount, {&reproductionSet.templateMesh.positions});
  for (ClusterSet& clusterSet : clusterSets) {
    const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
    std::vector<const std::vector<float>*> templates = {&clusterTemplate.wood.positions};
    if (!clusterTemplate.levels.empty()) templates.push_back(&clusterTemplate.levels[0].positions);
    fitRows(clusterSet.instances, clusterSet.instanceCount, templates);
  }
  // a vertex at p pressed in (a recorded organ's at its age: p = position + (age - 1) rate)
  auto press = [&](std::vector<float>& positions, const std::vector<double>* rate, double age) {
    for (size_t i = 0; i + 2 < positions.size(); i += 3) {
      const double grown = rate && i + 2 < rate->size() ? age - 1 : 0;
      Vec3 p{};
      for (size_t k = 0; k < 3; k++) p[k] = positions[i + k] + grown * (rate ? (*rate)[i + k] : 0);
      if (inside(p) || !KeepOut(p, support, 0)) continue;
      for (size_t k = 0; k < 3; k++) positions[i + k] = static_cast<float>(p[k] - grown * (rate ? (*rate)[i + k] : 0));
    }
  };
  press(leaves->positions, nullptr, 1);
  press(reproduction->positions, nullptr, 1);
  // organs: a base outside moved in (as far as the least of it drawn needs), then shorter
  // about it till they fit (a stolon's run and a leaf's sheath with it; a stalk and a tendril
  // are kept as they are made: they start on stems kept inside); a recorded set's vertices
  // pressed in
  for (const std::unique_ptr<OrganSet>& organSet : bladeOrgans) {
    if (organSet->kind == OrganKind::Stalk || organSet->kind == OrganKind::Tendril) continue;
    if (organSet->kind == OrganKind::Linear) {
      press(organSet->mesh.positions, &organSet->rate, organSet->age);
      continue;
    }
    std::vector<Organ> organs = std::move(organSet->organs);
    for (Organ& organ : organs) {
      const LinearInAge length = organ.length, sheath = organ.sheath ? organ.sheath->length : LinearInAge{};
      const double fullRun = organ.fullRun;
      auto scaled = [&](double scale) {
        organ.length = {length[0] * scale, length[1] * scale};
        organ.fullRun = fullRun * scale;
        if (organ.sheath) organ.sheath->length = {sheath[0] * scale, sheath[1] * scale};
      };
      auto drawn = [&](double scale) {
        scaled(scale);
        organSet->organs.assign(1, organ);
        MeshBuffer mesh;
        EvalOrganSetBody(*organSet, organSet->age, mesh);
        return mesh;
      };
      auto fits = [&](double scale) {
        const MeshBuffer mesh = drawn(scale);
        for (size_t i = 0; i + 2 < mesh.positions.size(); i += 3)
          if (!inside({mesh.positions[i], mesh.positions[i + 1], mesh.positions[i + 2]})) return false;
        return true;
      };
      // (the organ drawn at its least moved by as much as takes its furthest point out in, a
      // few times over: the bound's surfaces may meet at a corner)
      for (int pass = 0; pass < ORGAN_BASE_PASSES && !fits(1); pass++) {
        const MeshBuffer least = drawn(ORGAN_LEAST_SCALE);
        double worstRoom = 0;
        Vec3 worst{};
        for (size_t i = 0; i + 2 < least.positions.size(); i += 3) {
          const Vec3 point = {least.positions[i], least.positions[i + 1], least.positions[i + 2]};
          const double room = inside(point) ? 0 : BoundsRoom(point, support);
          if (room < worstRoom) {
            worstRoom = room;
            worst = point;
          }
        }
        Vec3 kept = worst;
        if (!(worstRoom < 0) || !KeepInside(kept, support, 0)) break;
        const Vec3 shift = vector3::Sub(kept, worst);
        organ.base[0] = vector3::Add(organ.base[0], shift);
        organ.position = vector3::Add(organ.position, shift);
      }
      scaled(fit(fits));
    }
    organSet->organs = std::move(organs);
  }
  keepCropInBounds(inside, fit);
}

// The past crops' sag set in the wood (cropBend's set move) carries what a carrier carries (its
// instances, mesh vertices and organs) only as far as keeps it inside the bounds, the same share
// of the way for all of it, so a fruit stays on its stalk's end; the further move under the
// full crop is kept as it was, from there. (The wood's own points are each kept inside as bent.)
template <typename Inside, typename Fit>
void Grower::keepSetCropInBounds(const Inside& inside, const Fit& fit) {
  struct SetPoint {
    Vec3 rest{}, now{};
  };
  std::map<int32_t, std::vector<SetPoint>> carried;
  auto movesOf = [&](const std::vector<float>& values) -> std::vector<float>* {
    const auto found = setMoves.find(&values);
    return found == setMoves.end() ? nullptr : &found->second;
  };
  auto instancePoints = [&](const std::vector<float>& rows, int count, const std::vector<int32_t>& car, const std::vector<const std::vector<float>*>& templates) {
    const std::vector<float>* moves = movesOf(rows);
    if (count <= 0 || !moves || moves->size() < size_t(count) * 3) return;
    const size_t stride = rows.size() / size_t(count);
    for (int j = 0; j < count && size_t(j) < car.size(); j++) {
      const Vec3 move = {(*moves)[size_t(j) * 3], (*moves)[size_t(j) * 3 + 1], (*moves)[size_t(j) * 3 + 2]};
      if (car[size_t(j)] < 0 || !(vector3::Len(move) > 0)) continue;
      const float* row = &rows[size_t(j) * stride];
      const Vec3 base = {row[0], row[1], row[2]};
      std::vector<SetPoint>& points = carried[car[size_t(j)]];
      for (const std::vector<float>* positions : templates)
        for (size_t i = 0; i + 2 < positions->size(); i += 3) {
          Vec3 local{};
          for (size_t k = 0; k < 3; k++) local = vector3::AddScaled(local, {row[3 + 3 * k], row[4 + 3 * k], row[5 + 3 * k]}, (*positions)[i + k]);
          const Vec3 now = vector3::Add(base, local);
          points.push_back({vector3::Sub(now, move), now});
        }
    }
  };
  for (const LeafSet& leafSet : leafSets)
    if (!leafSet.lods.empty()) instancePoints(leafSet.instances, leafSet.instanceCount, leafSet.car, {&leafSet.lods[0].positions});
  for (const ReproductionSet& reproductionSet : reproductionSets) instancePoints(reproductionSet.instances, reproductionSet.instanceCount, reproductionSet.car, {&reproductionSet.templateMesh.positions});
  for (const ClusterSet& clusterSet : clusterSets) {
    const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
    std::vector<const std::vector<float>*> templates = {&clusterTemplate.wood.positions};
    if (!clusterTemplate.levels.empty()) templates.push_back(&clusterTemplate.levels[0].positions);
    instancePoints(clusterSet.instances, clusterSet.instanceCount, clusterSet.car, templates);
  }
  auto eachMeshVertex = [&](MeshBuffer& mesh, const auto& each) {
    std::vector<float>* moves = movesOf(mesh.positions);
    if (!moves) return;
    for (size_t run = 0; run < mesh.carRuns.size(); run++) {
      const int32_t carrier = mesh.carRuns[run].car;
      const uint32_t end = run + 1 < mesh.carRuns.size() ? mesh.carRuns[run + 1].firstVertex : mesh.count;
      for (uint32_t vertex = mesh.carRuns[run].firstVertex; carrier >= 0 && vertex < end && size_t(vertex) * 3 + 2 < moves->size(); vertex++) each(carrier, &mesh.positions[size_t(vertex) * 3], &(*moves)[size_t(vertex) * 3]);
    }
  };
  for (MeshBuffer* mesh : {&wood, leaves, reproduction})
    eachMeshVertex(*mesh, [&](int32_t carrier, const float* position, const float* move) {
      const Vec3 now = {position[0], position[1], position[2]};
      carried[carrier].push_back({vector3::Sub(now, {move[0], move[1], move[2]}), now});
    });
  // an organ's place before its set sag: its mesh without its bend
  for (const std::unique_ptr<OrganSet>& organSet : bladeOrgans) {
    std::vector<Organ> organs = std::move(organSet->organs);
    for (const Organ& organ : organs) {
      if (organ.car < 0 || !organ.hasBend) continue;
      Organ unbent = organ;
      unbent.hasBend = false;
      MeshBuffer now, rest;
      organSet->organs.assign(1, organ);
      EvalOrganSetBody(*organSet, organSet->age, now);
      organSet->organs.assign(1, unbent);
      EvalOrganSetBody(*organSet, organSet->age, rest);
      std::vector<SetPoint>& points = carried[organ.car];
      for (size_t i = 0; i + 2 < now.positions.size() && i + 2 < rest.positions.size(); i += 3)
        points.push_back({{rest.positions[i], rest.positions[i + 1], rest.positions[i + 2]}, {now.positions[i], now.positions[i + 1], now.positions[i + 2]}});
    }
    organSet->organs = std::move(organs);
  }
  std::map<int32_t, double> shares;
  for (const auto& [carrier, points] : carried) {
    auto fits = [&](double share) { return std::ranges::all_of(points, [&](const SetPoint& point) { return !inside(point.rest) || inside(vector3::Lerp(point.rest, point.now, share)); }); }; // NOLINT(clang-analyzer-core.CallAndMessage): every point is set where it is pushed
    const double share = fit(fits);
    if (share < 1) shares[carrier] = share;
  }
  if (shares.empty()) return;
  auto shareOf = [&](int32_t carrier) {
    const auto found = shares.find(carrier);
    return found == shares.end() ? 1.0 : found->second;
  };
  // (a place taken back from where the sag left it toward where it was, the move kept as cut)
  auto cut = [&](float* position, float* move, double share) {
    for (size_t k = 0; k < 3; k++) {
      const double rest = position[k] - move[k];
      move[k] = static_cast<float>(move[k] * share);
      position[k] = static_cast<float>(rest + move[k]);
    }
  };
  auto cutRows = [&](std::vector<float>& rows, int count, const std::vector<int32_t>& car) {
    std::vector<float>* moves = movesOf(rows);
    if (count <= 0 || !moves) return;
    const size_t stride = rows.size() / size_t(count);
    for (int j = 0; j < count && size_t(j) < car.size() && size_t(j) * 3 + 2 < moves->size(); j++) {
      const double share = shareOf(car[size_t(j)]);
      if (share < 1) cut(&rows[size_t(j) * stride], &(*moves)[size_t(j) * 3], share);
    }
  };
  for (LeafSet& leafSet : leafSets) cutRows(leafSet.instances, leafSet.instanceCount, leafSet.car);
  for (ReproductionSet& reproductionSet : reproductionSets) cutRows(reproductionSet.instances, reproductionSet.instanceCount, reproductionSet.car);
  for (ClusterSet& clusterSet : clusterSets) cutRows(clusterSet.instances, clusterSet.instanceCount, clusterSet.car);
  for (MeshBuffer* mesh : {&wood, leaves, reproduction})
    eachMeshVertex(*mesh, [&](int32_t carrier, float* position, float* move) {
      const double share = shareOf(carrier);
      if (share < 1) cut(position, move, share);
    });
  // (a node's set transform taken that share of the way from none, its full-crop transform
  // moved with it: the further move under the crop as it was)
  constexpr size_t BEND_NODE = 27, BEND_NOW = 3, BEND_FULL = 15, BEND_TRANSFORM = 12;
  constexpr std::array<double, BEND_TRANSFORM> NONE = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
  for (const std::unique_ptr<OrganSet>& organSet : bladeOrgans)
    for (Organ& organ : organSet->organs) {
      if (organ.car < 0 || !organ.hasBend) continue;
      const double share = shareOf(organ.car);
      if (share >= 1) continue;
      for (size_t node = 0; node + BEND_NODE <= organ.bend.size(); node += BEND_NODE)
        for (size_t k = 0; k < BEND_TRANSFORM; k++) {
          const double now = organ.bend[node + BEND_NOW + k], cutNow = NONE[k] + (now - NONE[k]) * share;
          organ.bend[node + BEND_NOW + k] = cutNow;
          organ.bend[node + BEND_FULL + k] += cutNow - now;
        }
    }
}

// Under the full crop (PlantOutput.cropLoad 1): what a carrier carries sags no further than
// keeps it inside the bounds, its further move (its instances' cropOffsets and cropTurns, its
// mesh vertices' cropOffsets, its stalks' and axis organs' full-crop transforms) cut to the
// largest share that does, the same for all it carries, so a fruit stays on its stalk's end
template <typename Inside, typename Fit>
void Grower::keepCropInBounds(const Inside& inside, const Fit& fit) {
  // each carrier's points: where they are, and where under the full crop
  struct CropPoint {
    Vec3 now{}, full{};
  };
  std::map<int32_t, std::vector<CropPoint>> carried;
  auto instancePoints = [&](const std::vector<float>& rows, int count, const std::vector<int32_t>& car, const std::vector<float>& cropOffsets, const std::vector<float>* cropTurns,
                            const std::vector<const std::vector<float>*>& templates) {
    if (count <= 0 || car.empty() || cropOffsets.size() < size_t(count) * 3) return;
    const size_t stride = rows.size() / size_t(count);
    for (int j = 0; j < count; j++) {
      const int32_t carrier = car[size_t(j)];
      const Vec3 offset = {cropOffsets[size_t(j) * 3], cropOffsets[size_t(j) * 3 + 1], cropOffsets[size_t(j) * 3 + 2]};
      const Vec3 turn = cropTurns && cropTurns->size() >= size_t(count) * 3 ? Vec3{(*cropTurns)[size_t(j) * 3], (*cropTurns)[size_t(j) * 3 + 1], (*cropTurns)[size_t(j) * 3 + 2]} : Vec3{};
      const double angle = vector3::Len(turn);
      if (carrier < 0 || (!(vector3::Len(offset) > 0) && !(angle > 0))) continue;
      const float* row = &rows[size_t(j) * stride];
      const Vec3 base = {row[0], row[1], row[2]};
      std::vector<CropPoint>& points = carried[carrier];
      for (const std::vector<float>* positions : templates)
        for (size_t i = 0; i + 2 < positions->size(); i += 3) {
          Vec3 local{};
          for (size_t k = 0; k < 3; k++) local = vector3::AddScaled(local, {row[3 + 3 * k], row[4 + 3 * k], row[5 + 3 * k]}, (*positions)[i + k]);
          const Vec3 turned = angle > 0 ? vector3::RotAxis(local, vector3::Scale(turn, 1 / angle), angle) : local;
          points.push_back({vector3::Add(base, local), vector3::Add(vector3::Add(base, offset), turned)});
        }
    }
  };
  for (const LeafSet& leafSet : leafSets)
    if (!leafSet.lods.empty()) instancePoints(leafSet.instances, leafSet.instanceCount, leafSet.car, leafSet.cropOffsets, nullptr, {&leafSet.lods[0].positions});
  for (const ReproductionSet& reproductionSet : reproductionSets)
    instancePoints(reproductionSet.instances, reproductionSet.instanceCount, reproductionSet.car, reproductionSet.cropOffsets, &reproductionSet.cropTurns, {&reproductionSet.templateMesh.positions});
  for (const ClusterSet& clusterSet : clusterSets) {
    const ClusterTemplate& clusterTemplate = (*clusterContext->pool)[size_t(clusterSet.templateIndex)];
    std::vector<const std::vector<float>*> templates = {&clusterTemplate.wood.positions};
    if (!clusterTemplate.levels.empty()) templates.push_back(&clusterTemplate.levels[0].positions);
    instancePoints(clusterSet.instances, clusterSet.instanceCount, clusterSet.car, clusterSet.cropOffsets, nullptr, templates);
  }
  auto meshPoints = [&](const MeshBuffer& mesh) {
    if (!mesh.hasCropOffsets) return;
    for (size_t run = 0; run < mesh.carRuns.size(); run++) {
      const int32_t carrier = mesh.carRuns[run].car;
      const uint32_t end = run + 1 < mesh.carRuns.size() ? mesh.carRuns[run + 1].firstVertex : mesh.count;
      if (carrier < 0) continue;
      for (uint32_t vertex = mesh.carRuns[run].firstVertex; vertex < end && size_t(vertex) * 3 + 2 < mesh.cropOffsets.size(); vertex++) {
        const Vec3 at = {mesh.positions[vertex * 3], mesh.positions[vertex * 3 + 1], mesh.positions[vertex * 3 + 2]};
        carried[carrier].push_back({at, vector3::Add(at, {mesh.cropOffsets[vertex * 3], mesh.cropOffsets[vertex * 3 + 1], mesh.cropOffsets[vertex * 3 + 2]})});
      }
    }
  };
  meshPoints(*leaves);
  meshPoints(*reproduction);
  for (const std::unique_ptr<OrganSet>& organSet : bladeOrgans) {
    std::vector<Organ> organs = std::move(organSet->organs);
    for (const Organ& organ : organs) {
      if (organ.car < 0 || !organ.hasBend) continue;
      organSet->organs.assign(1, organ);
      MeshBuffer mesh;
      EvalOrganSetBody(*organSet, organSet->age, mesh);
      std::vector<CropPoint>& points = carried[organ.car];
      for (size_t i = 0; i + 2 < mesh.positions.size() && i + 2 < mesh.cropOffsets.size(); i += 3) {
        const Vec3 at = {mesh.positions[i], mesh.positions[i + 1], mesh.positions[i + 2]};
        points.push_back({at, vector3::Add(at, {mesh.cropOffsets[i], mesh.cropOffsets[i + 1], mesh.cropOffsets[i + 2]})});
      }
    }
    organSet->organs = std::move(organs);
  }
  // each carrier's share
  std::map<int32_t, double> shares;
  for (const auto& [carrier, points] : carried) {
    auto fits = [&](double share) { return std::ranges::all_of(points, [&](const CropPoint& point) { return !inside(point.now) || inside(vector3::Lerp(point.now, point.full, share)); }); }; // NOLINT(clang-analyzer-core.CallAndMessage): every point is set where it is pushed
    const double share = fit(fits);
    if (share < 1) shares[carrier] = share;
  }
  if (shares.empty()) return;
  auto shareOf = [&](int32_t carrier) {
    const auto found = shares.find(carrier);
    return found == shares.end() ? 1.0 : found->second;
  };
  auto scaleRows = [&](int count, const std::vector<int32_t>& car, std::vector<float>& cropOffsets, std::vector<float>* cropTurns) {
    for (int j = 0; j < count && size_t(j) < car.size(); j++) {
      const double share = shareOf(car[size_t(j)]);
      if (share >= 1) continue;
      for (size_t k = 0; k < 3; k++) {
        if (size_t(j) * 3 + k < cropOffsets.size()) cropOffsets[size_t(j) * 3 + k] = static_cast<float>(cropOffsets[size_t(j) * 3 + k] * share);
        if (cropTurns && size_t(j) * 3 + k < cropTurns->size()) (*cropTurns)[size_t(j) * 3 + k] = static_cast<float>((*cropTurns)[size_t(j) * 3 + k] * share);
      }
    }
  };
  for (LeafSet& leafSet : leafSets) scaleRows(leafSet.instanceCount, leafSet.car, leafSet.cropOffsets, nullptr);
  for (ReproductionSet& reproductionSet : reproductionSets) scaleRows(reproductionSet.instanceCount, reproductionSet.car, reproductionSet.cropOffsets, &reproductionSet.cropTurns);
  for (ClusterSet& clusterSet : clusterSets) scaleRows(clusterSet.instanceCount, clusterSet.car, clusterSet.cropOffsets, nullptr);
  for (MeshBuffer* mesh : {leaves, reproduction}) {
    if (!mesh->hasCropOffsets) continue;
    for (size_t run = 0; run < mesh->carRuns.size(); run++) {
      const double share = mesh->carRuns[run].car < 0 ? 1 : shareOf(mesh->carRuns[run].car);
      const uint32_t end = run + 1 < mesh->carRuns.size() ? mesh->carRuns[run + 1].firstVertex : mesh->count;
      for (uint32_t vertex = mesh->carRuns[run].firstVertex; share < 1 && vertex < end && size_t(vertex) * 3 + 2 < mesh->cropOffsets.size(); vertex++)
        for (size_t k = 0; k < 3; k++) mesh->cropOffsets[vertex * 3 + k] = static_cast<float>(mesh->cropOffsets[vertex * 3 + k] * share);
    }
  }
  // (a node's full-crop transform taken that share of the way from its transform now: its
  // vertices' further move, linear in it, cut by the share)
  constexpr size_t BEND_NODE = 27, BEND_NOW = 3, BEND_FULL = 15, BEND_TRANSFORM = 12;
  for (const std::unique_ptr<OrganSet>& organSet : bladeOrgans)
    for (Organ& organ : organSet->organs) {
      if (organ.car < 0 || !organ.hasBend) continue;
      const double share = shareOf(organ.car);
      if (share >= 1) continue;
      for (size_t node = 0; node + BEND_NODE <= organ.bend.size(); node += BEND_NODE)
        for (size_t k = 0; k < BEND_TRANSFORM; k++) {
          const double now = organ.bend[node + BEND_NOW + k];
          organ.bend[node + BEND_FULL + k] = now + (organ.bend[node + BEND_FULL + k] - now) * share;
        }
    }
}

void Grower::finish() {
  taproot();
  tubers();
  keepInBounds();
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
      const std::vector<float>& instances = clusterSet.instances;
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
  // the rows gone by the age kept compact as they were made (keepLeafRow): attached as the
  // others are, and never moved by the crop
  for (LeafSet& leafSet : leafSets) {
    if (!leafSet.gone) continue;
    LeafSet::Gone& gone = *leafSet.gone;
    gone.attach.assign(gone.rows.size(), -1);
    if (!tubeNodePoints.empty())
      for (size_t j = 0; j < gone.rows.size(); j++) {
        GoneRows::Row& row = gone.rows.rows[j];
        const std::array<float, 3> position = gone.rows.position(j);
        const double point = attachPointOf(windIndex, {position[0], position[1], position[2]}, j < gone.windCar.size() ? gone.windCar[j] : -1);
        gone.attach[j] = int32_t(point);
        if (point >= 0 && size_t(point) < tubePointNode.size()) row.sway = static_cast<float>(js::Max(0, row.sway - tubePointNode[size_t(point)]->wind[0]));
      }
    std::vector<int32_t>().swap(gone.windCar);
    gone.hasCropOffsets = leafSet.hasCropOffsets;
    if (gone.hasCropOffsets) gone.cropOffsets.assign(size_t(gone.instanceCount) * 3, 0.0F);
  }
  // Playback: the instances still in a set but gone by the age (the cluster reference tree's)
  // move apart (st.gone), so the set itself is the plant at the age
  const LeafTone tone(config);
  const double litterYears = js::Max(0, config.leafLitterYears);
  for (LeafSet& leafSet : leafSets) {
    const std::vector<float>& lifetimes = leafSet.life;
    if (lifetimes.empty() || !leafSet.instanceCount || leafSet.gone) continue;
    int goneCount = 0;
    for (int j = 0; j < leafSet.instanceCount; j++)
      if (lifetimes[size_t(2 * j + 1)] <= ageYears) goneCount++;
    if (!goneCount) continue;
    LeafSet::Gone& gone = goneOf(leafSet);
    gone.hasCropOffsets = leafSet.hasCropOffsets;
    gone.instanceCount = goneCount;
    // the gone rows kept compact (and those on the ground at the age as litter), the rows
    // there at the age closing up in place
    const bool litters = !leafSet.isWood && litterYears > 0 && upAxis[1] > 0.3;
    gone.attach.reserve(size_t(goneCount));
    if (gone.hasCropOffsets) gone.cropOffsets.reserve(size_t(goneCount) * 3);
    const bool hasCar = !leafSet.car.empty();
    auto moveBlock = [](auto& values, size_t width, size_t from, size_t to) { std::copy_n(values.begin() + long(from * width), width, values.begin() + long(to * width)); };
    size_t keptCount = 0;
    for (int j = 0; j < leafSet.instanceCount; j++) {
      const auto instanceIndex = size_t(j);
      const float* row = &leafSet.instances[instanceIndex * LEAF_INST_STRIDE];
      const std::array<float, 2> lifespan{lifetimes[2 * instanceIndex], lifetimes[2 * instanceIndex + 1]};
      if (lifespan[1] <= ageYears) {
        gone.rows.add(row, &leafSet.timeline[instanceIndex * 4], lifespan, &tone);
        gone.attach.push_back(int32_t(leafSet.attach[instanceIndex]));
        if (gone.hasCropOffsets) gone.cropOffsets.insert(gone.cropOffsets.end(), leafSet.cropOffsets.begin() + long(instanceIndex * 3), leafSet.cropOffsets.begin() + long(instanceIndex * 3 + 3));
        const float fell = lifespan[1];
        if (litters && fell <= ageYears && ageYears + drying.years < fell + litterYears) Extend(gone.litter, std::array<float, LeafSet::LITTER_STRIDE>{row[0], row[1], row[2], row[9], row[10], row[11], row[17], row[18], fell});
        continue;
      }
      if (keptCount != instanceIndex) {
        moveBlock(leafSet.instances, LEAF_INST_STRIDE, instanceIndex, keptCount);
        moveBlock(leafSet.timeline, 4, instanceIndex, keptCount);
        moveBlock(leafSet.life, 2, instanceIndex, keptCount);
        if (leafSet.hasCropOffsets) moveBlock(leafSet.cropOffsets, 3, instanceIndex, keptCount);
        leafSet.attach[keptCount] = leafSet.attach[instanceIndex];
        if (hasCar) leafSet.car[keptCount] = leafSet.car[instanceIndex];
      }
      keptCount++;
    }
    leafSet.instances.resize(keptCount * LEAF_INST_STRIDE);
    leafSet.instances.shrink_to_fit();
    leafSet.attach.resize(keptCount);
    leafSet.attach.shrink_to_fit();
    leafSet.timeline.resize(keptCount * 4);
    leafSet.life.resize(keptCount * 2);
    if (leafSet.hasCropOffsets) leafSet.cropOffsets.resize(keptCount * 3);
    if (hasCar) leafSet.car.resize(keptCount);
    leafSet.instanceCount = int(keptCount);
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
      reproductionSet.cropTurns.resize(std::max(reproductionSet.cropTurns.size(), size_t(reproductionSet.instanceCount) * 3), 0.0);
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
  trimStreams();
}

void Grower::trimStreams() {
  auto trim = [](auto&... streams) { (streams.shrink_to_fit(), ...); };
  for (LeafSet& leafSet : leafSets) trim(leafSet.instances, leafSet.timeline, leafSet.life, leafSet.cropOffsets, leafSet.attach, leafSet.car, leafSet.windCar);
  for (ClusterSet& clusterSet : clusterSets) trim(clusterSet.instances, clusterSet.life, clusterSet.cropOffsets, clusterSet.attach, clusterSet.car, clusterSet.windCar);
  for (ReproductionSet& reproductionSet : reproductionSets)
    trim(reproductionSet.instances, reproductionSet.timeline, reproductionSet.life, reproductionSet.anchor, reproductionSet.cropOffsets, reproductionSet.attach, reproductionSet.car, reproductionSet.windCar);
}

} // namespace verdant
