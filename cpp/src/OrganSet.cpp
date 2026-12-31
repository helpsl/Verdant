#include "OrganSet.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "ParamEnums.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

TipFrame CrownTip(const CrownAnchor& anchor, double ageFraction) {
  const size_t nodeCount = anchor.times.size();
  size_t k = nodeCount;
  while (k > 1 && anchor.times[k - 1] > ageFraction) k--;
  if (k < nodeCount) {
    const double fraction = Clamp((ageFraction - anchor.times[k - 1]) / js::Max(1e-9, anchor.times[k] - anchor.times[k - 1]), 0, 1);
    if (fraction > 1e-3 || k < 2) return {vector3::Lerp(anchor.position[k - 1], anchor.position[k], js::Max(fraction, 1e-3)), anchor.direction[k], anchor.normal[k], anchor.wind[k]};
  }
  return {anchor.position[k - 1], anchor.direction[k - 1], anchor.normal[k - 1], anchor.wind[k - 1]};
}

const FoliageLight& CrownField(const OrganSet& organSet, double ageFraction) {
  const LightKeys& lightKeys = *organSet.light;
  if (organSet.fieldX == ageFraction && organSet.field) return *organSet.field;
  FoliageLight foliageLight(lightKeys.fieldExtent, lightKeys.cellsPerSide);
  const LightKeys::Interval* interval = nullptr;
  for (const auto& candidate : lightKeys.intervals)
    if (ageFraction >= candidate.startAge && ageFraction < candidate.endAge) {
      interval = &candidate;
      break;
    }
  if (!interval)
    foliageLight.leafAreaDensity = lightKeys.snaps[ageFraction >= lightKeys.end || lightKeys.intervals.empty() ? lightKeys.last : lightKeys.intervals[0].fromSnapshot];
  else {
    const double fraction = (ageFraction - interval->startAge) / (interval->endAge - interval->startAge);
    const std::vector<float>&fromCells = lightKeys.snaps[interval->fromSnapshot], &toCells = lightKeys.snaps[interval->toSnapshot];
    for (size_t i = 0; i < fromCells.size(); i++)
      foliageLight.leafAreaDensity[i] = static_cast<float>(static_cast<double>(fromCells[i]) + (static_cast<double>(toCells[i]) - static_cast<double>(fromCells[i])) * fraction);
  }
  foliageLight.fit();
  organSet.fieldX = ageFraction;
  organSet.field = std::move(foliageLight);
  return *organSet.field;
}

double LightThrough(const LightKeys& lightKeys, const FoliageLight& foliageLight, const Vec3& point) {
  const double sun = LightThrough(foliageLight, point, lightKeys.sunDirection, lightKeys.samples, lightKeys.extinction);
  if (lightKeys.skyFraction <= 0) return sun;
  double sky = 0;
  for (const Vec3& skyDirection : lightKeys.sky) sky += js::Exp(-lightKeys.extinction * foliageLight.depth(point, skyDirection));
  return Mix(sun, sky / static_cast<double>(lightKeys.sky.size()), lightKeys.skyFraction);
}

std::vector<NodeFrame> CrownTrunk(const CrownAnchor& anchor, double ageFraction) {
  const size_t nodeCount = anchor.times.size();
  auto node = [&](size_t i, const Vec3& position) { return NodeFrame{position, anchor.direction[i], anchor.normal[i], anchor.radius[i], anchor.wind[i], anchor.occlusion[i]}; };
  size_t k = nodeCount;
  while (k > 1 && anchor.times[k - 1] > ageFraction) k--;
  std::vector<NodeFrame> nodes;
  for (size_t i = 0; i < k; i++) nodes.push_back(node(i, anchor.position[i]));
  if (k < nodeCount) {
    const double fraction = Clamp((ageFraction - anchor.times[k - 1]) / js::Max(1e-9, anchor.times[k] - anchor.times[k - 1]), 0, 1);
    if (fraction > 1e-3 || k < 2) nodes.push_back(node(k, vector3::Lerp(anchor.position[k - 1], anchor.position[k], js::Max(fraction, 1e-3))));
  }
  return nodes;
}

