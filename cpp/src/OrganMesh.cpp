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
inline Vec3 WindU(const Vec3& w, double u) { return {w[0], Clamp(w[1] + u * 0.5, 0, 1), w[2]}; }
inline bool Truthy(double x) { return x != 0 && !std::isnan(x); }
inline bool HasStr(const Str& s) { return !s.null && s.n > 0; } // a string's truthiness
} // namespace

// A tube along pts (5 sides, frames carried along by parallel transport) into buf
void PolyTube(MeshBuf& buf, const std::vector<Vec3>& pts, double r0, double r1, const Col& col, const Vec3& w, double ord,
              double ao, bool windFade) {
  if (pts.size() < 2) return;
  const int sides = 5, stride = sides + 1;
  const uint32_t baseV = buf.count;
  const int last = static_cast<int>(pts.size()) - 1;
  Vec3 prevD = vector3::Norm(vector3::Sub(pts[1], pts[0])), n = InitNormal(prevD);
  for (int i = 0; i <= last; i++) {
    const double t = static_cast<double>(i) / last;
    const Vec3 tan = vector3::Norm(vector3::Sub(pts[i + 1 < last ? i + 1 : last], pts[i - 1 > 0 ? i - 1 : 0]));
    n = Transport(prevD, n, tan);
    prevD = tan;
    const Vec3 b = vector3::Cross(tan, n);
    const double r = Mix(r0, r1, t);
    for (int j = 0; j <= sides; j++) {
      const double th = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 nr = vector3::Add(vector3::Scale(n, js::Cos(th)), vector3::Scale(b, js::Sin(th)));
      buf.vert(vector3::AddS(pts[i], nr, r), nr, static_cast<double>(j) / sides, t, col, windFade ? Vec3{w[0], w[1] * t, w[2]} : w, ord,
               ao);
    }
  }
  for (int i = 0; i < last; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t a = baseV + i * stride + j, b = a + stride;
      buf.quad(a, a + 1, b, b + 1);
    }
}

// A frond (pinnate leaf): a bare stipe (petioleRatio), then a rachis bearing pinnae in
// pairs (bipinnate with compoundOrder 2), each pinna a blade (bladeMesh).
void FrondMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double sz, const Vec3& windW,
               double ord, double arch, double colTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRNG;
  MeshBuf& leaves = *leafContext.leaves;
  const double pairs = Clamp(js::Round(leafSettings.pinnaePairs), 1, 60);
  const bool isBipinnate = js::Round(js::OrElse(leafSettings.compoundOrder, 1)) >= 2;
  const double ageF = Clamp(leafContext.leafAgeNow, 0, 1);
  const double stipe = Clamp(leafSettings.petioleRatio, 0, 0.8);
  const double nSeg = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe)));
  const double du = 1 / nSeg, ds = sz * du;
  const double pinFrac = (leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (isBipinnate ? 0.30 : 0.24)) * js::Pow(ageF, 1.5);
  const double coil = (1 - ageF) * leafSettings.circinateCoil + leafContext.vernCoil;
  Vec3 p = baseP, d = vector3::Norm(outDir);
  // up is the frond's upper (adaxial) face; a positive arch bends away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, d)), -1);
  if (vector3::Len(side) < 1e-4) side = InitNormal(d);
  Vec3 up = vector3::Norm(vector3::Cross(side, d));
  std::vector<Vec3> rachis{p};
  size_t stipeEnd = 0;
  int k = 0;
  const double pinAo = Clamp(leafContext.lightAt(baseP), 0.22, 1.0);

  for (int si = 0; si < nSeg; si++) {
    const double u = (si + 0.5) * du, span = js::Max(0.05, 1 - stipe);
    const double lu = (u - stipe) / span; // along the blade
    const double lu1 = ((si + 1) * du - stipe) / span;
    // pinnae spaced evenly along the blade: the pairs that fall in this segment
    while (k < pairs && (k + 0.5) / pairs < lu1) {
      const double pu = (k + 0.5) / pairs;
      k++;
      const double env = js::Sin(js::Pow(pu, 0.65) * js::PI);
      const double pLen = sz * pinFrac * env;
      // (too small to show yet: its draws taken all the same, so the pinnae after it draw
      // what they do at every age: a parametric frond)
      if (pLen < 0.006) {
        leafRNG.nextSigned();
        const double nb = isBipinnate ? 4 * js::Max(1, js::Round(leafSettings.subPinnaePairs)) : 2;
        for (int b = 0; b < nb; b++) leafRNG.range(0, js::PI * 2);
        continue;
      }
      const double angB = Deg2rad(leafSettings.pinnaAngleDeg) - Deg2rad(leafSettings.pinnaApexSweepDeg) * Clamp((pu - 0.55) / 0.45, 0, 1);
      const double droop = Deg2rad(leafSettings.pinnaDroopDeg);
      const double tint = colTint * (1 + 0.06 * leafRNG.nextSigned());
      for (const double sign : {-1.0, 1.0}) {
        Vec3 pDir = vector3::Norm(vector3::Add(vector3::Scale(side, sign * js::Sin(angB)), vector3::Scale(d, js::Cos(angB))));
        pDir = vector3::Norm(vector3::Add(vector3::Scale(pDir, js::Cos(droop)), vector3::Scale(up, -js::Sin(droop))));
        const Vec3 pSide = vector3::Norm(vector3::Cross(up, pDir));
        if (isBipinnate) {
          const double subPairs = js::Max(1, js::Round(leafSettings.subPinnaePairs));
          for (int sk = 0; sk < subPairs; sk++) {
            const double su = (sk + 0.5) / subPairs;
            const Vec3 sp = vector3::AddS(p, pDir, su * pLen);
            const double sLen = pLen * 0.32 * js::Sin(su * js::PI);
            for (const double ss : {-1.0, 1.0}) {
              const Vec3 sd2 = vector3::Norm(vector3::Add(vector3::Scale(pSide, ss * 0.85), vector3::Scale(pDir, 0.52)));
              if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), sk, static_cast<int>(ss));
              BladeMesh(leafContext, sp, sd2, vector3::Norm(vector3::Cross(up, sd2)), sLen, sLen * leafSettings.laminaAspect, arch * 0.2, 0, 0, 0, windW, ord, tint);
            }
          }
        } else {
          if (leafContext.onPinna) leafContext.onPinna(k - 1, static_cast<int>(sign), 0, 0);
          BladeMesh(leafContext, p, pDir, pSide, pLen, pLen * leafSettings.laminaAspect, arch * 0.35, 0, 0, 0, windW, ord, tint);
        }
      }
    }
    if (lu <= 0) stipeEnd = rachis.size();
    // Arch away from the upper face; a crozier coils toward it, tightest at the tip
    const double bend = arch * ageF * du - coil * js::Pow(u, 2.2) * du * 3.0 + leafContext.gravityScale * leafSettings.sag * 0.35 * ds * ageF;
    const Vec3 nextD = vector3::Norm(vector3::Add(d, vector3::Scale(up, -bend)));
    side = vector3::Norm(vector3::Perp(side, nextD));
    up = vector3::Norm(vector3::Cross(side, nextD));
    d = nextD;
    p = vector3::AddS(p, d, ds);
    if (leafContext.heightOf(p) < leafContext.leafFloor) p = leafContext.liftTo(p, leafContext.leafFloor);
    rachis.push_back(p);
  }
  // Stipe (browner) and rachis
  const double rachisR = js::Max(0.0015, sz * leafSettings.rachisRadiusFrac);
  // pinnaTerminal: an odd-pinnate leaf ends in a leaflet (rose, bean, tomato)
  if (leafSettings.pinnaTerminal && !isBipinnate) {
    const double tLen = sz * pinFrac * 1.15;
    if (tLen > 0.006) {
      if (leafContext.onPinna) leafContext.onPinna(-1, 0, 0, 0);
      BladeMesh(leafContext, p, d, vector3::Norm(vector3::Cross(up, d)), tLen, tLen * leafSettings.laminaAspect, arch * 0.35, 0, 0, 0, windW, ord, colTint);
    } else {
      leafRNG.range(0, js::PI * 2); // (its draw all the same, as a pinna's)
    }
  }
  const Col green = color3::Scale(leafContext.baseLeafCol, 0.8);
  if (stipeEnd > 0) {
    PolyTube(leaves, std::vector<Vec3>(rachis.begin(), rachis.begin() + js::Min(stipeEnd + 1, rachis.size())), rachisR * 1.15,
             rachisR, color3::Lerp(green, Col(HexRgb(leafSettings.stipeColor.view())), 0.6), windW, ord, pinAo);
  }
  PolyTube(leaves, std::vector<Vec3>(rachis.begin() + stipeEnd, rachis.end()), rachisR, rachisR * 0.35, green, windW, ord, pinAo);
}

