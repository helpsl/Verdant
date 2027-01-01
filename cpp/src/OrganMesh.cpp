#include "OrganMesh.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"

#include "ParamEnums.hpp"
#include "Params.hpp"
#include "ReproductiveSurface.hpp"
#include "Support.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

namespace {
inline Vec3 WindU(const Vec3& wind, double u) { return {wind[0], Clamp(wind[1] + u * 0.5, 0, 1), wind[2]}; }
inline bool Truthy(double value) { return value != 0 && !std::isnan(value); }
inline bool HasStr(const Str& text) { return !text.null && text.n > 0; }
// the reach of a bipinnate pinna's leaflets to either side, of the pinna's length
constexpr double BIPINNATE_PINNA_SPREAD = 0.55;
// a rachilla's radius at its last pinnules, of its radius at the rachis
constexpr double RACHILLA_TIP_TAPER = 0.5;
// how far into the blade's base (of its length) a basal lobe sets off
// a fan leaf's web, and its creases, darker than the blades
constexpr double FAN_WEB_SHADE = 0.92, FAN_CREASE_SHADE = 0.8;
// a dichotomously veined fan's web: rings from the base, so its texture follows the veins
constexpr int FAN_WEB_RINGS = 4;
constexpr double BASAL_LOBE_INSET = 0.25;
// a capillary leaf's threads: sides; each fork's segments this much longer than the last's;
// the threads' radius at the blade's base and at the tips, of laminaAspect × length / 2
constexpr int CAPILLARY_SIDES = 3;
constexpr double CAPILLARY_GROWTH = 1.15, CAPILLARY_BASE_RADIUS = 1.3, CAPILLARY_TIP_RADIUS = 0.8;
} // namespace

Color PetioleColor(const Params& leafSettings, const Color& leafColor, double darken) {
  return HasStr(leafSettings.petioleColor) ? Color(HexRgb(leafSettings.petioleColor.view())) : color3::Scale(leafColor, darken);
}

// 5 sides; frames carried along by parallel transport.
void PolyTube(MeshBuffer& mesh, const std::vector<Vec3>& points, double startRadius, double endRadius, const Color& color, const Vec3& wind, double order,
              double occlusion, bool windFade) {
  if (points.size() < 2) return;
  const int sides = 5, stride = sides + 1;
  const uint32_t baseVertex = mesh.count;
  const int last = static_cast<int>(points.size()) - 1;
  Vec3 previousTangent = vector3::Norm(vector3::Sub(points[1], points[0])), normal = InitialNormal(previousTangent);
  for (int i = 0; i <= last; i++) {
    const double t = static_cast<double>(i) / last;
    const Vec3 tangent = vector3::Norm(vector3::Sub(points[i + 1 < last ? i + 1 : last], points[i - 1 > 0 ? i - 1 : 0]));
    normal = Transport(previousTangent, normal, tangent);
    previousTangent = tangent;
    const Vec3 binormal = vector3::Cross(tangent, normal);
    const double radius = Mix(startRadius, endRadius, t);
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 radial = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      mesh.addVertex(vector3::AddScaled(points[i], radial, radius), radial, static_cast<double>(j) / sides, t, color, windFade ? Vec3{wind[0], wind[1] * t, wind[2]} : wind, order,
                     occlusion);
    }
  }
  for (int i = 0; i < last; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t ringVertex = baseVertex + i * stride + j, nextRingVertex = ringVertex + stride;
      mesh.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
}

// A frond (pinnate leaf): a bare stipe (petioleRatio), then a rachis bearing pinnae in
// pairs (bipinnate with compoundOrder 2), each pinna a blade (bladeMesh). A bipinnate
// frond's pinnae each on a rachilla (rachillaRadiusFrac), a tube out to its last pinnules,
// drawn after the rachis.
void FrondMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double frondLength, const Vec3& wind,
               double order, double arch, double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRandom = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const double pairs = Clamp(js::Round(leafSettings.pinnaePairs), 1, 60);
  const bool isBipinnate = js::Round(js::OrElse(leafSettings.compoundOrder, 1)) >= 2;
  const double leafAge = Clamp(leafContext.leafAgeNow, 0, 1);
  const double stipe = Clamp(leafSettings.petioleRatio, 0, 0.8);
  const double interjectedRatio = isBipinnate ? 0 : leafContext.interjectedLeafletRatio;
  // (twice the segments with interjected leaflets, so each pair stands clear of the pinnae beside it)
  const double segmentCount = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe))) * (interjectedRatio > 0 ? 2 : 1);
  const double segmentFraction = 1 / segmentCount, segmentLength = frondLength * segmentFraction;
  const double pinnaLengthFraction = (leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (isBipinnate ? 0.30 : 0.24)) * js::Pow(leafAge, 1.5);
  const double coil = (1 - leafAge) * leafSettings.circinateCoil + leafContext.vernationCoil;
  const double pinnaExponent = PinnaExponent(leafSettings);
  Vec3 position = basePoint, direction = vector3::Norm(outDirection);
  // up is the frond's upper (adaxial) face; a positive arch bends away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitialNormal(direction);
  Vec3 upward = vector3::Norm(vector3::Cross(side, direction));
  std::vector<Vec3> rachis{position};
  size_t stipeEnd = 0;
  int k = 0, interjectedPair = 1;
  const double rachisOcclusion = Clamp(leafContext.lightAt(basePoint), 0.22, 1.0);
  const double rachillaRadius = isBipinnate ? frondLength * js::Max(0, leafSettings.rachillaRadiusFrac) : 0;
  std::vector<std::array<Vec3, 2>> rachillae;

  for (int segment = 0; segment < segmentCount; segment++) {
    const double u = (segment + 0.5) * segmentFraction, span = js::Max(0.05, 1 - stipe);
    const double bladeU = (u - stipe) / span; // along the blade
    const double segmentEndU = ((segment + 1) * segmentFraction - stipe) / span;
    // pinnae spaced evenly along the blade: the pairs that fall in this segment
    while (k < pairs && (k + 0.5) / pairs < segmentEndU) {
      const double pinnaU = (k + 0.5) / pairs;
      k++;
      const double envelope = js::Sin(js::Pow(pinnaU, pinnaExponent) * js::PI);
      const double pinnaLength = frondLength * pinnaLengthFraction * envelope;
      // Too small to show yet, but its draws are still taken, so the pinnae after it draw
      // the same at every age (a parametric frond).
      if (pinnaLength < 0.006) {
        leafRandom.nextSigned();
        const double skippedDraws = isBipinnate ? 4 * js::Max(1, js::Round(leafSettings.subPinnaePairs)) : 2;
        for (int draw = 0; draw < skippedDraws; draw++) leafRandom.range(0, js::PI * 2);
        continue;
      }
      const double pinnaAngle = DegreesToRadians(leafSettings.pinnaAngleDeg) - DegreesToRadians(leafSettings.pinnaApexSweepDeg) * Clamp((pinnaU - 0.55) / 0.45, 0, 1);
      const double droop = DegreesToRadians(leafSettings.pinnaDroopDeg);
      const double tint = colorTint * (1 + 0.06 * leafRandom.nextSigned());
      for (const double sign : {-1.0, 1.0}) {
        Vec3 pinnaDirection = vector3::Norm(vector3::Add(vector3::Scale(side, sign * js::Sin(pinnaAngle)), vector3::Scale(direction, js::Cos(pinnaAngle))));
        pinnaDirection = vector3::Norm(vector3::Add(vector3::Scale(pinnaDirection, js::Cos(droop)), vector3::Scale(upward, -js::Sin(droop))));
        const Vec3 pinnaSide = vector3::Norm(vector3::Cross(upward, pinnaDirection));
        if (isBipinnate && leafContext.bladeLod >= 3) {
          // far off a pinna's leaflets read as one feathery strip: a blade over their reach
          BladeMesh(leafContext, position, pinnaDirection, pinnaSide, pinnaLength, pinnaLength * BIPINNATE_PINNA_SPREAD, arch * 0.2, 0, 0, 0, wind, order, tint);
          // (the draws of the leaflets it stands for are still taken, so a replayed frond's run out even)
          const double leafletDraws = 2 * js::Max(1, js::Round(leafSettings.subPinnaePairs)) - 1;
          for (int draw = 0; draw < leafletDraws; draw++) leafRandom.range(0, js::PI * 2);
        } else if (isBipinnate) {
          const double subPairs = js::Max(1, js::Round(leafSettings.subPinnaePairs));
          // (its rachilla out to its last pinnules' base)
          if (rachillaRadius > 0) rachillae.push_back({position, vector3::AddScaled(position, pinnaDirection, (subPairs - 0.5) / subPairs * pinnaLength)});
          for (int subPair = 0; subPair < subPairs; subPair++) {
            const double subPinnaU = (subPair + 0.5) / subPairs;
            const Vec3 subPinnaBase = vector3::AddScaled(position, pinnaDirection, subPinnaU * pinnaLength);
            const double subPinnaLength = pinnaLength * 0.32 * js::Sin(subPinnaU * js::PI);
            for (const double subSign : {-1.0, 1.0}) {
              const Vec3 subPinnaDirection = vector3::Norm(vector3::Add(vector3::Scale(pinnaSide, subSign * 0.85), vector3::Scale(pinnaDirection, 0.52)));
              if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), subPair, static_cast<int>(subSign));
              BladeMesh(leafContext, subPinnaBase, subPinnaDirection, vector3::Norm(vector3::Cross(upward, subPinnaDirection)), subPinnaLength, subPinnaLength * leafSettings.laminaAspect * 0.5, arch * 0.2, 0, 0, 0, wind, order, tint);
            }
          }
        } else {
          if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), 0, 0);
          BladeMesh(leafContext, position, pinnaDirection, pinnaSide, pinnaLength, pinnaLength * leafSettings.laminaAspect * 0.5, arch * 0.35, 0, 0, 0, wind, order, tint);
        }
      }
    }
    // interjected leaflets: a small pair midway between each two pinna pairs
    while (interjectedRatio > 0 && interjectedPair < pairs && interjectedPair / pairs < segmentEndU) {
      const double leafletU = interjectedPair / pairs;
      interjectedPair++;
      const double leafletLength = frondLength * pinnaLengthFraction * js::Sin(js::Pow(leafletU, pinnaExponent) * js::PI) * interjectedRatio;
      const double tint = colorTint * (1 + 0.06 * leafRandom.nextSigned());
      // (too small or too far to show: its blades' draws are taken all the same)
      if (leafletLength < 0.006 || leafContext.bladeLod >= 2) {
        for (int draw = 0; draw < 2; draw++) leafRandom.range(0, js::PI * 2);
        continue;
      }
      const double leafletAngle = DegreesToRadians(leafSettings.pinnaAngleDeg);
      for (const double sign : {-1.0, 1.0}) {
        const Vec3 leafletDirection = vector3::Norm(vector3::Add(vector3::Scale(side, sign * js::Sin(leafletAngle)), vector3::Scale(direction, js::Cos(leafletAngle))));
        BladeMesh(leafContext, position, leafletDirection, vector3::Norm(vector3::Cross(upward, leafletDirection)), leafletLength, leafletLength * leafSettings.laminaAspect * 0.5, arch * 0.35, 0, 0, 0, wind, order, tint);
      }
    }
    if (bladeU <= 0) stipeEnd = rachis.size();
    // Arch away from the upper face; a crozier coils toward it, tightest at the tip
    const double bend = arch * leafAge * segmentFraction - coil * js::Pow(u, 2.2) * segmentFraction * 3.0 + leafContext.gravityScale * LaminaSag(leafSettings) * 0.35 * segmentLength * leafAge;
    const Vec3 nextDirection = vector3::Norm(vector3::Add(direction, vector3::Scale(upward, -bend)));
    side = vector3::Norm(vector3::Perp(side, nextDirection));
    upward = vector3::Norm(vector3::Cross(side, nextDirection));
    direction = nextDirection;
    position = vector3::AddScaled(position, direction, segmentLength);
    if (leafContext.heightOf(position) < leafContext.leafFloor) position = leafContext.liftTo(position, leafContext.leafFloor);
    rachis.push_back(position);
  }
  // Stipe (browner) and rachis
  const double rachisRadius = js::Max(0.0015, frondLength * leafSettings.rachisRadiusFrac);
  // pinnaTerminal: an odd-pinnate leaf ends in a leaflet (rose, bean, tomato)
  if (leafSettings.pinnaTerminal && !isBipinnate) {
    const double terminalLength = frondLength * pinnaLengthFraction * 1.15;
    if (terminalLength > 0.006) {
      if (leafContext.onPinna) leafContext.onPinna(-1, 0, 0, 0);
      BladeMesh(leafContext, position, direction, vector3::Norm(vector3::Cross(upward, direction)), terminalLength, terminalLength * leafSettings.laminaAspect * 0.5, arch * 0.35, 0, 0, 0, wind, order, colorTint);
    } else {
      leafRandom.range(0, js::PI * 2); // its draw taken all the same, as a pinna's
    }
  }
  const Color green = color3::Scale(leafContext.baseLeafColor, 0.8);
  if (stipeEnd > 0) {
    PolyTube(leaves, std::vector<Vec3>(rachis.begin(), rachis.begin() + static_cast<std::ptrdiff_t>(js::Min(static_cast<double>(stipeEnd + 1), static_cast<double>(rachis.size())))), rachisRadius * 1.15,
             rachisRadius, color3::Lerp(green, Color(HexRgb(leafSettings.stipeColor.view())), 0.6), wind, order, rachisOcclusion);
  }
  PolyTube(leaves, std::vector<Vec3>(rachis.begin() + static_cast<std::ptrdiff_t>(stipeEnd), rachis.end()), rachisRadius, rachisRadius * Clamp(leafSettings.rachisTipRatio, 0, 1), green, wind, order,
           rachisOcclusion);
  for (const auto& rachilla : rachillae)
    PolyTube(leaves, {rachilla[0], rachilla[1]}, rachillaRadius, rachillaRadius * RACHILLA_TIP_TAPER, green, wind, order, rachisOcclusion);
}

namespace {
double SurfaceArea(const MeshBuffer& mesh) {
  auto positionOf = [&](uint32_t vertex) { return Vec3{mesh.positions[vertex * 3], mesh.positions[vertex * 3 + 1], mesh.positions[vertex * 3 + 2]}; };
  double area = 0;
  for (size_t i = 0; i < mesh.indices.size(); i += 3) {
    const Vec3 corner = positionOf(mesh.indices[i]);
    area += 0.5 * vector3::Len(vector3::Cross(vector3::Sub(positionOf(mesh.indices[i + 1]), corner), vector3::Sub(positionOf(mesh.indices[i + 2]), corner)));
  }
  return area;
}
} // namespace

