// growPlant's PASS 4, the helpers: playback's intervals, the leaf settings (useLeafCfg),
// meshed leaves (emitFoliarOrgan, head leaves), leaf templates and instances
// (src/verdant-core.js lines 3169-3570), line for line. The pass: GrowerFoliagePass.cpp.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "Params.hpp"

namespace verdant {

namespace {
constexpr double LEAF_FALL_SPAN = 0.35, LEAF_OUT_STAGGER = 0.03, LEAF_OUT_SPAN = 0.07;
inline double JsMod(double a, double b) { return std::fmod(a, b); }
} // namespace

// ---- playback's intervals ----
Grower::Span Grower::dateL(const Node& nd) const {
  if (IsUndef(nd.ts) || IsUndef(nd.th) || !std::isfinite(nd.th)) return {!IsUndef(nd.th) ? nd.th : nd.t, 0};
  return {nd.ts, (nd.th - nd.ts) / Y};
}
Grower::Span Grower::axisI(const Branch& br) const {
  const Node& n0 = *(br.hasNodesAll ? br.nodesAll : br.nodes)[0];
  return cutI(formedI(n0), {-js::Infinity, !IsUndef(br.deathX) ? br.deathX : js::Infinity});
}
Grower::Span Grower::bareCut(const Branch& br, Span I) const {
  if (!(I[0] < I[1])) return I;
  if (!br.hasBfGrid) return cutI(I, {-js::Infinity, br.bareFrom});
  const std::vector<double>& v = br.bfV;
  const double n = static_cast<double>(v.size()) - 1, h = br.bfA / n;
  auto at = [&](double x) {
    const double u = Clamp(x / h, 0, n), m = js::Min(n - 1, js::Floor(u));
    return Mix(v[static_cast<size_t>(m)], v[static_cast<size_t>(m) + 1], u - m);
  };
  const double x0 = js::Max(0, I[0]);
  if (at(x0) <= x0) return NONE;
  for (double m = js::Floor(x0 / h); m < n; m++) {
    const double xa = js::Max(x0, m * h), xb = (m + 1) * h, ga = at(xa) - xa, gb = v[static_cast<size_t>(m) + 1] - xb;
    if (gb <= 0) return {I[0], js::Min(I[1], xa + ga / js::Max(1e-12, ga - gb) * (xb - xa))};
  }
  return I;
}
Grower::Span Grower::leafI(const Branch& br, const Node& nd, bool spur) const {
  const Span t = dateL(nd);
  const Span I = cutI(formedI(nd), axisI(br));
  Span J = below(-(foliageYrs + t[0]), 1 - t[1]);
  if (br.early && !IsUndef(br.renewFrom0)) {
    const double R = br.renewFrom0, m = br.hasTsMap ? br.tsMap(R) : R;
    J = joinI(J, below(m - t[0], (R - m) / Y - t[1]));
  }
  if (spur) J = IsUndef(nd.spurOff) ? Span{-js::Infinity, js::Infinity} : joinI(J, {-js::Infinity, nd.spurOff});
  return bareCut(br, cutI(I, J));
}
static const std::vector<Branch*>* KidsOf(const Branch& br, int i) {
  const int ci = !br.crownIdx.empty() && i < static_cast<int>(br.crownIdx.size()) ? br.crownIdx[static_cast<size_t>(i)] : -1;
  if (ci < 0) return nullptr;
  auto it = br.kidsAt.find(ci);
  return it == br.kidsAt.end() || it->second.empty() ? nullptr : &it->second;
}
Grower::Span Grower::juvI(const Branch& br, int i, const Node& nd, double q) const {
  const std::vector<Branch*>* kids = KidsOf(br, i);
  if (!kids) return NONE;
  const Span t = dateL(nd);
  Span I = cutI(formedI(nd), axisI(br));
  I = cutI(I, below(-(t[0] + q * juvYrs), 1 - t[1]));
  for (const Branch* k : *kids) {
    const Span b = dateL(*(k->hasNodesAll ? k->nodesAll : k->nodes)[0]);
    I = cutI(I, below(-((1 - q) * t[0] + q * b[0]), 1 - (1 - q) * t[1] - q * b[1]));
  }
  return bareCut(br, I);
}
Grower::Span Grower::tipI(const Branch& br, const Node& pv, const Node& nd, double fs) const {
  const Span a = dateL(pv), b = dateL(nd);
  const double on = formedI(nd)[0];
  const double k = 1 - a[1] - fs * (b[1] - a[1]), x = k > 1e-12 ? (a[0] + fs * (b[0] - a[0])) / k : js::Infinity;
  return cutI({js::Max(x, formedI(pv)[0]), on}, axisI(br));
}
Grower::Span Grower::beforeKids(const Branch& br, int i, Span I) const {
  const std::vector<Branch*>* kids = KidsOf(br, i);
  if (!kids) return NONE;
  for (const Branch* k : *kids) {
    const Span b = dateL(*(k->hasNodesAll ? k->nodesAll : k->nodes)[0]);
    I = cutI(I, below(-b[0], 1 - b[1]));
  }
  return I;
}
std::optional<Grower::Span> Grower::pbLife(const Span& I, bool now) const {
  if (now) return Span{Clamp(I[0], 0, A), js::Infinity};
  const Span l = {js::Max(0, I[0]), js::Min(I[1], A)};
  if (l[1] > l[0]) return l;
  return std::nullopt;
}

double Grower::lightInst(const Vec3& p) {
  if (pbNow || !instSpan || !hasFoliageAt || !(A > 0)) return lightAt(p);
  const Span& s = *instSpan;
  const int k = static_cast<int>(Clamp(js::Round((s[0] + js::Min(s[1], A)) / 2 / A * 8), 1, 8));
  if (k == 8) return lightAt(p);
  if (!pbFields[k]) pbFields[k] = foliageAt(A * k / 8);
  return lightIn(*pbFields[k], p);
}

// ---- the leaf settings ----
std::optional<Timeline> Grower::leafLife(double r) const {
  if (!(r < L->abscission)) return std::nullopt;
  const double u = r / L->abscission, out = cfg.leafOutTime + LEAF_OUT_STAGGER * u, g = cfg.leafFallTime + LEAF_FALL_SPAN * u;
  return Timeline{out, out + LEAF_OUT_SPAN, g, g};
}
void Grower::useLeafCfg(const Params* c, bool force) {
  if (L == c && !force) return;
  L = c;
  springCol = HexRgb(L->leafSpringColor.view());
  summerCol = HexRgb(L->leafSummerColor.view());
  autumnCol = HexRgb(L->leafAutumnColor.view());
  varCol = HexRgb(L->variegationColor.view());
  baseLeafCol = Col::sized(9);
  const Vec3 aut = V3::Lerp(summerCol.first(), autumnCol.first(), L->abscission);
  for (int k = 0; k < 3; k++) {
    baseLeafCol[k] = springCol[k];
    baseLeafCol[3 + k] = summerCol[k];
    baseLeafCol[6 + k] = aut[k];
  }
  abaxCol = HexRgb(L->abaxialColor.view());
  peakPow = js::Log(0.5) / js::Log(Clamp(L->laminaPeak, 0.15, 0.85));
  vFoldRad = Deg2rad(L->bladeVFold);
  vernCoil = (1 - age) * (L->leafComplexity == LeafComplexity::Pinnate ? 2.4 : 0.4);
}
LeafCtx& Grower::bladeX() {
  LeafCtx& X = bx;
  X.L = L;
  X.LEAF_FLOOR = LEAF_FLOOR;
  X.abaxCol = abaxCol;
  X.alongSubstrate = fAlong;
  X.baseLeafCol = baseLeafCol;
  X.bladeLod = bladeLod;
  X.gravDir = gravDir;
  X.heightOf = fHeight;
  X.leafRNG = &leafSrc;
  X.leaves = leaves;
  X.liftTo = fLift;
  X.lightAt = fLight;
  X.leafAgeNow = leafAgeNow;
  X.furl = leafFurl;
  X.wilt = leafWilt;
  X.peakPow = peakPow;
  X.s_g = s_g;
  X.upAxis = upAxis;
  X.vFoldRad = vFoldRad;
  X.varCol = varCol;
  X.vernCoil = vernCoil;
  X.waterY = waterY;
  X.counted = fCount;
  return X;
}

// ---- meshed leaves ----
void Grower::emitHeadLeaf(const Vec3& base, const Vec3& rad0, double t, double R, double elong, double wrapRad, double peel,
                          const Col& col, const Vec3& wind, double ao) {
  MeshBuf& lv = *leaves;
  const double sc = Mix(0.42, 1.0, t), Rs = R * sc, Hs = R * elong * sc;
  const Vec3 C = V3::AddS(base, upAxis, Hs), side = V3::Norm(V3::Cross(upAxis, rad0));
  const double lam0 = 0.22, lam1 = js::PI * Mix(1.25, 0.9, t), wMax = js::Min(wrapRad, js::PI * 0.98) * 0.5;
  const int rows = 24, cols = 20, stride = cols + 1;
  const uint32_t bv = lv.count;
  const Col ribC = C3::Lerp(col, LinRgb(0.94, 0.95, 0.82), 0.4);
  const Col rimC = C3::Scale(C3::Lerp(col, LinRgb(0.30, 0.52, 0.40), 0.45), 0.92);
  for (int i = 0; i <= rows; i++) {
    const double u = static_cast<double>(i) / rows, lam = Mix(lam0, lam1, u);
    const Vec3 mid = V3::Add(V3::Scale(upAxis, -js::Cos(lam)), V3::Scale(rad0, js::Sin(lam)));
    const double halfW = i < rows ? wMax * js::Pow(js::Sin(js::PI * Mix(0.12, 0.88, u)), 0.35) : 0;
    const double lift = peel * t * t * u * u * u * R * 0.7;
    for (int j = 0; j <= cols; j++) {
      const double v = (static_cast<double>(j) / cols) * 2 - 1, be = v * halfW;
      const Vec3 q = V3::Add(V3::Scale(mid, js::Cos(be)), V3::Scale(side, js::Sin(be)));
      const double qu = V3::Dot(q, upAxis);
      const Vec3 qh = V3::Sub(q, V3::Scale(upAxis, qu));
      const Vec3 nrm = V3::Norm(V3::Add(V3::Scale(qh, 1 / Rs), V3::Scale(upAxis, qu / Hs)));
      const double rib = js::Exp(-(v * 6) * (v * 6));
      const double ph = JsMod(u * 5.5 - js::Abs(v) * 1.6, 1);
      const double vein = js::Abs(v) > 0.08 ? js::Exp(-js::Pow(js::Min(ph, 1 - ph) * 9, 2)) * (1 - 0.6 * js::Abs(v)) : 0;
      const double edge = js::Pow(js::Abs(v), 6) * (0.5 + 0.5 * js::Sin(u * 23 + t * 7)) * R * 0.06 * sc;
      const Vec3 pt = V3::AddS(V3::Add(V3::AddS(C, qh, Rs), V3::Scale(upAxis, qu * Hs)), nrm,
                               lift * (1 - 0.5 * v * v) + (rib * 0.012 + vein * 0.006) * Rs + edge);
      const Col c = C3::Lerp(C3::Lerp(C3::Lerp(col, rimC, js::Pow(js::Abs(v), 3)), ribC, rib), C3::Lerp(col, ribC, 0.55), vein);
      lv.vert(pt, nrm, static_cast<double>(j) / cols, u, c, {wind[0], Clamp(wind[1] + u * 0.15, 0, 1), wind[2]}, 1, ao);
    }
  }
  for (int i = 0; i < rows; i++)
    for (int j = 0; j < cols; j++) {
      const uint32_t a = bv + static_cast<uint32_t>(i * stride + j), b = a + stride;
      lv.quad(a, b, a + 1, b + 1);
    }
}

void Grower::emitFoliarOrgan(const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double sz, const Vec3& windW,
                             double ord, std::optional<double> archOverride, double colTint) {
  MeshBuf* buf = leaves;
  const std::optional<Timeline> keep = buf->tlNow;
  const std::optional<Vec3> keepO = buf->orgNow;
  buf->tlNow = leafLife(leafSrc.next());
  buf->orgNow = buf->tlNow ? std::optional<Vec3>(baseP) : std::nullopt;
  emitFoliarOrganBody(baseP, outDir, sideHint, sz, windW, ord, archOverride, colTint);
  buf->tlNow = keep;
  buf->orgNow = keepO;
}
void Grower::emitFoliarOrganBody(const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double sz, const Vec3& windW,
                                 double ord, std::optional<double> archOverride, double colTint) {
  const double arch = archOverride ? *archOverride : L->bladeArch;
  if (L->leafComplexity == LeafComplexity::SpineCluster) {
    MeshBuf& lv = *leaves;
    const double ao = Clamp(lightAt(baseP), 0.22, 1.0);
    const Vec3 radCol = HexRgb(L->spineColor.view()), cenCol = HexRgb(L->centralSpineColor.view());
    const double jit = Clamp(L->spineLengthJitter, 0, 1);
    auto emitSpine = [&](double az, double tilt, double len, double halfW, const Vec3& col) {
      const Vec3 rad = V3::RotAxis(sideHint, outDir, az);
      const Vec3 spD = V3::Norm(V3::Add(V3::Scale(outDir, js::Cos(tilt)), V3::Scale(rad, js::Sin(tilt))));
      const Vec3 sSide = V3::Norm(V3::Cross(spD, rad));
      const Vec3 sN = V3::Norm(V3::Cross(sSide, spD));
      const uint32_t bV = lv.count;
      lv.vert(V3::AddS(baseP, sSide, -halfW), sN, 0, 0, col, windW, ord, ao);
      lv.vert(V3::AddS(baseP, sSide, halfW), sN, 1, 0, col, windW, ord, ao);
      lv.vert(V3::AddS(baseP, spD, len), sN, 0.5, 1, V3::Scale(col, 0.85), windW, ord, ao);
      lv.tri(bV, bV + 1, bV + 2);
    };
    if (L->areoleSize > 0) {
      const double padR = sz * L->areoleSize;
      const uint32_t bV = lv.count;
      const Vec3 padC = HexRgb(L->areoleColor.view());
      const Vec3 pc = V3::AddS(baseP, outDir, padR * 0.15);
      lv.vert(pc, outDir, 0.5, 0.5, padC, windW, ord, ao);
      for (int k = 0; k < 6; k++) {
        const Vec3 rr = V3::RotAxis(sideHint, outDir, (k / 6.0) * js::PI * 2);
        lv.vert(V3::AddS(baseP, rr, padR), outDir, 0.5, 0.5, padC, windW, ord, ao);
      }
      for (int k = 0; k < 6; k++) lv.tri(bV, bV + 1 + k, bV + 1 + ((k + 1) % 6));
    }
    const double nSp = js::Max(0, js::Round(L->spineCount)), spread = Deg2rad(L->spineSpreadDeg);
    const double halfW = sz * L->spineWidth * 0.5, az0 = leafSrc.range(0, js::PI * 2);
    for (double k = 0; k < nSp; k++) {
      const double az = az0 + ((k + 0.5 * leafSrc.nextSigned()) / js::Max(1, nSp)) * js::PI * 2;
      const double tilt = spread * (1 + 0.15 * leafSrc.nextSigned());
      const double len = sz * (1 - jit * leafSrc.next());
      const Vec3 col = V3::Scale(radCol, 1 + 0.12 * leafSrc.nextSigned());
      emitSpine(az, tilt, len, halfW, col);
    }
    const double nC = js::Max(0, js::Round(L->centralSpineCount));
    for (double k = 0; k < nC; k++) {
      const double az = az0 + (k / js::Max(1, nC)) * js::PI * 2 + leafSrc.nextSigned() * 0.4;
      const double tilt = nC == 1 ? Deg2rad(8) * leafSrc.next() : Deg2rad(L->centralSpineSpreadDeg) * (1 + 0.2 * leafSrc.nextSigned());
      const double len = sz * L->centralSpineLength * (1 - jit * 0.5 * leafSrc.next());
      emitSpine(az, tilt, len, halfW * 1.6, cenCol);
    }
    leafCount++;
    return;
  }
  if (L->leafComplexity == LeafComplexity::Pinnate) {
    FrondMesh(bladeX(), baseP, outDir, sideHint, sz, windW, ord, arch, colTint);
    return;
  }
  if (L->leafComplexity == LeafComplexity::Palmate) {
    const double lobes = Clamp(js::Round(L->pinnaePairs), 3, 60);
    const double petL = sz * L->petioleRatio;
    const Vec3 fanP = V3::AddS(baseP, outDir, petL);
    if (petL > 0.005) {
      const double petR = js::Max(0.002, sz * 0.01);
      LeafTube(*leaves, baseP, fanP, petR, petR * 0.8, C3::Scale(baseLeafCol, 0.8), windW, ord, Clamp(lightAt(baseP), 0.22, 1.0));
    }
    const Vec3 up = V3::Norm(V3::Cross(sideHint, outDir));
    for (double k = 0; k < lobes; k++) {
      const double f = lobes > 1 ? (k / (lobes - 1)) * 2 - 1 : 0;
      const Vec3 lDir = V3::Norm(V3::RotAxis(outDir, up, f * Deg2rad(L->palmateSpreadDeg)));
      const Vec3 lSide = V3::Norm(V3::Cross(up, lDir));
      const double lLen = sz * (1 - L->petioleRatio) * (1 - 0.32 * js::Abs(f));
      BladeMesh(bladeX(), fanP, lDir, lSide, lLen, lLen * L->laminaAspect * 0.42, arch * 0.6, L->laminaCamber, L->marginRuffle, 0,
                windW, ord, colTint);
    }
    return;
  }
  BladeMesh(bladeX(), baseP, outDir, sideHint, sz, sz * L->laminaAspect * 0.5, arch, L->laminaCamber, L->marginRuffle,
            L->petioleRatio, windW, ord, colTint);
}

void Grower::emitStalk(const Vec3& p0, const Vec3& p1, double r0, double r1, const Col& col, const Vec3& w, double ord,
                       double ao, double archY, const std::optional<Vec3>& ctrl, int segs, MeshBuf& buf) {
  if (V3::Len(V3::Sub(p1, p0)) < 1e-4) return;
  const int sides = 5, stride = sides + 1;
  const uint32_t baseV = buf.count;
  const Vec3 mid = ctrl ? *ctrl : V3::Add(V3::Lerp(p0, p1, 0.5), {0, V3::Len(V3::Sub(p1, p0)) * archY, 0});
  Vec3 prevD = V3::Norm(V3::Sub(mid, p0)), n = InitNormal(prevD);
  for (int i = 0; i <= segs; i++) {
    const double t = static_cast<double>(i) / segs, it = 1 - t;
    const Vec3 pt = {it * it * p0[0] + 2 * it * t * mid[0] + t * t * p1[0], it * it * p0[1] + 2 * it * t * mid[1] + t * t * p1[1],
                     it * it * p0[2] + 2 * it * t * mid[2] + t * t * p1[2]};
    const Vec3 tan = V3::Norm({2 * it * (mid[0] - p0[0]) + 2 * t * (p1[0] - mid[0]), 2 * it * (mid[1] - p0[1]) + 2 * t * (p1[1] - mid[1]),
                               2 * it * (mid[2] - p0[2]) + 2 * t * (p1[2] - mid[2])});
    n = Transport(prevD, n, tan);
    prevD = tan;
    const Vec3 b = V3::Cross(tan, n);
    const double r = Mix(r0, r1, t);
    for (int j = 0; j <= sides; j++) {
      const double th = (static_cast<double>(j) / sides) * js::PI * 2;
      const Vec3 nr = V3::Add(V3::Scale(n, js::Cos(th)), V3::Scale(b, js::Sin(th)));
      buf.vert(V3::AddS(pt, nr, r), nr, static_cast<double>(j) / sides, t, col, {w[0], w[1] * t, w[2]}, ord, ao);
    }
  }
  for (int i = 0; i < segs; i++)
    for (int j = 0; j < sides; j++) {
      const uint32_t a = baseV + static_cast<uint32_t>(i * stride + j), b = a + stride;
      buf.quad(a, a + 1, b, b + 1);
    }
}

// ---- leaf instancing ----
static double MeshArea(const MeshBuf& m) {
  double a = 0;
  for (size_t i = 0; i < m.idx.size(); i += 3) {
    auto P = [&](uint32_t v) { return Vec3{m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]}; };
    const Vec3 p = P(m.idx[i]), q = P(m.idx[i + 1]), r = P(m.idx[i + 2]);
    a += 0.5 * V3::Len(V3::Cross(V3::Sub(q, p), V3::Sub(r, p)));
  }
  return a;
}
static double VariantDraw(int v, uint32_t salt, int i) {
  return Hash32(0x5eed5eed, salt, v, i) / 4294967296.0 * 2 - 1;
}