// (a petiole: a quadratic arc with a little rise, as a 5-sided tube)
void LeafTube(MeshBuf& leaves, const Vec3& p0, const Vec3& p1, double r0, double r1, const Col& col, const Vec3& w,
              double ord, double ao) {
  const int segs = 5, sides = 5, stride = sides + 1;
  const uint32_t baseV = leaves.count;
  const Vec3 mid = vector3::Add(vector3::Lerp(p0, p1, 0.5), {0, vector3::Len(vector3::Sub(p1, p0)) * 0.08, 0});
  Vec3 prevD = vector3::Norm(vector3::Sub(mid, p0)), n = InitNormal(prevD);
  for (int i = 0; i <= segs; i++) {
    const double t = static_cast<double>(i) / segs, it = 1 - t;
    const Vec3 pt = {it * it * p0[0] + 2 * it * t * mid[0] + t * t * p1[0], it * it * p0[1] + 2 * it * t * mid[1] + t * t * p1[1],
                     it * it * p0[2] + 2 * it * t * mid[2] + t * t * p1[2]};
    const Vec3 tan = vector3::Norm({2 * it * (mid[0] - p0[0]) + 2 * t * (p1[0] - mid[0]), 2 * it * (mid[1] - p0[1]) + 2 * t * (p1[1] - mid[1]),
                                    2 * it * (mid[2] - p0[2]) + 2 * t * (p1[2] - mid[2])});
    n = Transport(prevD, n, tan);
    prevD = tan;
    const Vec3 b = vector3::Cross(tan, n);
    const double r = Mix(r0, r1, t);
    for (int j = 0; j <= sides; j++) {
      const double th = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 nr = vector3::Add(vector3::Scale(n, js::Cos(th)), vector3::Scale(b, js::Sin(th)));
      leaves.vert(vector3::AddS(pt, nr, r), nr, static_cast<double>(j) / sides, t, col, {w[0], w[1] * t, w[2]}, ord, ao);
    }
  }
  for (int i = 0; i < segs; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t a = baseV + i * stride + j, b = a + stride;
      leaves.quad(a, a + 1, b, b + 1);
    }
}

// a peltate blade (petioleInsertion > 0.32): its petiole, then the round pad on it
void PeltateMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& startDir, double len, double radPad, const Vec3& windW,
                 double ord, double colTint) {
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRNG;
  MeshBuf& leaves = *leafContext.leaves;
  const double waterY = leafContext.waterY;
  const double ao = Clamp(leafContext.lightAt(baseP), 0.28, 1.0);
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
    const double h = waterY + len * leafRNG.range(0.05, 0.55) - leafContext.heightOf(tip);
    tip = vector3::AddS(tip, leafContext.upAxis, h);
  }
  LeafTube(leaves, baseP, tip, 0.011, 0.008, color3::Scale(leafContext.baseLeafCol, 0.85), windW, ord, ao);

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
  const Col cIn = color3::Scale(leafContext.baseLeafCol, colTint * 0.92), cOut = color3::Scale(leafContext.baseLeafCol, colTint * 1.10);
  const double notchAz = leafRNG.range(0, js::PI * 2);

  for (int r = 0; r <= rings; r++) {
    const double ru = static_cast<double>(r) / rings;
    for (int j = 0; j <= segs; j++) {
      const double frac = static_cast<double>(j) / segs;
      // padSinusDeg: the V-notch (sinus) cut to the petiole; null, the old fixed notch
      const double sin2 = !IsNull(leafSettings.padSinusDeg) ? Deg2rad(Clamp(leafSettings.padSinusDeg, 0, 120)) * 0.5 : 0.08;
      const double th = notchAz + Mix(sin2, js::PI * 2 - sin2, frac);
      const Vec3 dirR = vector3::Add(vector3::Scale(refX, js::Cos(th)), vector3::Scale(refZ, js::Sin(th)));
      const double ruf = leafSettings.marginRuffle * radPad * 0.16 * (ru * ru) * js::Sin(th * rufCyc);
      const double cup = leafSettings.laminaCamber * radPad * 0.25 * (ru * ru);
      Vec3 pt = vector3::Add(vector3::AddS(tip, dirR, ru * radPad), vector3::Scale(padUp, cup + ruf));
      if (leafContext.heightOf(pt) < leafContext.leafFloor) pt = leafContext.liftTo(pt, leafContext.leafFloor);
      const Vec3 vn = vector3::Norm(vector3::Lerp(vector3::Add(padUp, vector3::Scale(dirR, -leafSettings.laminaCamber * 0.4 * ru)), {0, 1, 0}, leafSettings.normalBias));
      Col col = color3::Lerp(cIn, cOut, ru);
      if (leafSettings.variegation > 0.02 && ru > 0.72) col = color3::Lerp(col, leafContext.varCol, leafSettings.variegation * (ru - 0.72) * 3.2);
      leaves.vert(pt, vn, frac, ru, col, {windW[0] * (isFloat ? 0.15 : 1), windW[1] * (isFloat ? 0.2 : 1), windW[2]}, ord, ao);
    }
  }
  for (int r = 0; r < rings; r++)
    for (int j = 0; j < segs; j++) {
      const uint32_t a = baseV + r * stride + j, b = a + stride;
      leaves.quad(a, a + 1, b, b + 1);
    }
  if (leafContext.counted) leafContext.counted();
}