FruitLevels CoarseFruit(const MeshBuffer& fruit) {
  FruitLevels levels;
  MeshBuffer& hull = levels.hull;
  double& length = levels.length;
  if (fruit.hasTimelines || fruit.hasOrigins || fruit.hasCropOffsets) return levels;
  double baseZ = js::POSITIVE_INFINITY, tipZ = -js::POSITIVE_INFINITY;
  for (uint32_t vertex = 0; vertex < fruit.count; vertex++) {
    baseZ = js::Min(baseZ, fruit.positions[vertex * 3 + 2]);
    tipZ = js::Max(tipZ, fruit.positions[vertex * 3 + 2]);
  }
  if (!(tipZ - baseZ > 0)) return levels;
  length = tipZ - baseZ;
  struct Slice {
    double vertexCount = 0, occlusion = 0, order = 0, spreadWide = 0, spreadNarrow = 0;
    Vec3 centre{}, wind{};
    std::array<double, 3 * Color::MAX_KEYS> color{};
  };
  std::array<Slice, FRUIT_HULL_RINGS> slices;
  auto sliceOf = [&](uint32_t vertex) { return static_cast<size_t>(js::Min(FRUIT_HULL_RINGS - 1, floor((fruit.positions[vertex * 3 + 2] - baseZ) / length * FRUIT_HULL_RINGS))); };
  auto positionOf = [&](uint32_t vertex) { return Vec3{fruit.positions[vertex * 3], fruit.positions[vertex * 3 + 1], fruit.positions[vertex * 3 + 2]}; };
  const int colorSize = ColAt(fruit, 0).size();
  for (uint32_t vertex = 0; vertex < fruit.count; vertex++) {
    Slice& slice = slices[sliceOf(vertex)];
    slice.vertexCount++;
    slice.centre = vector3::Add(slice.centre, positionOf(vertex));
    slice.wind = vector3::Add(slice.wind, {fruit.wind[vertex * 3], fruit.wind[vertex * 3 + 1], fruit.wind[vertex * 3 + 2]});
    slice.occlusion += fruit.occlusion[vertex];
    slice.order = fruit.order[vertex];
    const Color color = ColAt(fruit, vertex);
    for (int k = 0; k < colorSize; k++) slice.color[static_cast<size_t>(k)] += color[k];
  }
  for (Slice& slice : slices) {
    if (!(slice.vertexCount > 0)) return levels;
    slice.centre = vector3::Scale(slice.centre, 1 / slice.vertexCount);
    slice.wind = vector3::Scale(slice.wind, 1 / slice.vertexCount);
    slice.occlusion /= slice.vertexCount;
    for (double& component : slice.color) component /= slice.vertexCount;
  }
  // the fruit's widest way across, over every slice, and each slice's spread along it and
  // square to it
  double spreadXX = 0, spreadXY = 0, spreadYY = 0;
  for (uint32_t vertex = 0; vertex < fruit.count; vertex++) {
    const Vec3 offset = vector3::Sub(positionOf(vertex), slices[sliceOf(vertex)].centre);
    spreadXX += offset[0] * offset[0];
    spreadXY += offset[0] * offset[1];
    spreadYY += offset[1] * offset[1];
  }
  const double wideAngle = 0.5 * js::Atan2(2 * spreadXY, spreadXX - spreadYY);
  const Vec3 wide = {js::Cos(wideAngle), js::Sin(wideAngle), 0}, narrow = {-js::Sin(wideAngle), js::Cos(wideAngle), 0};
  for (uint32_t vertex = 0; vertex < fruit.count; vertex++) {
    Slice& slice = slices[sliceOf(vertex)];
    const Vec3 offset = vector3::Sub(positionOf(vertex), slice.centre);
    slice.spreadWide += vector3::Dot(offset, wide) * vector3::Dot(offset, wide);
    slice.spreadNarrow += vector3::Dot(offset, narrow) * vector3::Dot(offset, narrow);
  }
  auto colorOf = [&](const Slice& slice) {
    Color color = ColAt(fruit, 0);
    for (int k = 0; k < colorSize; k++) color[k] = slice.color[static_cast<size_t>(k)];
    return color;
  };
  const uint32_t stride = FRUIT_HULL_SIDES + 1;
  for (int ring = 0; ring < FRUIT_HULL_RINGS; ring++) {
    const Slice& slice = slices[static_cast<size_t>(ring)];
    // (points evenly round an ellipse lie its semi-axis / √2 from its centre, root mean square)
    const double semiWide = sqrt(2 * slice.spreadWide / slice.vertexCount), semiNarrow = sqrt(2 * slice.spreadNarrow / slice.vertexCount);
    const Color color = colorOf(slice);
    for (int side = 0; side <= FRUIT_HULL_SIDES; side++) {
      const double angle = (static_cast<double>(side) / FRUIT_HULL_SIDES) * js::PI * 2, cosine = js::Cos(angle), sine = js::Sin(angle);
      const Vec3 outward = vector3::Add(vector3::Scale(wide, cosine * semiNarrow), vector3::Scale(narrow, sine * semiWide));
      const Vec3 normal = vector3::Len(outward) > 1e-12 ? vector3::Norm(outward) : vector3::Add(vector3::Scale(wide, cosine), vector3::Scale(narrow, sine));
      hull.addVertex(vector3::Add(slice.centre, vector3::Add(vector3::Scale(wide, cosine * semiWide), vector3::Scale(narrow, sine * semiNarrow))), normal, static_cast<double>(side) / FRUIT_HULL_SIDES,
                     static_cast<double>(ring) / (FRUIT_HULL_RINGS - 1), color, slice.wind, slice.order, slice.occlusion);
    }
  }
  const Slice &baseSlice = slices[0], &tipSlice = slices[FRUIT_HULL_RINGS - 1];
  const uint32_t basePole = hull.addVertex({baseSlice.centre[0], baseSlice.centre[1], baseZ}, {0, 0, -1}, 0.5, 0, colorOf(baseSlice), baseSlice.wind, baseSlice.order, baseSlice.occlusion);
  const uint32_t tipPole = hull.addVertex({tipSlice.centre[0], tipSlice.centre[1], tipZ}, {0, 0, 1}, 0.5, 1, colorOf(tipSlice), tipSlice.wind, tipSlice.order, tipSlice.occlusion);
  for (uint32_t side = 0; side < FRUIT_HULL_SIDES; side++) {
    hull.tri(basePole, side + 1, side);
    for (uint32_t ring = 0; ring + 1 < FRUIT_HULL_RINGS; ring++) {
      const uint32_t lowerVertex = ring * stride + side, upperVertex = lowerVertex + stride;
      hull.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
    }
    hull.tri((FRUIT_HULL_RINGS - 1) * stride + side, (FRUIT_HULL_RINGS - 1) * stride + side + 1, tipPole);
  }
  // the octahedron: the hull's ends and the ends of its widest ring's axes, grown about its
  // middle to the hull's surface area (a convex shape's silhouette, averaged over every
  // side it is seen from, is a quarter of its surface)
  const Slice* widest = slices.data();
  for (const Slice& slice : slices)
    if (slice.spreadWide + slice.spreadNarrow > widest->spreadWide + widest->spreadNarrow) widest = &slice;
  auto hullPosition = [&](uint32_t vertex) { return Vec3{hull.positions[vertex * 3], hull.positions[vertex * 3 + 1], hull.positions[vertex * 3 + 2]}; };
  const Vec3 basePoint = hullPosition(basePole), tipPoint = hullPosition(tipPole), middle = vector3::Lerp(basePoint, tipPoint, 0.5);
  MeshBuffer& octahedron = levels.octahedron;
  constexpr uint32_t OCTAHEDRON_BASE = 0, OCTAHEDRON_GIRDLE = 1, OCTAHEDRON_TIP = 5;
  octahedron.addVertex(basePoint, {0, 0, -1}, 0.5, 0, colorOf(baseSlice), baseSlice.wind, baseSlice.order, baseSlice.occlusion);
  for (int quarter = 0; quarter < 4; quarter++) {
    const bool alongNarrow = quarter % 2 == 1;
    const Vec3 outward = vector3::Scale(alongNarrow ? narrow : wide, quarter < 2 ? 1 : -1);
    const double semiAxis = sqrt(2 * (alongNarrow ? widest->spreadNarrow : widest->spreadWide) / widest->vertexCount);
    octahedron.addVertex(vector3::AddScaled(widest->centre, outward, semiAxis), outward, quarter / 4.0, 0.5, colorOf(*widest), widest->wind, widest->order, widest->occlusion);
  }
  octahedron.addVertex(tipPoint, {0, 0, 1}, 0.5, 1, colorOf(tipSlice), tipSlice.wind, tipSlice.order, tipSlice.occlusion);
  for (uint32_t quarter = 0; quarter < 4; quarter++) {
    const uint32_t girdleVertex = OCTAHEDRON_GIRDLE + quarter, nextVertex = OCTAHEDRON_GIRDLE + (quarter + 1) % 4;
    octahedron.tri(OCTAHEDRON_BASE, nextVertex, girdleVertex);
    octahedron.tri(girdleVertex, nextVertex, OCTAHEDRON_TIP);
  }
  const double octahedronArea = SurfaceArea(octahedron);
  if (octahedronArea > 0) {
    const double growth = sqrt(SurfaceArea(hull) / octahedronArea);
    for (uint32_t vertex = 0; vertex < octahedron.count; vertex++)
      for (size_t k = 0; k < 3; k++) octahedron.positions[vertex * 3 + k] = static_cast<float>(middle[k] + (octahedron.positions[vertex * 3 + k] - middle[k]) * growth);
  }
  // each kept where it has fewer triangles than the level before
  size_t finerIndexCount = fruit.indices.size();
  if (hull.indices.size() < finerIndexCount)
    finerIndexCount = hull.indices.size();
  else
    hull = MeshBuffer{};
  if (octahedron.indices.size() >= finerIndexCount) octahedron = MeshBuffer{};
  bool skinned = false;
  for (size_t k = 0; k < fruit.uv.size() && !skinned; k += 2) skinned = fruit.uv[k] >= FRUIT_SKIN_U && fruit.uv[k] < PETAL_U;
  if (skinned)
    for (MeshBuffer* level : {&hull, &octahedron})
      for (size_t k = 0; k < level->uv.size(); k += 2) level->uv[k] = static_cast<float>(level->uv[k] + FRUIT_SKIN_U);
  return levels;
}

// A petiole: a quadratic arc with a little rise.
void LeafTube(MeshBuffer& leaves, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& color, const Vec3& wind,
              double order, double occlusion, int segmentCount, int sides) {
  const int stride = sides + 1;
  const uint32_t baseVertex = leaves.count;
  const Vec3 controlPoint = vector3::Add(vector3::Lerp(start, end, 0.5), {0, vector3::Len(vector3::Sub(end, start)) * 0.08, 0});
  Vec3 previousTangent = vector3::Norm(vector3::Sub(controlPoint, start)), normal = InitialNormal(previousTangent);
  for (int i = 0; i <= segmentCount; i++) {
    const double t = static_cast<double>(i) / segmentCount, oneMinusT = 1 - t;
    const Vec3 point = {oneMinusT * oneMinusT * start[0] + 2 * oneMinusT * t * controlPoint[0] + t * t * end[0], oneMinusT * oneMinusT * start[1] + 2 * oneMinusT * t * controlPoint[1] + t * t * end[1],
                        oneMinusT * oneMinusT * start[2] + 2 * oneMinusT * t * controlPoint[2] + t * t * end[2]};
    const Vec3 tangent = vector3::Norm({2 * oneMinusT * (controlPoint[0] - start[0]) + 2 * t * (end[0] - controlPoint[0]), 2 * oneMinusT * (controlPoint[1] - start[1]) + 2 * t * (end[1] - controlPoint[1]),
                                        2 * oneMinusT * (controlPoint[2] - start[2]) + 2 * t * (end[2] - controlPoint[2])});
    normal = Transport(previousTangent, normal, tangent);
    previousTangent = tangent;
    const Vec3 binormal = vector3::Cross(tangent, normal);
    const double radius = Mix(startRadius, endRadius, t);
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 radial = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      leaves.addVertex(vector3::AddScaled(point, radial, radius), radial, static_cast<double>(j) / sides, t, color, {wind[0], wind[1] * t, wind[2]}, order, occlusion);
    }
  }
  for (int i = 0; i < segmentCount; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t ringVertex = baseVertex + i * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
}

// a peltate blade (petioleInsertion > 0.32): its petiole, then the round pad on it
namespace {
// the petiole of a peltate leaf of 0.46 m and more, at its base and its top
constexpr double PELTATE_PETIOLE_BASE_RADIUS = 0.011, PELTATE_PETIOLE_TOP_RADIUS = 0.008;
// a pad's veins and its navel paler than the blade between them; the vertices round its
// rim between two veins
constexpr double PAD_VEIN_LIGHTEN = 1.45, PAD_NAVEL_LIGHTEN = 1.8;
constexpr int PAD_VEIN_SEGMENTS = 6;
// the vertices round a lobed pad's rim a lobe, at least
constexpr int PAD_LOBE_SEGMENTS = 10;
// a pad's teeth (marginSerration01 ×) this share of its radius deep
constexpr double PAD_TOOTH_DEPTH = 0.2;
} // namespace
void PeltateMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& startDirection, double length, double padRadius, const Vec3& wind,
                 double order, double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRandom = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const double waterY = leafContext.waterY;
  const double occlusion = Clamp(leafContext.lightAt(basePoint), 0.28, 1.0);
  // the petiole 1.4 x petioleRatio of the leaf's size, 0.3 of it at least: the pad stands clear
  Vec3 tip = vector3::AddScaled(basePoint, startDirection, length * js::Max(0.3, leafSettings.petioleRatio * 1.4));
  bool isFloat = false;
  // floatingLeafFraction: of an emergent plant's leaves, this share lie on the water
  const bool floats = leafSettings.buoyancy > 0.2 || (waterY > 0.02 && leafSettings.floatingLeafFraction > 0 && leafRandom.next() < leafSettings.floatingLeafFraction);
  if (waterY > 0.02 && floats) {
    const double x = basePoint[0] + startDirection[0] * length * 0.65;
    const double y = waterY + 0.008 + leafRandom.range(-0.004, 0.012);
    tip = {x, y, basePoint[2] + startDirection[2] * length * 0.65};
    isFloat = true;
  } else if (waterY > 0.02 && leafSettings.buoyancy <= 0.2) {
    // Emergent (buoyancy low, as lotus): the petiole holds the blade above the water. Its
    // draw is taken whether or not the tip needs the lift: a leaf's draws are the same at every age
    const double rise = waterY + length * leafRandom.range(0.05, 0.55) - leafContext.heightOf(tip);
    if (rise > 0) tip = vector3::AddScaled(tip, leafContext.upAxis, rise);
  }
  // petioleThickness its diameter (x the leaf's size); 0: in proportion to a small leaf, 22 mm across at most
  const double petioleGirth = leafSettings.petioleThickness > 0 ? 0.5 * leafSettings.petioleThickness * length / PELTATE_PETIOLE_BASE_RADIUS
                                                                : js::Min(1, js::Max(0.0008, 0.024 * length) / PELTATE_PETIOLE_BASE_RADIUS);
  LeafTube(leaves, basePoint, tip, PELTATE_PETIOLE_BASE_RADIUS * petioleGirth, PELTATE_PETIOLE_TOP_RADIUS * petioleGirth, PetioleColor(leafSettings, leafContext.baseLeafColor, 0.85), wind, order, occlusion);

  // A peltate blade turns its face up (toward the sky) on the bend at the petiole's top
  const Vec3 padUp = isFloat                                           ? Vec3{0, 1, 0}
                     : (leafSettings.buoyancy <= 0.2 && waterY > 0.02) ? vector3::Norm(vector3::Add(vector3::Scale(startDirection, 0.25), leafContext.upAxis))
                                                                       : vector3::Norm(vector3::Add(startDirection, {0, 0.8, 0}));
  const Vec3 referenceX = InitialNormal(padUp), referenceZ = vector3::Cross(padUp, referenceX);
  // Tessellation from the ruffle's frequency (8 samples a wave)
  const double ruffleCycles = !IsNull(leafSettings.marginRuffleCycles) ? js::Max(0, leafSettings.marginRuffleCycles) : 9;
  const bool fine = leafSettings.marginRuffle > 0.05;
  const int rings = fine ? 6 : 4;
  const double veinCount = js::Round(Clamp(leafSettings.padVeins, 0, 40));
  int segmentCount = fine ? static_cast<int>(js::Min(160, js::Max(20, js::Ceil(ruffleCycles * 8)))) : 20;
  // (a vertex on every vein)
  int veinStep = veinCount > 0 ? static_cast<int>(js::Max(PAD_VEIN_SEGMENTS, js::Ceil(segmentCount / veinCount))) : 0;
  if (veinCount > 0) segmentCount = veinStep * static_cast<int>(veinCount);
  // Palmately lobed (leaf.lobing Palmate): lobes round the rim from the sinus, an even number
  // of vertices each with one on its tip; the veins then run to the tips
  const int padLobes = PalmateLobeCount(leafSettings);
  const int lobeHalfSegments = PAD_LOBE_SEGMENTS / 2;
  int lobeSteps = padLobes > 0 ? 2 * static_cast<int>(js::Max(lobeHalfSegments, js::Ceil(segmentCount / (2.0 * padLobes)))) : 0;
  if (padLobes > 0) segmentCount = lobeSteps * padLobes;
  // marginSerration01 on a pad: about marginToothCount teeth along each lobe's rim (an odd
  // number, one on the lobe's tip), or round an unlobed pad's rim (a whole number between
  // veins); a vertex on each tooth's tip and one in each notch
  double padTeeth = 0;
  if (leafSettings.marginSerration > 0.01) {
    const double wanted = !IsNull(leafSettings.marginTeeth) ? js::Max(1, js::Round(leafSettings.marginTeeth)) : 10;
    if (padLobes > 0) {
      padTeeth = 2 * floor(wanted / 2) + 1;
      lobeSteps = static_cast<int>(2 * padTeeth * js::Ceil(lobeSteps / (2 * padTeeth)));
      segmentCount = lobeSteps * padLobes;
    } else if (veinCount > 0) {
      const double perVein = js::Max(1, js::Round(wanted / veinCount));
      padTeeth = perVein * veinCount;
      veinStep = static_cast<int>(2 * perVein * js::Ceil(veinStep / (2 * perVein)));
      segmentCount = veinStep * static_cast<int>(veinCount);
    } else {
      padTeeth = wanted;
      segmentCount = static_cast<int>(2 * padTeeth * js::Ceil(segmentCount / (2 * padTeeth)));
    }
  }
  const double padLobeDepth = Clamp(leafSettings.marginLobeDepth, 0, 0.95), padLobeTaper = Clamp(leafSettings.lobeTaper, 0, 0.9);
  const double padLobeApex = Clamp(leafSettings.laminaApexShape, 0, 1);
  // the rim's radius (of padRadius) at a share of the way round from the sinus
  auto lobedRim = [&](double aroundFraction) {
    const double lobePlace = js::Min(aroundFraction * padLobes, padLobes - 1e-9), lobeIndex = floor(lobePlace), phase = lobePlace - lobeIndex;
    const double offset = padLobes > 1 ? (lobeIndex / (padLobes - 1)) * 2 - 1 : 0;
    const double tipRadius = 1 - padLobeTaper * js::Abs(offset), sinusRadius = 1 - padLobeDepth;
    const double pointed = js::Pow(1 - js::Abs(2 * phase - 1), 0.75), rounded = js::Sqrt(js::Sin(js::PI * phase));
    return sinusRadius + (tipRadius - sinusRadius) * Mix(pointed, rounded, padLobeApex);
  };
  const uint32_t stride = segmentCount + 1, baseVertex = leaves.count;
  const Color innerColor = color3::Scale(leafContext.baseLeafColor, colorTint * 0.92), outerColor = color3::Scale(leafContext.baseLeafColor, colorTint * 1.10);
  double notchAzimuth = leafRandom.range(0, js::PI * 2);
  // a lobed blade's sinus toward the petiole's foot, its longest lobe away from the plant
  if (padLobes > 0) {
    const Vec3 back = vector3::Perp(vector3::Scale(startDirection, -1), padUp);
    if (vector3::Len(back) > 1e-6) notchAzimuth = js::Atan2(vector3::Dot(back, referenceZ), vector3::Dot(back, referenceX));
  }

  for (int ring = 0; ring <= rings; ring++) {
    const double ringFraction = static_cast<double>(ring) / rings;
    for (int j = 0; j <= segmentCount; j++) {
      const double aroundFraction = static_cast<double>(j) / segmentCount;
      // padSinusDeg: the V-notch (sinus) cut to the petiole; null: a fixed narrow notch
      const double sinusHalfAngle = !IsNull(leafSettings.padSinusDeg) ? DegreesToRadians(Clamp(leafSettings.padSinusDeg, 0, 120)) * 0.5 : 0.08;
      const double angle = notchAzimuth + Mix(sinusHalfAngle, js::PI * 2 - sinusHalfAngle, aroundFraction);
      Vec3 radialDirection = vector3::Add(vector3::Scale(referenceX, js::Cos(angle)), vector3::Scale(referenceZ, js::Sin(angle)));
      if (padLobes > 0) radialDirection = vector3::Scale(radialDirection, lobedRim(aroundFraction));
      // (teeth on the rim: a triangle wave, a notch at each sinus and at the vertex before each tooth)
      if (padTeeth > 0) {
        const double toothPlace = aroundFraction * (padLobes > 0 ? padLobes : 1) * padTeeth, tooth = 1 - js::Abs(1 - 2 * (toothPlace - floor(toothPlace)));
        radialDirection = vector3::Scale(radialDirection, 1 + leafSettings.marginSerration * PAD_TOOTH_DEPTH * tooth * js::Pow(ringFraction, 4));
      }
      const double ruffleLift = leafSettings.marginRuffle * padRadius * 0.16 * (ringFraction * ringFraction) * js::Sin(angle * ruffleCycles);
      const double cup = leafSettings.laminaCamber * padRadius * 0.25 * (ringFraction * ringFraction);
      Vec3 point = vector3::Add(vector3::AddScaled(tip, radialDirection, ringFraction * padRadius), vector3::Scale(padUp, cup + ruffleLift));
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const Vec3 normal = vector3::Norm(vector3::Lerp(vector3::Add(padUp, vector3::Scale(radialDirection, -leafSettings.laminaCamber * 0.4 * ringFraction)), {0, 1, 0}, leafSettings.trueNormals ? 0 : leafSettings.normalBias));
      Color color = color3::Lerp(innerColor, outerColor, ringFraction);
      if (veinCount > 0) {
        if (ring == 0)
          color = color3::Scale(color, PAD_NAVEL_LIGHTEN);
        else if (padLobes > 0 ? j % lobeSteps == lobeSteps / 2 : j % veinStep == 0)
          color = color3::Scale(color, Mix(PAD_VEIN_LIGHTEN, 1, ringFraction * ringFraction * 0.6));
      }
      if (leafSettings.variegation > 0.02 && ringFraction > 0.72) color = color3::Lerp(color, leafContext.variegationColor, leafSettings.variegation * (ringFraction - 0.72) * 3.2);
      leaves.addVertex(point, normal, aroundFraction, ringFraction, color, {wind[0] * (isFloat ? 0.15 : 1), wind[1] * (isFloat ? 0.2 : 1), wind[2]}, order, occlusion);
    }
  }
  for (int ring = 0; ring < rings; ring++)
    for (int j = 0; j < segmentCount; j++) {
      const uint32_t ringVertex = baseVertex + ring * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
  if (leafContext.counted) leafContext.counted();
}

