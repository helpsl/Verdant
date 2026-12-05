#include "OrganMesh.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"

#include "Params.hpp"
#include "Support.hpp"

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
} // namespace

// 5 sides; frames carried along by parallel transport.
void PolyTube(MeshBuffer& buf, const std::vector<Vec3>& pts, double startRadius, double endRadius, const Color& col, const Vec3& wind, double ord,
              double occlusion, bool windFade) {
  if (pts.size() < 2) return;
  const int sides = 5, stride = sides + 1;
  const uint32_t baseV = buf.count;
  const int last = static_cast<int>(pts.size()) - 1;
  Vec3 prevD = vector3::Norm(vector3::Sub(pts[1], pts[0])), normal = InitNormal(prevD);
  for (int i = 0; i <= last; i++) {
    const double t = static_cast<double>(i) / last;
    const Vec3 tan = vector3::Norm(vector3::Sub(pts[i + 1 < last ? i + 1 : last], pts[i - 1 > 0 ? i - 1 : 0]));
    normal = Transport(prevD, normal, tan);
    prevD = tan;
    const Vec3 binormal = vector3::Cross(tan, normal);
    const double radius = Mix(startRadius, endRadius, t);
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 radial = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      buf.addVertex(vector3::AddS(pts[i], radial, radius), radial, static_cast<double>(j) / sides, t, col, windFade ? Vec3{wind[0], wind[1] * t, wind[2]} : wind, ord,
                    occlusion);
    }
  }
  for (int i = 0; i < last; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t ringVertex = baseV + i * stride + j, nextRingVertex = ringVertex + stride;
      buf.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
}

// A frond (pinnate leaf): a bare stipe (petioleRatio), then a rachis bearing pinnae in
// pairs (bipinnate with compoundOrder 2), each pinna a blade (bladeMesh).
void FrondMesh(LeafContext& leafContext, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double frondLength, const Vec3& windW,
               double ord, double arch, double colTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const double pairs = Clamp(js::Round(leafSettings.pinnaePairs), 1, 60);
  const bool isBipinnate = js::Round(js::OrElse(leafSettings.compoundOrder, 1)) >= 2;
  const double ageF = Clamp(leafContext.leafAgeNow, 0, 1);
  const double stipe = Clamp(leafSettings.petioleRatio, 0, 0.8);
  const double nSeg = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe)));
  const double segmentFraction = 1 / nSeg, segmentLength = frondLength * segmentFraction;
  const double pinFrac = (leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (isBipinnate ? 0.30 : 0.24)) * js::Pow(ageF, 1.5);
  const double coil = (1 - ageF) * leafSettings.circinateCoil + leafContext.vernationCoil;
  Vec3 position = baseP, direction = vector3::Norm(outDir);
  // up is the frond's upper (adaxial) face; a positive arch bends away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitNormal(direction);
  Vec3 upward = vector3::Norm(vector3::Cross(side, direction));
  std::vector<Vec3> rachis{position};
  size_t stipeEnd = 0;
  int k = 0;
  const double pinAo = Clamp(leafContext.lightAt(baseP), 0.22, 1.0);

  for (int segment = 0; segment < nSeg; segment++) {
    const double u = (segment + 0.5) * segmentFraction, span = js::Max(0.05, 1 - stipe);
    const double bladeU = (u - stipe) / span; // along the blade
    const double lu1 = ((segment + 1) * segmentFraction - stipe) / span;
    // pinnae spaced evenly along the blade: the pairs that fall in this segment
    while (k < pairs && (k + 0.5) / pairs < lu1) {
      const double pinnaU = (k + 0.5) / pairs;
      k++;
      const double env = js::Sin(js::Pow(pinnaU, 0.65) * js::PI);
      const double pLen = frondLength * pinFrac * env;
      // Too small to show yet, but its draws are still taken, so the pinnae after it draw
      // the same at every age (a parametric frond).
      if (pLen < 0.006) {
        leafRNG.nextSigned();
        const double skippedDraws = isBipinnate ? 4 * js::Max(1, js::Round(leafSettings.subPinnaePairs)) : 2;
        for (int draw = 0; draw < skippedDraws; draw++) leafRNG.range(0, js::PI * 2);
        continue;
      }
      const double angB = Deg2rad(leafSettings.pinnaAngleDeg) - Deg2rad(leafSettings.pinnaApexSweepDeg) * Clamp((pinnaU - 0.55) / 0.45, 0, 1);
      const double droop = Deg2rad(leafSettings.pinnaDroopDeg);
      const double tint = colTint * (1 + 0.06 * leafRNG.nextSigned());
      for (const double sign : {-1.0, 1.0}) {
        Vec3 pDir = vector3::Norm(vector3::Add(vector3::Scale(side, sign * js::Sin(angB)), vector3::Scale(direction, js::Cos(angB))));
        pDir = vector3::Norm(vector3::Add(vector3::Scale(pDir, js::Cos(droop)), vector3::Scale(upward, -js::Sin(droop))));
        const Vec3 pSide = vector3::Norm(vector3::Cross(upward, pDir));
        if (isBipinnate) {
          const double subPairs = js::Max(1, js::Round(leafSettings.subPinnaePairs));
          for (int subPair = 0; subPair < subPairs; subPair++) {
            const double subPinnaU = (subPair + 0.5) / subPairs;
            const Vec3 subPinnaBase = vector3::AddS(position, pDir, subPinnaU * pLen);
            const double sLen = pLen * 0.32 * js::Sin(subPinnaU * js::PI);
            for (const double subSign : {-1.0, 1.0}) {
              const Vec3 sd2 = vector3::Norm(vector3::Add(vector3::Scale(pSide, subSign * 0.85), vector3::Scale(pDir, 0.52)));
              if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), subPair, static_cast<int>(subSign));
              BladeMesh(leafContext, subPinnaBase, sd2, vector3::Norm(vector3::Cross(upward, sd2)), sLen, sLen * leafSettings.laminaAspect, arch * 0.2, 0, 0, 0, windW, ord, tint);
            }
          }
        } else {
          if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), 0, 0);
          BladeMesh(leafContext, position, pDir, pSide, pLen, pLen * leafSettings.laminaAspect, arch * 0.35, 0, 0, 0, windW, ord, tint);
        }
      }
    }
    if (bladeU <= 0) stipeEnd = rachis.size();
    // Arch away from the upper face; a crozier coils toward it, tightest at the tip
    const double bend = arch * ageF * segmentFraction - coil * js::Pow(u, 2.2) * segmentFraction * 3.0 + leafContext.gravityScale * leafSettings.sag * 0.35 * segmentLength * ageF;
    const Vec3 nextD = vector3::Norm(vector3::Add(direction, vector3::Scale(upward, -bend)));
    side = vector3::Norm(vector3::Perp(side, nextD));
    upward = vector3::Norm(vector3::Cross(side, nextD));
    direction = nextD;
    position = vector3::AddS(position, direction, segmentLength);
    if (leafContext.heightOf(position) < leafContext.leafFloor) position = leafContext.liftTo(position, leafContext.leafFloor);
    rachis.push_back(position);
  }
  // Stipe (browner) and rachis
  const double rachisR = js::Max(0.0015, frondLength * leafSettings.rachisRadiusFrac);
  // pinnaTerminal: an odd-pinnate leaf ends in a leaflet (rose, bean, tomato)
  if (leafSettings.pinnaTerminal && !isBipinnate) {
    const double tLen = frondLength * pinFrac * 1.15;
    if (tLen > 0.006) {
      if (leafContext.onPinna) leafContext.onPinna(-1, 0, 0, 0);
      BladeMesh(leafContext, position, direction, vector3::Norm(vector3::Cross(upward, direction)), tLen, tLen * leafSettings.laminaAspect, arch * 0.35, 0, 0, 0, windW, ord, colTint);
    } else {
      leafRNG.range(0, js::PI * 2); // its draw taken all the same, as a pinna's
    }
  }
  const Color green = color3::Scale(leafContext.baseLeafColor, 0.8);
  if (stipeEnd > 0) {
    PolyTube(leaves, std::vector<Vec3>(rachis.begin(), rachis.begin() + static_cast<std::ptrdiff_t>(js::Min(static_cast<double>(stipeEnd + 1), static_cast<double>(rachis.size())))), rachisR * 1.15,
             rachisR, color3::Lerp(green, Color(HexRgb(leafSettings.stipeColor.view())), 0.6), windW, ord, pinAo);
  }
  PolyTube(leaves, std::vector<Vec3>(rachis.begin() + static_cast<std::ptrdiff_t>(stipeEnd), rachis.end()), rachisR, rachisR * 0.35, green, windW, ord, pinAo);
}