double KeyedLight(const OrganSet& organSet, const std::vector<double>& lightKeys, double ageFraction) {
  const std::vector<double>& keyTimes = organSet.lightKeyTimes;
  const size_t keyCount = keyTimes.size();
  if (ageFraction <= keyTimes[0]) return lightKeys[0];
  if (ageFraction >= keyTimes[keyCount - 1]) return lightKeys[keyCount - 1];
  size_t j = 0;
  while (j + 2 < keyCount && ageFraction >= keyTimes[j + 1]) j++;
  return lightKeys[j] + (lightKeys[j + 1] - lightKeys[j]) * (ageFraction - keyTimes[j]) / (keyTimes[j + 1] - keyTimes[j]);
}

// the node radius at x, from an axis organ's radius keys
namespace {
double KeyedRadius(const OrganSet& organSet, const std::vector<double>& radiusKeys, double ageFraction) {
  if (!organSet.light) Trap();
  const auto& intervals = organSet.light->intervals;
  if (ageFraction >= organSet.light->end) return radiusKeys[radiusKeys.size() - 1];
  if (ageFraction <= intervals[0].startAge) return radiusKeys[0];
  size_t j = 0;
  while (j + 1 < intervals.size() && ageFraction >= intervals[j].endAge) j++;
  const double fraction = (ageFraction - intervals[j].startAge) / (intervals[j].endAge - intervals[j].startAge);
  return radiusKeys[j] + (radiusKeys[j + 1] - radiusKeys[j]) * fraction;
}
} // namespace

Vec3 OrganBase(const OrganSet& organSet, const Organ& organ, double ageFraction) { return vector3::AddScaled(organ.base[0], organ.radialOffset, KeyedRadius(organSet, organ.radiusKeys, ageFraction)); }

CrownPlace PlaceInCrown(const OrganSet& organSet, const Organ& organ, double ageFraction) {
  const CrownAnchor& anchor = *organSet.anchor; // NOLINT(bugprone-unchecked-optional-access): only a crown's sets are placed
  const Organ::Crown& crown = *organ.crown;     // NOLINT(bugprone-unchecked-optional-access): and its organs all have a crown
  const TipFrame tip = CrownTip(anchor, js::Min(ageFraction, anchor.upTo));
  const Vec3 radial = vector3::RotAxis(tip.normal, tip.direction, crown.azimuth), side = vector3::Norm(vector3::Cross(tip.direction, radial));
  const Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(tip.direction, js::Cos(crown.pitch)), vector3::Scale(radial, js::Sin(crown.pitch))));
  const Vec3 onTip = vector3::AddScaled(tip.position, radial, anchor.tipRadius * 0.5);
  return {crown.drop > 0 ? vector3::AddScaled(onTip, tip.direction, -crown.drop * (organ.length[0] + organ.length[1] * ageFraction)) : onTip, direction, side, tip.wind};
}

double OrganLight(const OrganSet& organSet, const Organ& organ, double ageFraction) {
  if (organ.hasLightKeys) return KeyedLight(organSet, organ.lightKeys, ageFraction);
  if (!organSet.light) return organ.light;
  const Vec3 base = organSet.anchor       ? PlaceInCrown(organSet, organ, ageFraction).base
                    : organ.hasRadiusKeys ? OrganBase(organSet, organ, ageFraction)
                                          : Vec3{organ.base[0][0] + organ.base[1][0] * ageFraction, organ.base[0][1] + organ.base[1][1] * ageFraction, organ.base[0][2] + organ.base[1][2] * ageFraction};
  return LightThrough(*organSet.light, CrownField(organSet, ageFraction), base);
}