// Sheaths: a sleeve round an axis
void SleeveMesh(MeshBuffer& leaves, const Vec3& position, const Vec3& direction, const Vec3& normal, double startRadius, double endRadius, double length, double azimuth,
                double arc, const Color& baseColor, const Vec3& wind, double order, double occlusion, double shadeStart, double shadeEnd) {
  const int rings = 5;
  const int segmentCount = static_cast<int>(js::Max(6, js::Ceil(16 * arc / (js::PI * 2))));
  const uint32_t stride = segmentCount + 1, baseVertex = leaves.count;
  for (int i = 0; i <= rings; i++) {
    const double t = static_cast<double>(i) / rings, radius = Mix(startRadius, endRadius, t * t);
    const Color color = color3::Scale(baseColor, Mix(shadeStart, shadeEnd, t));
    const Vec3 ringCentre = vector3::AddScaled(position, direction, length * t);
    for (int j = 0; j <= segmentCount; j++) {
      const double angle = azimuth + (static_cast<double>(j) / segmentCount - 0.5) * arc;
      const Vec3 radial = vector3::RotAxis(normal, direction, angle);
      leaves.addVertex(vector3::AddScaled(ringCentre, radial, radius), radial, static_cast<double>(j) / segmentCount, t, color, {wind[0], Clamp(wind[1] + t * 0.2, 0, 1), wind[2]},
                       order, occlusion);
    }
  }
  for (int i = 0; i < rings; i++)
    for (int j = 0; j < segmentCount; j++) {
      const uint32_t ringVertex = baseVertex + i * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
}

// A crown leaf's sheath (leafSheathLength): down the stem from the crown for sl, following
// stemNodes (its curve and girth), wrapping 1.7 pi round it at az.
void SheathMesh(MeshBuffer& leaves, const std::vector<NodeFrame>& stemNodes, double sheathLength, double girthScale, double azimuth, const Color& color) {
  double left = sheathLength;
  const int nodeCount = static_cast<int>(stemNodes.size());
  for (int j = nodeCount - 1; j > 0 && left > 1e-4; j--) {
    const NodeFrame& upperNode = stemNodes[j];
    const NodeFrame& lowerNode = stemNodes[j - 1];
    const double internodeLength = vector3::Len(vector3::Sub(upperNode.position, lowerNode.position));
    if (internodeLength < 1e-6) continue;
    const double use = js::Min(internodeLength, left), coverStart = 1 - use / internodeLength; // the part of this internode it covers
    const Vec3 base = vector3::Lerp(lowerNode.position, upperNode.position, coverStart), direction = vector3::Norm(vector3::Sub(upperNode.position, lowerNode.position));
    const double startRadius = Mix(lowerNode.radius, upperNode.radius, coverStart) * girthScale, endRadius = upperNode.radius * girthScale * (j == nodeCount - 1 ? 1.12 : 1);
    const double upperShade = Mix(1.08, 0.9, (left - use * 0) / sheathLength), lowerShade = Mix(1.08, 0.9, (left - use) / sheathLength);
    SleeveMesh(leaves, base, direction, upperNode.normal, startRadius, endRadius, use, azimuth, js::PI * 1.7, color, upperNode.wind, 1, upperNode.occlusion, lowerShade, upperShade);
    left -= use;
  }
}

// A leaf blade (or lamina): rows along its midrib, bent step by step (arch, young curl,
// gravity, buoyancy), columns across.
namespace {
struct RowPoint {
  Vec3 point;
  double x, u, bladeU;
  Vec3 upward, side;
};
struct TearRow {
  Vec3 point, normal;
  double x, u, bladeU, halfWidth;
  Vec3 upward;
  Color color;
};
struct TubeRow {
  Vec3 position, direction, side, upward;
  double radius, u;
};
struct PetioleCentre {
  Vec3 position, side, upward;
  double u;
};
// The rows, u 0 to 1, of a lobed blade at a coarse level of levelRows rows: the petiole's even
// rows (up to petioleRatio, the level's share of them), then along the lamina a row at each
// sinus and each crest (crest: its place in a lobe, 0.5 unswept), each half lobe split evenly
// so the lamina has at least the level's rows.
std::vector<double> LobedRows(int lobes, double crest, double petioleRatio, double levelRows) {
  std::vector<double> rows;
  if (petioleRatio > 0) {
    const int petioleRows = petioleRatio > 0.01 ? static_cast<int>(js::Max(1, js::Round(levelRows * petioleRatio))) : 1;
    for (int k = 0; k < petioleRows; k++) rows.push_back(petioleRatio * k / petioleRows);
  }
  const double laminaShare = js::Max(0.05, 1 - petioleRatio);
  const int perHalfLobe = static_cast<int>(js::Max(1, js::Ceil(levelRows * (1 - petioleRatio) / (2.0 * lobes))));
  for (int lobe = 0; lobe < lobes; lobe++) {
    const std::array<double, 3> halves = {static_cast<double>(lobe), lobe + crest, lobe + 1.0};
    for (size_t half = 0; half < 2; half++)
      for (int k = 0; k < perHalfLobe; k++) {
        const double bladeU = (halves[half] + (halves[half + 1] - halves[half]) * k / perHalfLobe) / lobes;
        rows.push_back(js::Min(1, petioleRatio + bladeU * laminaShare));
      }
  }
  if (rows.back() < 1) rows.push_back(1);
  return rows;
}
// A palmately lobed leaf: a round petiole, then its lobes fanned in the blade's plane from the
// petiole's top, each a blade with its own midrib. Neighbours overlap from the base out to
// the sinus between them, so the lamina is whole there. marginLobeDepth is the sinus's
// depth (of the lobe's length), palmateSpreadDeg the outermost lobes' angle from the middle
// one, lobeTaper how much shorter they are.
void PalmateLobedMesh(LeafContext& leafContext, int lobeCount, const Vec3& basePoint, const Vec3& startDirection, const Vec3& sideHint, double length,
                      double archAmount, double camberAmount, double ruffleAmount, double petioleRatio, const Vec3& wind, double order,
                      double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  const Vec3 direction = vector3::Norm(startDirection);
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitialNormal(direction);
  const Vec3 upward = vector3::Norm(vector3::Cross(side, direction));
  const double petioleLength = petioleRatio > 0.01 ? length * petioleRatio : 0;
  const Vec3 fanBase = vector3::AddScaled(basePoint, direction, petioleLength);
  if (petioleLength > 0) {
    const double radius = leafSettings.petioleThickness > 0 ? 0.5 * leafSettings.petioleThickness * length : js::Max(0.0015, length * 0.01);
    LeafTube(*leafContext.leaves, basePoint, fanBase, radius * 1.15, radius * 0.85, color3::Scale(PetioleColor(leafSettings, leafContext.baseLeafColor, 0.8), colorTint), wind, order,
             Clamp(leafContext.lightAt(basePoint), 0.22, 1.0), PETIOLE_LOD_SEGMENTS[leafContext.bladeLod], PETIOLE_LOD_SIDES[leafContext.bladeLod]);
  }
  const int perSide = (lobeCount - 1) / 2;
  const double halfSpread = DegreesToRadians(Clamp(leafSettings.palmateSpreadDeg, 5, 170));
  const double halfStep = js::Min(halfSpread / perSide / 2, DegreesToRadians(60));
  const double sinusAt = 1 - Clamp(leafSettings.marginLobeDepth, 0, 0.95);
  const double sinusWarped = js::Pow(sinusAt, leafContext.peakPow), sinusEndShape = sinusWarped > 0.5 ? leafSettings.laminaApexShape : leafSettings.laminaBaseShape;
  const double sinusEnvelope = js::Pow(js::Sin(sinusWarped * js::PI), 1 - 0.85 * Clamp(sinusEndShape, 0, 1));
  const double bladeLength = length - petioleLength;
  leafContext.palmateLobe = true;
  for (int k = 0; k < lobeCount; k++) {
    const double offset = static_cast<double>(k - perSide) / perSide;
    const double angle = offset * halfSpread;
    const Vec3 lobeDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(angle)), vector3::Scale(side, js::Sin(angle))));
    const double lobeLength = bladeLength * (1 - Clamp(leafSettings.lobeTaper, 0, 0.9) * js::Abs(offset));
    // (wide enough to meet its neighbour's margin at the sinus)
    const double halfWidth = js::Min(lobeLength * 0.75, sinusAt * lobeLength * js::Tan(halfStep) / js::Max(0.05, sinusEnvelope));
    // (the middle lobe uppermost, each pair a little under the one inside it)
    const Vec3 lobeBase = vector3::AddScaled(fanBase, upward, -0.0015 * bladeLength * js::Abs(k - perSide));
    BladeMesh(leafContext, lobeBase, lobeDirection, vector3::Scale(side, -1), lobeLength, halfWidth, archAmount, camberAmount, ruffleAmount, 0, wind, order, colorTint);
  }
  leafContext.palmateLobe = false;
}
// A blade with basal lobes (leaf.basalLobeLengthRatio): a round petiole, the blade bent off
// its top by laminaBendDeg, and a lobe either side of the petiole's top, in the blade's plane,
// basalLobeAngleDeg off straight back. Each lobe sets off from inside the blade's base, so the
// margin runs on from the blade into the lobe; the lobes just under the blade.
void BasalLobedMesh(LeafContext& leafContext, double lobeRatio, const Vec3& basePoint, const Vec3& startDirection, const Vec3& sideHint, double length,
                    double maxHalfWidth, double archAmount, double camberAmount, double ruffleAmount, double petioleRatio, const Vec3& wind, double order,
                    double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  Vec3 direction = vector3::Norm(startDirection);
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitialNormal(direction);
  Vec3 upward = vector3::Norm(vector3::Cross(side, direction));
  const double petioleLength = petioleRatio > 0.01 ? length * petioleRatio : 0;
  const Vec3 bladeBase = vector3::AddScaled(basePoint, direction, petioleLength);
  if (petioleLength > 0) {
    const double radius = leafSettings.petioleThickness > 0 ? 0.5 * leafSettings.petioleThickness * length : js::Max(0.0015, length * 0.01);
    LeafTube(*leafContext.leaves, basePoint, bladeBase, radius * 1.15, radius * 0.85, color3::Scale(PetioleColor(leafSettings, leafContext.baseLeafColor, 0.8), colorTint), wind, order,
             Clamp(leafContext.lightAt(basePoint), 0.22, 1.0), PETIOLE_LOD_SEGMENTS[leafContext.bladeLod], PETIOLE_LOD_SIDES[leafContext.bladeLod]);
    if (Truthy(leafSettings.laminaBendDeg)) {
      const double bendAngle = DegreesToRadians(leafSettings.laminaBendDeg);
      direction = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(upward, -js::Sin(bendAngle))));
      upward = vector3::Norm(vector3::Cross(side, direction));
    }
  }
  const double bladeLength = length - petioleLength;
  leafContext.palmateLobe = true;
  BladeMesh(leafContext, bladeBase, direction, vector3::Scale(side, -1), bladeLength, maxHalfWidth, archAmount, camberAmount, ruffleAmount, 0, wind, order, colorTint);
  // (a lobe's narrow base hidden under the blade's)
  const double inset = BASAL_LOBE_INSET * bladeLength, lobeLength = lobeRatio * bladeLength + inset;
  const double lobeHalfWidth = maxHalfWidth * Clamp(leafSettings.basalLobeWidthRatio, 0.1, 2) * lobeLength / js::Max(1e-6, bladeLength);
  const double angle = js::PI - DegreesToRadians(Clamp(leafSettings.basalLobeAngleDeg, 0, 120));
  const Vec3 lobeBase = vector3::AddScaled(vector3::AddScaled(bladeBase, direction, inset), upward, -0.0015 * bladeLength);
  for (double sign = -1; sign <= 1; sign += 2) {
    const Vec3 lobeDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(angle)), vector3::Scale(side, sign * js::Sin(angle))));
    const Vec3 lobeSide = vector3::Norm(vector3::Add(vector3::Scale(side, js::Cos(angle)), vector3::Scale(direction, -sign * js::Sin(angle))));
    BladeMesh(leafContext, lobeBase, lobeDirection, vector3::Scale(lobeSide, -1), lobeLength, lobeHalfWidth, archAmount, camberAmount, ruffleAmount, 0, wind, order, colorTint);
  }
  leafContext.palmateLobe = false;
}
} // namespace