// A petiole: a quadratic arc with a little rise.
void LeafTube(MeshBuffer& leaves, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& col, const Vec3& wind,
              double ord, double occlusion) {
  const int segs = 5, sides = 5, stride = sides + 1;
  const uint32_t baseV = leaves.count;
  const Vec3 mid = vector3::Add(vector3::Lerp(start, end, 0.5), {0, vector3::Len(vector3::Sub(end, start)) * 0.08, 0});
  Vec3 prevD = vector3::Norm(vector3::Sub(mid, start)), normal = InitNormal(prevD);
  for (int i = 0; i <= segs; i++) {
    const double t = static_cast<double>(i) / segs, inverseT = 1 - t;
    const Vec3 point = {inverseT * inverseT * start[0] + 2 * inverseT * t * mid[0] + t * t * end[0], inverseT * inverseT * start[1] + 2 * inverseT * t * mid[1] + t * t * end[1],
                        inverseT * inverseT * start[2] + 2 * inverseT * t * mid[2] + t * t * end[2]};
    const Vec3 tan = vector3::Norm({2 * inverseT * (mid[0] - start[0]) + 2 * t * (end[0] - mid[0]), 2 * inverseT * (mid[1] - start[1]) + 2 * t * (end[1] - mid[1]),
                                    2 * inverseT * (mid[2] - start[2]) + 2 * t * (end[2] - mid[2])});
    normal = Transport(prevD, normal, tan);
    prevD = tan;
    const Vec3 binormal = vector3::Cross(tan, normal);
    const double radius = Mix(startRadius, endRadius, t);
    for (int j = 0; j <= sides; j++) {
      const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 radial = vector3::Add(vector3::Scale(normal, js::Cos(angle)), vector3::Scale(binormal, js::Sin(angle)));
      leaves.addVertex(vector3::AddS(point, radial, radius), radial, static_cast<double>(j) / sides, t, col, {wind[0], wind[1] * t, wind[2]}, ord, occlusion);
    }
  }
  for (int i = 0; i < segs; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t ringVertex = baseV + i * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
}

// a peltate blade (petioleInsertion > 0.32): its petiole, then the round pad on it
void PeltateMesh(LeafContext& leafContext, const Vec3& baseP, const Vec3& startDir, double len, double radPad, const Vec3& windW,
                 double ord, double colTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const double waterY = leafContext.waterY;
  const double occlusion = Clamp(leafContext.lightAt(baseP), 0.28, 1.0);
  Vec3 tip = vector3::AddS(baseP, startDir, len * js::Max(0.3, leafSettings.petioleRatio * 1.4));
  bool isFloat = false;
  // floatingLeafFraction: of an emergent plant's leaves, this share lie on the water
  const bool floats = leafSettings.buoyancy > 0.2 || (waterY > 0.02 && leafSettings.floatingLeafFraction > 0 && leafRNG.next() < leafSettings.floatingLeafFraction);
  if (waterY > 0.02 && floats) {
    const double x = baseP[0] + startDir[0] * len * 0.65;
    const double y = waterY + 0.008 + leafRNG.range(-0.004, 0.012);
    tip = {x, y, baseP[2] + startDir[2] * len * 0.65};
    isFloat = true;
  } else if (waterY > 0.02 && leafSettings.buoyancy <= 0.2 && leafContext.heightOf(tip) < waterY + 0.05 * len) {
    // Emergent (buoyancy low, as lotus): the petiole holds the blade above the water
    const double rise = waterY + len * leafRNG.range(0.05, 0.55) - leafContext.heightOf(tip);
    tip = vector3::AddS(tip, leafContext.upAxis, rise);
  }
  LeafTube(leaves, baseP, tip, 0.011, 0.008, color3::Scale(leafContext.baseLeafColor, 0.85), windW, ord, occlusion);

  // A peltate blade turns its face up (toward the sky) on the bend at the petiole's top
  const Vec3 padUp = isFloat                                           ? Vec3{0, 1, 0}
                     : (leafSettings.buoyancy <= 0.2 && waterY > 0.02) ? vector3::Norm(vector3::Add(vector3::Scale(startDir, 0.25), leafContext.upAxis))
                                                                       : vector3::Norm(vector3::Add(startDir, {0, 0.8, 0}));
  const Vec3 refX = InitNormal(padUp), refZ = vector3::Cross(padUp, refX);
  // Tessellation from the ruffle's frequency (8 samples a wave)
  const double rufCyc = !IsNull(leafSettings.marginRuffleCycles) ? js::Max(0, leafSettings.marginRuffleCycles) : 9;
  const bool fine = leafSettings.marginRuffle > 0.05;
  const int rings = fine ? 6 : 4;
  const int segs = fine ? static_cast<int>(js::Min(160, js::Max(20, js::Ceil(rufCyc * 8)))) : 20;
  const uint32_t stride = segs + 1, baseV = leaves.count;
  const Color cIn = color3::Scale(leafContext.baseLeafColor, colTint * 0.92), cOut = color3::Scale(leafContext.baseLeafColor, colTint * 1.10);
  const double notchAz = leafRNG.range(0, js::PI * 2);

  for (int ring = 0; ring <= rings; ring++) {
    const double ringFraction = static_cast<double>(ring) / rings;
    for (int j = 0; j <= segs; j++) {
      const double frac = static_cast<double>(j) / segs;
      // padSinusDeg: the V-notch (sinus) cut to the petiole; null: a fixed narrow notch
      const double sin2 = !IsNull(leafSettings.padSinusDeg) ? Deg2rad(Clamp(leafSettings.padSinusDeg, 0, 120)) * 0.5 : 0.08;
      const double angle = notchAz + Mix(sin2, js::PI * 2 - sin2, frac);
      const Vec3 dirR = vector3::Add(vector3::Scale(refX, js::Cos(angle)), vector3::Scale(refZ, js::Sin(angle)));
      const double ruf = leafSettings.marginRuffle * radPad * 0.16 * (ringFraction * ringFraction) * js::Sin(angle * rufCyc);
      const double cup = leafSettings.laminaCamber * radPad * 0.25 * (ringFraction * ringFraction);
      Vec3 point = vector3::Add(vector3::AddS(tip, dirR, ringFraction * radPad), vector3::Scale(padUp, cup + ruf));
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const Vec3 normal = vector3::Norm(vector3::Lerp(vector3::Add(padUp, vector3::Scale(dirR, -leafSettings.laminaCamber * 0.4 * ringFraction)), {0, 1, 0}, leafSettings.normalBias));
      Color col = color3::Lerp(cIn, cOut, ringFraction);
      if (leafSettings.variegation > 0.02 && ringFraction > 0.72) col = color3::Lerp(col, leafContext.variegationColor, leafSettings.variegation * (ringFraction - 0.72) * 3.2);
      leaves.addVertex(point, normal, frac, ringFraction, col, {windW[0] * (isFloat ? 0.15 : 1), windW[1] * (isFloat ? 0.2 : 1), windW[2]}, ord, occlusion);
    }
  }
  for (int ring = 0; ring < rings; ring++)
    for (int j = 0; j < segs; j++) {
      const uint32_t ringVertex = baseV + ring * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
    }
  if (leafContext.counted) leafContext.counted();
}

// Sheaths: a sleeve round an axis
void SleeveMesh(MeshBuffer& leaves, const Vec3& pos, const Vec3& dir, const Vec3& nrm, double startRadius, double endRadius, double len, double azimuth,
                double arc, const Color& col, const Vec3& wind, double ord, double occlusion, double grad0, double grad1) {
  const int rings = 5;
  const int segs = static_cast<int>(js::Max(6, js::Ceil(16 * arc / (js::PI * 2))));
  const uint32_t stride = segs + 1, baseV = leaves.count;
  for (int i = 0; i <= rings; i++) {
    const double t = static_cast<double>(i) / rings, radius = Mix(startRadius, endRadius, t * t);
    const Color color = color3::Scale(col, Mix(grad0, grad1, t));
    const Vec3 ctr = vector3::AddS(pos, dir, len * t);
    for (int j = 0; j <= segs; j++) {
      const double angle = azimuth + (static_cast<double>(j) / segs - 0.5) * arc;
      const Vec3 rad = vector3::RotAxis(nrm, dir, angle);
      leaves.addVertex(vector3::AddS(ctr, rad, radius), rad, static_cast<double>(j) / segs, t, color, {wind[0], Clamp(wind[1] + t * 0.2, 0, 1), wind[2]},
                       ord, occlusion);
    }
  }
  for (int i = 0; i < rings; i++)
    for (int j = 0; j < segs; j++) {
      const uint32_t ringVertex = baseV + i * stride + j, nextRingVertex = ringVertex + stride;
      leaves.quad(ringVertex, nextRingVertex, ringVertex + 1, nextRingVertex + 1);
    }
}

// A crown leaf's sheath (leafSheathLength): down the stem from the crown for sl, following
// stemNodes (its curve and girth), wrapping 1.7 pi round it at az.
void SheathMesh(MeshBuffer& leaves, const std::vector<NodeFrame>& stemNodes, double sheathLength, double girthScale, double azimuth, const Color& col) {
  double left = sheathLength;
  const int nodeCount = static_cast<int>(stemNodes.size());
  for (int j = nodeCount - 1; j > 0 && left > 1e-4; j--) {
    const NodeFrame& upperNode = stemNodes[j];
    const NodeFrame& lowerNode = stemNodes[j - 1];
    const double seg = vector3::Len(vector3::Sub(upperNode.position, lowerNode.position));
    if (seg < 1e-6) continue;
    const double use = js::Min(seg, left), coverStart = 1 - use / seg; // the part of this internode it covers
    const Vec3 base = vector3::Lerp(lowerNode.position, upperNode.position, coverStart), direction = vector3::Norm(vector3::Sub(upperNode.position, lowerNode.position));
    const double startRadius = Mix(lowerNode.radius, upperNode.radius, coverStart) * girthScale, endRadius = upperNode.radius * girthScale * (j == nodeCount - 1 ? 1.12 : 1);
    const double upperShade = Mix(1.08, 0.9, (left - use * 0) / sheathLength), lowerShade = Mix(1.08, 0.9, (left - use) / sheathLength);
    SleeveMesh(leaves, base, direction, upperNode.normal, startRadius, endRadius, use, azimuth, js::PI * 1.7, col, upperNode.wind, 1, upperNode.occlusion, lowerShade, upperShade);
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
  double x, u, halfWidth;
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
} // namespace

void BladeMesh(LeafContext& leafContext, const Vec3& baseP, const Vec3& startDir, const Vec3& sideHint, double len, double maxHalfW,
               double archAmt, double camberAmt, double ruffleAmt, double petRatio, const Vec3& windW, double ord,
               double colTint) {
  if (leafContext.bladeLengthMax) *leafContext.bladeLengthMax = js::Max(*leafContext.bladeLengthMax, len);
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRandom;
  MeshBuffer& leaves = *leafContext.leaves;
  const int bladeLod = leafContext.bladeLod;
  const double vernCoil = leafContext.vernationCoil, peakPow = leafContext.peakPow, waterY = leafContext.waterY;
  if (leafSettings.petioleInsertion > 0.32 && leafSettings.leafComplexity == LeafComplexity::Simple) {
    PeltateMesh(leafContext, baseP, startDir, len, maxHalfW * 0.58, windW, ord, colTint);
    return;
  }
  // furl: a leaf still rolled up, a tight tube tapering to a point; wilt: a dead leaf
  // collapsing, folded shut along its midrib and shrunk across
  const double furl = Clamp(js::OrElse(leafContext.furl, 0), 0, 1), wilt = Clamp(js::OrElse(leafContext.wilt, 0), 0, 1);
  if (wilt > 0) maxHalfW *= 1 - 0.55 * wilt;
  const double vFoldUse = wilt > 0 ? Mix(leafContext.vFoldAngle, 1.35, wilt) : leafContext.vFoldAngle;
  const double closure = furl > 0 ? js::Max(Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1), 0.97) : Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1);
  const double thick = js::Max(0, js::OrElse(leafSettings.laminaThickness, 0));
  const bool isTubular = closure > 0.12;
  const bool isVolumetric = thick > 0.002 && !isTubular;
  // Rows along the blade: enough for its bending, and from the margin's own frequencies
  const double rufCyc = !IsNull(leafSettings.marginRuffleCycles) ? js::Max(0, leafSettings.marginRuffleCycles) : 22 / (js::PI * 2);
  const double teeth = !IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10;
  const int nTears = isTubular || isVolumetric || bladeLod > 0 ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.laminaTears, 0))));
  // A parametric organ takes the rows of its curliest age (coilRows), the same at every age.
  double segsD = (ruffleAmt > 0.08 || js::Abs(archAmt) > 0.7 || js::Max(vernCoil, js::OrElse(leafContext.coilRows, 0)) > 0.2 ||
                  leafSettings.marginSerration > 0.05 || isTubular)
                     ? 10
                     : 6;
  if (ruffleAmt > 0.05) segsD = js::Max(segsD, js::Ceil(rufCyc * 8));
  if (leafSettings.marginSerration > 0.01) segsD = js::Max(segsD, js::Ceil(teeth * 4 / js::Max(0.05, 1 - petRatio)));
  if (leafSettings.laminaApexShape > 0.05 || leafSettings.laminaBaseShape > 0.05) segsD = js::Max(segsD, 12);
  const int lobes = isTubular ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0))));
  if (lobes > 0) segsD = js::Max(segsD, js::Ceil(lobes * 6 / js::Max(0.05, 1 - petRatio)));
  if (nTears > 0) segsD = js::Max(segsD, js::Ceil((nTears + 1) * 3 / js::Max(0.05, 1 - petRatio)));
  // Fenestration (laminaHoles a side): holes are grid cells left out
  const int nHoles = isTubular || isVolumetric || bladeLod > 0 ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.laminaHoles, 0))));
  if (nHoles > 0) segsD = js::Max(segsD, js::Ceil(nHoles * 9 / js::Max(0.05, 1 - petRatio)));
  segsD = js::Min({96, bladeLod > 0 ? js::Max(2, BLADE_LOD_ROWS[bladeLod]) : 96, segsD});
  const int segs = static_cast<int>(segsD);
  // (the coarsest level a kite: two rows, the margins only, no midrib: two triangles)
  const int cols = isTubular ? 9 : nHoles > 0  ? 25
                               : nTears > 0    ? 9
                               : bladeLod >= 4 ? 2
                               : bladeLod >= 2 ? 3
                                               : ((camberAmt != 0 || ruffleAmt > 0.05 || isVolumetric) ? 5 : 3);
  const double halfC = (cols - 1) / 2.0;
  const double segmentFraction = 1.0 / segs, segmentLength = len * segmentFraction;
  Vec3 position = baseP, direction = vector3::Norm(startDir);
  // up is the blade's upper (adaxial) face; a positive arch bends the tip away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, direction)), -1);
  if (vector3::Len(side) < 1e-4) side = InitNormal(direction);
  Vec3 upward = vector3::Norm(vector3::Cross(side, direction));

  const uint32_t baseV = leaves.count;
  const double occlusion = Clamp(leafContext.lightAt(baseP), 0.22, 1.0);
  const Color col0 = color3::Scale(leafContext.baseLeafColor, colTint * 0.88);
  const Color col1 = color3::Scale(leafContext.baseLeafColor, colTint * 1.12);
  const double rufflePhase = leafRNG.range(0, js::PI * 2);
  if (leafContext.onBlade) leafContext.onBlade(rufflePhase, segs, cols);
  const double phiMax = Mix(0.01, js::PI, closure);
  std::vector<std::vector<RowPoint>> rows;
  std::vector<TearRow> tearRows;
  std::vector<TubeRow> tubeRows;
  // petioleThickness (x leaf length): the petiole drawn as a round stalk this thick
  const bool petTube = !isTubular && !isVolumetric && petRatio > 0.01 && leafSettings.petioleThickness > 0;
  std::vector<PetioleCentre> petC;
  auto inPet = [&](int row) { return petTube && (row + 1) * segmentFraction <= petRatio + 1e-9; };
  std::vector<Vec3> midPts; // the midline, row by row (the midrib runs along it)
  const double midR = !isTubular && leafSettings.midribRadius > 0 ? leafSettings.midribRadius * len : 0;

  for (int row = 0; row <= segs; row++) {
    const double u = row * segmentFraction;
    double halfWidth = NAN, bladeU = 0;
    if (u < petRatio && petRatio > 0.01) {
      halfWidth = js::Max(0.0015, maxHalfW * 0.045); // the petiole: ~1.5 cm across on a 45 cm leaf
    } else {
      bladeU = Clamp((u - petRatio) / js::Max(0.05, 1 - petRatio), 0, 1);
      double env = isTubular && closure > 0.72 && !(furl != 0)
                       ? Mix(0.24, 1.0, js::Sin(js::Pow(bladeU, peakPow) * js::PI * 0.78))
                       : js::Sin(js::Pow(bladeU, peakPow) * js::PI);
      // Outline: laminaApexShape / laminaBaseShape 0 taper to a point, 1 round off bluntly
      if (!isTubular) {
        const double warpedU = js::Pow(bladeU, peakPow), endShape = warpedU > 0.5 ? leafSettings.laminaApexShape : leafSettings.laminaBaseShape;
        if (endShape > 0.001) env = env > 1e-9 ? js::Pow(env, 1 - 0.85 * Clamp(endShape, 0, 1)) : 0;
      }
      halfWidth = maxHalfW * env;
      // Lobed margin: marginLobes rounded lobes a side
      if (lobes > 0) {
        const double lobeWave = js::Abs(js::Sin(js::PI * lobes * bladeU));
        halfWidth *= 1 - Clamp(leafSettings.marginLobeDepth, 0, 0.95) * js::Pow(1 - lobeWave, 2.2);
      }
      if (leafSettings.marginSerration > 0.01) {
        halfWidth *= 1 + leafSettings.marginSerration * js::Pow(js::Abs(js::Sin(bladeU * js::PI * teeth)), 2.6) * js::Sin(bladeU * js::PI);
      }
    }

    const Color cRow = color3::Lerp(col0, col1, u);
    if (petTube && u <= petRatio + segmentFraction) petC.push_back({position, side, upward, u});
    std::vector<RowPoint> rowPts;
    if (midR > 0) midPts.push_back(vector3::AddS(position, upward, -0.35 * midR));
    // (a furled leaf is rolled several turns: its tube is narrower than one turn's)
    const double furlR = 1 / (1 + 2.2 * furl);
    if (isTubular) tubeRows.push_back({position, direction, side, upward, js::Max(0.003, halfWidth / phiMax * furlR), u});
    for (int column = 0; column < cols; column++) {
      const double x = (column - halfC) / halfC;
      const double absoluteX = js::Abs(x);
      Vec3 point, rawN;
      if (isTubular) {
        const double arcR = js::Max(0.003, halfWidth / phiMax * furlR);
        const double phi = x * phiMax;
        const double lipFlare = (closure > 0.7 && row == segs && !(furl != 0)) ? 1.14 : 1.0;
        const double sideOffset = js::Sin(phi) * arcR * lipFlare;
        const double upOffset = (1 - js::Cos(phi)) * arcR * lipFlare;
        point = vector3::Add(vector3::AddS(position, side, sideOffset), vector3::Scale(upward, upOffset));
        rawN = vector3::Norm(vector3::Add(vector3::Scale(side, js::Sin(phi)), vector3::Scale(upward, -js::Cos(phi))));
      } else {
        const double vLift = js::Sin(vFoldUse) * halfWidth * absoluteX;
        const double cupLift = camberAmt * halfWidth * 0.55 * (x * x);
        const double ruf = ruffleAmt * halfWidth * 0.34 * (x * x) * js::Pow(u, 0.7) * js::Sin(u * 22 + rufflePhase + x * 1.6);
        point = vector3::Add(vector3::AddS(position, side, x * halfWidth * js::Cos(vFoldUse)), vector3::Scale(upward, vLift + cupLift + ruf));
        rawN = vector3::Norm(vector3::Add(upward, vector3::Scale(side, -x * (js::Sin(vFoldUse) + camberAmt * 0.5))));
      }
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const Vec3 normal = vector3::Norm(vector3::Lerp(rawN, {0, 1, 0}, isTubular ? leafSettings.normalBias * 0.25 : leafSettings.normalBias));
      Color cVert = cRow;
      if (leafSettings.variegation > 0.01) {
        const double varMask = isTubular ? Clamp((u - 0.65) * 3.0, 0, 1) : Clamp((absoluteX - 0.52) * 2.2, 0, 1);
        cVert = color3::Lerp(cVert, isTubular ? leafContext.abaxialColor : leafContext.variegationColor, leafSettings.variegation * varMask);
      }
      if (nTears > 0 || nHoles > 0)
        tearRows.push_back({point, normal, x, u, halfWidth, upward, cVert});
      else
        leaves.addVertex(point, normal, column / static_cast<double>(cols - 1), u, cVert, WindU(windW, u), ord, occlusion);
      if (isVolumetric) rowPts.push_back({point, x, u, bladeU, upward, side});
    }
    if (isVolumetric) rows.push_back(std::move(rowPts));

    if (row == segs) break;
    // laminaBendDeg: the blade sets off from the petiole's top bent down by this angle
    if (Truthy(leafSettings.laminaBendDeg) && petRatio > 0.01 && u < petRatio && (row + 1) * segmentFraction >= petRatio) {
      const double bendAngle = Deg2rad(leafSettings.laminaBendDeg);
      direction = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(bendAngle)), vector3::Scale(upward, -js::Sin(bendAngle))));
      side = vector3::Norm(vector3::Perp(side, direction));
      upward = vector3::Norm(vector3::Cross(side, direction));
    }
    const double intrinsicBend = (archAmt + vernCoil * js::Pow(u, 1.5)) * segmentFraction;
    const double gravBend = leafContext.gravityScale * leafSettings.sag * 0.42 * segmentLength;
    Vec3 fBend = vector3::Add(vector3::Scale(upward, -intrinsicBend), vector3::Scale(vector3::Perp(leafContext.gravityDirection, direction), gravBend));
    if (waterY > 0.02 && position[1] < waterY) {
      fBend = vector3::Add(fBend, vector3::Scale(vector3::Perp({0, 1, 0}, direction), leafContext.gravityScale * leafSettings.buoyancy * 1.2 * segmentLength));
    }
    const double bendMagnitude = vector3::Len(fBend);
    if (bendMagnitude > 1e-5) {
      const double ang = js::Min(0.62, bendMagnitude);
      const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(direction, js::Cos(ang)), vector3::Scale(vector3::Scale(fBend, 1 / bendMagnitude), js::Sin(ang))));
      side = vector3::Norm(vector3::Perp(side, nextD));
      upward = vector3::Norm(vector3::Cross(side, nextD));
      direction = nextD;
    }
    position = vector3::AddS(position, direction, segmentLength);
    // A blade that reaches the ground lies along it instead of passing through
    if (leafContext.heightOf(position) < leafContext.leafFloor) {
      position = leafContext.liftTo(position, leafContext.leafFloor);
      if (vector3::Dot(direction, leafContext.upAxis) < 0) {
        direction = leafContext.alongSubstrate(direction, 0);
        side = vector3::Norm(vector3::Perp(side, direction));
        upward = vector3::Norm(vector3::Cross(side, direction));
      }
    }
  }

  // pitcherMouthSlope (x mouth diameter): the mouth cut obliquely
  const double slopeCut = isTubular && closure > 0.7 && leafSettings.pitcherMouthSlope > 0 && tubeRows.size() > 1
                              ? 2 * tubeRows.back().radius * 1.14 * Clamp(leafSettings.pitcherMouthSlope, 0, 1.5)
                              : 0;
  const double slopeFade = js::Min(2 * slopeCut, 0.8 * segs * segmentLength);
  auto mouthBack = [&](int row, double weight) { return slopeCut > 0 ? weight * slopeCut * js::Max(0, 1 - (segs - row) * segmentLength / slopeFade) : 0; };
  if (slopeCut > 0 && nTears == 0 && nHoles == 0) {
    for (int row = 0; row <= segs; row++)
      for (int column = 0; column < cols; column++) {
        const double phi = ((column - halfC) / halfC) * phiMax, back = mouthBack(row, (1 - js::Cos(phi)) / 2);
        if (back <= 0) continue;
        const size_t k = (static_cast<size_t>(baseV) + row * cols + column) * 3;
        const Vec3& rowDirection = tubeRows[row].direction;
        leaves.positions[k] -= rowDirection[0] * back;
        leaves.positions[k + 1] -= rowDirection[1] * back;
        leaves.positions[k + 2] -= rowDirection[2] * back;
      }
  }

  // Fenestration: grid cells left out, holes centred laminaHolePosition of the way from
  // midrib to margin, spaced evenly along the blade's middle 12-90%
  const double hSize = Clamp(leafSettings.laminaHoleSize, 0.05, 0.95);
  auto inHole = [&](int row, int column) {
    if (nHoles == 0) return false;
    const double bladeU = ((row + 0.5) * segmentFraction - petRatio) / js::Max(0.05, 1 - petRatio);
    if (bladeU < 0.12 || bladeU > 0.9) return false;
    const double x = js::Abs((column + 0.5 - halfC) / halfC);
    const double holeCoordinate = (bladeU - 0.12) / 0.78 * nHoles, k = js::Min(nHoles - 1, js::Floor(holeCoordinate));
    const double alongOffset = (holeCoordinate - (k + 0.5)) / (0.5 * hSize), acrossOffset = (x - Clamp(leafSettings.laminaHolePosition, 0.1, 0.9)) / (0.22 * hSize);
    return alongOffset * alongOffset + acrossOffset * acrossOffset < 1;
  };
  if (nHoles > 0) {
    // Round the holes: a vertex of the kept blade lying inside a hole's ellipse moves out
    // onto its edge (its position read bilinearly off the unmoved grid)
    const double holePosition = Clamp(leafSettings.laminaHolePosition, 0.1, 0.9), alongRadius = 0.5 * hSize * 0.78 / nHoles, acrossRadius = 0.22 * hSize;
    std::vector<Vec3> pts0;
    pts0.reserve(tearRows.size());
    for (const auto& tearRow : tearRows) pts0.push_back(tearRow.point);
    auto sampleGrid = [&](double rowPosition, double columnPosition) {
      const int baseRow = static_cast<int>(Clamp(js::Floor(rowPosition), 0, segs - 1)), baseColumn = static_cast<int>(Clamp(js::Floor(columnPosition), 0, cols - 2));
      const double rowBlend = Clamp(rowPosition - baseRow, 0, 1), columnBlend = Clamp(columnPosition - baseColumn, 0, 1);
      auto gridPoint = [&](int rowOffset, int columnOffset) -> const Vec3& { return pts0[(baseRow + rowOffset) * cols + baseColumn + columnOffset]; };
      return vector3::Lerp(vector3::Lerp(gridPoint(0, 0), gridPoint(0, 1), columnBlend), vector3::Lerp(gridPoint(1, 0), gridPoint(1, 1), columnBlend), rowBlend);
    };
    static constexpr int ADJACENT_CELLS[4][2] = {{-1, -1}, {-1, 0}, {0, -1}, {0, 0}};
    for (int row = 0; row <= segs; row++)
      for (int column = 0; column < cols; column++) {
        bool used = false;
        for (const auto& offset : ADJACENT_CELLS) {
          const int rowOffset = offset[0], columnOffset = offset[1];
          if (row + rowOffset >= 0 && row + rowOffset < segs && column + columnOffset >= 0 && column + columnOffset < cols - 1 && !inHole(row + rowOffset, column + columnOffset)) {
            used = true;
            break;
          }
        }
        if (!used) continue;
        const double bladeU = (row * segmentFraction - petRatio) / js::Max(0.05, 1 - petRatio), x = (column - halfC) / halfC;
        const double holeCoordinate = (bladeU - 0.12) / 0.78 * nHoles, k = Clamp(js::Floor(holeCoordinate), 0, nHoles - 1);
        const double luC = 0.12 + (k + 0.5) * 0.78 / nHoles, sideSign = x < 0 ? -1 : 1;
        const double alongOffset = (bladeU - luC) / alongRadius, acrossOffset = (js::Abs(x) - holePosition) / acrossRadius, ellipseDistance = js::Hypot(alongOffset, acrossOffset);
        if (ellipseDistance >= 1 || ellipseDistance < 1e-3) continue;
        const double lu2 = luC + (bladeU - luC) / ellipseDistance, movedX = sideSign * (holePosition + (js::Abs(x) - holePosition) / ellipseDistance);
        tearRows[row * cols + column].point = sampleGrid((lu2 * js::Max(0.05, 1 - petRatio) + petRatio) / segmentFraction, movedX * halfC + halfC);
      }
  }
  if (nTears > 0) {
    // Tears along the veins: the lamina between two tears is its own strip, each strip's
    // margin drooping by its own amount (laminaTearDroop), so the tears open. A vertex is
    // emitted once per strip that uses it.
    const int firstTearRow = static_cast<int>(js::Min(segs - 1, js::Ceil(petRatio * segs) + 1));
    std::vector<int> tearAt[2];
    const double phaseK = js::Floor(rufflePhase * 1e4);
    for (int bladeHalf = 0; bladeHalf < 2; bladeHalf++)
      for (int k = 0; k < nTears; k++) {
        const double tearFraction = (k + 0.5 + 0.6 * (Hash32(bladeHalf, k, phaseK) / 4294967296.0 - 0.5)) / nTears;
        tearAt[bladeHalf].push_back(static_cast<int>(js::Min(segs - 1, firstTearRow + js::Round(tearFraction * (segs - 1 - firstTearRow)))));
      }
    const double depth = Clamp(leafSettings.laminaTearDepth, 0.05, 1), droop = leafSettings.laminaTearDroop, gap = Clamp(js::OrElse(leafSettings.laminaTearGap, 0), 0, 0.9);
    auto stripOf = [&](int bladeHalf, int row) {
      int stripIndex = 0;
      for (const int tear : tearAt[bladeHalf]) stripIndex += tear <= row ? 1 : 0;
      return stripIndex;
    };
    std::map<int64_t, uint32_t> cache;
    auto vtx = [&](int row, int column, int bladeHalf, int k) -> uint32_t {
      const TearRow& tearRow = tearRows[row * cols + column];
      const double marginWeight = Clamp((js::Abs(tearRow.x) - (1 - depth)) / js::Max(1e-3, depth), 0, 1);
      const int64_t key = marginWeight > 0 ? (static_cast<int64_t>(row) * cols + column) * 64 + bladeHalf * 32 + k : (static_cast<int64_t>(row) * cols + column) * 64 + 63;
      const auto cached = cache.find(key);
      if (cached != cache.end()) return cached->second;
      const double droopAmount = marginWeight > 0 ? droop * (0.35 + 0.65 * (Hash32(bladeHalf, k, 77, phaseK) / 4294967296.0)) : 0;
      Vec3 point = vector3::AddS(tearRow.point, tearRow.upward, -droopAmount * tearRow.halfWidth * marginWeight * marginWeight);
      // laminaTearGap: each strip narrows toward the margin, drawn in toward its own middle
      if (gap > 0 && marginWeight > 0) {
        const double stripStart = k > 0 ? tearAt[bladeHalf][k - 1] : 0, stripEnd = k < nTears ? tearAt[bladeHalf][k] : segs, stripMiddle = (stripStart + stripEnd) / 2;
        if ((row < stripMiddle && k > 0) || (row > stripMiddle && k < nTears)) {
          const int lowerRow = static_cast<int>(js::Floor(stripMiddle)), upperRow = static_cast<int>(js::Min(segs, lowerRow + 1));
          const Vec3 middlePoint = vector3::Lerp(tearRows[lowerRow * cols + column].point, tearRows[upperRow * cols + column].point, stripMiddle - lowerRow);
          point = vector3::Lerp(point, vector3::AddS(middlePoint, tearRow.upward, -droopAmount * tearRow.halfWidth * marginWeight * marginWeight), gap * marginWeight);
        }
      }
      if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
      const uint32_t id = leaves.count;
      leaves.addVertex(point, tearRow.normal, column / static_cast<double>(cols - 1), tearRow.u, tearRow.color, WindU(windW, tearRow.u), ord, occlusion);
      cache[key] = id;
      return id;
    };
    for (int row = 0; row < segs; row++) {
      for (int column = 0; column < cols - 1; column++) {
        if (inHole(row, column) || inPet(row)) continue;
        const int bladeHalf = column < halfC ? 0 : 1, k = stripOf(bladeHalf, row);
        // (the four corners in order: each may emit a vertex)
        const uint32_t lowerLeft = vtx(row, column, bladeHalf, k), lowerRight = vtx(row, column + 1, bladeHalf, k), upperLeft = vtx(row + 1, column, bladeHalf, k), upperRight = vtx(row + 1, column + 1, bladeHalf, k);
        leaves.quad(lowerLeft, lowerRight, upperLeft, upperRight);
      }
    }
  } else {
    const uint32_t gridBase = nHoles > 0 ? leaves.count : baseV;
    if (nHoles > 0)
      for (size_t i = 0; i < tearRows.size(); i++) {
        const TearRow& tearRow = tearRows[i];
        leaves.addVertex(tearRow.point, tearRow.normal, static_cast<double>(i % cols) / (cols - 1), tearRow.u, tearRow.color, WindU(windW, tearRow.u), ord, occlusion);
      }
    for (int row = 0; row < segs; row++) {
      for (int column = 0; column < cols - 1; column++) {
        if (inHole(row, column) || inPet(row)) continue;
        const uint32_t rowVertex = gridBase + row * cols + column, nextRowVertex = rowVertex + cols;
        leaves.quad(rowVertex, rowVertex + 1, nextRowVertex, nextRowVertex + 1);
      }
    }
  }

  if (petTube && petC.size() > 1) {
    const uint32_t petioleBase = leaves.count;
    const int sides = 6;
    const Color pcol = color3::Scale(leafContext.baseLeafColor, colTint * 0.85);
    for (const PetioleCentre& petioleCentre : petC) {
      const double radius = 0.5 * leafSettings.petioleThickness * len * Mix(1.15, 0.85, Clamp(petioleCentre.u / petRatio, 0, 1));
      for (int j = 0; j <= sides; j++) {
        const double angle = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 radial = vector3::Add(vector3::Scale(petioleCentre.side, js::Cos(angle)), vector3::Scale(petioleCentre.upward, js::Sin(angle)));
        Vec3 point = vector3::AddS(petioleCentre.position, radial, radius);
        if (leafContext.heightOf(point) < leafContext.leafFloor) point = leafContext.liftTo(point, leafContext.leafFloor);
        leaves.addVertex(point, radial, static_cast<double>(j) / sides, petioleCentre.u, pcol, WindU(windW, petioleCentre.u), ord, occlusion);
      }
    }
    for (size_t i = 0; i + 1 < petC.size(); i++)
      for (int j = 0; j < sides; j++) {
        const uint32_t ringVertex = petioleBase + i * (sides + 1) + j, nextRingVertex = ringVertex + sides + 1;
        leaves.quad(ringVertex, ringVertex + 1, nextRingVertex, nextRingVertex + 1);
      }
  }
  // midribRadius (x leaf length): the midrib as a raised ridge along the midline
  if (midR > 0 && midPts.size() > 2) {
    const size_t from = petTube ? (petC.size() > 1 ? petC.size() - 1 : 0) : 0;
    const std::vector<Vec3> pts(midPts.begin() + static_cast<std::ptrdiff_t>(js::Min(static_cast<double>(from), static_cast<double>(midPts.size()))), midPts.end());
    const double midribRadius = midR;
    const Color midribColor = HasStr(leafSettings.midribColor) ? color3::Scale(Color(HexRgb(leafSettings.midribColor.view())), colTint)
                                                               : color3::Lerp(color3::Scale(leafContext.baseLeafColor, colTint), Color(LinRgb(0.9, 0.92, 0.62)), 0.45);
    PolyTube(leaves, pts, midribRadius, midribRadius * 0.12, midribColor, {windW[0], Clamp(windW[1] + 0.25, 0, 1), windW[2]}, ord, occlusion);
  }

  // Pitcher parts on a closed tube (laminaClosure > 0.7)
  if (isTubular && closure > 0.7 && tubeRows.size() > 1) {
    const Color lipC = color3::Lerp(leafContext.abaxialColor, col1, 0.25), hoodC = color3::Lerp(col1, leafContext.abaxialColor, leafSettings.variegation);
    const TubeRow& mouth = tubeRows.back();
    const double mouthRadius = mouth.radius * 1.14;
    const Vec3 mouthCentre = vector3::AddS(mouth.position, mouth.upward, mouthRadius); // the mouth's centre
    const int nRows = static_cast<int>(tubeRows.size());
    // pitcherWing (x tube radius): a fin (ala) along the fused adaxial line
    if (leafSettings.pitcherWing > 0) {
      const uint32_t wingBase = leaves.count;
      for (int row = 0; row < nRows; row++) {
        const TubeRow& tubeRow = tubeRows[row];
        const Vec3 seam = vector3::AddS(vector3::AddS(tubeRow.position, tubeRow.upward, 2 * tubeRow.radius), tubeRow.direction, -mouthBack(row, 1));
        double wingWidth = tubeRow.radius * leafSettings.pitcherWing * js::Sin(js::Min(1, tubeRow.u * 1.15) * js::PI * 0.95);
        if (wingWidth < 1e-5) wingWidth = 0; // closed exactly (a sliver would survive the zero-area drop)
        const Vec3 wingNormal = tubeRow.side;
        leaves.addVertex(seam, wingNormal, 0, tubeRow.u, col0, WindU(windW, tubeRow.u), ord, occlusion);
        leaves.addVertex(vector3::AddS(seam, tubeRow.upward, wingWidth), wingNormal, 1, tubeRow.u, col1, WindU(windW, tubeRow.u), ord, occlusion);
      }
      for (int i = 0; i < nRows - 1; i++) leaves.quad(wingBase + 2 * i, wingBase + 2 * i + 1, wingBase + 2 * i + 2, wingBase + 2 * i + 3);
    }
    // pitcherLip (x mouth radius): the peristome, a rolled rim round the mouth
    if (leafSettings.pitcherLip > 0) {
      std::vector<Vec3> ring;
      for (int j = 0; j <= 16; j++) {
        const double angle = (j / 16.0) * js::PI * 2;
        ring.push_back(vector3::AddS(vector3::Add(mouthCentre, vector3::Add(vector3::Scale(mouth.side, js::Sin(angle) * mouthRadius), vector3::Scale(mouth.upward, -js::Cos(angle) * mouthRadius))),
                                     mouth.direction, -mouthBack(nRows - 1, (1 - js::Cos(angle)) / 2)));
      }
      const double lipRadius = mouthRadius * leafSettings.pitcherLip;
      PolyTube(leaves, ring, lipRadius, lipRadius, lipC, {windW[0], Clamp(windW[1] + 0.5, 0, 1), windW[2]}, ord, occlusion, false);
    }
    // pitcherHood (x mouth diameter): an erect, rounded lid on the abaxial side of the mouth
    if (leafSettings.pitcherHood > 0) {
      const double hoodLength = 2 * mouthRadius * leafSettings.pitcherHood, hoodWidth = mouthRadius * 1.15;
      const Vec3 hoodDirection = vector3::Norm(vector3::AddS(mouth.direction, mouth.upward, 0.25)), hoodSide = mouth.side, hoodUpward = vector3::Norm(vector3::Cross(hoodSide, hoodDirection));
      const Vec3 base = mouth.position;
      const int hRows = 6, hCols = 7;
      const uint32_t hoodBase = leaves.count;
      for (int i = 0; i <= hRows; i++) {
        const double t = static_cast<double>(i) / hRows;
        const double widthProfile = js::Sin(js::PI * (0.32 + 0.68 * t)), halfWidth = widthProfile > 1e-6 ? hoodWidth * js::Pow(widthProfile, 0.6) : 0;
        for (int j = 0; j < hCols; j++) {
          const double x = (static_cast<double>(j) / (hCols - 1)) * 2 - 1;
          const Vec3 point = vector3::Add(vector3::AddS(base, hoodDirection, hoodLength * t), vector3::Add(vector3::Scale(hoodSide, x * halfWidth), vector3::Scale(hoodUpward, x * x * halfWidth * 0.35 + t * t * hoodLength * 0.15)));
          leaves.addVertex(point, hoodUpward, static_cast<double>(j) / (hCols - 1), t,
                           color3::Lerp(hoodC, leafContext.abaxialColor, 0.8 * js::Pow(js::Abs(js::Sin(x * 7 + t * 3)), 6)),
                           {windW[0], Clamp(windW[1] + 0.5, 0, 1), windW[2]}, ord, occlusion);
        }
      }
      for (int i = 0; i < hRows; i++)
        for (int j = 0; j < hCols - 1; j++) {
          const uint32_t rowVertex = hoodBase + i * hCols + j;
          leaves.quad(rowVertex, rowVertex + 1, rowVertex + hCols, rowVertex + hCols + 1);
        }
    }
  }

  // Closed plump abaxial (underside) shell for volumetric succulent blades
  if (isVolumetric) {
    const uint32_t botV = leaves.count;
    for (int row = 0; row <= segs; row++) {
      const std::vector<RowPoint>& rRow = rows[row];
      for (int column = 0; column < cols; column++) {
        const RowPoint& rowPoint = rRow[column];
        const double depth = thick * js::Sin(js::Pow(rowPoint.bladeU, 0.55) * js::PI) * (1 - rowPoint.x * rowPoint.x);
        Vec3 bPt = vector3::AddS(rowPoint.point, rowPoint.upward, -depth);
        if (leafContext.heightOf(bPt) < leafContext.leafFloor) bPt = leafContext.liftTo(bPt, leafContext.leafFloor);
        const Vec3 bottomNormal = vector3::Norm(vector3::Add(vector3::Scale(rowPoint.upward, -1), vector3::Scale(rowPoint.side, rowPoint.x * 0.75)));
        leaves.addVertex(bPt, bottomNormal, column / static_cast<double>(cols - 1), rowPoint.u, color3::Scale(leafContext.abaxialColor, colTint), WindU(windW, rowPoint.u), ord, occlusion * 0.85);
      }
    }
    for (int row = 0; row < segs; row++)
      for (int column = 0; column < cols - 1; column++) {
        const uint32_t rowVertex = botV + row * cols + column, nextRowVertex = rowVertex + cols;
        leaves.quad(rowVertex, nextRowVertex, rowVertex + 1, nextRowVertex + 1);
      }
  }
  if (leafContext.counted) leafContext.counted();
}