// Sheaths: a sleeve round an axis
void SleeveMesh(MeshBuf& leaves, const Vec3& pos, const Vec3& dir, const Vec3& nrm, double r0, double r1, double len, double az,
                double arc, const Col& col, const Vec3& wind, double ord, double ao, double grad0, double grad1) {
  const int rings = 5;
  const int segs = static_cast<int>(js::Max(6, js::Ceil(16 * arc / (js::PI * 2))));
  const uint32_t stride = segs + 1, baseV = leaves.count;
  for (int i = 0; i <= rings; i++) {
    const double t = static_cast<double>(i) / rings, r = Mix(r0, r1, t * t);
    const Col c = color3::Scale(col, Mix(grad0, grad1, t));
    const Vec3 ctr = vector3::AddS(pos, dir, len * t);
    for (int j = 0; j <= segs; j++) {
      const double a = az + (static_cast<double>(j) / segs - 0.5) * arc;
      const Vec3 rad = vector3::RotAxis(nrm, dir, a);
      leaves.vert(vector3::AddS(ctr, rad, r), rad, static_cast<double>(j) / segs, t, c, {wind[0], Clamp(wind[1] + t * 0.2, 0, 1), wind[2]},
                  ord, ao);
    }
  }
  for (int i = 0; i < rings; i++)
    for (int j = 0; j < segs; j++) {
      const uint32_t a = baseV + i * stride + j, b = a + stride;
      leaves.quad(a, b, a + 1, b + 1);
    }
}

// A crown leaf's sheath (leafSheathLength): down the stem from the crown for sl, following
// the stem's nodes N (its curve and girth), over 1.7 pi round it at az
void SheathMesh(MeshBuf& leaves, const std::vector<NodeFrame>& stemNodes, double sl, double f, double az, const Col& col) {
  double left = sl;
  const int n = static_cast<int>(stemNodes.size());
  for (int j = n - 1; j > 0 && left > 1e-4; j--) {
    const NodeFrame& hi = stemNodes[j];
    const NodeFrame& lo = stemNodes[j - 1];
    const double seg = vector3::Len(vector3::Sub(hi.pos, lo.pos));
    if (seg < 1e-6) continue;
    const double use = js::Min(seg, left), t0 = 1 - use / seg; // the part of this internode it covers
    const Vec3 base = vector3::Lerp(lo.pos, hi.pos, t0), d = vector3::Norm(vector3::Sub(hi.pos, lo.pos));
    const double r0 = Mix(lo.radius, hi.radius, t0) * f, r1 = hi.radius * f * (j == n - 1 ? 1.12 : 1);
    const double g0 = Mix(1.08, 0.9, (left - use * 0) / sl), g1 = Mix(1.08, 0.9, (left - use) / sl);
    SleeveMesh(leaves, base, d, hi.normal, r0, r1, use, az, js::PI * 1.7, col, hi.wind, 1, hi.ao, g1, g0);
    left -= use;
  }
}

// ---------------------------------------------------------------------------------
// bladeMesh: a leaf blade (or lamina) as mesh: rows along its midrib, bent step by step
// (arch, young curl, gravity, buoyancy), columns across.
namespace {
struct RowPt {
  Vec3 pt;
  double x, u, lu;
  Vec3 up, side;
};
struct TearRow {
  Vec3 pt, vn;
  double x, u, hw;
  Vec3 up;
  Col col;
};
struct TubeRow {
  Vec3 p, d, side, up;
  double r, u;
};
struct PetC {
  Vec3 p, side, up;
  double u;
};
} // namespace

void BladeMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& startDir, const Vec3& sideHint, double len, double maxHalfW,
               double archAmt, double camberAmt, double ruffleAmt, double petRatio, const Vec3& windW, double ord,
               double colTint) {
  if (leafContext.bladeLenMax) *leafContext.bladeLenMax = js::Max(*leafContext.bladeLenMax, len);
  const Params& leafSettings = *leafContext.leafSettings;
  DrawSource& leafRNG = *leafContext.leafRNG;
  MeshBuf& leaves = *leafContext.leaves;
  const int bladeLod = leafContext.bladeLod;
  const double vernCoil = leafContext.vernCoil, peakPow = leafContext.peakPow, waterY = leafContext.waterY;
  if (leafSettings.petioleInsertion > 0.32 && leafSettings.leafComplexity == LeafComplexity::Simple) {
    PeltateMesh(leafContext, baseP, startDir, len, maxHalfW * 0.58, windW, ord, colTint);
    return;
  }
  // furl: a leaf still rolled up, a tight tube tapering to a point; wilt: a dead leaf
  // collapsing, folded shut along its midrib and shrunk across
  const double furl = Clamp(js::OrElse(leafContext.furl, 0), 0, 1), wilt = Clamp(js::OrElse(leafContext.wilt, 0), 0, 1);
  if (wilt > 0) maxHalfW *= 1 - 0.55 * wilt;
  const double vFoldUse = wilt > 0 ? Mix(leafContext.vFoldRad, 1.35, wilt) : leafContext.vFoldRad;
  const double closure = furl > 0 ? js::Max(Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1), 0.97) : Clamp(js::OrElse(leafSettings.laminaClosure, 0), 0, 1);
  const double thick = js::Max(0, js::OrElse(leafSettings.laminaThickness, 0));
  const bool isTubular = closure > 0.12;
  const bool isVolumetric = thick > 0.002 && !isTubular;
  // Rows along the blade: enough for its bending, and from the margin's own frequencies
  const double rufCyc = !IsNull(leafSettings.marginRuffleCycles) ? js::Max(0, leafSettings.marginRuffleCycles) : 22 / (js::PI * 2);
  const double teeth = !IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10;
  const int nTears = isTubular || isVolumetric || bladeLod > 0 ? 0 : static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.laminaTears, 0))));
  // (a parametric organ has the rows of its curliest age, X.coilRows: the same at every age)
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
  const double du = 1.0 / segs, ds = len * du;
  Vec3 p = baseP, d = vector3::Norm(startDir);
  // up is the blade's upper (adaxial) face; a positive arch bends the tip away from it
  Vec3 side = vector3::Scale(vector3::Norm(vector3::Perp(sideHint, d)), -1);
  if (vector3::Len(side) < 1e-4) side = InitNormal(d);
  Vec3 up = vector3::Norm(vector3::Cross(side, d));

  const uint32_t baseV = leaves.count;
  const double ao = Clamp(leafContext.lightAt(baseP), 0.22, 1.0);
  const Col col0 = color3::Scale(leafContext.baseLeafCol, colTint * 0.88);
  const Col col1 = color3::Scale(leafContext.baseLeafCol, colTint * 1.12);
  const double rufflePhase = leafRNG.range(0, js::PI * 2);
  if (leafContext.onBlade) leafContext.onBlade(rufflePhase, segs, cols); // (recording a parametric organ)
  const double phiMax = Mix(0.01, js::PI, closure);
  std::vector<std::vector<RowPt>> rows;
  std::vector<TearRow> tearRows;
  std::vector<TubeRow> tubeRows;
  // petioleThickness (x leaf length): the petiole drawn as a round stalk this thick
  const bool petTube = !isTubular && !isVolumetric && petRatio > 0.01 && leafSettings.petioleThickness > 0;
  std::vector<PetC> petC;
  auto inPet = [&](int s) { return petTube && (s + 1) * du <= petRatio + 1e-9; };
  std::vector<Vec3> midPts; // the midline, row by row (the midrib runs along it)
  const double midR = !isTubular && leafSettings.midribRadius > 0 ? leafSettings.midribRadius * len : 0;

  for (int s = 0; s <= segs; s++) {
    const double u = s * du;
    double hw, lu = 0;
    if (u < petRatio && petRatio > 0.01) {
      hw = js::Max(0.0015, maxHalfW * 0.045); // the petiole: ~1.5 cm across on a 45 cm leaf
    } else {
      lu = Clamp((u - petRatio) / js::Max(0.05, 1 - petRatio), 0, 1);
      double env = isTubular && closure > 0.72 && !(furl != 0)
                       ? Mix(0.24, 1.0, js::Sin(js::Pow(lu, peakPow) * js::PI * 0.78))
                       : js::Sin(js::Pow(lu, peakPow) * js::PI);
      // Outline: laminaApexShape / laminaBaseShape 0 taper to a point, 1 round off bluntly
      if (!isTubular) {
        const double tw = js::Pow(lu, peakPow), sh = tw > 0.5 ? leafSettings.laminaApexShape : leafSettings.laminaBaseShape;
        if (sh > 0.001) env = env > 1e-9 ? js::Pow(env, 1 - 0.85 * Clamp(sh, 0, 1)) : 0;
      }
      hw = maxHalfW * env;
      // Lobed margin: marginLobes rounded lobes a side
      if (lobes > 0) {
        const double sn = js::Abs(js::Sin(js::PI * lobes * lu));
        hw *= 1 - Clamp(leafSettings.marginLobeDepth, 0, 0.95) * js::Pow(1 - sn, 2.2);
      }
      if (leafSettings.marginSerration > 0.01) {
        hw *= 1 + leafSettings.marginSerration * js::Pow(js::Abs(js::Sin(lu * js::PI * teeth)), 2.6) * js::Sin(lu * js::PI);
      }
    }

    const Col cRow = color3::Lerp(col0, col1, u);
    if (petTube && u <= petRatio + du) petC.push_back({p, side, up, u});
    std::vector<RowPt> rowPts;
    if (midR > 0) midPts.push_back(vector3::AddS(p, up, -0.35 * midR));
    // (a furled leaf is rolled several turns: its tube is narrower than one turn's)
    const double furlR = 1 / (1 + 2.2 * furl);
    if (isTubular) tubeRows.push_back({p, d, side, up, js::Max(0.003, hw / phiMax * furlR), u});
    for (int ci = 0; ci < cols; ci++) {
      const double x = (ci - halfC) / halfC;
      const double ax = js::Abs(x);
      Vec3 pt, rawN;
      if (isTubular) {
        const double arcR = js::Max(0.003, hw / phiMax * furlR);
        const double phi = x * phiMax;
        const double lipFlare = (closure > 0.7 && s == segs && !(furl != 0)) ? 1.14 : 1.0;
        const double dx = js::Sin(phi) * arcR * lipFlare;
        const double dy = (1 - js::Cos(phi)) * arcR * lipFlare;
        pt = vector3::Add(vector3::AddS(p, side, dx), vector3::Scale(up, dy));
        rawN = vector3::Norm(vector3::Add(vector3::Scale(side, js::Sin(phi)), vector3::Scale(up, -js::Cos(phi))));
      } else {
        const double vLift = js::Sin(vFoldUse) * hw * ax;
        const double cupLift = camberAmt * hw * 0.55 * (x * x);
        const double ruf = ruffleAmt * hw * 0.34 * (x * x) * js::Pow(u, 0.7) * js::Sin(u * 22 + rufflePhase + x * 1.6);
        pt = vector3::Add(vector3::AddS(p, side, x * hw * js::Cos(vFoldUse)), vector3::Scale(up, vLift + cupLift + ruf));
        rawN = vector3::Norm(vector3::Add(up, vector3::Scale(side, -x * (js::Sin(vFoldUse) + camberAmt * 0.5))));
      }
      if (leafContext.heightOf(pt) < leafContext.leafFloor) pt = leafContext.liftTo(pt, leafContext.leafFloor);
      const Vec3 vn = vector3::Norm(vector3::Lerp(rawN, {0, 1, 0}, isTubular ? leafSettings.normalBias * 0.25 : leafSettings.normalBias));
      Col cVert = cRow;
      if (leafSettings.variegation > 0.01) {
        const double varMask = isTubular ? Clamp((u - 0.65) * 3.0, 0, 1) : Clamp((ax - 0.52) * 2.2, 0, 1);
        cVert = color3::Lerp(cVert, isTubular ? leafContext.abaxCol : leafContext.varCol, leafSettings.variegation * varMask);
      }
      if (nTears > 0 || nHoles > 0)
        tearRows.push_back({pt, vn, x, u, hw, up, cVert});
      else
        leaves.vert(pt, vn, ci / static_cast<double>(cols - 1), u, cVert, WindU(windW, u), ord, ao);
      if (isVolumetric) rowPts.push_back({pt, x, u, lu, up, side});
    }
    if (isVolumetric) rows.push_back(std::move(rowPts));

    if (s == segs) break;
    // laminaBendDeg: the blade sets off from the petiole's top bent down by this angle
    if (Truthy(leafSettings.laminaBendDeg) && petRatio > 0.01 && u < petRatio && (s + 1) * du >= petRatio) {
      const double ba = Deg2rad(leafSettings.laminaBendDeg);
      d = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ba)), vector3::Scale(up, -js::Sin(ba))));
      side = vector3::Norm(vector3::Perp(side, d));
      up = vector3::Norm(vector3::Cross(side, d));
    }
    const double intrinsicBend = (archAmt + vernCoil * js::Pow(u, 1.5)) * du;
    const double gravBend = leafContext.gravityScale * leafSettings.sag * 0.42 * ds;
    Vec3 fBend = vector3::Add(vector3::Scale(up, -intrinsicBend), vector3::Scale(vector3::Perp(leafContext.gravDir, d), gravBend));
    if (waterY > 0.02 && p[1] < waterY) {
      fBend = vector3::Add(fBend, vector3::Scale(vector3::Perp({0, 1, 0}, d), leafContext.gravityScale * leafSettings.buoyancy * 1.2 * ds));
    }
    const double fm = vector3::Len(fBend);
    if (fm > 1e-5) {
      const double ang = js::Min(0.62, fm);
      const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ang)), vector3::Scale(vector3::Scale(fBend, 1 / fm), js::Sin(ang))));
      side = vector3::Norm(vector3::Perp(side, nextD));
      up = vector3::Norm(vector3::Cross(side, nextD));
      d = nextD;
    }
    p = vector3::AddS(p, d, ds);
    // A blade that reaches the ground lies along it instead of passing through
    if (leafContext.heightOf(p) < leafContext.leafFloor) {
      p = leafContext.liftTo(p, leafContext.leafFloor);
      if (vector3::Dot(d, leafContext.upAxis) < 0) {
        d = leafContext.alongSubstrate(d, 0);
        side = vector3::Norm(vector3::Perp(side, d));
        up = vector3::Norm(vector3::Cross(side, d));
      }
    }
  }

  // pitcherMouthSlope (x mouth diameter): the mouth cut obliquely
  const double slopeCut = isTubular && closure > 0.7 && leafSettings.pitcherMouthSlope > 0 && tubeRows.size() > 1
                              ? 2 * tubeRows.back().r * 1.14 * Clamp(leafSettings.pitcherMouthSlope, 0, 1.5)
                              : 0;
  const double slopeFade = js::Min(2 * slopeCut, 0.8 * segs * ds);
  auto mouthBack = [&](int s, double f) { return slopeCut > 0 ? f * slopeCut * js::Max(0, 1 - (segs - s) * ds / slopeFade) : 0; };
  if (slopeCut > 0 && nTears == 0 && nHoles == 0) {
    for (int si = 0; si <= segs; si++)
      for (int ci = 0; ci < cols; ci++) {
        const double phi = ((ci - halfC) / halfC) * phiMax, back = mouthBack(si, (1 - js::Cos(phi)) / 2);
        if (back <= 0) continue;
        const size_t k = (static_cast<size_t>(baseV) + si * cols + ci) * 3;
        const Vec3& dd = tubeRows[si].d;
        leaves.pos[k] -= dd[0] * back;
        leaves.pos[k + 1] -= dd[1] * back;
        leaves.pos[k + 2] -= dd[2] * back;
      }
  }

  // Fenestration: grid cells left out, holes centred laminaHolePosition of the way from
  // midrib to margin, spaced evenly along the blade's middle 12-90%
  const double hSize = Clamp(leafSettings.laminaHoleSize, 0.05, 0.95);
  auto inHole = [&](int s, int ci) {
    if (nHoles == 0) return false;
    const double lu = ((s + 0.5) * du - petRatio) / js::Max(0.05, 1 - petRatio);
    if (lu < 0.12 || lu > 0.9) return false;
    const double x = js::Abs((ci + 0.5 - halfC) / halfC);
    const double f = (lu - 0.12) / 0.78 * nHoles, k = js::Min(nHoles - 1, js::Floor(f));
    const double dl = (f - (k + 0.5)) / (0.5 * hSize), dx = (x - Clamp(leafSettings.laminaHolePosition, 0.1, 0.9)) / (0.22 * hSize);
    return dl * dl + dx * dx < 1;
  };
  if (nHoles > 0) {
    // Round the holes: a vertex of the kept blade lying inside a hole's ellipse moves out
    // onto its edge (its position read bilinearly off the unmoved grid)
    const double hp = Clamp(leafSettings.laminaHolePosition, 0.1, 0.9), aL = 0.5 * hSize * 0.78 / nHoles, aX = 0.22 * hSize;
    std::vector<Vec3> pts0;
    pts0.reserve(tearRows.size());
    for (const auto& r : tearRows) pts0.push_back(r.pt);
    auto at = [&](double sf, double cf) {
      const int s0 = static_cast<int>(Clamp(js::Floor(sf), 0, segs - 1)), c0 = static_cast<int>(Clamp(js::Floor(cf), 0, cols - 2));
      const double ts = Clamp(sf - s0, 0, 1), tc = Clamp(cf - c0, 0, 1);
      auto gridPoint = [&](int a, int b) -> const Vec3& { return pts0[(s0 + a) * cols + c0 + b]; };
      return vector3::Lerp(vector3::Lerp(gridPoint(0, 0), gridPoint(0, 1), tc), vector3::Lerp(gridPoint(1, 0), gridPoint(1, 1), tc), ts);
    };
    static constexpr int ADJACENT_CELLS[4][2] = {{-1, -1}, {-1, 0}, {0, -1}, {0, 0}};
    for (int sI = 0; sI <= segs; sI++)
      for (int ci = 0; ci < cols; ci++) {
        bool used = false;
        for (const auto& ab : ADJACENT_CELLS) {
          const int a = ab[0], b = ab[1];
          if (sI + a >= 0 && sI + a < segs && ci + b >= 0 && ci + b < cols - 1 && !inHole(sI + a, ci + b)) {
            used = true;
            break;
          }
        }
        if (!used) continue;
        const double lu = (sI * du - petRatio) / js::Max(0.05, 1 - petRatio), x = (ci - halfC) / halfC;
        const double f = (lu - 0.12) / 0.78 * nHoles, k = Clamp(js::Floor(f), 0, nHoles - 1);
        const double luC = 0.12 + (k + 0.5) * 0.78 / nHoles, sg = x < 0 ? -1 : 1;
        const double dl = (lu - luC) / aL, dx = (js::Abs(x) - hp) / aX, dd = js::Hypot(dl, dx);
        if (dd >= 1 || dd < 1e-3) continue;
        const double lu2 = luC + (lu - luC) / dd, x2 = sg * (hp + (js::Abs(x) - hp) / dd);
        tearRows[sI * cols + ci].pt = at((lu2 * js::Max(0.05, 1 - petRatio) + petRatio) / du, x2 * halfC + halfC);
      }
  }
  if (nTears > 0) {
    // Tears along the veins: the lamina between two tears is its own strip, each strip's
    // margin drooping by its own amount (laminaTearDroop), so the tears open. A vertex is
    // emitted once per strip that uses it.
    const int s0 = static_cast<int>(js::Min(segs - 1, js::Ceil(petRatio * segs) + 1));
    std::vector<int> tearAt[2];
    const double phaseK = js::Floor(rufflePhase * 1e4);
    for (int sd = 0; sd < 2; sd++)
      for (int k = 0; k < nTears; k++) {
        const double f = (k + 0.5 + 0.6 * (Hash32(sd, k, phaseK) / 4294967296.0 - 0.5)) / nTears;
        tearAt[sd].push_back(static_cast<int>(js::Min(segs - 1, s0 + js::Round(f * (segs - 1 - s0)))));
      }
    const double depth = Clamp(leafSettings.laminaTearDepth, 0.05, 1), droop = leafSettings.laminaTearDroop, gap = Clamp(js::OrElse(leafSettings.laminaTearGap, 0), 0, 0.9);
    auto stripOf = [&](int sd, int s) {
      int n = 0;
      for (int t : tearAt[sd]) n += t <= s ? 1 : 0;
      return n;
    };
    std::map<int64_t, uint32_t> cache;
    auto vtx = [&](int s, int ci, int sd, int k) -> uint32_t {
      const TearRow& r = tearRows[s * cols + ci];
      const double m = Clamp((js::Abs(r.x) - (1 - depth)) / js::Max(1e-3, depth), 0, 1);
      const int64_t key = m > 0 ? (static_cast<int64_t>(s) * cols + ci) * 64 + sd * 32 + k : (static_cast<int64_t>(s) * cols + ci) * 64 + 63;
      const auto it = cache.find(key);
      if (it != cache.end()) return it->second;
      const double dk = m > 0 ? droop * (0.35 + 0.65 * (Hash32(sd, k, 77, phaseK) / 4294967296.0)) : 0;
      Vec3 pt = vector3::AddS(r.pt, r.up, -dk * r.hw * m * m);
      // laminaTearGap: each strip narrows toward the margin, drawn in toward its own middle
      if (gap > 0 && m > 0) {
        const double lo = k > 0 ? tearAt[sd][k - 1] : 0, hi = k < nTears ? tearAt[sd][k] : segs, c = (lo + hi) / 2;
        if ((s < c && k > 0) || (s > c && k < nTears)) {
          const int c0 = static_cast<int>(js::Floor(c)), c1 = static_cast<int>(js::Min(segs, c0 + 1));
          const Vec3 pc = vector3::Lerp(tearRows[c0 * cols + ci].pt, tearRows[c1 * cols + ci].pt, c - c0);
          pt = vector3::Lerp(pt, vector3::AddS(pc, r.up, -dk * r.hw * m * m), gap * m);
        }
      }
      if (leafContext.heightOf(pt) < leafContext.leafFloor) pt = leafContext.liftTo(pt, leafContext.leafFloor);
      const uint32_t id = leaves.count;
      leaves.vert(pt, r.vn, ci / static_cast<double>(cols - 1), r.u, r.col, WindU(windW, r.u), ord, ao);
      cache[key] = id;
      return id;
    };
    for (int s = 0; s < segs; s++) {
      for (int ci = 0; ci < cols - 1; ci++) {
        if (inHole(s, ci) || inPet(s)) continue;
        const int sd = ci < halfC ? 0 : 1, k = stripOf(sd, s);
        // (the four corners in order: each may emit a vertex)
        const uint32_t a = vtx(s, ci, sd, k), b = vtx(s, ci + 1, sd, k), c = vtx(s + 1, ci, sd, k), e = vtx(s + 1, ci + 1, sd, k);
        leaves.quad(a, b, c, e);
      }
    }
  } else {
    const uint32_t vb = nHoles > 0 ? leaves.count : baseV;
    if (nHoles > 0)
      for (size_t i = 0; i < tearRows.size(); i++) {
        const TearRow& r = tearRows[i];
        leaves.vert(r.pt, r.vn, static_cast<double>(i % cols) / (cols - 1), r.u, r.col, WindU(windW, r.u), ord, ao);
      }
    for (int s = 0; s < segs; s++) {
      for (int ci = 0; ci < cols - 1; ci++) {
        if (inHole(s, ci) || inPet(s)) continue;
        const uint32_t a = vb + s * cols + ci, b = a + cols;
        leaves.quad(a, a + 1, b, b + 1);
      }
    }
  }

  if (petTube && petC.size() > 1) {
    const uint32_t pb = leaves.count;
    const int sides = 6;
    const Col pcol = color3::Scale(leafContext.baseLeafCol, colTint * 0.85);
    for (const PetC& q : petC) {
      const double r = 0.5 * leafSettings.petioleThickness * len * Mix(1.15, 0.85, Clamp(q.u / petRatio, 0, 1));
      for (int j = 0; j <= sides; j++) {
        const double th = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 nr = vector3::Add(vector3::Scale(q.side, js::Cos(th)), vector3::Scale(q.up, js::Sin(th)));
        Vec3 pt = vector3::AddS(q.p, nr, r);
        if (leafContext.heightOf(pt) < leafContext.leafFloor) pt = leafContext.liftTo(pt, leafContext.leafFloor);
        leaves.vert(pt, nr, static_cast<double>(j) / sides, q.u, pcol, WindU(windW, q.u), ord, ao);
      }
    }
    for (size_t i = 0; i + 1 < petC.size(); i++)
      for (int j = 0; j < sides; j++) {
        const uint32_t a = pb + i * (sides + 1) + j, b = a + sides + 1;
        leaves.quad(a, a + 1, b, b + 1);
      }
  }
  // midribRadius (x leaf length): the midrib as a raised ridge along the midline
  if (midR > 0 && midPts.size() > 2) {
    const size_t from = petTube ? (petC.size() > 1 ? petC.size() - 1 : 0) : 0;
    const std::vector<Vec3> pts(midPts.begin() + js::Min(from, midPts.size()), midPts.end());
    const double rM = midR;
    const Col mc = HasStr(leafSettings.midribColor) ? color3::Scale(Col(HexRgb(leafSettings.midribColor.view())), colTint)
                                                    : color3::Lerp(color3::Scale(leafContext.baseLeafCol, colTint), Col(LinRgb(0.9, 0.92, 0.62)), 0.45);
    PolyTube(leaves, pts, rM, rM * 0.12, mc, {windW[0], Clamp(windW[1] + 0.25, 0, 1), windW[2]}, ord, ao);
  }

  // Pitcher parts on a closed tube (laminaClosure > 0.7)
  if (isTubular && closure > 0.7 && tubeRows.size() > 1) {
    const Col lipC = color3::Lerp(leafContext.abaxCol, col1, 0.25), hoodC = color3::Lerp(col1, leafContext.abaxCol, leafSettings.variegation);
    const TubeRow& mouth = tubeRows.back();
    const double mR = mouth.r * 1.14;
    const Vec3 mC = vector3::AddS(mouth.p, mouth.up, mR); // the mouth's centre
    const int nRows = static_cast<int>(tubeRows.size());
    // pitcherWing (x tube radius): a fin (ala) along the fused adaxial line
    if (leafSettings.pitcherWing > 0) {
      const uint32_t bw = leaves.count;
      for (int ti = 0; ti < nRows; ti++) {
        const TubeRow& tr = tubeRows[ti];
        const Vec3 seam = vector3::AddS(vector3::AddS(tr.p, tr.up, 2 * tr.r), tr.d, -mouthBack(ti, 1));
        double wW = tr.r * leafSettings.pitcherWing * js::Sin(js::Min(1, tr.u * 1.15) * js::PI * 0.95);
        if (wW < 1e-5) wW = 0; // closed exactly (a sliver would survive the zero-area drop)
        const Vec3 n = tr.side;
        leaves.vert(seam, n, 0, tr.u, col0, WindU(windW, tr.u), ord, ao);
        leaves.vert(vector3::AddS(seam, tr.up, wW), n, 1, tr.u, col1, WindU(windW, tr.u), ord, ao);
      }
      for (int i = 0; i < nRows - 1; i++) leaves.quad(bw + 2 * i, bw + 2 * i + 1, bw + 2 * i + 2, bw + 2 * i + 3);
    }
    // pitcherLip (x mouth radius): the peristome, a rolled rim round the mouth
    if (leafSettings.pitcherLip > 0) {
      std::vector<Vec3> ring;
      for (int j = 0; j <= 16; j++) {
        const double a = (j / 16.0) * js::PI * 2;
        ring.push_back(vector3::AddS(vector3::Add(mC, vector3::Add(vector3::Scale(mouth.side, js::Sin(a) * mR), vector3::Scale(mouth.up, -js::Cos(a) * mR))),
                                     mouth.d, -mouthBack(nRows - 1, (1 - js::Cos(a)) / 2)));
      }
      const double lr = mR * leafSettings.pitcherLip;
      PolyTube(leaves, ring, lr, lr, lipC, {windW[0], Clamp(windW[1] + 0.5, 0, 1), windW[2]}, ord, ao, false);
    }
    // pitcherHood (x mouth diameter): an erect, rounded lid on the abaxial side of the mouth
    if (leafSettings.pitcherHood > 0) {
      const double hL = 2 * mR * leafSettings.pitcherHood, hW = mR * 1.15;
      const Vec3 hd = vector3::Norm(vector3::AddS(mouth.d, mouth.up, 0.25)), hs = mouth.side, hu = vector3::Norm(vector3::Cross(hs, hd));
      const Vec3 base = mouth.p;
      const int hRows = 6, hCols = 7;
      const uint32_t bh = leaves.count;
      for (int i = 0; i <= hRows; i++) {
        const double t = static_cast<double>(i) / hRows;
        const double sn = js::Sin(js::PI * (0.32 + 0.68 * t)), w = sn > 1e-6 ? hW * js::Pow(sn, 0.6) : 0;
        for (int j = 0; j < hCols; j++) {
          const double x = (static_cast<double>(j) / (hCols - 1)) * 2 - 1;
          const Vec3 pt = vector3::Add(vector3::AddS(base, hd, hL * t), vector3::Add(vector3::Scale(hs, x * w), vector3::Scale(hu, x * x * w * 0.35 + t * t * hL * 0.15)));
          leaves.vert(pt, hu, static_cast<double>(j) / (hCols - 1), t,
                      color3::Lerp(hoodC, leafContext.abaxCol, 0.8 * js::Pow(js::Abs(js::Sin(x * 7 + t * 3)), 6)),
                      {windW[0], Clamp(windW[1] + 0.5, 0, 1), windW[2]}, ord, ao);
        }
      }
      for (int i = 0; i < hRows; i++)
        for (int j = 0; j < hCols - 1; j++) {
          const uint32_t a = bh + i * hCols + j;
          leaves.quad(a, a + 1, a + hCols, a + hCols + 1);
        }
    }
  }

  // Closed plump abaxial (underside) shell for volumetric succulent blades
  if (isVolumetric) {
    const uint32_t botV = leaves.count;
    for (int s = 0; s <= segs; s++) {
      const std::vector<RowPt>& rRow = rows[s];
      for (int ci = 0; ci < cols; ci++) {
        const RowPt& rp = rRow[ci];
        const double depth = thick * js::Sin(js::Pow(rp.lu, 0.55) * js::PI) * (1 - rp.x * rp.x);
        Vec3 bPt = vector3::AddS(rp.pt, rp.up, -depth);
        if (leafContext.heightOf(bPt) < leafContext.leafFloor) bPt = leafContext.liftTo(bPt, leafContext.leafFloor);
        const Vec3 bN = vector3::Norm(vector3::Add(vector3::Scale(rp.up, -1), vector3::Scale(rp.side, rp.x * 0.75)));
        leaves.vert(bPt, bN, ci / static_cast<double>(cols - 1), rp.u, color3::Scale(leafContext.abaxCol, colTint), WindU(windW, rp.u), ord, ao * 0.85);
      }
    }
    for (int s = 0; s < segs; s++)
      for (int ci = 0; ci < cols - 1; ci++) {
        const uint32_t a = botV + s * cols + ci, b = a + cols;
        leaves.quad(a, b, a + 1, b + 1);
      }
  }
  if (leafContext.counted) leafContext.counted();
}