void EvalOrgan(const OrganSet& organSet, const Organ& organ, double ageFraction, MeshBuffer& mesh, const OrganHooks* hooks, int lod) {
  const auto& scene = organSet.scene;
  auto atAge = [ageFraction](const LinearInAge& linear) { return linear[0] + linear[1] * ageFraction; };
  Vec3 baseIntercept = organ.base[0], baseSlope = organ.base[1], organDirection = organ.direction, organSide = organ.side, organWind = organ.wind;
  if (organ.hasRadiusKeys) {
    baseIntercept = OrganBase(organSet, organ, ageFraction);
    baseSlope = {0, 0, 0};
  }
  if (organSet.anchor) {
    const CrownPlace place = PlaceInCrown(organSet, organ, ageFraction);
    const double anchorAge = js::Min(ageFraction, organSet.anchor->upTo);
    if (organ.sheath) {
      // the trunk's nodes lit as the build lights them, by the field at their centres
      std::vector<NodeFrame> trunkNodes = CrownTrunk(*organSet.anchor, anchorAge);
      if (organSet.light) {
        const auto& light = *organSet.light;
        const FoliageLight& foliageLight = CrownField(organSet, ageFraction);
        for (NodeFrame& trunkNode : trunkNodes) trunkNode.occlusion = Clamp(LightThrough(light, foliageLight, trunkNode.position), 0.15, 1.0);
      }
      SheathMesh(mesh, trunkNodes, organ.sheath->length[0] + organ.sheath->length[1] * anchorAge, organ.sheath->radiusScale, organ.crown->azimuth, organ.sheath->color); // NOLINT(bugprone-unchecked-optional-access): an anchored set's organs all have a crown
    }
    baseIntercept = place.base;
    baseSlope = {0, 0, 0};
    organDirection = place.direction;
    organSide = place.side;
    organWind = place.wind;
  }
  const Vec3 base = {baseIntercept[0] + baseSlope[0] * ageFraction, baseIntercept[1] + baseSlope[1] * ageFraction, baseIntercept[2] + baseSlope[2] * ageFraction};
  const Vec3 upAxis = scene.upAxis;
  auto heightOf = [&upAxis](const Vec3& point) { return vector3::Dot(point, upAxis); };
  auto along = [&upAxis](const Vec3& direction, double lift) { return vector3::Norm(vector3::AddScaled(direction, upAxis, lift - vector3::Dot(direction, upAxis))); };
  auto liftTo = [&upAxis](const Vec3& point, double floor) { return vector3::AddScaled(point, upAxis, floor - vector3::Dot(point, upAxis)); };
  auto counted = []() {};
  DrawSource phase = DrawSource::fixed(organ.phase);
  LeafContext leafContext;
  leafContext.leafSettings = &organSet.blade;
  leafContext.leafFloor = scene.floor;
  leafContext.abaxialColor = organSet.derived.abaxialColor;
  leafContext.baseLeafColor = organ.color;
  leafContext.bladeLod = lod;
  leafContext.alongSubstrate = along;
  leafContext.gravityDirection = scene.gravityDirection;
  leafContext.heightOf = heightOf;
  leafContext.liftTo = liftTo;
  leafContext.leafRandom = &phase;
  leafContext.leaves = &mesh;
  leafContext.peakPow = organSet.derived.peakPow;
  leafContext.gravityScale = scene.gravityScale;
  leafContext.upAxis = upAxis;
  leafContext.vFoldAngle = organSet.derived.vFoldAngle;
  leafContext.variegationColor = organSet.derived.variegationColor;
  leafContext.vernationCoil = (1 - ageFraction) * organSet.initialCoil;
  leafContext.waterY = scene.waterY;
  leafContext.coilRows = organSet.coilRows;
  leafContext.counted = counted;
  leafContext.furl = organ.furl;
  leafContext.wilt = organ.wilt;
  const double own = organ.light;
  auto lightOwn = [own](const Vec3&) { return own; };
  const FoliageLight* foliageLight = organSet.light ? &CrownField(organSet, ageFraction) : nullptr;
  auto lightField = [&organSet, foliageLight](const Vec3& point) { return LightThrough(*organSet.light, *foliageLight, point); };
  const double keyed = !organSet.light && organ.hasLightKeys ? KeyedLight(organSet, organ.lightKeys, ageFraction) : 0;
  auto lightKeyed = [keyed](const Vec3&) { return keyed; };
  if (organSet.light)
    leafContext.lightAt = lightField;
  else if (organ.hasLightKeys)
    leafContext.lightAt = lightKeyed;
  else
    leafContext.lightAt = lightOwn;
  const double length = atAge(organ.length);
  const std::optional<Timeline> savedTimeline = mesh.newTimeline;
  const std::optional<Vec3> savedOrigin = mesh.newOrigin;
  mesh.newTimeline = organ.timeline;
  mesh.newOrigin = organ.timeline ? std::optional<Vec3>(base) : std::nullopt;
  if (organSet.kind == OrganKind::Frond) {
    // the build's draws, replayed so the frond is the same at every age
    DrawSource draws = DrawSource::replay(organ.draws);
    leafContext.leafRandom = &draws;
    leafContext.leafAgeNow = organ.leafAge;
    if (hooks) {
      leafContext.onPinna = hooks->onPinna;
      leafContext.onBlade = hooks->onBlade;
    }
    FrondMesh(leafContext, base, organDirection, organSide, length, organWind, 1, organ.arch, organ.tint);
    mesh.newTimeline = savedTimeline;
    mesh.newOrigin = savedOrigin;
    if (draws.drawIndex != organ.draws.size()) Trap();
    return;
  }
  DrawSource draws = organ.hasDraws ? DrawSource::replay(organ.draws) : phase;
  leafContext.leafRandom = &draws;
  const uint32_t first = mesh.count;
  if (organSet.blade.leafComplexity == LeafComplexity::Palmate)
    PalmateLeafMesh(leafContext, base, organDirection, organSide, length, organWind, organ.order, organ.arch, organ.tint);
  else
    BladeMesh(leafContext, base, organDirection, organSide, length, length * organ.aspect * 0.5, organ.arch, organ.camber, organ.ruffle, organ.petioleRatio, organWind, organ.order, organ.tint);
  mesh.newTimeline = savedTimeline;
  mesh.newOrigin = savedOrigin;
  if (organ.hasBend) BendMesh(mesh, first, organ.bend, scene.upAxis);
  if (organ.hasDraws && draws.drawIndex != organ.draws.size()) Trap();
}