// A tendril from p0 on its node's stem (radial out from it, nodeDirection along it): a short arc, then
// coils; a support within reach is grasped. nodeR, the stem's radius, caps its girth.
void TendrilMesh(MeshBuffer& buf, const TendrilScene& scene, Vec3 start, const Vec3& rad, const Vec3& ndDir, double tendrilLength, double coilsP,
                 double nodeR, const Color& col, const Vec3& wind, double ord, double occlusion) {
  Vec3 direction = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.8), vector3::Scale(ndDir, 0.6)));
  double reach = tendrilLength * 0.55;
  bool grasp = false;
  // Near the ground (a creeping vine) a tendril reaches out over it, not into it
  if (start[1] < tendrilLength && direction[1] < 0.1) direction = vector3::Norm({direction[0], 0.1, direction[2]});
  static const std::optional<Support> NO_SUPPORT;
  const std::optional<Surface> surf = QuerySurface(start, scene.support ? *scene.support : NO_SUPPORT);
  if (surf && surf->distance > 0 && surf->distance < tendrilLength * 0.7) {
    const Vec3 toSupport = vector3::Sub(surf->closest, start);
    reach = vector3::Len(toSupport);
    direction = vector3::Norm(toSupport);
    grasp = true;
  }
  std::vector<Vec3> pts{start};
  const int arcSteps = 6;
  for (int k = 1; k <= arcSteps; k++) {
    // a slight arc, sagging toward gravity when free
    const double u = static_cast<double>(k) / arcSteps;
    const double sagV = grasp ? 0 : scene.gravityScale * 0.12 * reach * u * u;
    pts.push_back(vector3::AddS(vector3::AddS(start, direction, reach * u), scene.gravityDirection, sagV));
  }
  // Coil: a helix about the reach's end direction (or the support's surface)
  const Vec3 end = pts.back();
  const Vec3 axis = grasp ? vector3::Norm(vector3::Perp(scene.upAxis, surf->normal)) : direction;
  const Vec3 coilAxis = vector3::Len(axis) > 0.1 ? axis : InitNormal(direction);
  const Vec3 firstBasis = InitNormal(coilAxis), secondBasis = vector3::Cross(coilAxis, firstBasis);
  const double coils = js::Max(0.5, coilsP), coilRadius = grasp ? js::Max(0.004, tendrilLength * 0.025) : tendrilLength * 0.05;
  const double pitch = coilRadius * (grasp ? 0.9 : 0.6);
  const int coilSteps = static_cast<int>(js::Max(8, js::Ceil(coils * 10)));
  const Vec3 ctr = vector3::AddS(end, firstBasis, -coilRadius);
  for (int k = 1; k <= coilSteps; k++) {
    const double t = static_cast<double>(k) / coilSteps, angle = t * coils * js::PI * 2, turnRadius = coilRadius * (1 - 0.35 * t);
    pts.push_back(vector3::Add(vector3::AddS(ctr, coilAxis, pitch * coils * t), vector3::Add(vector3::Scale(firstBasis, js::Cos(angle) * turnRadius), vector3::Scale(secondBasis, js::Sin(angle) * turnRadius))));
  }
  const double baseRadius = js::Max(0.0008, js::Min(nodeR * 0.25, tendrilLength * 0.012));
  for (Vec3& point : pts) point[1] = js::Max(point[1], baseRadius * 1.5); // lying on the ground at worst
  PolyTube(buf, pts, baseRadius, baseRadius * 0.4, col, wind, ord, occlusion, true);
}