std::vector<int> Grower::leafTemplates(const Params* c, std::optional<double> coil) {
  auto& byC = leafTmplOf[c];
  auto found = byC.find(coil);
  if (found != byC.end()) return found->second;
  std::vector<int> ids;
  MeshBuf* keepBuf = leaves;
  const DrawSource keepSrc = leafSrc;
  const double keepCount = leafCount;
  const Params* keepL = L;
  Params c0 = *c;
  c0.sag = 0;
  c0.normalBias = 0;
  useLeafCfg(&c0, true);
  if (coil) vernCoil = *coil;
  const Vec3 T = V3::Scale(upAxis, 1000);
  const int nVar = static_cast<int>(Clamp(js::Round(c->leafVariants), 1, 16));
  const double oj = Clamp(js::OrElse(c->leafOutlineJitter, 0), 0, 1);
  for (int v = 0; v < nVar; v++) {
    const double phase = ((v + 0.5) / nVar) * js::PI * 2;
    Params cv;
    if (oj > 0) {
      auto h = [v](int i) { return VariantDraw(v, 0x1eaf, i); };
      cv = *c;
      cv.sag = 0;
      cv.normalBias = 0;
      cv.marginLobeDepth = Clamp(js::OrElse(c->marginLobeDepth, 0) * (1 + oj * 0.6 * h(1)), 0, 0.95);
      cv.marginSerration = js::Max(0, js::OrElse(c->marginSerration, 0) * (1 + oj * 0.6 * h(2)));
      cv.laminaApexShape = Clamp(js::OrElse(c->laminaApexShape, 0) + oj * 0.5 * h(3), 0, 1);
      useLeafCfg(&cv, true);
      if (coil) vernCoil = *coil;
    }
    PRNG spineRng(Hash32(0x5917e, v));
    leafSrc = c->leafComplexity == LeafComplexity::SpineCluster ? DrawSource::live(spineRng) : DrawSource::tmpl(phase);
    std::vector<MeshBuf> lods;
    bladeLenMaxV = 0;
    bx.bladeLenMax = &bladeLenMaxV;
    for (int lv = 0; lv < BLADE_LOD_LEVELS; lv++) {
      bladeLod = lv;
      MeshBuf tm;
      leaves = &tm;
      emitFoliarOrgan(T, {0, 0, 1}, {1, 0, 0}, 1, {0, 0, 0}, 0);
      for (size_t i = 0; i < tm.pos.size(); i += 3) {
        tm.pos[i] -= T[0];
        tm.pos[i + 1] -= T[1];
        tm.pos[i + 2] -= T[2];
      }
      for (double& a : tm.ao) a = 1;
      if (lv > 0) {
        const double k = MeshArea(lods[0]) / js::Max(1e-12, MeshArea(tm));
        if (k > 0.5 && k < 3)
          for (size_t i = 0; i < tm.pos.size(); i += 3) tm.pos[i] *= k;
      }
      leaves = keepBuf;
      lods.push_back(std::move(tm));
    }
    bladeLod = 0;
    const bool compound = c->leafComplexity == LeafComplexity::Pinnate || c->leafComplexity == LeafComplexity::Palmate;
    const double lodSize = compound && bladeLenMaxV > 0 && bladeLenMaxV < 1 ? bladeLenMaxV : UNDEFINED_NUMBER;
    bx.bladeLenMax = nullptr;
    ids.push_back(static_cast<int>(leafSets.size()));
    LeafSet st;
    st.lods = std::move(lods);
    st.bladeLods = true;
    st.lodSize = lodSize;
    leafSets.push_back(std::move(st));
    if (oj > 0) useLeafCfg(&c0, true); // (cv goes out of scope: L back on c0, which derives the same)
  }
  leaves = keepBuf;
  leafSrc = keepSrc;
  leafCount = keepCount;
  L = nullptr;
  useLeafCfg(keepL);
  byC[coil] = ids;
  return ids;
}

