// Twig clusters: a tree's small twigs and their foliage are cut into clusters; a reference
// tree of the same settings bakes a pool of them into their own frames, and a plant grown
// with the pool draws each of its clusters as an instance of the nearest template.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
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
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Support.hpp"

namespace verdant {

namespace {
constexpr double CLUSTER_SCALE_MIN = 0.8, CLUSTER_SCALE_MAX = 1.25;
constexpr double CLUSTER_REF_SEED = 0x5EEDC1;
constexpr int NEEDLE_LEVELS = 5;              // NEEDLE_LOD_STEPS (a blade cluster has BLADE_LOD_LEVELS: one more, after the full one)
constexpr int CLUSTER_THIN_LEVELS = 2;        // further levels of a blade cluster, each keeping half the leaves of the one before
constexpr double CLUSTER_THIN_LEAVES_MIN = 4; // a cluster of fewer leaves has none
constexpr double CLUSTER_LEVEL_TRIANGLE_BUDGET = 40000;
// The wood at a needle shoot's levels 2 on (a blade cluster's 3 on: these by its level less one): every WOOD_SIDE_STEP'th side of a twig's sweep,
// and its line within WOOD_LINE_TOLERANCE × lodSize (half a pixel where a viewer picks the
// level: a leaf's rows BLADE_LOD_PX apart, a needle a pixel wide at its step)
constexpr int WOOD_LEVEL_FIRST = 2;
constexpr uint32_t WOOD_SIDE_STEP[NEEDLE_LEVELS] = {1, 1, 1, 2, 2};
constexpr double WOOD_LINE_TOLERANCE_BLADES[NEEDLE_LEVELS] = {0, 0, 1.0 / 32, 1.0 / 16, 1.0 / 8};
constexpr double WOOD_LINE_TOLERANCE_NEEDLES[NEEDLE_LEVELS] = {0, 0, 1, 2, 4};
constexpr uint32_t WOOD_DOME_RINGS = 3; // a sweep's last rings: its tip's dome

template <class Real>
Vec3 Sl3(const std::vector<Real>& values, uint32_t vertex) { return {values[vertex * 3], values[vertex * 3 + 1], values[vertex * 3 + 2]}; }

double DescDist(const std::array<double, 8>& a, const std::array<double, 8>& b) {
  double squaredDistance = 0;
  for (size_t i = 0; i < a.size(); i++) squaredDistance += (a[i] - b[i]) * (a[i] - b[i]);
  return squaredDistance;
}

void CopyVertex(MeshBuffer& out, const MeshBuffer& source, uint32_t vertex) {
  out.addVertex(Sl3(source.positions, vertex), Sl3(source.normals, vertex), source.uv[vertex * 2], source.uv[vertex * 2 + 1], ColAt(source, vertex), Sl3(source.wind, vertex), source.order[vertex], source.occlusion[vertex]);
}

// A twig's sweep in a cluster's wood: rings of sides + 1 vertices from firstVertex, base
// first, the last WOOD_DOME_RINGS its tip's dome
struct Sweep {
  uint32_t firstVertex, ringCount, sides;
};

// A sweep with every sideStep'th side, only the rings the line through their centres needs
// to stay within tolerance (of place and of radius), and its dome as a cone to its apex
void CoarsenSweep(MeshBuffer& out, const MeshBuffer& wood, const Sweep& sweep, uint32_t sideStep, double tolerance) {
  const uint32_t stride = sweep.sides + 1, bodyCount = sweep.ringCount - WOOD_DOME_RINGS;
  std::vector<Vec3> centres(bodyCount);
  std::vector<double> radii(bodyCount);
  for (uint32_t ring = 0; ring < bodyCount; ring++) {
    Vec3 sum{};
    for (uint32_t side = 0; side < sweep.sides; side++) sum = vector3::Add(sum, Sl3(wood.positions, sweep.firstVertex + ring * stride + side));
    centres[ring] = vector3::Scale(sum, 1.0 / sweep.sides);
    radii[ring] = vector3::Len(vector3::Sub(Sl3(wood.positions, sweep.firstVertex + ring * stride), centres[ring]));
  }
  std::vector<bool> kept(bodyCount, false);
  kept[0] = kept[bodyCount - 1] = true;
  std::vector<std::pair<uint32_t, uint32_t>> spans{{0, bodyCount - 1}};
  while (!spans.empty()) {
    const auto [from, until] = spans.back();
    spans.pop_back();
    const Vec3 chord = vector3::Sub(centres[until], centres[from]);
    const double chordSquared = vector3::Dot(chord, chord);
    double worst = tolerance;
    uint32_t worstRing = from;
    for (uint32_t ring = from + 1; ring < until; ring++) {
      const Vec3 offset = vector3::Sub(centres[ring], centres[from]);
      const double along = chordSquared > 0 ? Clamp(vector3::Dot(offset, chord) / chordSquared, 0, 1) : 0;
      const double error = js::Max(vector3::Len(vector3::Sub(offset, vector3::Scale(chord, along))), js::Abs(radii[ring] - Mix(radii[from], radii[until], along)));
      if (error > worst) {
        worst = error;
        worstRing = ring;
      }
    }
    if (worstRing != from) {
      kept[worstRing] = true;
      spans.emplace_back(from, worstRing);
      spans.emplace_back(worstRing, until);
    }
  }
  const uint32_t baseVertex = out.count, coarseSides = sweep.sides / sideStep, coarseStride = coarseSides + 1;
  uint32_t coarseRings = 0;
  auto copyRing = [&](uint32_t ring) {
    for (uint32_t side = 0; side <= sweep.sides; side += sideStep) CopyVertex(out, wood, sweep.firstVertex + ring * stride + side);
    coarseRings++;
  };
  for (uint32_t ring = 0; ring < bodyCount; ring++)
    if (kept[ring]) copyRing(ring);
  copyRing(sweep.ringCount - 1);
  for (uint32_t ring = 0; ring + 1 < coarseRings; ring++)
    for (uint32_t side = 0; side < coarseSides; side++) {
      const uint32_t lowerVertex = baseVertex + ring * coarseStride + side, upperVertex = lowerVertex + coarseStride;
      out.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
    }
}

// a point and a direction in a cluster's frame (origin at its base, 1 its size)
struct Frame {
  const ClusterDesc& cluster;
  double inverseSize;
  Vec3 base; // the cluster's base, where the past crops' set left it (as its wood and leaves)
  Vec3 local(const Vec3& point) const {
    const Vec3 offset = vector3::Sub(point, base);
    return {vector3::Dot(offset, cluster.right) * inverseSize, vector3::Dot(offset, cluster.upward) * inverseSize, vector3::Dot(offset, cluster.heading) * inverseSize};
  }
  Vec3 localDirection(const Vec3& direction) const { return {vector3::Dot(direction, cluster.right), vector3::Dot(direction, cluster.upward), vector3::Dot(direction, cluster.heading)}; }
};

// a timeline time at or past which a leaf never goes
constexpr double NEVER_FALLS = 1e5;

// One cluster in its frame
ClusterTemplate BakeCluster(const Grower& referenceTree, const Branch* root) {
  const ClusterDesc& cluster = *root->cluster;
  // its leaves each their own pigment, and the cluster its own (Pack: CLUSTER_PIGMENT_SHARE of the spread each)
  const LeafTone tone(referenceTree.config);
  // (the reference tree's meshes are bent by its past crops: the template is the twig as it
  // hangs from its base, which the limb's sag carries with it)
  Vec3 base = cluster.base;
  const Node& baseNode = *root->nodes[0];
  if (baseNode.hasCropMotion()) {
    const Rigid& set = referenceTree.cropOf(baseNode).set;
    base = {set.rotation[0] * base[0] + set.rotation[1] * base[1] + set.rotation[2] * base[2] + set.translation[0], set.rotation[3] * base[0] + set.rotation[4] * base[1] + set.rotation[5] * base[2] + set.translation[1],
            set.rotation[6] * base[0] + set.rotation[7] * base[1] + set.rotation[8] * base[2] + set.translation[2]};
  }
  const Frame frame{cluster, 1 / cluster.size, base};
  auto copyRanges = [&](MeshBuffer& out, const MeshBuffer& source, const std::vector<RecordRange>& ranges) {
    for (const RecordRange& range : ranges) {
      const uint32_t base = out.count;
      for (uint32_t vertex = range.from.vertexCount; vertex < range.until.vertexCount; vertex++) {
        if (source.hasTimelines)
          out.newTimeline = Timeline{source.timelines[vertex * 4], source.timelines[vertex * 4 + 1], source.timelines[vertex * 4 + 2], source.timelines[vertex * 4 + 3]};
        else
          out.newTimeline.reset();
        out.addVertex(frame.local(Sl3(source.positions, vertex)), frame.localDirection(Sl3(source.normals, vertex)), source.uv[vertex * 2], source.uv[vertex * 2 + 1], ColAt(source, vertex), Sl3(source.wind, vertex),
                      source.order[vertex], source.occlusion[vertex]);
        out.newTimeline.reset();
      }
      out.copyTriangles(source.indices, range.from.indexCount, range.until.indexCount - range.from.indexCount, range.from.vertexCount, base);
    }
  };
  ClusterTemplate clusterTemplate;
  // each axis's wood in the template: a sweep to coarsen, or vertices and indices to keep
  struct WoodPiece {
    uint32_t firstVertex, vertexCount;
    size_t firstIndex, indexCount;
    uint32_t sides;
  };
  std::vector<WoodPiece> woodPieces;
  for (const Branch* branch : cluster.branches) {
    const uint32_t firstVertex = clusterTemplate.wood.count;
    const size_t firstIndex = clusterTemplate.wood.indices.size();
    copyRanges(clusterTemplate.wood, referenceTree.wood, branch->recordRanges(true));
    woodPieces.push_back({firstVertex, clusterTemplate.wood.count - firstVertex, firstIndex, clusterTemplate.wood.indices.size() - firstIndex, branch->recordRanges(true).size() == 1 ? static_cast<uint32_t>(branch->woodSides) : 0});
  }
  // the cluster's leaf instances: [set, first, end) per branch and pass
  struct Run {
    const Grower::LeafSet* leafSet;
    size_t first, end;
  };
  std::vector<Run> runs, woodRuns;
  for (const Branch* branch : cluster.branches)
    for (const RecordRange& range : branch->recordRanges(false))
      for (size_t k = 0; k < range.until.leafSetSizes.size(); k++) {
        const size_t first = (k < range.from.leafSetSizes.size() ? range.from.leafSetSizes[k] : 0) / LEAF_INST_STRIDE, end = range.until.leafSetSizes[k] / LEAF_INST_STRIDE;
        const Grower::LeafSet& leafSet = referenceTree.leafSets[k];
        if (end > first) (leafSet.isWood ? woodRuns : runs).push_back({&leafSet, first, end});
      }
  // spines and prickles go with the wood, at its one level
  for (const Run& run : woodRuns) {
    const MeshBuffer& lodMesh = run.leafSet->lods[std::min<size_t>(1, run.leafSet->lods.size() - 1)];
    for (size_t j = run.first; j < run.end; j++) ExpandLeafInstance(clusterTemplate.wood, lodMesh, run.leafSet->instances, j * LEAF_INST_STRIDE, &cluster, frame.base, nullptr, 0);
  }
  double bladeCount = 0, needleCount = 0, sizeSum = 0;
  for (const Run& run : runs) {
    const auto instanceCount = static_cast<double>(run.end - run.first);
    if (!IsUndef(run.leafSet->needleWidth)) {
      needleCount += instanceCount;
      sizeSum += run.leafSet->needleWidth * instanceCount;
    } else {
      bladeCount += instanceCount;
      size_t source = 0; // (its leaf set's in fallenSources)
      if (referenceTree.config.leafLitterYears > 0) {
        const uint64_t key = LeafSetKey(*run.leafSet);
        while (source < clusterTemplate.fallenSources.size() && clusterTemplate.fallenSources[source] != key) source++;
        if (source == clusterTemplate.fallenSources.size()) clusterTemplate.fallenSources.push_back(key);
      }
      for (size_t j = run.first; j < run.end; j++) {
        const size_t offset = j * LEAF_INST_STRIDE;
        if (referenceTree.config.leafLitterYears > 0) {
          const Vec3 place = frame.local({run.leafSet->instances[offset], run.leafSet->instances[offset + 1], run.leafSet->instances[offset + 2]});
          const double goneAt = run.leafSet->timeline.size() > j * 4 + 3 ? run.leafSet->timeline[j * 4 + 3] : NEVER_FALLS;
          Append(clusterTemplate.fallen, {place[0], place[1], place[2], js::Hypot(run.leafSet->instances[offset + 9], run.leafSet->instances[offset + 10], run.leafSet->instances[offset + 11]) * frame.inverseSize,
                                          goneAt < 0 || goneAt >= NEVER_FALLS ? -1 : goneAt - js::Floor(goneAt), run.leafSet->instances[offset + 18], double(source)});
        }
        sizeSum += js::Hypot(run.leafSet->instances[offset + 9], run.leafSet->instances[offset + 10], run.leafSet->instances[offset + 11]) * js::OrElse(run.leafSet->lodSize, 1);
      }
    }
  }
  clusterTemplate.needles = needleCount > bladeCount;
  const int clusterLevels = clusterTemplate.needles ? NEEDLE_LEVELS : BLADE_LOD_LEVELS;
  auto lodMeshOf = [](const Run& run, int level) {
    for (int lod = std::min(level, static_cast<int>(run.leafSet->lods.size()) - 1); lod >= 0; lod--)
      if (!run.leafSet->lods[size_t(lod)].indices.empty()) return &run.leafSet->lods[size_t(lod)];
    return run.leafSet->lods.data();
  };
  // the finest level whose leaves fit the budget (fine compound leaves would fill memory)
  int finestLevel = 0;
  for (; finestLevel < clusterLevels - 1; finestLevel++) {
    double triangles = 0;
    for (const Run& run : runs) triangles += static_cast<double>(run.end - run.first) * static_cast<double>(lodMeshOf(run, finestLevel)->indices.size()) / 3;
    if (triangles <= CLUSTER_LEVEL_TRIANGLE_BUDGET) break;
  }
  size_t finestIndexCount = 0; // of the last level kept
  for (int level = 0; level < clusterLevels; level++) {
    MeshBuffer mesh;
    for (const Branch* branch : cluster.branches) copyRanges(mesh, *referenceTree.leaves, branch->recordRanges(false));
    for (const Run& run : runs) {
      const MeshBuffer* lodMesh = lodMeshOf(run, std::max(level, finestLevel));
      for (size_t j = run.first; j < run.end; j++) ExpandLeafInstance(mesh, *lodMesh, run.leafSet->instances, j * LEAF_INST_STRIDE, &cluster, frame.base, &run.leafSet->timeline, j * 4, &tone, CLUSTER_PIGMENT_SHARE, referenceTree.config.trueNormals);
    }
    // (no coarser than the level before, its leaves having no such level: that one serves)
    if (level > 0 && mesh.indices.size() >= finestIndexCount) mesh = MeshBuffer{};
    if (!mesh.indices.empty()) finestIndexCount = mesh.indices.size();
    clusterTemplate.levels.push_back(std::move(mesh));
  }
  // past the kites: every 2nd leaf, then every 4th, each grown to keep the cluster's leaf
  // area (a needle shoot's levels thin its needles already)
  for (int thinning = 1; thinning <= CLUSTER_THIN_LEVELS && !clusterTemplate.needles && bladeCount >= CLUSTER_THIN_LEAVES_MIN; thinning++) {
    const size_t step = size_t{1} << thinning;
    const double growth = js::Sqrt(static_cast<double>(step));
    MeshBuffer mesh;
    for (const Branch* branch : cluster.branches) copyRanges(mesh, *referenceTree.leaves, branch->recordRanges(false));
    size_t leafIndex = 0;
    std::vector<float> grown(LEAF_INST_STRIDE);
    for (const Run& run : runs) {
      const MeshBuffer* lodMesh = lodMeshOf(run, clusterLevels - 1 + thinning);
      for (size_t j = run.first; j < run.end; j++) {
        if (leafIndex++ % step != 0) continue;
        std::copy_n(run.leafSet->instances.begin() + static_cast<std::ptrdiff_t>(j * LEAF_INST_STRIDE), LEAF_INST_STRIDE, grown.begin());
        for (size_t axis = 3; axis < 12; axis++) grown[axis] = static_cast<float>(grown[axis] * growth);
        ExpandLeafInstance(mesh, *lodMesh, grown, 0, &cluster, frame.base, &run.leafSet->timeline, j * 4, &tone, CLUSTER_PIGMENT_SHARE, referenceTree.config.trueNormals);
      }
    }
    clusterTemplate.levels.push_back(std::move(mesh));
  }
  clusterTemplate.lodSize = (bladeCount + needleCount) != 0 ? (sizeSum / (bladeCount + needleCount)) * frame.inverseSize : 0;
  for (int level = 1; level < clusterLevels; level++) {
    MeshBuffer mesh;
    const int woodLevel = clusterTemplate.needles ? level : level - 1;
    if (woodLevel >= WOOD_LEVEL_FIRST && clusterTemplate.lodSize > 0) {
      const double tolerance = clusterTemplate.lodSize * (clusterTemplate.needles ? WOOD_LINE_TOLERANCE_NEEDLES : WOOD_LINE_TOLERANCE_BLADES)[woodLevel];
      for (const WoodPiece& piece : woodPieces) {
        const uint32_t stride = piece.sides + 1, sideStep = WOOD_SIDE_STEP[woodLevel];
        if (piece.sides >= 3 * sideStep && piece.sides % sideStep == 0 && piece.vertexCount % stride == 0 && piece.vertexCount / stride >= WOOD_DOME_RINGS + 2) {
          CoarsenSweep(mesh, clusterTemplate.wood, {piece.firstVertex, piece.vertexCount / stride, piece.sides}, sideStep, tolerance);
          continue;
        }
        const uint32_t base = mesh.count;
        for (uint32_t vertex = 0; vertex < piece.vertexCount; vertex++) CopyVertex(mesh, clusterTemplate.wood, piece.firstVertex + vertex);
        mesh.copyTriangles(clusterTemplate.wood.indices, piece.firstIndex, piece.indexCount, piece.firstVertex, base);
      }
      // (buds, leaf scars and spines smaller than a pixel at this level, twice its line's tolerance, left out)
      for (const Run& run : woodRuns) {
        const MeshBuffer* lodMesh = lodMeshOf(run, clusterLevels - 1);
        for (size_t j = run.first; j < run.end; j++) {
          const float* basis = &run.leafSet->instances[j * LEAF_INST_STRIDE + 3];
          const double size = js::Max(js::Hypot(basis[0], basis[1], basis[2]), js::Max(js::Hypot(basis[3], basis[4], basis[5]), js::Hypot(basis[6], basis[7], basis[8])));
          if (size * frame.inverseSize < 2 * tolerance) continue;
          ExpandLeafInstance(mesh, *lodMesh, run.leafSet->instances, j * LEAF_INST_STRIDE, &cluster, frame.base, nullptr, 0, &tone, CLUSTER_PIGMENT_SHARE, referenceTree.config.trueNormals);
        }
      }
    }
    // (no coarser than the level before: that one serves)
    size_t previousIndexCount = clusterTemplate.wood.indices.size();
    for (const MeshBuffer& previous : clusterTemplate.woodLevels)
      if (!previous.indices.empty()) previousIndexCount = previous.indices.size();
    if (mesh.indices.size() >= previousIndexCount) mesh = MeshBuffer{};
    clusterTemplate.woodLevels.push_back(std::move(mesh));
  }
  // (the thinned levels: the wood of the level before)
  while (clusterTemplate.woodLevels.size() + 1 < clusterTemplate.levels.size()) clusterTemplate.woodLevels.emplace_back();
  for (const MeshBuffer* mesh : {&clusterTemplate.wood, clusterTemplate.levels.data()})
    for (uint32_t vertex = 0; vertex < mesh->count; vertex++) clusterTemplate.bound = js::Max(clusterTemplate.bound, js::Hypot(mesh->positions[vertex * 3], mesh->positions[vertex * 3 + 1], mesh->positions[vertex * 3 + 2]));
  // its flower and fruit sites, each with last year's place, in the frame
  auto siteLocal = [&](const Grower::Site& site) {
    ClusterTemplate::LocalSite localSite;
    localSite.position = frame.local(site.position);
    localSite.direction = frame.localDirection(site.direction);
    localSite.wind = site.wind;
    localSite.order = site.order;
    localSite.occlusion = site.occlusion;
    if (site.stem) localSite.stem = Grower::Stem{frame.local(site.stem->position), frame.localDirection(site.stem->direction), site.stem->radius * frame.inverseSize};
    return localSite;
  };
  for (const Grower::SiteCandidate& candidate : referenceTree.siteCandidates)
    if (candidate.root == root) clusterTemplate.sites.push_back({siteLocal(candidate.site), siteLocal(candidate.lastYear)});
  clusterTemplate.description = DescribeCluster(cluster);
  clusterTemplate.size = cluster.size;
  clusterTemplate.baseRadius = cluster.baseRadius;
  clusterTemplate.baseDirection = frame.localDirection(cluster.baseDirection);
  return clusterTemplate;
}

// A frame turned by the least rotation that takes a direction given in it onto a world one
std::array<Vec3, 3> TurnFrame(const Vec3& right, const Vec3& upward, const Vec3& heading, const Vec3& local, const Vec3& target) {
  const Vec3 from = vector3::Norm(vector3::Add(vector3::Add(vector3::Scale(right, local[0]), vector3::Scale(upward, local[1])), vector3::Scale(heading, local[2])));
  const Vec3 targetDirection = vector3::Norm(target), crossProduct = vector3::Cross(from, targetDirection);
  const double sine = vector3::Len(crossProduct), cosine = Clamp(vector3::Dot(from, targetDirection), -1, 1);
  if (sine < 1e-9) return {right, upward, heading};
  const double turnAngle = js::Atan2(sine, cosine);
  const Vec3 axis = vector3::Scale(crossProduct, 1 / sine);
  return {vector3::RotAxis(right, axis, turnAngle), vector3::RotAxis(upward, axis, turnAngle), vector3::RotAxis(heading, axis, turnAngle)};
}
} // namespace

std::array<double, 8> DescribeCluster(const ClusterDesc& cluster) {
  const Vec3 localDirection = {vector3::Dot(cluster.baseDirection, cluster.right), vector3::Dot(cluster.baseDirection, cluster.upward), vector3::Dot(cluster.baseDirection, cluster.heading)};
  return {js::Log(js::Max(1e-6, cluster.size)) * 3, (cluster.baseRadius / js::Max(1e-6, cluster.size)) * 20, cluster.tilt, cluster.age, cluster.light, localDirection[0] * 2, localDirection[1] * 2, localDirection[2] * 2};
}

void ExpandLeafInstance(MeshBuffer& out, const MeshBuffer& leafTemplate, const std::vector<float>& instances, size_t offset, const ClusterDesc* frame, const Vec3& frameBase,
                        const std::vector<float>* timelines, size_t timelineOffset, const LeafTone* tone, double pigmentShare, bool trueNormals) {
  const uint32_t base = out.count;
  const std::optional<Timeline> savedTimeline = out.newTimeline;
  if (timelines && !timelines->empty()) out.newTimeline = Timeline{(*timelines)[timelineOffset], (*timelines)[timelineOffset + 1], (*timelines)[timelineOffset + 2], (*timelines)[timelineOffset + 3]};
  const double bendX = instances[offset + 12], bendY = instances[offset + 13], curl = instances[offset + 14], normalBias = trueNormals ? 0 : instances[offset + 15];
  const double inverseFrameSize = frame ? 1 / frame->size : 0;
  const double pigment = tone ? tone->pigment(&instances[offset]) * tone->pigmentMax() * pigmentShare : 0;
  for (uint32_t vertex = 0; vertex < leafTemplate.count; vertex++) {
    const auto bentVertex = BendLeafVertex(leafTemplate.positions[vertex * 3], leafTemplate.positions[vertex * 3 + 1], leafTemplate.positions[vertex * 3 + 2], leafTemplate.normals[vertex * 3], leafTemplate.normals[vertex * 3 + 1], leafTemplate.normals[vertex * 3 + 2], bendX, bendY, curl);
    Vec3 worldPosition, rawNormal;
    for (size_t axis = 0; axis < 3; axis++) {
      worldPosition[axis] = instances[offset + axis] + instances[offset + 3 + axis] * bentVertex[0] + instances[offset + 6 + axis] * bentVertex[1] + instances[offset + 9 + axis] * bentVertex[2];
      rawNormal[axis] = instances[offset + 3 + axis] * bentVertex[3] + instances[offset + 6 + axis] * bentVertex[4] + instances[offset + 9 + axis] * bentVertex[5];
    }
    const Vec3 worldNormal = vector3::Norm(vector3::Lerp(vector3::Norm(rawNormal), {0, 1, 0}, normalBias));
    out.addVertex(frame ? Frame{*frame, inverseFrameSize, frameBase}.local(worldPosition) : worldPosition, frame ? Frame{*frame, inverseFrameSize, frameBase}.localDirection(worldNormal) : worldNormal, leafTemplate.uv[vertex * 2], leafTemplate.uv[vertex * 2 + 1], Pigmented(color3::Scale(ColAt(leafTemplate, vertex), instances[offset + 16]), pigment),
                  {instances[offset + 19], Clamp(instances[offset + 20] + leafTemplate.wind[vertex * 3 + 1], 0, 1), instances[offset + 21]}, instances[offset + 17], instances[offset + 18] * leafTemplate.occlusion[vertex]);
  }
  out.copyTriangles(leafTemplate.indices, 0, leafTemplate.indices.size(), 0, base);
  out.newTimeline = savedTimeline;
}

std::vector<size_t> PickClusterTemplates(const std::vector<Branch*>& roots, int count) {
  if (roots.empty()) return {};
  std::vector<std::array<double, 8>> descriptions;
  descriptions.reserve(roots.size());
  for (const Branch* root : roots) descriptions.push_back(DescribeCluster(*root->cluster));
  std::array<double, 8> mean{};
  for (size_t i = 0; i < 8; i++) {
    double sum = 0;
    for (const auto& description : descriptions) sum += description[i];
    mean[i] = sum / static_cast<double>(descriptions.size());
  }
  size_t first = 0;
  for (size_t i = 1; i < descriptions.size(); i++)
    if (DescDist(descriptions[i], mean) < DescDist(descriptions[first], mean)) first = i;
  std::vector<size_t> picked{first};
  std::vector<double> minDistances;
  minDistances.reserve(descriptions.size());
  for (const auto& description : descriptions) minDistances.push_back(DescDist(description, descriptions[first]));
  while (picked.size() < std::min(static_cast<size_t>(count), descriptions.size())) {
    size_t best = 0;
    for (size_t i = 1; i < descriptions.size(); i++)
      if (minDistances[i] > minDistances[best]) best = i;
    if (!(minDistances[best] > 0)) break;
    picked.push_back(best);
    for (size_t i = 0; i < descriptions.size(); i++) minDistances[i] = js::Min(minDistances[i], DescDist(descriptions[i], descriptions[best]));
  }
  return picked;
}
std::vector<ClusterTemplate> BakeClusterPool(const Grower& referenceTree) {
  std::vector<ClusterTemplate> pool;
  pool.reserve(referenceTree.templateClusters.size());
  for (const size_t i : referenceTree.templateClusters) pool.push_back(BakeCluster(referenceTree, referenceTree.clusterRoots[i]));
  return pool;
}

Vec3 Grower::ClusterInst::local(const Vec3& point) const {
  const Vec3 offset = vector3::Sub(point, base);
  return {vector3::Dot(offset, right) / scale, vector3::Dot(offset, upward) / scale, vector3::Dot(offset, heading) / scale};
}
Vec3 Grower::ClusterInst::direction(const Vec3& localDirection) const {
  return vector3::Add(vector3::Add(vector3::Scale(right, localDirection[0]), vector3::Scale(upward, localDirection[1])), vector3::Scale(heading, localDirection[2]));
}
Vec3 Grower::ClusterInst::world(const Vec3& localPoint) const { return vector3::Add(base, vector3::Scale(direction(localPoint), scale)); }

constexpr int CLUSTER_GROUND_PASSES = 4;       // swings tried: another vertex can be the lowest after one
constexpr double CLUSTER_GROUND_MARGIN = 0.02; // rad past the angle that brings the lowest vertex to the ground
// Each cluster as an instance of its nearest template (22 floats, as a leaf's: no bend,
// colour 1, its order, AO 1, the wind sway and phase of its base), its size fitted within
// CLUSTER_SCALE_MIN..MAX, turned so its base leaves the parent along the real twig's
void Grower::placeClusters() {
  if (!clusterContext || !clusterContext->pool) return;
  const std::vector<ClusterTemplate>& pool = *clusterContext->pool;
  std::vector<int> setOf(pool.size(), -1);
  std::vector<ClusterSet> sets;
  // a template's outermost vertices (its wood's and leaves', one each way of 26), in its own frame
  std::vector<std::vector<Vec3>> outermost(pool.size());
  auto outermostOf = [&](size_t templateIndex) -> const std::vector<Vec3>& {
    std::vector<Vec3>& points = outermost[templateIndex];
    if (!points.empty()) return points;
    const ClusterTemplate& clusterTemplate = pool[templateIndex];
    for (int x = -1; x <= 1; x++)
      for (int y = -1; y <= 1; y++)
        for (int z = -1; z <= 1; z++) {
          if (x == 0 && y == 0 && z == 0) continue;
          const Vec3 way{static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)};
          double furthest = -js::POSITIVE_INFINITY;
          Vec3 found{0, 0, 0};
          auto scan = [&](const MeshBuffer& mesh) {
            for (size_t k = 0; k + 2 < mesh.positions.size(); k += 3) {
              const Vec3 position{mesh.positions[k], mesh.positions[k + 1], mesh.positions[k + 2]};
              const double along = vector3::Dot(position, way);
              if (along > furthest) {
                furthest = along;
                found = position;
              }
            }
          };
          scan(clusterTemplate.wood);
          if (!clusterTemplate.levels.empty()) scan(clusterTemplate.levels[0]);
          points.push_back(found);
        }
    return points;
  };
  // a template's every vertex (its wood's and leaves'), and their centroid's direction from its base
  std::vector<std::vector<Vec3>> vertices(pool.size());
  std::vector<Vec3> centroidDirection(pool.size(), Vec3{0, 0, 1});
  auto verticesOf = [&](size_t templateIndex) -> const std::vector<Vec3>& {
    std::vector<Vec3>& points = vertices[templateIndex];
    if (!points.empty()) return points;
    const ClusterTemplate& clusterTemplate = pool[templateIndex];
    Vec3 sum{0, 0, 0};
    auto take = [&](const MeshBuffer& mesh) {
      for (size_t k = 0; k + 2 < mesh.positions.size(); k += 3) {
        points.push_back({mesh.positions[k], mesh.positions[k + 1], mesh.positions[k + 2]});
        sum = vector3::Add(sum, points.back());
      }
    };
    take(clusterTemplate.wood);
    if (!clusterTemplate.levels.empty()) take(clusterTemplate.levels[0]);
    if (vector3::Len(sum) > 1e-9) centroidDirection[templateIndex] = vector3::Norm(sum);
    return points;
  };
  for (Branch* branch : clusterRoots) {
    const ClusterDesc& cluster = *branch->cluster;
    const auto description = DescribeCluster(cluster);
    size_t best = 0;
    for (size_t i = 1; i < pool.size(); i++)
      if (DescDist(description, pool[i].description) < DescDist(description, pool[best].description)) best = i;
    const ClusterTemplate& clusterTemplate = pool[best];
    const double raw = cluster.size / clusterTemplate.size, k = Clamp(raw, CLUSTER_SCALE_MIN, CLUSTER_SCALE_MAX), scale = clusterTemplate.size * k;
    const auto turnedFrame = TurnFrame(cluster.right, cluster.upward, cluster.heading, clusterTemplate.baseDirection, cluster.baseDirection);
    ClusterInst& instance = clusterInstances[branch];
    instance.clusterTemplate = &clusterTemplate;
    instance.scale = scale;
    instance.wind0 = cluster.wind0;
    instance.base = cluster.base;
    instance.right = turnedFrame[0];
    instance.upward = turnedFrame[1];
    instance.heading = turnedFrame[2];
    // A cluster that would reach into the ground (its branch sags, and the template is not
    // the twig that grew there) is swung up about its base until it clears it.
    for (int pass = 0; pass < CLUSTER_GROUND_PASSES; pass++) {
      const double baseHeight = heightOf(instance.base);
      if (baseHeight <= LEAF_FLOOR) break;
      double lowest = js::POSITIVE_INFINITY;
      Vec3 lowestPoint{};
      for (const Vec3& localPoint : outermostOf(best)) {
        const Vec3 point = instance.world(localPoint);
        if (heightOf(point) < lowest) {
          lowest = heightOf(point);
          lowestPoint = point;
        }
      }
      if (!(lowest < LEAF_FLOOR)) break;
      const Vec3 arm = vector3::Sub(lowestPoint, instance.base), level = vector3::Perp(arm, upAxis);
      const double armLength = vector3::Len(arm), levelLength = vector3::Len(level);
      if (armLength < 1e-9 || levelLength < 1e-9) break;
      const Vec3 axis = vector3::Norm(vector3::Cross(level, upAxis));
      const double swing = js::Asin(Clamp((LEAF_FLOOR - baseHeight) / armLength, -1, 1)) - js::Asin(Clamp((lowest - baseHeight) / armLength, -1, 1)) + CLUSTER_GROUND_MARGIN;
      instance.right = vector3::RotAxis(instance.right, axis, swing);
      instance.upward = vector3::RotAxis(instance.upward, axis, swing);
      instance.heading = vector3::RotAxis(instance.heading, axis, swing);
    }
    // one still under the ground at any vertex (or whose base is too near it to swing so) is
    // turned toward plumb and, failing that, lifted
    if (heightOf(instance.base) > 0 && heightOf(instance.base) - clusterTemplate.bound * scale < LEAF_FLOOR) {
      const std::vector<Vec3>& drawn = verticesOf(best);
      const Placement held = heldOffGround({instance.base, {vector3::Scale(instance.right, scale), vector3::Scale(instance.upward, scale), vector3::Scale(instance.heading, scale)}},
                                           vector3::Norm(instance.direction(centroidDirection[best])), drawn);
      instance.base = held.position;
      instance.right = vector3::Norm(held.axes[0]);
      instance.upward = vector3::Norm(held.axes[1]);
      instance.heading = vector3::Norm(held.axes[2]);
    }
    // in bounds (environment.bounds) it is grown smaller about its base till it fits, as
    // keepInBounds grows an instance, here so that what it bears (its template's sites, which
    // it holds too) stays on it
    if (support && support->bounded && heightOf(instance.base) >= 0) {
      if (!Inside(instance.base, support)) KeepOut(instance.base, support, 0);
      const std::vector<Vec3>& drawn = verticesOf(best);
      const ClusterInst placed = instance;
      instance.scale *= LargestFit([&](double share) {
        ClusterInst smaller = placed;
        smaller.scale *= share;
        auto inside = [&](const Vec3& localPoint) {
          const Vec3 point = smaller.world(localPoint);
          return heightOf(point) < 0 || Inside(point, support);
        };
        return std::ranges::all_of(drawn, inside) && std::ranges::all_of(clusterTemplate.sites, [&](const ClusterTemplate::SitePair& pair) { return inside(pair.site.position) && inside(pair.lastYear.position); });
      });
    }
    const double placedScale = instance.scale;
    if (setOf[best] < 0) {
      setOf[best] = static_cast<int>(sets.size());
      sets.push_back({});
      sets.back().templateIndex = static_cast<int>(best);
    }
    ClusterSet& clusterSet = sets[size_t(setOf[best])];
    clusterSet.roots.push_back(branch);
    const Vec3 rightScaled = vector3::Scale(instance.right, placedScale), upScaled = vector3::Scale(instance.upward, placedScale), headingScaled = vector3::Scale(instance.heading, placedScale);
    Append(clusterSet.instances, {instance.base[0], instance.base[1], instance.base[2], rightScaled[0], rightScaled[1], rightScaled[2], upScaled[0], upScaled[1], upScaled[2], headingScaled[0], headingScaled[1], headingScaled[2], 0, 0, 0, 0, 1,
                                  static_cast<double>(cluster.order), 1, cluster.wind0[0], 0, cluster.wind0[2]});
    clusterSet.instanceCount++;
    clusterSet.car.push_back(branch->parentBranch ? carAt(branch->parentBranch->nodes[size_t(branch->parentIndex)], cluster.base) : -1);
    clusterSet.windCar.push_back(clusterSet.car.back());
    clusterDiagnostics.count++;
    clusterDiagnostics.scale.push_back(raw);
    clusterDiagnostics.radius.push_back((clusterTemplate.baseRadius * k) / js::Max(1e-9, cluster.baseRadius));
    const Vec3 localDirection = {vector3::Dot(cluster.baseDirection, instance.right), vector3::Dot(cluster.baseDirection, instance.upward), vector3::Dot(cluster.baseDirection, instance.heading)};
    clusterDiagnostics.tilt.push_back(js::Acos(Clamp(vector3::Dot(localDirection, clusterTemplate.baseDirection), -1, 1)) * 180 / js::PI);
    clusterDiagnostics.lean.push_back(js::Acos(Clamp(vector3::Dot(instance.upward, cluster.upward), -1, 1)) * 180 / js::PI);
  }
  // in the pool's order
  for (size_t i = 0; i < pool.size(); i++)
    if (setOf[i] >= 0) clusterSets.push_back(std::move(sets[size_t(setOf[i])]));
  hasPlaced = true;
  // growth playback: a cluster shows from its root axis's start until the axis is shed
  for (ClusterSet& clusterSet : clusterSets) {
    for (const Branch* root : clusterSet.roots) {
      const Span interval = axisInterval(*root);
      Append(clusterSet.life, {Clamp(interval[0], 0, ageYears), interval[1] > ageYears ? js::POSITIVE_INFINITY : js::Max(interval[1], interval[0])});
    }
    clusterSet.roots.clear();
  }
}