// ---------------------------------------------------------------------------------
// A tendril: from p0 on its node's stem (rad out from it, ndDir along it) L0 long, a short
// arc then coils; a support within reach is grasped. nodeR, the stem's radius, caps its girth.
void TendrilMesh(MeshBuf& buf, const TendrilScene& sc, Vec3 p0, const Vec3& rad, const Vec3& ndDir, double tendrilLength, double coilsP,
                 double nodeR, const Col& col, const Vec3& wind, double ord, double ao) {
  Vec3 d = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.8), vector3::Scale(ndDir, 0.6)));
  double reach = tendrilLength * 0.55;
  bool grasp = false;
  // Near the ground (a creeping vine) a tendril reaches out over it, not into it
  if (p0[1] < tendrilLength && d[1] < 0.1) d = vector3::Norm({d[0], 0.1, d[2]});
  static const std::optional<Support> NO_SUPPORT;
  const std::optional<Surface> surf = QuerySurface(p0, sc.support ? *sc.support : NO_SUPPORT);
  if (surf && surf->dist > 0 && surf->dist < tendrilLength * 0.7) {
    const Vec3 to = vector3::Sub(surf->closest, p0);
    reach = vector3::Len(to);
    d = vector3::Norm(to);
    grasp = true;
  }
  std::vector<Vec3> pts{p0};
  const int n1 = 6;
  for (int k = 1; k <= n1; k++) {
    // a slight arc, sagging toward gravity when free
    const double u = static_cast<double>(k) / n1;
    const double sagV = grasp ? 0 : sc.gravityScale * 0.12 * reach * u * u;
    pts.push_back(vector3::AddS(vector3::AddS(p0, d, reach * u), sc.gravDir, sagV));
  }
  // Coil: a helix about the reach's end direction (or the support's surface)
  const Vec3 end = pts.back();
  const Vec3 axis = grasp ? vector3::Norm(vector3::Perp(sc.upAxis, surf->normal)) : d;
  const Vec3 ax = vector3::Len(axis) > 0.1 ? axis : InitNormal(d);
  const Vec3 e1 = InitNormal(ax), e2 = vector3::Cross(ax, e1);
  const double coils = js::Max(0.5, coilsP), rc = grasp ? js::Max(0.004, tendrilLength * 0.025) : tendrilLength * 0.05;
  const double pitch = rc * (grasp ? 0.9 : 0.6);
  const int nc = static_cast<int>(js::Max(8, js::Ceil(coils * 10)));
  const Vec3 ctr = vector3::AddS(end, e1, -rc);
  for (int k = 1; k <= nc; k++) {
    const double t = static_cast<double>(k) / nc, th = t * coils * js::PI * 2, rr = rc * (1 - 0.35 * t);
    pts.push_back(vector3::Add(vector3::AddS(ctr, ax, pitch * coils * t), vector3::Add(vector3::Scale(e1, js::Cos(th) * rr), vector3::Scale(e2, js::Sin(th) * rr))));
  }
  const double r0 = js::Max(0.0008, js::Min(nodeR * 0.25, tendrilLength * 0.012));
  for (Vec3& q : pts) q[1] = js::Max(q[1], r0 * 1.5); // lying on the ground at worst
  PolyTube(buf, pts, r0, r0 * 0.4, col, wind, ord, ao, true);
}