void Grower::addLeafInstance(LeafSet& set, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double len,
                             const Vec3& windW, double ord) {
  const Vec3 d = V3::Norm(outDir);
  Vec3 x = V3::Perp(sideHint, d);
  x = V3::Len(x) < 1e-4 ? V3::Scale(InitNormal(d), -1) : V3::Norm(x);
  const Vec3 y = V3::Norm(V3::Cross(V3::Scale(x, -1), d));
  double bxv = 0, byv = 0, th = 0;
  const double kg = s_g * L->sag * 0.42;
  const Vec3 gp = V3::Perp(gravDir, d);
  if (kg > 0 && V3::Len(gp) > 1e-4) {
    const double a0 = js::Acos(Clamp(V3::Dot(d, gravDir), -1, 1));
    th = a0 - 2 * js::Atan(js::Tan(a0 / 2) * js::Exp(-kg * len));
    const Vec3 b = V3::Norm(gp);
    bxv = V3::Dot(b, x);
    byv = V3::Dot(b, y);
  }
  const double ao = Clamp(lightInst(baseP), 0.22, 1.0);
  set.inst.insert(set.inst.end(), {baseP[0], baseP[1], baseP[2], x[0] * len, x[1] * len, x[2] * len, y[0] * len, y[1] * len,
                                   y[2] * len, d[0] * len, d[1] * len, d[2] * len, bxv, byv, th, L->normalBias, 1, ord, ao,
                                   windW[0], windW[1], windW[2]});
  set.timeline.insert(set.timeline.end(), instLife.begin(), instLife.end());
  const Span life = instSpan ? *instSpan : Span{0, js::Infinity};
  set.life.insert(set.life.end(), life.begin(), life.end());
  set.car.push_back(carNow);
  set.n++;
}

std::vector<NodeFrame> Grower::frames(const std::vector<Node*>& N) const {
  std::vector<NodeFrame> F;
  F.reserve(N.size());
  for (const Node* n : N) F.push_back({n->pos, n->dir, n->normal, n->radius, n->wind, n->ao});
  return F;
}

} // namespace verdant