// A palmate compound leaf (leaf.complexity Palmate): its petiole, its segments (pinnaPairCount,
// at least 3) fanned over palmateSpreadDeg a side, each a blade, and a fan leaf's web joining
// them out to palmateFusion01 of their length (fanNotch01 cut back between the middle two).
void PalmateLeafMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind, double order,
                     double arch, double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  MeshBuffer& leaves = *leafContext.leaves;
  const double lobes = Clamp(js::Round(leafSettings.pinnaePairs), 3, 60);
  const double petioleLength = size * leafSettings.petioleRatio;
  const Vec3 fanBase = vector3::AddScaled(basePoint, outDirection, petioleLength);
  if (petioleLength > 0.005) {
    const double petioleRadius = js::Max(0.002, size * 0.01);
    LeafTube(leaves, basePoint, fanBase, petioleRadius, petioleRadius * 0.8, PetioleColor(leafSettings, leafContext.baseLeafColor, 0.8), wind, order, Clamp(leafContext.lightAt(basePoint), 0.22, 1.0), PETIOLE_LOD_SEGMENTS[leafContext.bladeLod],
             PETIOLE_LOD_SIDES[leafContext.bladeLod]);
  }
  const Vec3 fanAxis = vector3::Norm(vector3::Cross(sideHint, outDirection));
  auto lobeDirectionAt = [&](double k) {
    return vector3::Norm(vector3::RotAxis(outDirection, fanAxis, (lobes > 1 ? (k / (lobes - 1)) * 2 - 1 : 0) * DegreesToRadians(leafSettings.palmateSpreadDeg)));
  };
  auto lobeLengthAt = [&](double k) { return size * (1 - leafSettings.petioleRatio) * (1 - 0.32 * js::Abs(lobes > 1 ? (k / (lobes - 1)) * 2 - 1 : 0)); };
  // a fan leaf: each segment joined to the next out to the fused share of its length, the
  // blade between them folded down to a crease
  const double fusion = Clamp(leafSettings.palmateFusion, 0, 1);
  if (fusion > 0 && lobes > 1) {
    MeshBuffer& mesh = leaves;
    const double fold = js::Tan(DegreesToRadians(Clamp(leafSettings.plicationDeg, 0, 60)));
    const double occlusion = Clamp(leafContext.lightAt(fanBase), 0.22, 1.0);
    const Color webColor = color3::Scale(leafContext.baseLeafColor, FAN_WEB_SHADE);
    // fanNotch01: the web between an even fan's middle two segments cut back, the fan two-lobed
    // (a dichotomously veined fan, ginkgo's, is one lamina: its veins cross the web)
    const bool veinedWeb = leafSettings.leafVenation == LeafVenation::Dichotomous;
    const double notch = Clamp(leafSettings.fanNotch01, 0, 1), notchWeb = js::Floor(lobes / 2) * 2 == lobes ? lobes / 2 - 1 : -1;
    for (double k = 0; k + 1 < lobes; k++) {
      const double webFusion = notch > 0 && k == notchWeb ? fusion * (1 - notch) : fusion;
      const Vec3 rib = vector3::AddScaled(fanBase, lobeDirectionAt(k), lobeLengthAt(k) * webFusion), nextRib = vector3::AddScaled(fanBase, lobeDirectionAt(k + 1), lobeLengthAt(k + 1) * webFusion);
      const Vec3 crease = vector3::AddScaled(vector3::Lerp(rib, nextRib, 0.5), fanAxis, -0.5 * vector3::Len(vector3::Sub(nextRib, rib)) * fold);
      const uint32_t baseVertex = mesh.count;
      if (veinedWeb) {
        // the web's halves textured as the segments' outer halves carried on to the crease (u
        // from a segment's midrib, 0.5, to its margin), in rings, so its veins run on from theirs
        const Color creaseColor = color3::Scale(webColor, FAN_CREASE_SHADE);
        for (int ring = 0; ring <= FAN_WEB_RINGS; ring++) {
          const double s = static_cast<double>(ring) / FAN_WEB_RINGS;
          const Vec3 ribPoint = vector3::Lerp(fanBase, rib, s), creasePoint = vector3::Lerp(fanBase, crease, s), nextPoint = vector3::Lerp(fanBase, nextRib, s);
          const Color ringCrease = color3::Lerp(webColor, creaseColor, s);
          mesh.addVertex(ribPoint, fanAxis, 0.5, s * webFusion, webColor, wind, order, occlusion);
          mesh.addVertex(creasePoint, fanAxis, 1, s * webFusion, ringCrease, wind, order, occlusion);
          mesh.addVertex(creasePoint, fanAxis, 0, s * webFusion, ringCrease, wind, order, occlusion);
          mesh.addVertex(nextPoint, fanAxis, 0.5, s * webFusion, webColor, wind, order, occlusion);
        }
        for (uint32_t ring = 0; ring < FAN_WEB_RINGS; ring++) {
          const uint32_t inner = baseVertex + ring * 4, outer = inner + 4;
          mesh.tri(inner, outer, outer + 1);
          if (ring > 0) mesh.tri(inner, outer + 1, inner + 1);
          mesh.tri(inner + 2, outer + 2, outer + 3);
          if (ring > 0) mesh.tri(inner + 2, outer + 3, inner + 3);
        }
        continue;
      }
      mesh.addVertex(fanBase, fanAxis, 0.5, 0, webColor, wind, order, occlusion);
      mesh.addVertex(rib, fanAxis, 0, webFusion, webColor, wind, order, occlusion);
      mesh.addVertex(crease, fanAxis, 0.5, webFusion, color3::Scale(webColor, FAN_CREASE_SHADE), wind, order, occlusion);
      mesh.addVertex(nextRib, fanAxis, 1, webFusion, webColor, wind, order, occlusion);
      mesh.tri(baseVertex, baseVertex + 1, baseVertex + 2);
      mesh.tri(baseVertex, baseVertex + 2, baseVertex + 3);
    }
  }
  for (double k = 0; k < lobes; k++) {
    const double lobeOffset = lobes > 1 ? (k / (lobes - 1)) * 2 - 1 : 0;
    const Vec3 lobeDirection = vector3::Norm(vector3::RotAxis(outDirection, fanAxis, lobeOffset * DegreesToRadians(leafSettings.palmateSpreadDeg)));
    const Vec3 lobeSide = vector3::Norm(vector3::Cross(fanAxis, lobeDirection));
    const double lobeLength = size * (1 - leafSettings.petioleRatio) * (1 - 0.32 * js::Abs(lobeOffset));
    BladeMesh(leafContext, fanBase, lobeDirection, lobeSide, lobeLength, lobeLength * leafSettings.laminaAspect * 0.42, arch * 0.6, leafSettings.laminaCamber, leafSettings.marginRuffle, 0,
              wind, order, colorTint);
  }
}

// A capillary leaf (leaf.capillaryForks): its petiole, then a blade of thread-like segments
// forking capillaryForks times over, each into two capillaryForkAngleDeg apart, each fork's
// plane a quarter turn round from the one before; each segment a straight 3-sided tube.
// Coarser levels fork less (one fewer from level 2, two from 4), the threads as much
// wider as there are fewer. It takes no draws.
void CapillaryMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& startDirection, const Vec3& sideHint, double length, double petioleRatio, const Vec3& wind,
                   double order, double colorTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  MeshBuffer& leaves = *leafContext.leaves;
  const double occlusion = Clamp(leafContext.lightAt(basePoint), 0.22, 1.0);
  const int forks = static_cast<int>(js::Round(Clamp(leafSettings.capillaryForks, 0, 6)));
  const int dropped = static_cast<int>(js::Min(forks, (leafContext.bladeLod >= 2 ? 1 : 0) + (leafContext.bladeLod >= 4 ? 1 : 0))), drawn = forks - dropped;
  const double threadRadius = 0.5 * Clamp(leafSettings.laminaAspect, 0.001, 0.2) * length * (1 << dropped);
  const double halfAngle = DegreesToRadians(Clamp(leafSettings.capillaryForkAngleDeg, 5, 120)) * 0.5;
  const double petiole = length * Clamp(petioleRatio, 0, 0.9), bladeLength = length - petiole;
  double weightSum = 0;
  for (int level = 0; level <= drawn; level++) weightSum += js::Pow(CAPILLARY_GROWTH, level);
  // (where along the leaf, 0 .. 1, a level's segments start)
  auto levelU = [&](int level) {
    double before = 0;
    for (int i = 0; i < level; i++) before += js::Pow(CAPILLARY_GROWTH, i);
    return (petiole + bladeLength * before / weightSum) / length;
  };
  auto radiusAt = [&](int level) { return threadRadius * Mix(CAPILLARY_BASE_RADIUS, CAPILLARY_TIP_RADIUS, level / (drawn + 1.0)); };
  auto thread = [&](const Vec3& from, const Vec3& to, double fromRadius, double toRadius, double fromU, double toU, const Color& color) {
    const Vec3 tangent = vector3::Norm(vector3::Sub(to, from)), normal = InitialNormal(tangent), binormal = vector3::Cross(tangent, normal);
    const uint32_t baseVertex = leaves.count;
    const int stride = CAPILLARY_SIDES + 1;
    for (int end = 0; end < 2; end++)
      for (int j = 0; j <= CAPILLARY_SIDES; j++) {
        const double angle = (static_cast<double>(j) / CAPILLARY_SIDES) * js::PI * 2, u = end ? toU : fromU;
        const Vec3 radial = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
        leaves.addVertex(vector3::AddScaled(end ? to : from, radial, end ? toRadius : fromRadius), radial, static_cast<double>(j) / CAPILLARY_SIDES, u, color, WindU(wind, u), order, occlusion);
      }
    for (int j = 0; j < CAPILLARY_SIDES; j++) leaves.quad(baseVertex + j, baseVertex + j + 1, baseVertex + stride + j, baseVertex + stride + j + 1);
  };
  auto keepAbove = [&](const Vec3& point) { return leafContext.heightOf(point) < leafContext.leafFloor ? leafContext.liftTo(point, leafContext.leafFloor) : point; };
  const Vec3 direction = vector3::Norm(startDirection);
  Vec3 side = vector3::Norm(vector3::Perp(sideHint, direction));
  if (vector3::Len(side) < 1e-4) side = InitialNormal(direction);
  const Vec3 bladeBase = keepAbove(vector3::AddScaled(basePoint, direction, petiole));
  if (petiole > 1e-5)
    thread(basePoint, bladeBase, radiusAt(0) * 1.15, radiusAt(0), 0, petioleRatio, color3::Scale(PetioleColor(leafSettings, leafContext.baseLeafColor, 0.85), colorTint));
  const Color threadColor = color3::Scale(leafContext.baseLeafColor, colorTint);
  struct Segment {
    Vec3 base, direction, across;
    int level;
  };
  std::vector<Segment> segments{{bladeBase, direction, side, 0}};
  while (!segments.empty()) {
    const Segment segment = segments.back();
    segments.pop_back();
    const Vec3 tip = keepAbove(vector3::AddScaled(segment.base, segment.direction, bladeLength * js::Pow(CAPILLARY_GROWTH, segment.level) / weightSum));
    thread(segment.base, tip, radiusAt(segment.level), radiusAt(segment.level + 1), levelU(segment.level), levelU(segment.level + 1), threadColor);
    if (segment.level == drawn) continue;
    // the fork in the plane of its segment and `across`; the next fork's a quarter turn round
    for (const double sign : {-1.0, 1.0}) {
      const Vec3 arm = vector3::Norm(vector3::Add(vector3::Scale(segment.direction, js::Cos(halfAngle)), vector3::Scale(segment.across, sign * js::Sin(halfAngle))));
      segments.push_back({tip, arm, vector3::Norm(vector3::Cross(arm, segment.across)), segment.level + 1});
    }
  }
}

void BladeMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& startDirection, const Vec3& sideHint, double length, double maxHalfWidth,
               double archAmount, double camberAmount, double ruffleAmount, double petioleRatio, const Vec3& wind, double order,
               double colorTint) {
  if (leafContext.bladeLengthMax) *leafContext.bladeLengthMax = js::Max(*leafContext.bladeLengthMax, length);
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRandom = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const int bladeLod = leafContext.bladeLod;
  const double vernationCoil = leafContext.vernationCoil, peakPow = leafContext.peakPow, waterY = leafContext.waterY;
  if (leafSettings.petioleInsertion > 0.32 && leafSettings.leafComplexity == LeafComplexity::Simple) {
    // (a recorded organ: a pad has no rows or ruffle to keep, but it is one)
    if (leafContext.onBlade) leafContext.onBlade(0, 0, 0);
    PeltateMesh(leafContext, basePoint, startDirection, length, maxHalfWidth * 0.58, wind, order, colorTint);
    return;
  }
  if (leafSettings.capillaryForks >= 0.5 && leafSettings.leafComplexity == LeafComplexity::Simple && !leafContext.palmateLobe) {
    // (a recorded organ, as a pad)
    if (leafContext.onBlade) leafContext.onBlade(0, 0, 0);
    CapillaryMesh(leafContext, basePoint, startDirection, sideHint, length, petioleRatio, wind, order, colorTint);
    return;
  }
  // (its two coarsest levels: one blade, the leaf's width, its palmate or basal lobes left out:
  // a palmate lobe's size the lesser of its sinus's depth and the arc to the next lobe's tip, a
  // basal lobe's the lesser of its length and width)
  if (leafContext.featureDroppedMax && !leafContext.palmateLobe && bladeLod >= 4) {
    const double laminaLength = length * (petioleRatio > 0.01 ? 1 - petioleRatio : 1);
    const int perSide = PalmateLobeCount(leafSettings) / 2;
    double dropped = perSide > 0 ? js::Min(laminaLength * Clamp(leafSettings.marginLobeDepth, 0, 0.95), laminaLength * DegreesToRadians(Clamp(leafSettings.palmateSpreadDeg, 5, 170)) / perSide) : 0;
    const double basalRatio = leafSettings.leafComplexity == LeafComplexity::Simple && BladeIsOpen(leafSettings) ? Clamp(leafSettings.basalLobeLengthRatio, 0, 1.2) : 0;
    if (basalRatio > 0.005) dropped = js::Max(dropped, js::Min(basalRatio * laminaLength, 2 * maxHalfWidth * Clamp(leafSettings.basalLobeWidthRatio, 0.1, 2) * basalRatio));
    *leafContext.featureDroppedMax = js::Max(*leafContext.featureDroppedMax, dropped);
  }
  // (the lobes it stands for take their draws all the same, a ruffle phase each past its own, so
  // an organ recorded at these levels evaluates at any)
  if (!leafContext.palmateLobe && bladeLod >= 4) {
    const bool basalLobes = leafSettings.leafComplexity == LeafComplexity::Simple && BladeIsOpen(leafSettings) && Clamp(leafSettings.basalLobeLengthRatio, 0, 1.2) > 0.005;
    const int standsFor = PalmateLobeCount(leafSettings) > 0 ? PalmateLobeCount(leafSettings) : basalLobes ? 3
                                                                                                           : 1;
    for (int draw = 1; draw < standsFor; draw++) leafRandom.range(0, js::PI * 2);
  }
  const int palmateLobes = leafContext.palmateLobe || leafContext.bladeLod >= 4 ? 0 : PalmateLobeCount(leafSettings);
  if (palmateLobes > 0) {
    PalmateLobedMesh(leafContext, palmateLobes, basePoint, startDirection, sideHint, length, archAmount, camberAmount, ruffleAmount, petioleRatio, wind, order,
                     colorTint);
    return;
  }
  const double basalLobes = leafContext.palmateLobe || bladeLod >= 4 || leafSettings.leafComplexity != LeafComplexity::Simple || !BladeIsOpen(leafSettings)
                                ? 0
                                : Clamp(leafSettings.basalLobeLengthRatio, 0, 1.2);
  if (basalLobes > 0.005) {
    BasalLobedMesh(leafContext, basalLobes, basePoint, startDirection, sideHint, length, maxHalfWidth, archAmount, camberAmount, ruffleAmount, petioleRatio, wind, order, colorTint);
    return;
  }
  // furl: a leaf still rolled up, a tight tube tapering to a point; wilt: a dead leaf
  // collapsing, folded shut along its midrib and shrunk across
  const double furl = Clamp(js::OrElse(leafContext.furl, 0), 0, 1), wilt = Clamp(js::OrElse(leafContext.wilt, 0), 0, 1);
  if (wilt > 0) maxHalfWidth *= 1 - 0.55 * wilt;
  const double vFoldUse = wilt > 0 ? Mix(leafContext.vFoldAngle, 1.35, wilt) : leafContext.vFoldAngle;
  const double closure = furl > 0 ? js::Max(Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1), 0.97) : Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1);
  const double thick = js::Max(0, js::OrElse(leafSettings.laminaThickness, 0));
  const bool isTubular = closure > 0.12;
  const bool isVolumetric = thick > 0.002 && !isTubular;
  // Rows along the blade: enough for its bending, and from the margin's own frequencies
  const double ruffleCycles = !IsNull(leafSettings.marginRuffleCycles) ? js::Max(0, leafSettings.marginRuffleCycles) : DEFAULT_RUFFLE_RAD / (js::PI * 2);
  const double ruffleRad = RuffleRad(leafSettings);
  const double teeth = !IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10;
  // (tears and holes stay at the first coarse level, which then keeps the full blade's rows)
  const int tearCount = isTubular || isVolumetric || bladeLod > 1 ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.laminaTears, 0))));
  // A parametric organ takes the rows of its curliest age (coilRows), the same at every age.
  double neededSegments = (ruffleAmount > 0.08 || js::Abs(archAmount) > 0.7 || js::Max(vernationCoil, js::OrElse(leafContext.coilRows, 0)) > 0.2 ||
                           leafSettings.marginSerration > 0.05 || isTubular)
                              ? 10
                              : 6;
  if (ruffleAmount > 0.05) neededSegments = js::Max(neededSegments, js::Ceil(ruffleCycles * 8));
  // a row a tooth's tip and one its notch, when nothing else asks for more rows
  const double serrationRows = js::Ceil(teeth * 2 / js::Max(0.05, 1 - petioleRatio));
  if (leafSettings.marginSerration > 0.01) neededSegments = js::Max(neededSegments, serrationRows);
  if (leafSettings.laminaApexShape > 0.05 || leafSettings.laminaBaseShape > 0.05) neededSegments = js::Max(neededSegments, 12);
  // laminaApexNotch01: an emarginate or obcordate tip, its notch six rows deep at least;
  // laminaBaseOblique01: one half of the blade (x > 0) set off this share of the blade further up
  const bool outlineExtras = leafSettings.leafComplexity != LeafComplexity::Pinnate && !isTubular;
  const double apexNotch = outlineExtras ? Clamp(leafSettings.laminaApexNotch01, 0, 0.4) : 0;
  const double baseOblique = outlineExtras ? Clamp(leafSettings.laminaBaseOblique01, 0, 0.6) : 0;
  if (apexNotch > 0) neededSegments = js::Max(neededSegments, js::Ceil(3 / apexNotch / js::Max(0.05, 1 - petioleRatio)));
  if (baseOblique > 0) neededSegments = js::Max(neededSegments, 12);
  const int lobes = isTubular || leafSettings.lobing == Lobing::Palmate ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0))));
  // marginLobeSweepDeg: a swept lobe's steep edge takes twice the rows
  const double lobeSweep = lobes > 0 && leafSettings.leafComplexity == LeafComplexity::Simple ? DegreesToRadians(Clamp(leafSettings.marginLobeSweepDeg, -60, 60)) : 0;
  const double lobeRowsNeeded = lobes > 0 ? js::Ceil(lobes * (lobeSweep != 0 ? SWEPT_LOBE_ROWS : LOBE_ROWS) / js::Max(0.05, 1 - petioleRatio)) : 0;
  if (lobes > 0) neededSegments = js::Max(neededSegments, lobeRowsNeeded);
  if (tearCount > 0) neededSegments = js::Max(neededSegments, js::Ceil((tearCount + 1) * 3 / js::Max(0.05, 1 - petioleRatio)));
  // a blistered blade: four rows a blister, four columns a blister a side
  const double bullate = isTubular ? 0 : Clamp(leafSettings.bladeBullate, 0, 1), bullaeAlong = Clamp(leafSettings.bullaeAlong, 2, 30), bullaeAcross = Clamp(leafSettings.bullaeAcross, 1, 5);
  const bool blistered = bullate > 0.005;
  if (blistered) neededSegments = js::Max(neededSegments, js::Ceil(bullaeAlong * 4 / js::Max(0.05, 1 - petioleRatio)));
  // Fenestration (laminaHoles a side): holes are grid cells left out
  const int holeCount = isTubular || isVolumetric || bladeLod > 1 ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.laminaHoles, 0))));
  if (holeCount > 0) neededSegments = js::Max(neededSegments, js::Ceil(holeCount * 9 / js::Max(0.05, 1 - petioleRatio)));
  const bool isCoarse = bladeLod > 0 && tearCount == 0 && holeCount == 0;
  neededSegments = js::Min({192, isCoarse ? js::Max(2, BLADE_LOD_ROWS[bladeLod]) : 192, neededSegments});
  // HostOptions.outlineToleranceM: the full level's rows placed where its outline and arch
  // curve (each margin then its own smooth line, teeth too)
  const bool fitOutline = bladeLod == 0 && leafContext.outlineTolerance > 0 && !isTubular && tearCount == 0 && holeCount == 0 && !leafContext.onBlade;
  // the first coarse levels, where their even rows can't hold the lobes: a row at each sinus
  // and crest, each its own width (no teeth), widened to the blade's area (innerWidthScale)
  const bool lobeRows = isCoarse && bladeLod <= LOBED_LOD_LEVELS && lobeRowsNeeded > BLADE_LOD_ROWS[bladeLod];
  const bool placedRows = fitOutline || lobeRows;
  // (the first coarse level keeps a toothed margin: fewer, wider teeth, a row each way)
  const bool zigzagTeeth = !placedRows && leafSettings.marginSerration > 0.01 && (neededSegments == serrationRows || (isCoarse && bladeLod == 1));
  // the half-width at u along the leaf (petiole or blade), and its blade u; sinusHalfWidth
  // the lobed margin's sinus line there; smoothTeeth: the teeth drawn in the outline (not as
  // a zigzag of rows, nor left out)
  double sinusHalfWidth = 0;
  const bool rowsSmoothTeeth = !zigzagTeeth && !lobeRows;
  bool smoothTeeth = rowsSmoothTeeth;
  auto widthAt = [&](double u, double& bladeU) {
    bladeU = 0;
    if (u < petioleRatio && petioleRatio > 0.01) return js::Max(0.0015, maxHalfWidth * 0.045); // the petiole: ~1.5 cm across on a 45 cm leaf
    bladeU = Clamp((u - petioleRatio) / js::Max(0.05, 1 - petioleRatio), 0, 1);
    // (a notched tip: the outline cut short, its two lobes left broad)
    const double outlineU = apexNotch > 0 ? bladeU * (1 - 0.5 * apexNotch) : bladeU;
    double envelope = isTubular && closure > 0.72 && !(furl != 0) ? Mix(0.24, 1.0, js::Sin(js::Pow(outlineU, peakPow) * js::PI * 0.78)) : js::Sin(js::Pow(outlineU, peakPow) * js::PI);
    // Outline: laminaApexShape / laminaBaseShape 0 taper to a point, 1 round off bluntly
    if (!isTubular) {
      const double warpedU = js::Pow(outlineU, peakPow), endShape = warpedU > 0.5 ? leafSettings.laminaApexShape : leafSettings.laminaBaseShape;
      if (endShape > 0.001) envelope = envelope > 1e-9 ? js::Pow(envelope, 1 - 0.85 * Clamp(endShape, 0, 1)) : 0;
    }
    double halfWidth = maxHalfWidth * envelope;
    // Lobed margin: marginLobes rounded lobes a side
    if (lobes > 0) {
      double lobeWave = js::Abs(js::Sin(js::PI * lobes * bladeU));
      if (lobeSweep != 0) {
        // the crest moved toward the end the lobe sweeps to, a sine rising to it and falling from it
        const double phase = lobes * bladeU - floor(lobes * bladeU), crest = 0.5 + 0.4 * js::Sin(lobeSweep);
        lobeWave = js::Sin(js::PI * (phase < crest ? 0.5 * phase / crest : 0.5 + 0.5 * (phase - crest) / (1 - crest)));
        sinusHalfWidth = halfWidth * (1 - Clamp(leafSettings.marginLobeDepth, 0, 0.95));
      }
      halfWidth *= 1 - Clamp(leafSettings.marginLobeDepth, 0, 0.95) * js::Pow(1 - lobeWave, 2.2);
    }
    if (smoothTeeth && leafSettings.marginSerration > 0.01) halfWidth *= 1 + leafSettings.marginSerration * js::Pow(js::Abs(js::Sin(bladeU * js::PI * teeth)), 2.6) * js::Sin(bladeU * js::PI);
    return halfWidth;
  };
  const double falcate = isTubular ? 0 : leafSettings.laminaFalcate * length;
  // (each margin, and the oblique base's short one, across the blade at u, as far out as the
  // fold and camber set it: halfWidth × (cos fold, sin fold + 0.55 camber); the arch's turn per length)
  const double marginReach = js::Hypot(js::Cos(vFoldUse), js::Sin(vFoldUse) + camberAmount * 0.55);
  auto marginsAt = [&](double u, OutlinePoints& margins) {
    double bladeU = 0, ignored = 0;
    const double halfWidth = widthAt(u, bladeU) * marginReach, shift = falcate * bladeU * bladeU, along = u * length;
    const double shortHalfWidth =
        baseOblique > 0 && bladeU > 0 ? widthAt(petioleRatio + Clamp((bladeU - baseOblique) / (1 - baseOblique), 0, 1) * js::Max(0.05, 1 - petioleRatio), ignored) * marginReach
                                      : halfWidth;
    margins = {{{along, shift + halfWidth}, {along, shift - halfWidth}, {along, shift + shortHalfWidth}, {along, shift - shortHalfWidth}}};
  };
  auto archAt = [&](double u) { return js::Abs(archAmount + vernationCoil * js::Pow(u, 1.5)) / length; };
  const std::vector<double> fittedRows = fitOutline ? OutlineRows(static_cast<int>(neededSegments), leafContext.outlineTolerance, length, marginsAt, archAt)
                                         : lobeRows ? LobedRows(lobes, lobeSweep != 0 ? 0.5 + 0.4 * js::Sin(lobeSweep) : 0.5, petioleRatio, BLADE_LOD_ROWS[bladeLod])
                                                    : std::vector<double>{};
  const int segmentCount = placedRows ? static_cast<int>(fittedRows.size()) - 1 : static_cast<int>(neededSegments);
  // a placed row's u
  auto rowU = [&](int row) { return fittedRows[static_cast<size_t>(row)]; };
  // (HostOptions.outlineToleranceM: the full level's distance from its outline, teeth and all)
  if (leafContext.outlineDeviation && bladeLod == 0) {
    smoothTeeth = true;
    *leafContext.outlineDeviation = js::Max(*leafContext.outlineDeviation, OutlineDeviation(placedRows ? fittedRows : EvenRows(segmentCount), length, marginsAt, archAt));
    smoothTeeth = rowsSmoothTeeth;
  }
  // PlantOutput.bladeFeatureDroppedM: the largest feature of the outline this level leaves out,
  // a lobe's or tooth's size the lesser of its spacing along the lamina and its depth
  if (leafContext.featureDroppedMax && bladeLod > 0) {
    const double laminaLength = length * js::Max(0.05, 1 - petioleRatio);
    double dropped = 0;
    if (lobes > 0 && isCoarse && !lobeRows && lobeRowsNeeded > segmentCount) dropped = js::Min(laminaLength / lobes, maxHalfWidth * Clamp(leafSettings.marginLobeDepth, 0, 0.95));
    if (leafSettings.marginSerration > 0.01 && isCoarse && (lobeRows || segmentCount < serrationRows)) dropped = js::Max(dropped, js::Min(laminaLength / teeth, maxHalfWidth * leafSettings.marginSerration));
    if (apexNotch > 0 && isCoarse) dropped = js::Max(dropped, js::Min(apexNotch * laminaLength, maxHalfWidth));
    // (tears and holes, past the first coarse level)
    const double tears = isTubular || isVolumetric ? 0 : js::Max(0, js::Round(js::OrElse(leafSettings.laminaTears, 0)));
    if (tears > 0 && tearCount == 0) dropped = js::Max(dropped, js::Min(laminaLength / (tears + 1), maxHalfWidth * Clamp(leafSettings.laminaTearDepth, 0.05, 1)));
    const double holes = isTubular || isVolumetric ? 0 : js::Max(0, js::Round(js::OrElse(leafSettings.laminaHoles, 0)));
    const double holeSize = Clamp(leafSettings.laminaHoleSize, 0.05, 0.95);
    if (holes > 0 && holeCount == 0) dropped = js::Max(dropped, js::Min(holeSize * 0.78 / holes * laminaLength, 0.44 * holeSize * maxHalfWidth));
    *leafContext.featureDroppedMax = js::Max(*leafContext.featureDroppedMax, dropped);
  }
  int bladeRow = 0;
  // (the coarsest level a kite: two rows, the margins only, no midrib: two triangles; a lobed
  // blade's second coarse level its lobes' rows, the margins only)
  const int columnCount = isTubular ? 9 : holeCount > 0                              ? 25
                                      : tearCount > 0                                ? 9
                                      : bladeLod >= 5 || (lobeRows && bladeLod >= 2) ? 2
                                      : bladeLod >= 3                                ? 3
                                      : blistered                                    ? static_cast<int>(js::Round(bullaeAcross)) * 8 + 1
                                      : apexNotch > 0                                ? 9
                                                                                     : ((camberAmount != 0 || ruffleAmount > 0.05 || isVolumetric) ? 5 : 3);
  const double centreColumn = (columnCount - 1) / 2.0;
  const double segmentFraction = 1.0 / segmentCount, segmentLength = length * segmentFraction;
  Vec3 position = basePoint, direction = vector3::Norm(startDirection);
  // up is the blade's upper (adaxial) face; a positive arch bends the tip away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitialNormal(direction);
  Vec3 upward = vector3::Norm(vector3::Cross(side, direction));

  const uint32_t baseVertex = leaves.count;
  const double laminaRoll = leafSettings.leafComplexity == LeafComplexity::Simple ? DegreesToRadians(Clamp(leafSettings.laminaRollDeg, 0, 90)) : 0;
  const double occlusion = Clamp(leafContext.lightAt(basePoint), 0.22, 1.0);
  const Color baseColor = color3::Scale(leafContext.baseLeafColor, colorTint * 0.88);
  const Color tipColor = color3::Scale(leafContext.baseLeafColor, colorTint * 1.12);
  const double rufflePhase = leafRandom.range(0, js::PI * 2);
  if (leafContext.onBlade) leafContext.onBlade(rufflePhase, segmentCount, columnCount);
  const double phiMax = Mix(0.01, js::PI, closure);
  std::vector<std::vector<RowPoint>> rows;
  std::vector<TearRow> tearRows;
  std::vector<TubeRow> tubeRows;
  // petioleThickness (x leaf length): the petiole drawn as a round stalk this thick
  const bool hasPetioleTube = !isTubular && !isVolumetric && petioleRatio > 0.01 && leafSettings.petioleThickness > 0;
  std::vector<PetioleCentre> petioleCentres;
  auto inPetiole = [&](int row) { return hasPetioleTube && (placedRows ? rowU(row + 1) : (row + 1) * segmentFraction) <= petioleRatio + 1e-9; };
  std::vector<Vec3> midlinePoints; // the midline, row by row (the midrib runs along it)
  const double ridgeRadius = !isTubular && leafSettings.midribRadius > 0 ? leafSettings.midribRadius * length : 0;

  auto rowAt = [&](int row) { return placedRows ? rowU(row) : row * segmentFraction; };
  // a row's half-width and its blade u; laminaRows counts the lamina's rows before it (a
  // zigzag margin's teeth on every other)
  constexpr int SPAN_SAMPLES = 24;
  auto rowHalfWidth = [&](int row, double& bladeU, int& laminaRows) {
    const double u = rowAt(row);
    double halfWidth = widthAt(u, bladeU);
    // (a coarse level's inner rows: the mean width over the row's span, so a few rows keep
    // the blade's area rather than landing on its petiole or a lobe's sinus)
    if (isCoarse && !lobeRows && row > 0 && row < segmentCount) {
      double sum = 0, ignored = 0;
      for (int k = 0; k < SPAN_SAMPLES; k++) sum += widthAt(u + ((k + 0.5) / SPAN_SAMPLES - 0.5) * segmentFraction, ignored);
      halfWidth = sum / SPAN_SAMPLES;
    }
    if (bladeU > 0 || !(u < petioleRatio && petioleRatio > 0.01)) {
      if (zigzagTeeth && laminaRows % 2 == 1) halfWidth *= 1 + leafSettings.marginSerration * js::Sin(bladeU * js::PI);
      laminaRows++;
    }
    return halfWidth;
  };
  // a coarse level's lamina (lobe rows, or level 2 on) between straight margins holds less
  // than its outline: its inner rows past the petiole widened so it holds the outline's area,
  // teeth and all; its end rows as they are
  auto widenedRow = [&](int row) { return row > 0 && row < segmentCount && !(rowAt(row) < petioleRatio && petioleRatio > 0.01); };
  double innerWidthScale = 1;
  if (isCoarse && !isTubular && (lobeRows || bladeLod >= 2)) {
    std::vector<double> rowWidths;
    int laminaRows = 0;
    double ignored = 0, outlineArea = 0, endArea = 0, innerArea = 0;
    for (int row = 0; row <= segmentCount; row++) rowWidths.push_back(rowHalfWidth(row, ignored, laminaRows));
    smoothTeeth = true;
    for (int row = 0; row < segmentCount; row++) {
      const double from = rowAt(row), to = rowAt(row + 1);
      for (int k = 0; k < SPAN_SAMPLES; k++) outlineArea += widthAt(from + (to - from) * (k + 0.5) / SPAN_SAMPLES, ignored) * (to - from) / SPAN_SAMPLES;
      for (const int end : {row, row + 1}) (widenedRow(end) ? innerArea : endArea) += rowWidths[static_cast<size_t>(end)] / 2 * (to - from);
    }
    smoothTeeth = rowsSmoothTeeth;
    innerWidthScale = innerArea > 0 ? Clamp((outlineArea - endArea) / innerArea, 1, 2) : 1;
  }

  for (int row = 0; row <= segmentCount; row++) {
    const double u = rowAt(row);
    // (a placed row's span to the next: its share of the bending)
    const double rowSpan = placedRows && row < segmentCount ? rowU(row + 1) - u : segmentFraction;
    double bladeU = 0, halfWidth = rowHalfWidth(row, bladeU, bladeRow);
    if (widenedRow(row)) halfWidth *= innerWidthScale;
    // the oblique base's short half: the outline set off baseOblique further up
    // (taken after the row's tooth, so it is the row's own width when there is none)
    double shortHalfWidth = halfWidth;
    if (baseOblique > 0 && !isCoarse && bladeU > 0) {
      const double keptSinus = sinusHalfWidth;
      double ignored = 0;
      shortHalfWidth = widthAt(petioleRatio + Clamp((bladeU - baseOblique) / (1 - baseOblique), 0, 1) * js::Max(0.05, 1 - petioleRatio), ignored);
      sinusHalfWidth = keptSinus;
    }

    // (leaf.petioleAlbedo: the petiole's rows its own colour)
    // laminaRollDeg: the blade's faces turned about its midrib, its bending frame kept
    const Vec3 faceSide = laminaRoll != 0 ? vector3::Add(vector3::Scale(side, js::Cos(laminaRoll)), vector3::Scale(upward, js::Sin(laminaRoll))) : side;
    const Vec3 faceUp = laminaRoll != 0 ? vector3::Sub(vector3::Scale(upward, js::Cos(laminaRoll)), vector3::Scale(side, js::Sin(laminaRoll))) : upward;
    const bool petioleRow = u < petioleRatio && petioleRatio > 0.01 && HasStr(leafSettings.petioleColor);
    const Color rowColor = petioleRow ? color3::Scale(PetioleColor(leafSettings, baseColor, 1), colorTint) : color3::Lerp(baseColor, tipColor, u);
    if (hasPetioleTube && (placedRows ? row == 0 || rowU(row - 1) <= petioleRatio : u <= petioleRatio + segmentFraction)) petioleCentres.push_back({position, faceSide, faceUp, u});
    std::vector<RowPoint> rowPoints;
    // a falcate blade's midrib swept to one side, the more toward its tip
    const double falcateShift = isTubular ? 0 : leafSettings.laminaFalcate * length * bladeU * bladeU;
    if (ridgeRadius > 0) midlinePoints.push_back(vector3::AddScaled(vector3::AddScaled(position, faceSide, falcateShift), faceUp, -0.35 * ridgeRadius));
    // (a furled leaf is rolled several turns: its tube is narrower than one turn's)
    const double furlScale = 1 / (1 + 2.2 * furl);
    if (isTubular) tubeRows.push_back({position, direction, faceSide, faceUp, js::Max(0.003, halfWidth / phiMax * furlScale), u});
    for (int column = 0; column < columnCount; column++) {
      const double x = (column - centreColumn) / centreColumn;
      const double absoluteX = js::Abs(x);
      Vec3 point, rawNormal;
      if (isTubular) {
        const double arcRadius = js::Max(0.003, halfWidth / phiMax * furlScale);
        const double phi = x * phiMax;
        const double lipFlare = (closure > 0.7 && row == segmentCount && !(furl != 0)) ? 1.14 : 1.0;
        const double sideOffset = js::Sin(phi) * arcRadius * lipFlare;
        const double upOffset = (1 - js::Cos(phi)) * arcRadius * lipFlare;
        point = vector3::Add(vector3::AddScaled(position, faceSide, sideOffset), vector3::Scale(faceUp, upOffset));
        rawNormal = vector3::Norm(vector3::Add(vector3::Scale(faceSide, js::Sin(phi)), vector3::Scale(faceUp, -js::Cos(phi))));
      } else {
        const double sideWidth = x > 0 ? shortHalfWidth : halfWidth;
        const double foldLift = js::Sin(vFoldUse) * sideWidth * absoluteX;
        const double cupLift = camberAmount * sideWidth * 0.55 * (x * x);
        const double ruffleLift = ruffleAmount * sideWidth * 0.34 * (x * x) * js::Pow(u, 0.7) * js::Sin(u * ruffleRad + rufflePhase + x * 1.6);
        // blisters: the lift, and its slope across (per metre of width) and along (per metre)
        double bullaLift = 0, slopeAcross = 0, slopeAlong = 0;
        if (blistered && bladeU > 0) {
          const double along = js::Sin(js::PI * bullaeAlong * bladeU), across = js::Sin(js::PI * bullaeAcross * absoluteX);
          bullaLift = bullate * BULLA_HEIGHT * sideWidth * along * along * across * across;
          slopeAcross = bullate * BULLA_HEIGHT * along * along * js::PI * bullaeAcross * js::Sin(2 * js::PI * bullaeAcross * absoluteX) * (x < 0 ? -1 : 1) / js::Cos(vFoldUse);
          slopeAlong = bullate * BULLA_HEIGHT * sideWidth * across * across * js::PI * bullaeAlong * js::Sin(2 * js::PI * bullaeAlong * bladeU) / (length * js::Max(0.05, 1 - petioleRatio));
        }
        // (a lobed blade's margins alone, as at its second coarse level: flat across, as the
        // lamina between them, its margins' lift left out: raised by each row's width they would
        // zigzag along it, a sinus's row lifted less than a crest's)
        const double lift = lobeRows && columnCount == 2 ? 0 : foldLift + cupLift + ruffleLift + bullaLift;
        point = vector3::Add(vector3::AddScaled(position, faceSide, x * sideWidth * js::Cos(vFoldUse) + falcateShift), vector3::Scale(faceUp, lift));
        // a swept lobe's part outside the sinus line leans along the midrib
        if (lobeSweep != 0 && !isCoarse) point = vector3::AddScaled(point, direction, js::Tan(lobeSweep) * js::Max(0, absoluteX * sideWidth - sinusHalfWidth));
        // a notched tip: the middle pulled back from the lobes either side, a narrow sinus
        if (apexNotch > 0 && !isCoarse) {
          const double notchRamp = Clamp((bladeU - (1 - 2 * apexNotch)) / (2 * apexNotch), 0, 1);
          point = vector3::AddScaled(point, direction, -apexNotch * length * js::Max(0.05, 1 - petioleRatio) * js::Pow(1 - absoluteX, 3) * notchRamp * notchRamp);
        }
        rawNormal = vector3::Norm(vector3::Sub(vector3::Add(faceUp, vector3::Scale(faceSide, -x * (js::Sin(vFoldUse) + camberAmount * 0.5) - slopeAcross)), vector3::Scale(direction, slopeAlong)));
      }
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const Vec3 normal = vector3::Norm(vector3::Lerp(rawNormal, {0, 1, 0}, leafSettings.trueNormals ? 0 : isTubular ? leafSettings.normalBias * 0.25
                                                                                                                     : leafSettings.normalBias));
      Color vertexColor = rowColor;
      if (leafSettings.variegation > 0.01) {
        const double variegationMask = isTubular ? Clamp((u - 0.65) * 3.0, 0, 1) : Clamp((absoluteX - 0.52) * 2.2, 0, 1);
        vertexColor = color3::Lerp(vertexColor, isTubular ? leafContext.abaxialColor : leafContext.variegationColor, leafSettings.variegation * variegationMask);
      }
      if (tearCount > 0 || holeCount > 0)
        tearRows.push_back({point, normal, x, u, bladeU, x > 0 ? shortHalfWidth : halfWidth, faceUp, vertexColor});
      else
        leaves.addVertex(point, normal, column / static_cast<double>(columnCount - 1), bladeU, vertexColor, WindU(wind, u), order, occlusion);
      if (isVolumetric) rowPoints.push_back({point, x, u, bladeU, faceUp, faceSide});
    }
    if (isVolumetric) rows.push_back(std::move(rowPoints));

    if (row == segmentCount) break;
    // laminaBendDeg: the blade sets off from the petiole's top bent down by this angle
    if (Truthy(leafSettings.laminaBendDeg) && petioleRatio > 0.01 && u < petioleRatio && (placedRows ? rowU(row + 1) : (row + 1) * segmentFraction) >= petioleRatio) {
      const double bendAngle = DegreesToRadians(leafSettings.laminaBendDeg);
      direction = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(upward, -js::Sin(bendAngle))));
      side = vector3::Norm(vector3::Perp(side, direction));
      upward = vector3::Norm(vector3::Cross(side, direction));
    }
    const double rowLength = placedRows ? length * rowSpan : segmentLength;
    const double intrinsicBend = (archAmount + vernationCoil * js::Pow(u, 1.5)) * rowSpan;
    const double gravityBend = leafContext.gravityScale * LaminaSag(leafSettings) * 0.42 * rowLength;
    Vec3 bendVector = vector3::Add(vector3::Scale(upward, -intrinsicBend), vector3::Scale(vector3::Perp(leafContext.gravityDirection, direction), gravityBend));
    if (waterY > 0.02 && position[1] < waterY) {
      bendVector = vector3::Add(bendVector, vector3::Scale(vector3::Perp({0, 1, 0}, direction), leafContext.gravityScale * leafSettings.buoyancy * 1.2 * rowLength));
    }
    const double bendMagnitude = vector3::Len(bendVector);
    const Vec3 rowDirection = direction;
    if (bendMagnitude > 1e-5) {
      const double turnAngle = js::Min(0.62, bendMagnitude);
      const Vec3 nextDirection = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(turnAngle)), vector3::Scale(vector3::Scale(bendVector, 1 / bendMagnitude), js::Sin(turnAngle))));
      side = vector3::Norm(vector3::Perp(side, nextDirection));
      upward = vector3::Norm(vector3::Cross(side, nextDirection));
      direction = nextDirection;
    }
    // (a fitted blade steps along its turn's middle, so its rows lie on the curve it bends to
    // however far apart they are)
    position = vector3::AddScaled(position, fitOutline ? vector3::Norm(vector3::Add(rowDirection, direction)) : direction, rowLength);
    // A blade that reaches the ground lies along it instead of passing through
    if (leafContext.heightOf(position) < leafContext.leafFloor) {
      position = leafContext.liftTo(position, leafContext.leafFloor);
      if (vector3::Dot(direction, leafContext.upAxis) < 0) {
        direction = leafContext.alongSubstrate(direction, 0);
        side = vector3::Norm(vector3::Perp(side, direction));
        upward = vector3::Norm(vector3::Cross(side, direction));
      }
    }
    // A buoyant blade that reaches the surface floats along it instead of standing in the air
    if (waterY > 0.02 && leafSettings.buoyancy > 0.2 && position[1] > waterY) {
      position[1] = waterY;
      const Vec3 flat = {direction[0], 0, direction[2]};
      if (vector3::Len(flat) > 1e-3) {
        direction = vector3::Norm(flat);
        side = vector3::Norm(vector3::Perp(side, direction));
        upward = vector3::Norm(vector3::Cross(side, direction));
      }
    }
  }

  // pitcherMouthSlope (x mouth diameter): the mouth cut obliquely
  const double slopeCut = isTubular && closure > 0.7 && leafSettings.pitcherMouthSlope > 0 && tubeRows.size() > 1
                              ? 2 * tubeRows.back().radius * 1.14 * Clamp(leafSettings.pitcherMouthSlope, 0, 1.5)
                              : 0;
  const double slopeFade = js::Min(2 * slopeCut, 0.8 * segmentCount * segmentLength);
  auto mouthBack = [&](int row, double weight) { return slopeCut > 0 ? weight * slopeCut * js::Max(0, 1 - (segmentCount - row) * segmentLength / slopeFade) : 0; };
  if (slopeCut > 0 && tearCount == 0 && holeCount == 0) {
    for (int row = 0; row <= segmentCount; row++)
      for (int column = 0; column < columnCount; column++) {
        const double phi = ((column - centreColumn) / centreColumn) * phiMax, back = mouthBack(row, (1 - js::Cos(phi)) / 2);
        if (back <= 0) continue;
        const size_t k = (static_cast<size_t>(baseVertex) + row * columnCount + column) * 3;
        const Vec3& rowDirection = tubeRows[row].direction;
        leaves.positions[k] = static_cast<float>(leaves.positions[k] - rowDirection[0] * back);
        leaves.positions[k + 1] = static_cast<float>(leaves.positions[k + 1] - rowDirection[1] * back);
        leaves.positions[k + 2] = static_cast<float>(leaves.positions[k + 2] - rowDirection[2] * back);
      }
  }

  // Fenestration: grid cells left out, holes centred laminaHolePosition of the way from
  // midrib to margin, spaced evenly along the blade's middle 12-90%
  const double holeSize = Clamp(leafSettings.laminaHoleSize, 0.05, 0.95);
  auto inHole = [&](int row, int column) {
    if (holeCount == 0) return false;
    const double bladeU = ((row + 0.5) * segmentFraction - petioleRatio) / js::Max(0.05, 1 - petioleRatio);
    if (bladeU < 0.12 || bladeU > 0.9) return false;
    const double x = js::Abs((column + 0.5 - centreColumn) / centreColumn);
    const double holeCoordinate = (bladeU - 0.12) / 0.78 * holeCount, k = js::Min(holeCount - 1, js::Floor(holeCoordinate));
    const double alongOffset = (holeCoordinate - (k + 0.5)) / (0.5 * holeSize), acrossOffset = (x - Clamp(leafSettings.laminaHolePosition, 0.1, 0.9)) / (0.22 * holeSize);
    return alongOffset * alongOffset + acrossOffset * acrossOffset < 1;
  };
  if (holeCount > 0) {
    // Round the holes: a vertex of the kept blade lying inside a hole's ellipse moves out
    // onto its edge (its position read bilinearly off the unmoved grid)
    const double holePosition = Clamp(leafSettings.laminaHolePosition, 0.1, 0.9), alongRadius = 0.5 * holeSize * 0.78 / holeCount, acrossRadius = 0.22 * holeSize;
    std::vector<Vec3> unmovedPoints;
    unmovedPoints.reserve(tearRows.size());
    for (const auto& tearRow : tearRows) unmovedPoints.push_back(tearRow.point);
    auto sampleGrid = [&](double rowPosition, double columnPosition) {
      const int baseRow = static_cast<int>(Clamp(js::Floor(rowPosition), 0, segmentCount - 1)), baseColumn = static_cast<int>(Clamp(js::Floor(columnPosition), 0, columnCount - 2));
      const double rowBlend = Clamp(rowPosition - baseRow, 0, 1), columnBlend = Clamp(columnPosition - baseColumn, 0, 1);
      auto gridPoint = [&](int rowOffset, int columnOffset) -> const Vec3& { return unmovedPoints[(baseRow + rowOffset) * columnCount + baseColumn + columnOffset]; };
      return vector3::Lerp(vector3::Lerp(gridPoint(0, 0), gridPoint(0, 1), columnBlend), vector3::Lerp(gridPoint(1, 0), gridPoint(1, 1), columnBlend), rowBlend);
    };
    static constexpr int ADJACENT_CELLS[4][2] = {{-1, -1}, {-1, 0}, {0, -1}, {0, 0}};
    for (int row = 0; row <= segmentCount; row++)
      for (int column = 0; column < columnCount; column++) {
        bool used = false;
        for (const auto& offset : ADJACENT_CELLS) {
          const int rowOffset = offset[0], columnOffset = offset[1];
          if (row + rowOffset >= 0 && row + rowOffset < segmentCount && column + columnOffset >= 0 && column + columnOffset < columnCount - 1 && !inHole(row + rowOffset, column + columnOffset)) {
            used = true;
            break;
          }
        }
        if (!used) continue;
        const double bladeU = (row * segmentFraction - petioleRatio) / js::Max(0.05, 1 - petioleRatio), x = (column - centreColumn) / centreColumn;
        const double holeCoordinate = (bladeU - 0.12) / 0.78 * holeCount, k = Clamp(js::Floor(holeCoordinate), 0, holeCount - 1);
        const double holeCentreU = 0.12 + (k + 0.5) * 0.78 / holeCount, sideSign = x < 0 ? -1 : 1;
        const double alongOffset = (bladeU - holeCentreU) / alongRadius, acrossOffset = (js::Abs(x) - holePosition) / acrossRadius, ellipseDistance = js::Hypot(alongOffset, acrossOffset);
        if (ellipseDistance >= 1 || ellipseDistance < 1e-3) continue;
        const double movedU = holeCentreU + (bladeU - holeCentreU) / ellipseDistance, movedX = sideSign * (holePosition + (js::Abs(x) - holePosition) / ellipseDistance);
        tearRows[row * columnCount + column].point = sampleGrid((movedU * js::Max(0.05, 1 - petioleRatio) + petioleRatio) / segmentFraction, movedX * centreColumn + centreColumn);
      }
  }
  if (tearCount > 0) {
    // Tears along the veins: the lamina between two tears is its own strip, each strip's
    // margin drooping by its own amount (laminaTearDroop), so the tears open. A vertex is
    // emitted once per strip that uses it.
    const int firstTearRow = static_cast<int>(js::Min(segmentCount - 1, js::Ceil(petioleRatio * segmentCount) + 1));
    std::vector<int> tearAt[2];
    const double phaseSeed = js::Floor(rufflePhase * 1e4);
    for (int bladeHalf = 0; bladeHalf < 2; bladeHalf++)
      for (int k = 0; k < tearCount; k++) {
        const double tearFraction = (k + 0.5 + 0.6 * (Hash32(bladeHalf, k, phaseSeed) / 4294967296.0 - 0.5)) / tearCount;
        tearAt[bladeHalf].push_back(static_cast<int>(js::Min(segmentCount - 1, firstTearRow + js::Round(tearFraction * (segmentCount - 1 - firstTearRow)))));
      }
    const double depth = Clamp(leafSettings.laminaTearDepth, 0.05, 1), droop = leafSettings.laminaTearDroop, gap = Clamp(js::OrElse(leafSettings.laminaTearGap, 0), 0, 0.9);
    auto stripOf = [&](int bladeHalf, int row) {
      int stripIndex = 0;
      for (const int tear : tearAt[bladeHalf]) stripIndex += tear <= row ? 1 : 0;
      return stripIndex;
    };
    std::map<int64_t, uint32_t> cache;
    auto stripVertex = [&](int row, int column, int bladeHalf, int k) -> uint32_t {
      const TearRow& tearRow = tearRows[row * columnCount + column];
      const double marginWeight = Clamp((js::Abs(tearRow.x) - (1 - depth)) / js::Max(1e-3, depth), 0, 1);
      const int64_t key = marginWeight > 0 ? (static_cast<int64_t>(row) * columnCount + column) * 64 + bladeHalf * 32 + k : (static_cast<int64_t>(row) * columnCount + column) * 64 + 63;
      const auto cached = cache.find(key);
      if (cached != cache.end()) return cached->second;
      const double droopAmount = marginWeight > 0 ? droop * (0.35 + 0.65 * (Hash32(bladeHalf, k, 77, phaseSeed) / 4294967296.0)) : 0;
      Vec3 point = vector3::AddScaled(tearRow.point, tearRow.upward, -droopAmount * tearRow.halfWidth * marginWeight * marginWeight);
      // laminaTearGap: each strip narrows toward the margin, drawn in toward its own middle
      if (gap > 0 && marginWeight > 0) {
        const double stripStart = k > 0 ? tearAt[bladeHalf][k - 1] : 0, stripEnd = k < tearCount ? tearAt[bladeHalf][k] : segmentCount, stripMiddle = (stripStart + stripEnd) / 2;
        if ((row < stripMiddle && k > 0) || (row > stripMiddle && k < tearCount)) {
          const int lowerRow = static_cast<int>(js::Floor(stripMiddle)), upperRow = static_cast<int>(js::Min(segmentCount, lowerRow + 1));
          const Vec3 middlePoint = vector3::Lerp(tearRows[lowerRow * columnCount + column].point, tearRows[upperRow * columnCount + column].point, stripMiddle - lowerRow);
          point = vector3::Lerp(point, vector3::AddScaled(middlePoint, tearRow.upward, -droopAmount * tearRow.halfWidth * marginWeight * marginWeight), gap * marginWeight);
        }
      }
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const uint32_t id = leaves.count;
      leaves.addVertex(point, tearRow.normal, column / static_cast<double>(columnCount - 1), tearRow.bladeU, tearRow.color, WindU(wind, tearRow.u), order, occlusion);
      cache[key] = id;
      return id;
    };
    for (int row = 0; row < segmentCount; row++) {
      for (int column = 0; column < columnCount - 1; column++) {
        if (inHole(row, column) || inPetiole(row)) continue;
        const int bladeHalf = column < centreColumn ? 0 : 1, k = stripOf(bladeHalf, row);
        // (the four corners in order: each may emit a vertex)
        const uint32_t lowerLeft = stripVertex(row, column, bladeHalf, k), lowerRight = stripVertex(row, column + 1, bladeHalf, k), upperLeft = stripVertex(row + 1, column, bladeHalf, k), upperRight = stripVertex(row + 1, column + 1, bladeHalf, k);
        leaves.quad(lowerLeft, lowerRight, upperLeft, upperRight);
      }
    }
  } else {
    const uint32_t gridBase = holeCount > 0 ? leaves.count : baseVertex;
    if (holeCount > 0)
      for (size_t i = 0; i < tearRows.size(); i++) {
        const TearRow& tearRow = tearRows[i];
        leaves.addVertex(tearRow.point, tearRow.normal, static_cast<double>(i % columnCount) / (columnCount - 1), tearRow.bladeU, tearRow.color, WindU(wind, tearRow.u), order, occlusion);
      }
    for (int row = 0; row < segmentCount; row++) {
      for (int column = 0; column < columnCount - 1; column++) {
        if (inHole(row, column) || inPetiole(row)) continue;
        const uint32_t rowVertex = gridBase + row * columnCount + column, nextRowVertex = rowVertex + columnCount;
        leaves.quad(rowVertex, rowVertex + 1, nextRowVertex, nextRowVertex + 1);
      }
    }
  }

  if (hasPetioleTube && petioleCentres.size() > 1) {
    const uint32_t petioleBase = leaves.count;
    const int sides = 6;
    const Color petioleColor = color3::Scale(PetioleColor(leafSettings, leafContext.baseLeafColor, 0.85), colorTint);
    for (const PetioleCentre& petioleCentre : petioleCentres) {
      const double radius = 0.5 * leafSettings.petioleThickness * length * Mix(1.15, 0.85, Clamp(petioleCentre.u / petioleRatio, 0, 1));
      for (int j = 0; j <= sides; j++) {
        const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 radial = vector3::Add(vector3::Scale(petioleCentre.side, js::Cos(angle)), vector3::Scale(petioleCentre.upward, js::Sin(angle)));
        Vec3 point = vector3::AddScaled(petioleCentre.position, radial, radius);
        if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
        leaves.addVertex(point, radial, static_cast<double>(j) / sides, 0, petioleColor, WindU(wind, petioleCentre.u), order, occlusion);
      }
    }
    for (size_t i = 0; i + 1 < petioleCentres.size(); i++)
      for (int j = 0; j < sides; j++) {
        const uint32_t ringVertex = petioleBase + i * (sides + 1) + j, nextRingVertex = ringVertex + sides + 1;
        // (side x upward points back along the petiole, so the ring runs the other way round)
        leaves.quad(ringVertex, nextRingVertex, ringVertex + 1, nextRingVertex + 1);
      }
  }
  // midribRadius (x leaf length): the midrib as a raised ridge along the midline
  if (ridgeRadius > 0 && midlinePoints.size() > 2) {
    const size_t from = hasPetioleTube ? (petioleCentres.size() > 1 ? petioleCentres.size() - 1 : 0) : 0;
    const std::vector<Vec3> midribPoints(midlinePoints.begin() + static_cast<std::ptrdiff_t>(js::Min(static_cast<double>(from), static_cast<double>(midlinePoints.size()))), midlinePoints.end());
    const double midribRadius = ridgeRadius;
    const Color midribColor = HasStr(leafSettings.midribColor) ? color3::Scale(Color(HexRgb(leafSettings.midribColor.view())), colorTint)
                                                               : color3::Lerp(color3::Scale(leafContext.baseLeafColor, colorTint), Color(LinRgb(0.9, 0.92, 0.62)), 0.45);
    PolyTube(leaves, midribPoints, midribRadius, midribRadius * 0.12, midribColor, {wind[0], Clamp(wind[1] + 0.25, 0, 1), wind[2]}, order, occlusion);
  }

  // Pitcher parts on a closed tube (laminaClosure > 0.7)
  if (isTubular && closure > 0.7 && tubeRows.size() > 1) {
    const Color lipColor = color3::Lerp(leafContext.abaxialColor, tipColor, 0.25), hoodColor = color3::Lerp(tipColor, leafContext.abaxialColor, leafSettings.variegation);
    const TubeRow& mouth = tubeRows.back();
    const double mouthRadius = mouth.radius * 1.14;
    const Vec3 mouthCentre = vector3::AddScaled(mouth.position, mouth.upward, mouthRadius); // the mouth's centre
    const int tubeRowCount = static_cast<int>(tubeRows.size());
    // pitcherWing (x tube radius): a fin (ala) along the fused adaxial line
    if (leafSettings.pitcherWing > 0) {
      const uint32_t wingBase = leaves.count;
      for (int row = 0; row < tubeRowCount; row++) {
        const TubeRow& tubeRow = tubeRows[row];
        const Vec3 seam = vector3::AddScaled(vector3::AddScaled(tubeRow.position, tubeRow.upward, 2 * tubeRow.radius), tubeRow.direction, -mouthBack(row, 1));
        double wingWidth = tubeRow.radius * leafSettings.pitcherWing * js::Sin(js::Min(1, tubeRow.u * 1.15) * js::PI * 0.95);
        if (wingWidth < 1e-5) wingWidth = 0; // closed exactly (a sliver would survive the zero-area drop)
        const Vec3 wingNormal = tubeRow.side;
        leaves.addVertex(seam, wingNormal, 0, tubeRow.u, baseColor, WindU(wind, tubeRow.u), order, occlusion);
        leaves.addVertex(vector3::AddScaled(seam, tubeRow.upward, wingWidth), wingNormal, 1, tubeRow.u, tipColor, WindU(wind, tubeRow.u), order, occlusion);
      }
      for (int i = 0; i < tubeRowCount - 1; i++) leaves.quad(wingBase + 2 * i, wingBase + 2 * i + 1, wingBase + 2 * i + 2, wingBase + 2 * i + 3);
    }
    // pitcherLip (x mouth radius): the peristome, a rolled rim round the mouth
    if (leafSettings.pitcherLip > 0) {
      std::vector<Vec3> ring;
      for (int j = 0; j <= 16; j++) {
        const double angle = (j / 16.0) * js::PI * 2;
        ring.push_back(vector3::AddScaled(vector3::Add(mouthCentre, vector3::Add(vector3::Scale(mouth.side, js::Sin(angle) * mouthRadius), vector3::Scale(mouth.upward, -js::Cos(angle) * mouthRadius))),
                                          mouth.direction, -mouthBack(tubeRowCount - 1, (1 - js::Cos(angle)) / 2)));
      }
      const double lipRadius = mouthRadius * leafSettings.pitcherLip;
      PolyTube(leaves, ring, lipRadius, lipRadius, lipColor, {wind[0], Clamp(wind[1] + 0.5, 0, 1), wind[2]}, order, occlusion, false);
    }
    // pitcherHood (x mouth diameter): an erect, rounded lid on the abaxial side of the mouth
    if (leafSettings.pitcherHood > 0) {
      const double hoodLength = 2 * mouthRadius * leafSettings.pitcherHood, hoodWidth = mouthRadius * 1.15;
      const Vec3 hoodDirection = vector3::Norm(vector3::AddScaled(mouth.direction, mouth.upward, 0.25)), hoodSide = mouth.side, hoodUpward = vector3::Norm(vector3::Cross(hoodSide, hoodDirection));
      const Vec3 base = mouth.position;
      const int hoodRows = 6, hoodColumns = 7;
      const uint32_t hoodBase = leaves.count;
      for (int i = 0; i <= hoodRows; i++) {
        const double t = static_cast<double>(i) / hoodRows;
        const double widthProfile = js::Sin(js::PI * (0.32 + 0.68 * t)), halfWidth = widthProfile > 1e-6 ? hoodWidth * js::Pow(widthProfile, 0.6) : 0;
        for (int j = 0; j < hoodColumns; j++) {
          const double x = (static_cast<double>(j) / (hoodColumns - 1)) * 2 - 1;
          const Vec3 point = vector3::Add(vector3::AddScaled(base, hoodDirection, hoodLength * t), vector3::Add(vector3::Scale(hoodSide, x * halfWidth), vector3::Scale(hoodUpward, x * x * halfWidth * 0.35 + t * t * hoodLength * 0.15)));
          leaves.addVertex(point, hoodUpward, static_cast<double>(j) / (hoodColumns - 1), t,
                           color3::Lerp(hoodColor, leafContext.abaxialColor, 0.8 * js::Pow(js::Abs(js::Sin(x * 7 + t * 3)), 6)),
                           {wind[0], Clamp(wind[1] + 0.5, 0, 1), wind[2]}, order, occlusion);
        }
      }
      for (int i = 0; i < hoodRows; i++)
        for (int j = 0; j < hoodColumns - 1; j++) {
          const uint32_t rowVertex = hoodBase + i * hoodColumns + j;
          leaves.quad(rowVertex, rowVertex + 1, rowVertex + hoodColumns, rowVertex + hoodColumns + 1);
        }
    }
  }

  // Closed plump abaxial (underside) shell for volumetric succulent blades
  if (isVolumetric) {
    const uint32_t bottomBase = leaves.count;
    const double keel = leafSettings.leafComplexity != LeafComplexity::Pinnate ? Clamp(leafSettings.laminaKeel01, 0, 1) : 0;
    for (int row = 0; row <= segmentCount; row++) {
      const std::vector<RowPoint>& currentRow = rows[row];
      for (int column = 0; column < columnCount; column++) {
        const RowPoint& rowPoint = currentRow[column];
        const double rise = js::Sin(js::Pow(rowPoint.bladeU, 0.55) * js::PI);
        // laminaKeel01: a lens underside (1 - x²) to a keel (1 - |x|), the section three-angled
        const double depth = keel > 0 ? thick * rise * Mix(1 - rowPoint.x * rowPoint.x, 1 - js::Abs(rowPoint.x), keel) : thick * rise * (1 - rowPoint.x * rowPoint.x);
        Vec3 bottomPoint = vector3::AddScaled(rowPoint.point, rowPoint.upward, -depth);
        if (leafContext.heightOf(bottomPoint) < leafContext.leafFloor) bottomPoint = leafContext.liftTo(bottomPoint, leafContext.leafFloor);
        // (a keel's faces lean out by its depth over the row's half-width)
        const double rowHalfWidth = vector3::Len(vector3::Sub(currentRow[columnCount - 1].point, currentRow[(columnCount - 1) / 2].point));
        const double keelSide = rowPoint.x < 0 ? -1 : (rowPoint.x > 0 ? 1 : 0), keelLean = keelSide * js::Min(3, thick * rise / js::Max(1e-5, rowHalfWidth));
        const double faceLean = keel > 0 ? Mix(rowPoint.x * 0.75, keelLean, keel) : rowPoint.x * 0.75;
        const Vec3 bottomNormal = vector3::Norm(vector3::Add(vector3::Scale(rowPoint.upward, -1), vector3::Scale(rowPoint.side, faceLean)));
        leaves.addVertex(bottomPoint, bottomNormal, column / static_cast<double>(columnCount - 1), rowPoint.bladeU, color3::Scale(rowPoint.u < petioleRatio && petioleRatio > 0.01 ? PetioleColor(leafSettings, leafContext.abaxialColor, 1) : leafContext.abaxialColor, colorTint), WindU(wind, rowPoint.u), order, occlusion * 0.85);
      }
    }
    for (int row = 0; row < segmentCount; row++)
      for (int column = 0; column < columnCount - 1; column++) {
        const uint32_t rowVertex = bottomBase + row * columnCount + column, nextRowVertex = rowVertex + columnCount;
        leaves.quad(rowVertex, nextRowVertex, rowVertex + 1, nextRowVertex + 1);
      }
  }
  if (leafContext.counted) leafContext.counted();
}