// lit through the plant's field at its node's centre, as the stem is there
void EvalTendril(const OrganSet& organSet, const Organ& organ, double ageFraction, MeshBuffer& mesh) {
  const double radius = organ.hasRadiusKeys ? 0 + 1 * KeyedRadius(organSet, organ.radiusKeys, ageFraction) : organ.radius;
  const double occlusion = organSet.light       ? Clamp(LightThrough(*organSet.light, CrownField(organSet, ageFraction), organ.position), 0.15, 1.0)
                           : organ.hasLightKeys ? Clamp(KeyedLight(organSet, organ.lightKeys, ageFraction), 0.15, 1.0)
                                                : organ.occlusion;
  const uint32_t firstVertex = mesh.count;
  const TendrilScene tendrilScene{&organSet.scene.support, organSet.scene.gravityScale, organSet.scene.gravityDirection, organSet.scene.upAxis};
  if (organ.attachPoint >= 0) mesh.newAttach = static_cast<uint32_t>(organ.attachPoint);
  TendrilMesh(mesh, tendrilScene, vector3::AddScaled(organ.position, organ.radial, radius * 0.9), organ.radial, organ.direction, organ.length[0] + organ.length[1] * ageFraction, organ.coils, radius, organ.color, organ.wind, organ.order, occlusion);
  mesh.newAttach.reset();
  if (organ.hasBend) BendMesh(mesh, firstVertex, organ.bend, organSet.scene.upAxis);
}