// An axis organ under the crop (the build's loadBend): the nodes of its branch round its
// base (bd: each node's place, then its transform under the crop now, ls, and under the
// full crop, lb; a transform R row by row, then t; 27 numbers a node, NaN: one not bent).
// Each vertex moves by the transforms of its nearest segment at its place along it,
// stopping at the ground; lo, its further move under the full crop.
void BendMesh(MeshBuf& buf, uint32_t b0, const std::vector<double>& bd, const Vec3& up) {
  const int n = static_cast<int>(bd.size() / 27);
  auto nodeValue = [&](int j, int k) { return bd[j * 27 + k]; };
  auto hOf = [&](const Vec3& p) { return p[0] * up[0] + p[1] * up[1] + p[2] * up[2]; };
  auto held = [&](const Vec3& p, const Vec3& to) {
    const double hp = hOf(p), ht = hOf(to);
    return ht < 0 && hp >= 0 ? vector3::Add(p, vector3::Scale(vector3::Sub(to, p), hp / (hp - ht))) : to;
  };
  struct Seg {
    int j;
    double u;
  };
  auto seg = [&](const Vec3& p) -> std::optional<Seg> { // (as alongBranch)
    std::optional<Seg> best;
    double bd2 = js::POSITIVE_INFINITY;
    for (int j = 0; j < n - 1; j++) {
      const double x0 = nodeValue(j, 0), x1 = nodeValue(j, 1), x2 = nodeValue(j, 2), e0 = nodeValue(j + 1, 0) - x0, e1 = nodeValue(j + 1, 1) - x1, e2 = nodeValue(j + 1, 2) - x2;
      const double ee = e0 * e0 + e1 * e1 + e2 * e2, q0 = p[0] - x0, q1 = p[1] - x1, q2 = p[2] - x2;
      const double u = ee > 0 ? Clamp((q0 * e0 + q1 * e1 + q2 * e2) / ee, 0, 1) : 0;
      const double r0 = q0 - e0 * u, r1 = q1 - e1 * u, r2 = q2 - e2 * u, dd = r0 * r0 + r1 * r1 + r2 * r2;
      if (dd < bd2) {
        bd2 = dd;
        best = Seg{j, u};
      }
    }
    if (best && !std::isnan(nodeValue(best->j, 3))) return best;
    return std::nullopt;
  };
  auto moved = [&](const Vec3& p, const Seg& g, int off) {
    const size_t fromOffset = g.j * 27 + off, toOffset = fromOffset + 27;
    const double u = g.u, v = 1 - u;
    Vec3 o;
    for (int r = 0; r < 3; r++)
      o[r] = p[r] + v * (bd[fromOffset + 3 * r] * p[0] + bd[fromOffset + 3 * r + 1] * p[1] + bd[fromOffset + 3 * r + 2] * p[2] + bd[fromOffset + 9 + r]) +
             u * (bd[toOffset + 3 * r] * p[0] + bd[toOffset + 3 * r + 1] * p[1] + bd[toOffset + 3 * r + 2] * p[2] + bd[toOffset + 9 + r]) - p[r];
    return o;
  };
  buf.hasLo = true;
  while (buf.lo.size() < static_cast<size_t>(b0) * 3) buf.lo.push_back(0);
  for (uint32_t i = b0; i < buf.count; i++) {
    const Vec3 p = {buf.pos[3 * i], buf.pos[3 * i + 1], buf.pos[3 * i + 2]};
    const std::optional<Seg> g = seg(p);
    if (!g) {
      buf.lo.insert(buf.lo.end(), {0, 0, 0});
      continue;
    }
    const Vec3 sp = held(p, moved(p, *g, 3)), fp = held(p, moved(p, *g, 15));
    // (lo is pushed vertex by vertex: this vertex's three are next)
    if (buf.lo.size() < static_cast<size_t>(3) * i + 3) buf.lo.resize(static_cast<size_t>(3) * i + 3, 0);
    for (int r = 0; r < 3; r++) {
      buf.pos[3 * i + r] = sp[r];
      buf.lo[3 * i + r] = fp[r] - sp[r];
    }
    if (buf.hasOrg) {
      const Vec3 q = {buf.org[3 * i], buf.org[3 * i + 1], buf.org[3 * i + 2]};
      if (const std::optional<Seg> gq = seg(q)) {
        const Vec3 qs = held(q, moved(q, *gq, 3));
        for (int r = 0; r < 3; r++) buf.org[3 * i + r] = qs[r];
      }
    }
  }
}

} // namespace verdant