// A tendril from p0 on its node's stem (radial out from it, nodeDirection along it): a short arc, then
// coils; a support within reach is grasped. nodeRadius, the stem's radius, caps its girth.
void TendrilMesh(MeshBuffer& mesh, const TendrilScene& scene, Vec3 start, const Vec3& radial, const Vec3& nodeDirection, double tendrilLength, double coilCount,
                 double nodeRadius, const Color& color, const Vec3& wind, double order, double occlusion) {
  Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(radial, 0.8), vector3::Scale(nodeDirection, 0.6)));
  double reach = tendrilLength * 0.55;
  bool grasp = false;
  // Near the ground (a creeping vine) a tendril reaches out over it, not into it
  if (start[1] < tendrilLength && direction[1] < 0.1) direction = vector3::Norm({direction[0], 0.1, direction[2]});
  static const std::optional<Support> NO_SUPPORT;
  const std::optional<Surface> surface = QuerySurface(start, scene.support ? *scene.support : NO_SUPPORT);
  if (surface && surface->distance > 0 && surface->distance < tendrilLength * 0.7) {
    const Vec3 toSupport = vector3::Sub(surface->closest, start);
    reach = vector3::Len(toSupport);
    direction = vector3::Norm(toSupport);
    grasp = true;
  }
  std::vector<Vec3> points{start};
  const int arcSteps = 6;
  for (int k = 1; k <= arcSteps; k++) {
    // a slight arc, sagging toward gravity when free
    const double u = static_cast<double>(k) / arcSteps;
    const double sagDistance = grasp ? 0 : scene.gravityScale * 0.12 * reach * u * u;
    points.push_back(vector3::AddScaled(vector3::AddScaled(start, direction, reach * u), scene.gravityDirection, sagDistance));
  }
  const double baseRadius = js::Max(0.0008, js::Min(nodeRadius * 0.25, tendrilLength * 0.012));
  // Coil: about a post, beam or wire it reached, wound on it (one tendril's thickness out,
  // as many turns as its length past the reach allows); else a helix about the reach's end
  // direction, or against the support's surface, outside it
  const Vec3 end = points.back();
  const double coils = js::Max(0.5, coilCount), tipRadius = baseRadius * 0.4;
  const double windRadius = grasp && surface->roundAxis ? surface->radius + tipRadius : js::NOT_A_NUMBER;
  const double windTurns = std::isfinite(windRadius) ? js::Min(coils, js::Max(0, tendrilLength - reach) / (2 * js::PI * windRadius)) : 0;
  if (windTurns >= 0.5 && surface && surface->roundAxis) { // (the last two implied by a finite windRadius)
    const Vec3 windAxis = *surface->roundAxis, outward = vector3::Norm(vector3::Perp(surface->normal, windAxis)), around = vector3::Cross(windAxis, outward);
    const Vec3 onAxis = vector3::AddScaled(end, outward, -surface->radius);
    const double pitch = baseRadius * 3; // each turn beside the last
    const int windSteps = static_cast<int>(js::Max(8, js::Ceil(windTurns * 16)));
    for (int k = 1; k <= windSteps; k++) {
      const double t = static_cast<double>(k) / windSteps, angle = t * windTurns * js::PI * 2;
      points.push_back(vector3::Add(vector3::AddScaled(onAxis, windAxis, pitch * windTurns * t), vector3::Add(vector3::Scale(outward, js::Cos(angle) * windRadius), vector3::Scale(around, js::Sin(angle) * windRadius))));
    }
  } else {
    const Vec3 axis = grasp ? vector3::Norm(vector3::Perp(scene.upAxis, surface->normal)) : direction;
    const Vec3 coilAxis = vector3::Len(axis) > 0.1 ? axis : InitialNormal(direction);
    // (grasping: the coil starts at the surface and turns out from it)
    const Vec3 firstBasis = grasp ? vector3::Norm(vector3::Perp(vector3::Scale(surface->normal, -1), coilAxis)) : InitialNormal(coilAxis), secondBasis = vector3::Cross(coilAxis, firstBasis);
    const double coilRadius = grasp ? js::Max(0.004, tendrilLength * 0.025) : tendrilLength * 0.05;
    const double pitch = coilRadius * (grasp ? 0.9 : 0.6);
    const int coilSteps = static_cast<int>(js::Max(8, js::Ceil(coils * 10)));
    const Vec3 coilCentre = vector3::AddScaled(end, firstBasis, -coilRadius);
    for (int k = 1; k <= coilSteps; k++) {
      const double t = static_cast<double>(k) / coilSteps, angle = t * coils * js::PI * 2, turnRadius = coilRadius * (1 - 0.35 * t);
      points.push_back(vector3::Add(vector3::AddScaled(coilCentre, coilAxis, pitch * coils * t), vector3::Add(vector3::Scale(firstBasis, js::Cos(angle) * turnRadius), vector3::Scale(secondBasis, js::Sin(angle) * turnRadius))));
    }
  }
  for (Vec3& point : points) point[1] = js::Max(point[1], baseRadius * 1.5); // lying on the ground at worst
  // in bounds (environment.bounds), kept inside them (turned about its base, else shortened)
  if (scene.support) KeepPathInside(points, baseRadius, scene.upAxis, *scene.support);
  PolyTube(mesh, points, baseRadius, baseRadius * 0.4, color, wind, order, occlusion, true);
}