// a stolon runs out at its linear rate until its full run
void EvalStolon(const OrganSet& organSet, const Organ& organ, double ageFraction, MeshBuffer& mesh) {
  const double run = js::Min(organ.fullRun, organ.length[0] + organ.length[1] * ageFraction);
  StolonMesh(mesh, organ.position, organ.radial, organ.side, organSet.scene.upAxis, run, organ.fullRun, organ.radius, organ.color, organ.wind, organ.occlusion);
}

void EvalStalk(const OrganSet& organSet, const Organ& organ, MeshBuffer& mesh) {
  const StalkShape& shape = *organ.stalk; // NOLINT(bugprone-unchecked-optional-access): a stalk set's organs are stalks
  const uint32_t firstVertex = mesh.count;
  mesh.anchor = shape.anchor;
  mesh.newTimeline = organ.timeline;
  mesh.newOrigin = shape.origin;
  if (organ.attachPoint >= 0) mesh.newAttach = static_cast<uint32_t>(organ.attachPoint);
  if (shape.path.empty())
    StalkMesh(mesh, shape.start, shape.end, shape.startRadius, shape.endRadius, organ.color, organ.wind, organ.order, organ.occlusion, 0, shape.control, shape.segments, shape.from, shape.to,
              shape.closedEnd);
  else
    StalkPathMesh(mesh, shape.path, shape.pathRadii, organ.color, organ.wind, organ.order, organ.occlusion);
  mesh.newAttach.reset();
  mesh.anchor.reset();
  mesh.newTimeline.reset();
  mesh.newOrigin.reset();
  if (organ.hasBend) BendMesh(mesh, firstVertex, organ.bend, organSet.scene.upAxis);
}

void EvalOrganSet(const OrganSet& organSet, double ageFraction, MeshBuffer& mesh) {
  EvalOrganSetBody(organSet, ageFraction, mesh);
  if (mesh.hasCropOffsets)
    while (mesh.cropOffsets.size() < static_cast<size_t>(mesh.count) * 3) mesh.cropOffsets.push_back(0); // no crop move for the rest
}

Color ColAt(const MeshBuffer& mesh, uint32_t vertex) {
  if (!mesh.hasColorKeys) return {mesh.colors[vertex * 3], mesh.colors[vertex * 3 + 1], mesh.colors[vertex * 3 + 2]};
  Color color = Color::sized(3 * (1 + static_cast<int>(mesh.colorKeys.size())));
  for (int k = 0; k < 3; k++) color[k] = mesh.colors[vertex * 3 + k];
  for (size_t j = 0; j < mesh.colorKeys.size(); j++)
    for (int k = 0; k < 3; k++) color[3 * static_cast<int>(j + 1) + k] = mesh.colorKeys[j][vertex * 3 + k];
  return color;
}