// An axis organ under the crop. bd holds the nodes of its branch round its base, 27 numbers
// a node: its place, then its transform under the crop now and under the full crop (each a
// row-major 3x3 then a translation); NaN: a node not bent. Each vertex moves by the
// transforms of its nearest segment, interpolated along it, stopping at the ground; lo
// gets its further move under the full crop.
void BendMesh(MeshBuffer& buf, uint32_t firstVertex, const std::vector<double>& nodeData, const Vec3& upAxis) {
  const int nodeCount = static_cast<int>(nodeData.size() / 27);
  auto nodeValue = [&](int j, int k) { return nodeData[j * 27 + k]; };
  auto hOf = [&](const Vec3& point) { return point[0] * upAxis[0] + point[1] * upAxis[1] + point[2] * upAxis[2]; };
  auto held = [&](const Vec3& point, const Vec3& target) {
    const double pointHeight = hOf(point), targetHeight = hOf(target);
    return targetHeight < 0 && pointHeight >= 0 ? vector3::Add(point, vector3::Scale(vector3::Sub(target, point), pointHeight / (pointHeight - targetHeight))) : target;
  };
  struct SegmentPoint {
    int j;
    double u;
  };
  auto seg = [&](const Vec3& point) -> std::optional<SegmentPoint> {
    std::optional<SegmentPoint> best;
    double bd2 = js::POSITIVE_INFINITY;
    for (int j = 0; j < nodeCount - 1; j++) {
      const double startX = nodeValue(j, 0), startY = nodeValue(j, 1), startZ = nodeValue(j, 2), edgeX = nodeValue(j + 1, 0) - startX, edgeY = nodeValue(j + 1, 1) - startY, edgeZ = nodeValue(j + 1, 2) - startZ;
      const double edgeLengthSquared = edgeX * edgeX + edgeY * edgeY + edgeZ * edgeZ, offsetX = point[0] - startX, offsetY = point[1] - startY, offsetZ = point[2] - startZ;
      const double u = edgeLengthSquared > 0 ? Clamp((offsetX * edgeX + offsetY * edgeY + offsetZ * edgeZ) / edgeLengthSquared, 0, 1) : 0;
      const double gapX = offsetX - edgeX * u, gapY = offsetY - edgeY * u, gapZ = offsetZ - edgeZ * u, distanceSquared = gapX * gapX + gapY * gapY + gapZ * gapZ;
      if (distanceSquared < bd2) {
        bd2 = distanceSquared;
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
  buf.hasCropOffsets = true;
  while (buf.cropOffsets.size() < static_cast<size_t>(firstVertex) * 3) buf.cropOffsets.push_back(0);
  for (uint32_t i = firstVertex; i < buf.count; i++) {
    const Vec3 position = {buf.positions[3 * i], buf.positions[3 * i + 1], buf.positions[3 * i + 2]};
    const std::optional<SegmentPoint> segment = seg(position);
    if (!segment) {
      buf.cropOffsets.insert(buf.cropOffsets.end(), {0, 0, 0});
      continue;
    }
    const Vec3 currentPosition = held(position, moved(position, *segment, 3)), fullCropPosition = held(position, moved(position, *segment, 15));
    // lo is pushed vertex by vertex: this vertex's three are next
    if (buf.cropOffsets.size() < static_cast<size_t>(3) * i + 3) buf.cropOffsets.resize(static_cast<size_t>(3) * i + 3, 0);
    for (int axis = 0; axis < 3; axis++) {
      buf.positions[3 * i + axis] = currentPosition[axis];
      buf.cropOffsets[3 * i + axis] = fullCropPosition[axis] - currentPosition[axis];
    }
    if (buf.hasOrigins) {
      const Vec3 organPosition = {buf.origins[3 * i], buf.origins[3 * i + 1], buf.origins[3 * i + 2]};
      if (const std::optional<SegmentPoint> organSegment = seg(organPosition)) {
        const Vec3 movedOrganPosition = held(organPosition, moved(organPosition, *organSegment, 3));
        for (int axis = 0; axis < 3; axis++) buf.origins[3 * i + axis] = movedOrganPosition[axis];
      }
    }
  }
}

} // namespace verdant