// a stalk's chords stay within this share of its length (or its radius, if more) of its curve
constexpr double STALK_LINE_TOLERANCE = 0.01;
// stalks thinner than this at the base are three-sided
constexpr double STALK_THIN_RADIUS_M = 0.0015;
// a closed stalk end's dome: its height, of the stalk's radius there (a healed scar, low)
constexpr double STALK_SCAR_DOME = 0.4;

// A stolon from start, run out along radial so far of its fullRun: arching up off the crown,
// then lying on the ground, veering a little to side; its tip lifts while it grows
// a flower or fruit stalk: a quadratic Bézier through controlPoint (or arched archY of its
// length above its middle), its sway rising along it; at most maxSegments, as few as keep
// it within STALK_LINE_TOLERANCE of the curve, and three-sided when thin; from .. to: the
// stretch of the curve drawn (its uv's v 0 .. 1 along the stretch), closedEnd a dome on its end
void StalkMesh(MeshBuffer& mesh, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& color, const Vec3& wind, double order,
               double occlusion, double archY, const std::optional<Vec3>& controlPoint, int maxSegments, double from, double to, bool closedEnd) {
  const double length = vector3::Len(vector3::Sub(end, start));
  if (length < 1e-4 || !(to > from)) return;
  const Vec3 curveControl = controlPoint ? *controlPoint : vector3::Add(vector3::Lerp(start, end, 0.5), {0, length * archY, 0});
  // (a quadratic Bézier's chords in n equal parts leave it by its sagitta / n²; a stretch of it
  // its share of them)
  const double sagitta = vector3::Len(vector3::Sub(curveControl, vector3::Lerp(start, end, 0.5))) * 0.5;
  const double tolerance = js::Max(startRadius, length * STALK_LINE_TOLERANCE);
  const int wholeSegments = static_cast<int>(Clamp(js::Ceil(js::Sqrt(sagitta / tolerance)), 1, maxSegments));
  const int segments = from == 0 && to == 1 ? wholeSegments : static_cast<int>(js::Max(1, js::Ceil(wholeSegments * (to - from) - 1e-9)));
  const int sides = startRadius < STALK_THIN_RADIUS_M ? 3 : 5, stride = sides + 1;
  const uint32_t baseVertex = mesh.count;
  auto pointAt = [&](double t) {
    const double complement = 1 - t;
    return Vec3{complement * complement * start[0] + 2 * complement * t * curveControl[0] + t * t * end[0], complement * complement * start[1] + 2 * complement * t * curveControl[1] + t * t * end[1],
                complement * complement * start[2] + 2 * complement * t * curveControl[2] + t * t * end[2]};
  };
  auto tangentAt = [&](double t) {
    const double complement = 1 - t;
    return vector3::Norm({2 * complement * (curveControl[0] - start[0]) + 2 * t * (end[0] - curveControl[0]), 2 * complement * (curveControl[1] - start[1]) + 2 * t * (end[1] - curveControl[1]),
                          2 * complement * (curveControl[2] - start[2]) + 2 * t * (end[2] - curveControl[2])});
  };
  Vec3 previousTangent = vector3::Norm(vector3::Sub(curveControl, start)), normal = InitialNormal(previousTangent);
  // (the frame carried from the curve's start, so a stretch's rings turn as the whole's)
  if (from > 0) {
    const Vec3 tangent = tangentAt(from);
    normal = Transport(previousTangent, normal, tangent);
    previousTangent = tangent;
  }
  for (int i = 0; i <= segments; i++) {
    const double along = static_cast<double>(i) / segments, t = from + (to - from) * along;
    const Vec3 point = pointAt(t), tangent = tangentAt(t);
    normal = Transport(previousTangent, normal, tangent);
    previousTangent = tangent;
    const Vec3 binormal = vector3::Cross(tangent, normal);
    const double radius = Mix(startRadius, endRadius, t);
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 ringNormal = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      mesh.addVertex(vector3::AddScaled(point, ringNormal, radius), ringNormal, static_cast<double>(j) / sides, along, color, {wind[0], wind[1] * t, wind[2]}, order, occlusion);
    }
  }
  for (int i = 0; i < segments; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t lowerVertex = baseVertex + static_cast<uint32_t>(i * stride + j), upperVertex = lowerVertex + stride;
      mesh.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
    }
  if (closedEnd) {
    // a low dome over the end ring (its pole at u 1, as the seam)
    const double radius = Mix(startRadius, endRadius, to);
    const Vec3 tangent = tangentAt(to);
    const uint32_t pole = mesh.count, lastRing = baseVertex + static_cast<uint32_t>(segments * stride);
    mesh.addVertex(vector3::AddScaled(pointAt(to), tangent, radius * STALK_SCAR_DOME), tangent, 1, 1, color, {wind[0], wind[1] * to, wind[2]}, order, occlusion);
    for (int j = 0; j < sides; j++) mesh.tri(lastRing + static_cast<uint32_t>(j), lastRing + static_cast<uint32_t>(j) + 1, pole);
  }
}