void EvalOrganSetBody(const OrganSet& organSet, double ageFraction, MeshBuffer& outputMesh, int lod) {
  // an organ with a life (a leaf on an axis) is drawn only between appearing and falling
  const double yearTime = ageFraction * organSet.years;
  if (organSet.kind == OrganKind::Tendril) {
    for (const Organ& organ : organSet.organs)
      if ((*organ.life)[0] <= yearTime && yearTime < (*organ.life)[1]) // NOLINT(bugprone-unchecked-optional-access): a tendril always has its life
        EvalTendril(organSet, organ, ageFraction, outputMesh);
    return;
  }
  if (organSet.kind == OrganKind::Stalk) {
    for (const Organ& organ : organSet.organs)
      if ((*organ.life)[0] <= yearTime) EvalStalk(organSet, organ, outputMesh); // NOLINT(bugprone-unchecked-optional-access): a stalk always has its life
    return;
  }
  if (organSet.kind == OrganKind::Stolon) {
    for (const Organ& organ : organSet.organs)
      if ((*organ.life)[0] <= yearTime) EvalStolon(organSet, organ, ageFraction, outputMesh); // NOLINT(bugprone-unchecked-optional-access): a stolon always has its life
    return;
  }
  if (organSet.kind == OrganKind::Blade || organSet.kind == OrganKind::Frond) {
    for (const Organ& organ : organSet.organs)
      if (!organ.life || ((*organ.life)[0] <= yearTime && yearTime < (*organ.life)[1])) EvalOrgan(organSet, organ, ageFraction, outputMesh, nullptr, lod);
    return;
  }
  const MeshBuffer& mesh = organSet.mesh;
  const uint32_t firstVertex = outputMesh.count;
  for (uint32_t vertex = 0; vertex < mesh.count; vertex++) {
    const size_t i = vertex * 3;
    outputMesh.addVertex({mesh.positions[i] + (ageFraction - 1) * organSet.rate[i], mesh.positions[i + 1] + (ageFraction - 1) * organSet.rate[i + 1], mesh.positions[i + 2] + (ageFraction - 1) * organSet.rate[i + 2]},
                         {mesh.normals[i], mesh.normals[i + 1], mesh.normals[i + 2]}, mesh.uv[vertex * 2], mesh.uv[vertex * 2 + 1], ColAt(mesh, vertex),
                         {mesh.wind[i], mesh.wind[i + 1], mesh.wind[i + 2]}, mesh.order[vertex], mesh.occlusion[vertex]);
  }
  for (const uint32_t i : mesh.indices) outputMesh.indices.push_back(firstVertex + i);
}

void OrganSetBounds(const OrganSet& organSet, double ageFraction, Vec3& boundsMin, Vec3& boundsMax) {
  if (organSet.kind == OrganKind::Tendril) {
    const double yearTime = ageFraction * organSet.years;
    for (const Organ& organ : organSet.organs)
      if ((*organ.life)[0] <= yearTime && yearTime < (*organ.life)[1]) { // NOLINT(bugprone-unchecked-optional-access): a tendril always has its life
        const double reach = (organ.length[0] + organ.length[1] * ageFraction) * 1.05 + 0.01;
        for (int k = 0; k < 3; k++) {
          boundsMin[k] = js::Min(boundsMin[k], organ.position[k] - reach);
          boundsMax[k] = js::Max(boundsMax[k], organ.position[k] + reach);
        }
      }
    return;
  }
  MeshBuffer mesh;
  EvalOrganSetBody(organSet, ageFraction, mesh, organSet.kind == OrganKind::Frond ? BLADE_LOD_LEVELS - 1 : 2);
  const std::vector<float>& positions = mesh.positions;
  Vec3 minCorner{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, maxCorner{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (size_t i = 0; i < positions.size(); i += 3)
    for (int k = 0; k < 3; k++) {
      minCorner[k] = js::Min(minCorner[k], positions[i + k]);
      maxCorner[k] = js::Max(maxCorner[k], positions[i + k]);
    }
  if (!(minCorner[0] <= maxCorner[0])) return;
  const double pad = ORGAN_BOUNDS_PAD * js::Hypot(maxCorner[0] - minCorner[0], maxCorner[1] - minCorner[1], maxCorner[2] - minCorner[2]) + 0.005;
  for (int k = 0; k < 3; k++) {
    boundsMin[k] = js::Min(boundsMin[k], minCorner[k] - pad);
    boundsMax[k] = js::Max(boundsMax[k], maxCorner[k] + pad);
  }
}

void ExpandOrgans(const std::vector<OrganSet>& sets, double yearTime, MeshBuffer& mesh) {
  for (const OrganSet& organSet : sets) EvalOrganSet(organSet, js::Min(1, js::Max(0.08, yearTime / js::Max(0.05, organSet.years))), mesh);
}

} // namespace verdant