void Grower::grow() {
  skeleton();
  // what only growing the axes needs
  woodSpace.reset();
  growQueue = {};
  earlyQueue = {};
  shed();
  roots();
  woodAtAge();
  windSway();
  clustersAndTubes();
  woodMesh();
  foliarOrgans();
  flowersAndFruit();
  cropBend();
  fitLeafOutlines();
  finish();
}

Plant::Plant(const PlantParams& params, const GrowHooks* hooks) : plantParams(params) {
  const Params& config = params.cfg;
  if (!(config.clusterSizeRatio > 0) || config.meristemLayout != MeristemLayout::BranchingAxes) {
    grower = std::make_unique<Grower>(this->plantParams, hooks, nullptr);
    return;
  }
  const double step = Clamp(config.clusterAgeStep, 0.02, 1);
  const double roundedAge = Clamp(js::Round(Clamp(config.ontogenyAge, 0, 1) / step) * step, step, 1);
  referenceParams = params;
  referenceParams.cfg.seed = CLUSTER_REF_SEED;
  referenceParams.cfg.ontogenyAge = roundedAge;
  referenceParams.cfg.season = 0;
  const uint64_t key = ClusterPoolKey(referenceParams);
  pool = FindClusterPool(key);
  if (!pool) {
    if (hooks && hooks->onPass) hooks->onPass("cluster pool", 0);
    referenceContext.record = true;
    std::vector<ClusterTemplate> baked;
    {
      const auto referenceTree = std::make_unique<Grower>(referenceParams, nullptr, &referenceContext);
      referenceTree->grow();
      baked = BakeClusterPool(*referenceTree);
    }
    pool = KeepClusterPool(key, std::move(baked));
    if (hooks && hooks->onClusterPool) hooks->onClusterPool(key, *pool);
  }
  // a reference tree too small to cut has no clusters to give: the plant stays whole
  clusterContext.pool = pool;
  grower = std::make_unique<Grower>(this->plantParams, hooks, pool->empty() ? nullptr : &clusterContext);
}

} // namespace verdant