// An axis (a raceme's rachis, a scorpioid cyme's): one tube through points, radii[i] at
// points[i], each ring square to the mean of its two segments' directions and shared by
// both, three-sided all along when thin at its base, its flutter rising with its length.
// Its end closed: to a point where its last radius is 0, else by a flat cap.
void StalkPathMesh(MeshBuffer& mesh, const std::vector<Vec3>& points, const std::vector<double>& radii, const Color& color, const Vec3& wind, double order,
                   double occlusion) {
  if (points.size() < 2 || radii.size() != points.size()) return;
  const size_t last = points.size() - 1;
  std::vector<double> along(points.size(), 0);
  for (size_t i = 1; i <= last; i++) along[i] = along[i - 1] + vector3::Len(vector3::Sub(points[i], points[i - 1]));
  const double length = along[last];
  if (length < 1e-4) return;
  const int sides = radii[0] < STALK_THIN_RADIUS_M ? 3 : 5, stride = sides + 1;
  const bool pointed = radii[last] <= 0;
  const uint32_t baseVertex = mesh.count;
  auto segmentDirection = [&](size_t i) { return vector3::Norm(vector3::Sub(points[i + 1], points[i])); };
  Vec3 previousTangent = segmentDirection(0), normal = InitialNormal(previousTangent), tangent = previousTangent;
  const size_t rings = pointed ? last : last + 1;
  for (size_t i = 0; i < rings; i++) {
    tangent = i == 0 ? segmentDirection(0) : i == last ? segmentDirection(last - 1)
                                                       : vector3::Norm(vector3::Add(segmentDirection(i - 1), segmentDirection(i)));
    normal = Transport(previousTangent, normal, tangent);
    previousTangent = tangent;
    const Vec3 binormal = vector3::Cross(tangent, normal);
    const double t = along[i] / length;
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 ringNormal = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      mesh.addVertex(vector3::AddScaled(points[i], ringNormal, radii[i]), ringNormal, static_cast<double>(j) / sides, t, color, {wind[0], wind[1] * t, wind[2]}, order, occlusion);
    }
  }
  for (size_t i = 0; i + 1 < rings; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t lowerVertex = baseVertex + static_cast<uint32_t>(i * stride + j), upperVertex = lowerVertex + stride;
      mesh.quad(lowerVertex, lowerVertex + 1, upperVertex, upperVertex + 1);
    }
  // the tip: its last ring fanned to the point, or to the cap's centre
  const uint32_t ringStart = baseVertex + static_cast<uint32_t>((rings - 1) * stride);
  const Vec3 tipDirection = segmentDirection(last - 1);
  const uint32_t tip = mesh.addVertex(points[last], tipDirection, 0.5, 1, color, wind, order, occlusion);
  for (int j = 0; j < sides; j++) mesh.tri(ringStart + static_cast<uint32_t>(j), ringStart + static_cast<uint32_t>(j) + 1, tip);
}

void StolonMesh(MeshBuffer& mesh, const Vec3& start, const Vec3& radial, const Vec3& side, const Vec3& upAxis, double run, double fullRun, double radius,
                const Color& color, const Vec3& wind, double occlusion) {
  if (run <= radius) return;
  const double archLength = fullRun * STOLON_ARCH_SHARE, archHeight = fullRun * STOLON_ARCH_RISE;
  std::vector<Vec3> points;
  for (int k = 0; k <= STOLON_STEPS; k++) {
    const double along = run * k / STOLON_STEPS;
    const double arch = along < archLength ? js::Sin(js::PI * along / archLength) * archHeight : 0;
    const double tipLift = (run < fullRun ? js::Max(0, 1 - (run - along) / (fullRun * 0.08)) : 0) * archHeight * 0.5;
    const Vec3 ground = vector3::AddScaled(vector3::AddScaled(start, radial, along), side, STOLON_VEER * along * along / fullRun);
    points.push_back(vector3::AddScaled(ground, upAxis, radius + arch + tipLift));
  }
  PolyTube(mesh, points, radius, radius * 0.8, color, wind, 1, occlusion, true);
}

// An axis organ under the crop. bd holds the nodes of its branch round its base, 27 numbers
// a node: its place, then its transform under the crop now and under the full crop (each a
// row-major 3x3 then a translation); NaN: a node not bent. Each vertex moves by the
// transforms of its nearest segment, interpolated along it, stopping at the ground; lo
// gets its further move under the full crop.
void BendMesh(MeshBuffer& mesh, uint32_t firstVertex, const std::vector<double>& nodeData, const Vec3& upAxis) {
  const int nodeCount = static_cast<int>(nodeData.size() / 27);
  auto nodeValue = [&](int j, int k) { return nodeData[j * 27 + k]; };
  auto heightOf = [&](const Vec3& point) { return point[0] * upAxis[0] + point[1] * upAxis[1] + point[2] * upAxis[2]; };
  auto held = [&](const Vec3& point, const Vec3& target) {
    const double pointHeight = heightOf(point), targetHeight = heightOf(target);
    return targetHeight < 0 && pointHeight >= 0 ? vector3::Add(point, vector3::Scale(vector3::Sub(target, point), pointHeight / (pointHeight - targetHeight))) : target;
  };
  struct SegmentPoint {
    int j;
    double u;
  };
  auto nearestSegment = [&](const Vec3& point) -> std::optional<SegmentPoint> {
    std::optional<SegmentPoint> best;
    double bestDistanceSquared = js::POSITIVE_INFINITY;
    for (int j = 0; j < nodeCount - 1; j++) {
      const double startX = nodeValue(j, 0), startY = nodeValue(j, 1), startZ = nodeValue(j, 2), edgeX = nodeValue(j + 1, 0) - startX, edgeY = nodeValue(j + 1, 1) - startY, edgeZ = nodeValue(j + 1, 2) - startZ;
      const double edgeLengthSquared = edgeX * edgeX + edgeY * edgeY + edgeZ * edgeZ, offsetX = point[0] - startX, offsetY = point[1] - startY, offsetZ = point[2] - startZ;
      const double u = edgeLengthSquared > 0 ? Clamp((offsetX * edgeX + offsetY * edgeY + offsetZ * edgeZ) / edgeLengthSquared, 0, 1) : 0;
      const double gapX = offsetX - edgeX * u, gapY = offsetY - edgeY * u, gapZ = offsetZ - edgeZ * u, distanceSquared = gapX * gapX + gapY * gapY + gapZ * gapZ;
      if (distanceSquared < bestDistanceSquared) {
        bestDistanceSquared = distanceSquared;
        best = SegmentPoint{j, u};
      }
    }
    if (best && !std::isnan(nodeValue(best->j, 3))) return best;
    return std::nullopt;
  };
  auto moved = [&](const Vec3& point, const SegmentPoint& segment, int off) {
    const size_t fromOffset = segment.j * 27 + off, toOffset = fromOffset + 27;
    const double u = segment.u, v = 1 - u;
    Vec3 displacement;
    for (int axis = 0; axis < 3; axis++)
      displacement[axis] = point[axis] + v * (nodeData[fromOffset + 3 * axis] * point[0] + nodeData[fromOffset + 3 * axis + 1] * point[1] + nodeData[fromOffset + 3 * axis + 2] * point[2] + nodeData[fromOffset + 9 + axis]) +
                           u * (nodeData[toOffset + 3 * axis] * point[0] + nodeData[toOffset + 3 * axis + 1] * point[1] + nodeData[toOffset + 3 * axis + 2] * point[2] + nodeData[toOffset + 9 + axis]) - point[axis];
    return displacement;
  };
  mesh.hasCropOffsets = true;
  while (mesh.cropOffsets.size() < static_cast<size_t>(firstVertex) * 3) mesh.cropOffsets.push_back(0);
  for (uint32_t i = firstVertex; i < mesh.count; i++) {
    const Vec3 position = {mesh.positions[3 * i], mesh.positions[3 * i + 1], mesh.positions[3 * i + 2]};
    const std::optional<SegmentPoint> segment = nearestSegment(position);
    if (!segment) {
      mesh.cropOffsets.insert(mesh.cropOffsets.end(), {0, 0, 0});
      continue;
    }
    const Vec3 currentPosition = held(position, moved(position, *segment, 3)), fullCropPosition = held(position, moved(position, *segment, 15));
    // lo is pushed vertex by vertex: this vertex's three are next
    if (mesh.cropOffsets.size() < static_cast<size_t>(3) * i + 3) mesh.cropOffsets.resize(static_cast<size_t>(3) * i + 3, 0);
    for (int axis = 0; axis < 3; axis++) {
      mesh.positions[3 * i + axis] = static_cast<float>(currentPosition[axis]);
      mesh.cropOffsets[3 * i + axis] = static_cast<float>(fullCropPosition[axis] - currentPosition[axis]);
    }
    if (mesh.hasOrigins) {
      const Vec3 organPosition = {mesh.origins[3 * i], mesh.origins[3 * i + 1], mesh.origins[3 * i + 2]};
      if (const std::optional<SegmentPoint> organSegment = nearestSegment(organPosition)) {
        const Vec3 movedOrganPosition = held(organPosition, moved(organPosition, *organSegment, 3));
        for (int axis = 0; axis < 3; axis++) mesh.origins[3 * i + axis] = static_cast<float>(movedOrganPosition[axis]);
      }
    }
  }
}

} // namespace verdant
