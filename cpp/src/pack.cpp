// The plant as the API's PlantOutput and its Templates (src/verdant-output.js packPlant),
// written to a Tape the glue (src/verdant-wasm.js) reads: meshes as streams, instances
// quantised, tubes packed, organ sets as BladeOrganSets, FrondOrganSets, LinearOrganSets or
// the recorded form (the core's organ set as the JavaScript core keeps it). What the
// glue adds: each template's content id (templateId) and the plant's key (plantKey), and
// which templates the receiver already holds.
#include "pack.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace verdant {

namespace {

constexpr int STRIDE = 22;

const char* const BLADE_KEYS[] = {"buoyancy", "midribColor", "midribRadius", "floatingLeafFraction", "laminaCamber", "marginRuffle", "padSinusDeg",
                                  "petioleRatio", "laminaApexShape", "laminaBaseShape", "laminaBendDeg", "laminaClosure", "laminaHolePosition",
                                  "laminaHoleSize", "laminaHoles", "laminaTearDepth", "laminaTearDroop", "laminaTearGap", "laminaTears",
                                  "laminaThickness", "leafComplexity", "marginLobeDepth", "marginLobes", "marginRuffleCycles", "marginSerration",
                                  "marginTeeth", "normalBias", "petioleInsertion", "petioleThickness", "pitcherHood", "pitcherLip",
                                  "pitcherMouthSlope", "pitcherWing", "sag", "variegation"};
const char* const FROND_KEYS[] = {"circinateCoil", "compoundOrder", "laminaAspect", "petioleRatio", "pinnaAngleDeg", "pinnaApexSweepDeg",
                                  "pinnaDroopDeg", "pinnaLengthFrac", "pinnaTerminal", "pinnaePairs", "rachisRadiusFrac", "stipeColor",
                                  "subPinnaePairs", "bladeArch"};
constexpr size_t N_BLADE = sizeof(BLADE_KEYS) / sizeof(BLADE_KEYS[0]), N_FROND = sizeof(FROND_KEYS) / sizeof(FROND_KEYS[0]);

// ---- FNV-1a 64 over bytes (the grouping key of a template's content) ----
struct Fnv {
  uint64_t h = 0xcbf29ce484222325ull;
  void bytes(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
  }
  void num(double v) { bytes(&v, 8); }
  void str(const char* s) { bytes(s, std::strlen(s) + 1); }
};

// ---- streams ----
struct Stream {
  uint32_t vertexCount = 0;
  std::vector<float> position, normal, uv, color, color2, color3, timeline, origin, loadOffset, wind, order, ao;
  bool hasColor2 = false, hasColor3 = false, hasTimeline = false, hasOrigin = false, hasLoad = false;
  std::vector<uint32_t> index;
};
std::vector<float> f32(const std::vector<double>& v) { return std::vector<float>(v.begin(), v.end()); }
Stream stream(const MeshBuf& m) {
  Stream s;
  s.vertexCount = m.count;
  s.position = f32(m.pos);
  s.normal = f32(m.norm);
  s.uv = f32(m.uv);
  s.color = f32(m.col);
  s.wind = f32(m.wind);
  s.order = f32(m.order);
  s.ao = f32(m.ao);
  s.index = m.idx;
  if (!m.colK.empty()) {
    s.color2 = f32(m.colK[0]);
    s.hasColor2 = true;
    if (m.colK.size() > 1) {
      s.color3 = f32(m.colK[1]);
      s.hasColor3 = true;
    }
  }
  if (m.hasTl) { s.timeline = f32(m.tl); s.hasTimeline = true; }
  if (m.hasOrg) { s.origin = f32(m.org); s.hasOrigin = true; }
  if (m.hasLo) { s.loadOffset = f32(m.lo); s.hasLoad = true; }
  return s;
}
void hashStream(Fnv& h, const Stream* s) {
  if (!s) { h.str("null"); return; }
  h.num(s->vertexCount);
  auto arr = [&](const char* k, const std::vector<float>& a, bool has) {
    h.str(k);
    h.num(has ? double(a.size()) : -1);
    if (has) h.bytes(a.data(), a.size() * 4);
  };
  arr("position", s->position, true);
  arr("normal", s->normal, true);
  arr("uv", s->uv, true);
  arr("color", s->color, true);
  arr("color2", s->color2, s->hasColor2);
  arr("color3", s->color3, s->hasColor3);
  arr("timeline", s->timeline, s->hasTimeline);
  arr("origin", s->origin, s->hasOrigin);
  arr("loadOffset", s->loadOffset, s->hasLoad);
  arr("wind", s->wind, true);
  arr("order", s->order, true);
  arr("ao", s->ao, true);
  h.str("index");
  h.num(double(s->index.size()));
  h.bytes(s->index.data(), s->index.size() * 4);
}
void writeStream(Tape& T, const Stream& s) {
  size_t n = 9 + s.hasColor2 + s.hasColor3 + s.hasTimeline + s.hasOrigin + s.hasLoad;
  T.obj(n);
  T.key("vertexCount"); T.num(s.vertexCount);
  T.key("position"); T.f32(s.position);
  T.key("normal"); T.f32(s.normal);
  T.key("uv"); T.f32(s.uv);
  T.key("color"); T.f32(s.color);
  T.key("wind"); T.f32(s.wind);
  T.key("order"); T.f32(s.order);
  T.key("ao"); T.f32(s.ao);
  T.key("index"); T.buf(Tape::U32, s.index.data(), s.index.size());
  if (s.hasColor2) { T.key("color2"); T.f32(s.color2); }
  if (s.hasColor3) { T.key("color3"); T.f32(s.color3); }
  if (s.hasTimeline) { T.key("timeline"); T.f32(s.timeline); }
  if (s.hasOrigin) { T.key("origin"); T.f32(s.origin); }
  if (s.hasLoad) { T.key("loadOffset"); T.f32(s.loadOffset); }
}
// a box round a stream's vertices and where the full crop moves them
void streamBounds(const Stream& s, Vec3& lo, Vec3& hi) {
  const auto& p = s.position;
  for (size_t i = 0; i < p.size(); i += 3)
    for (size_t k = 0; k < 3; k++) {
      const double v = p[i + k], w = s.hasLoad ? v + double(s.loadOffset[i + k]) : v;
      lo[k] = js::min({lo[k], v, w});
      hi[k] = js::max({hi[k], v, w});
    }
}

// ---- templates ----
struct Part {
  const char* material;
  std::vector<std::optional<Stream>> lods;
};
struct Templ {
  const char* kind;
  std::vector<Part> parts;
  const char* lodKind;
  bool hasLodRows = false, sizeFirst = false;  // (a cluster's: lodSize before lodRows)
  double lodSize = kUndef, needleWidth = kUndef;
  const char* timeline = nullptr;
  bool hasCollider = false;
  const char* colType = "capsule";
  double colR = 0, colH = 0, colM = 0;
  Vec3 bmin{}, bmax{};
  uint64_t key = 0;
};
void finishTempl(Templ& t) {
  Fnv h;
  h.str(t.kind);
  h.str(t.lodKind);
  h.num(t.hasLodRows);
  h.num(t.needleWidth);
  h.num(double(t.parts.size()));
  h.num(t.lodSize);
  h.str(t.timeline ? t.timeline : "-");
  h.num(t.hasCollider);
  if (t.hasCollider) { h.num(t.colR); h.num(t.colH); h.num(t.colM); }
  for (const Part& p : t.parts) {
    h.str(p.material);
    h.num(double(p.lods.size()));
    for (const auto& s : p.lods) hashStream(h, s ? &*s : nullptr);
  }
  t.key = h.h;
  Vec3 lo{js::Infinity, js::Infinity, js::Infinity}, hi{-js::Infinity, -js::Infinity, -js::Infinity};
  for (const Part& p : t.parts)
    if (!p.lods.empty() && p.lods[0]) streamBounds(*p.lods[0], lo, hi);
  if (lo[0] <= hi[0]) { t.bmin = lo; t.bmax = hi; } else { t.bmin = {0, 0, 0}; t.bmax = {0, 0, 0}; }
}
void writeBounds(Tape& T, const Vec3& a, const Vec3& b) {
  T.obj(2);
  T.key("min"); T.vec3(a);
  T.key("max"); T.vec3(b);
}
void writeTempl(Tape& T, const Templ& t) {
  T.obj(4 + t.hasLodRows + !isUndef(t.lodSize) + !isUndef(t.needleWidth) + (t.timeline != nullptr) + t.hasCollider);
  T.key("kind"); T.str(t.kind);
  T.key("parts");
  T.arr(t.parts.size());
  for (const Part& p : t.parts) {
    T.obj(2);
    T.key("material"); T.str(p.material);
    T.key("lods");
    T.arr(p.lods.size());
    for (const auto& s : p.lods) {
      if (s) writeStream(T, *s);
      else T.nul();
    }
  }
  T.key("lodKind"); T.str(t.lodKind);
  if (t.sizeFirst && !isUndef(t.lodSize)) { T.key("lodSize"); T.num(t.lodSize); }
  if (t.hasLodRows) { T.key("lodRows"); T.nums({0, 8, 4, 2, 1}); }
  if (!t.sizeFirst && !isUndef(t.lodSize)) { T.key("lodSize"); T.num(t.lodSize); }
  if (!isUndef(t.needleWidth)) { T.key("needleWidth"); T.num(t.needleWidth); }
  if (t.timeline) { T.key("timeline"); T.str(t.timeline); }
  if (t.hasCollider) {
    T.key("collider");
    T.obj(4);
    T.key("type"); T.str(t.colType);
    T.key("radius"); T.num(t.colR);
    T.key("height"); T.num(t.colH);
    T.key("massKg"); T.num(t.colM);
  }
  T.key("bounds"); writeBounds(T, t.bmin, t.bmax);
}

// ---- quantised instance sets ----
uint16_t toHalf(double v) {
  const float f = static_cast<float>(v);
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t sign = (x >> 16) & 0x8000, e = (x >> 23) & 0xff, m = x & 0x7fffff;
  if (e == 0xff) return static_cast<uint16_t>(sign | 0x7c00 | (m ? 0x200 : 0));
  const int he = static_cast<int>(e) - 127 + 15;
  if (he >= 0x1f) return static_cast<uint16_t>(sign | 0x7c00);
  if (he <= 0) {
    if (he < -10) return static_cast<uint16_t>(sign);
    const uint32_t mm = m | 0x800000, shift = static_cast<uint32_t>(14 - he), half = 1u << (shift - 1);
    uint32_t r = mm >> shift;
    const uint32_t rest = mm & ((1u << shift) - 1);
    if (rest > half || (rest == half && (r & 1))) r++;
    return static_cast<uint16_t>(sign | r);
  }
  uint32_t r = (static_cast<uint32_t>(he) << 10) | (m >> 13);
  const uint32_t rest = m & 0x1fff;
  if (rest > 0x1000 || (rest == 0x1000 && (r & 1))) r++;
  return static_cast<uint16_t>(sign | r);
}
double fromHalf(uint16_t h) {
  const int e = (h >> 10) & 0x1f, m = h & 0x3ff;
  const double sg = (h & 0x8000) ? -1 : 1;
  return sg * (e == 0 ? m * std::ldexp(1.0, -24) : e == 31 ? (m ? js::NaN : js::Infinity) : (1 + m / 1024.0) * std::ldexp(1.0, e - 15));
}
double unorm(double v, double lo, double span, double max, int dir = 0) {
  if (!(span > 0)) return 0;
  const double t = js::min(1, js::max(0, (v - lo) / span)) * max;
  return dir < 0 ? js::floor(t + 1e-9) : dir > 0 ? js::ceil(t - 1e-9) : js::round(t);
}
double snorm(double v, double max) { return js::round(js::min(1, js::max(-1, v)) * max); }
constexpr double ALWAYS_AT = -1, NEVER_AT = 1e6, TIME_ALWAYS = -2, TIME_NEVER = 3;
int timeKind(double v) { return v <= ALWAYS_AT ? 0 : v >= NEVER_AT ? 255 : -1; }

template <class T>
void put(std::vector<uint8_t>& b, size_t at, T v) { std::memcpy(b.data() + at, &v, sizeof(T)); }
template <class T>
T get(const std::vector<uint8_t>& b, size_t at) {
  T v;
  std::memcpy(&v, b.data() + at, sizeof(T));
  return v;
}

struct Row {
  const std::vector<double>* inst;
  size_t j;
  const std::vector<double>* tl;
  const std::vector<double>* lo;
  const std::vector<double>* life;
  const std::vector<double>* anchor;
};
// a quantised set as written (for the plant's box) and its tape
struct QSet {
  int templ;
  uint32_t count;
  std::vector<uint8_t> inst;
  Vec3 pmin, prange;
  double cLo, cHi, swayMax, pLo, pHi, normalUp;
  bool hasTimeline = false, timelineStream = false;
  std::array<double, 4> tmin{}, trange{};
  std::vector<uint8_t> t8;
  bool hasLife = false;
  std::vector<uint16_t> life;
  double lifeMax = 0;
  bool hasAnchor = false;
  std::vector<uint32_t> anchor;
  double bendMax = 0;
  std::vector<uint8_t> bend;
  double loadMax = 0;
  std::vector<int16_t> load;
};
QSet quantiseSet(int templ, const std::vector<Row>& rows, bool timed, bool bends, double normalUp, double age) {
  QSet S;
  S.templ = templ;
  const size_t n = rows.size();
  S.count = static_cast<uint32_t>(n);
  Vec3 lo3{js::Infinity, js::Infinity, js::Infinity}, hi3{-js::Infinity, -js::Infinity, -js::Infinity};
  double cLo = js::Infinity, cHi = -js::Infinity, swayMax = 0, pLo = js::Infinity, pHi = -js::Infinity, bendMax = 0, loadMax = 0;
  for (const Row& r : rows) {
    const std::vector<double>& I = *r.inst;
    const size_t o = r.j * STRIDE;
    for (size_t k = 0; k < 3; k++) {
      lo3[k] = js::min(lo3[k], I[o + k]);
      hi3[k] = js::max(hi3[k], I[o + k]);
    }
    cLo = js::min(cLo, I[o + 16]);
    cHi = js::max(cHi, I[o + 16]);
    swayMax = js::max(swayMax, I[o + 19]);
    pLo = js::min(pLo, I[o + 21]);
    pHi = js::max(pHi, I[o + 21]);
  }
  const Vec3 range3 = {hi3[0] - lo3[0], hi3[1] - lo3[1], hi3[2] - lo3[2]};
  std::vector<uint8_t>& bytes = S.inst;
  bytes.assign(n * 24, 0);
  for (size_t i = 0; i < n; i++) {
    const std::vector<double>& I = *rows[i].inst;
    const size_t o = rows[i].j * STRIDE, b = i * 24;
    for (size_t k = 0; k < 3; k++) put<uint16_t>(bytes, b + k * 2, static_cast<uint16_t>(unorm(I[o + k], lo3[k], range3[k], 65535)));
    const Vec3 X{I[o + 3], I[o + 4], I[o + 5]}, Y{I[o + 6], I[o + 7], I[o + 8]}, Z{I[o + 9], I[o + 10], I[o + 11]};
    const double s = js::hypot(Z[0], Z[1], Z[2]);
    if (!(s > 1e-12) && js::hypot({X[0], X[1], X[2], Y[0], Y[1], Y[2]}) <= 1e-12) put<int16_t>(bytes, b + 14, 32767);
    else {
      put<uint16_t>(bytes, b + 6, toHalf(s));
      const double m00 = X[0] / s, m10 = X[1] / s, m20 = X[2] / s, m01 = Y[0] / s, m11 = Y[1] / s, m21 = Y[2] / s, m02 = Z[0] / s, m12 = Z[1] / s,
                   m22 = Z[2] / s;
      double qx, qy, qz, qw;
      const double tr = m00 + m11 + m22;
      if (tr > 0) {
        const double t = js::sqrt(tr + 1) * 2;
        qw = t / 4; qx = (m21 - m12) / t; qy = (m02 - m20) / t; qz = (m10 - m01) / t;
      } else if (m00 > m11 && m00 > m22) {
        const double t = js::sqrt(1 + m00 - m11 - m22) * 2;
        qw = (m21 - m12) / t; qx = t / 4; qy = (m01 + m10) / t; qz = (m02 + m20) / t;
      } else if (m11 > m22) {
        const double t = js::sqrt(1 + m11 - m00 - m22) * 2;
        qw = (m02 - m20) / t; qx = (m01 + m10) / t; qy = t / 4; qz = (m12 + m21) / t;
      } else {
        const double t = js::sqrt(1 + m22 - m00 - m11) * 2;
        qw = (m10 - m01) / t; qx = (m02 + m20) / t; qy = (m12 + m21) / t; qz = t / 4;
      }
      const double ql = js::hypot({qx, qy, qz, qw}) * (qw < 0 ? -1 : 1);
      put<int16_t>(bytes, b + 8, static_cast<int16_t>(snorm(qx / ql, 32767)));
      put<int16_t>(bytes, b + 10, static_cast<int16_t>(snorm(qy / ql, 32767)));
      put<int16_t>(bytes, b + 12, static_cast<int16_t>(snorm(qz / ql, 32767)));
      put<int16_t>(bytes, b + 14, static_cast<int16_t>(snorm(qw / ql, 32767)));
    }
    bytes[b + 16] = static_cast<uint8_t>(unorm(I[o + 18], 0, 1, 255));
    bytes[b + 17] = static_cast<uint8_t>(unorm(I[o + 16], cLo, cHi - cLo, 255));
    bytes[b + 18] = static_cast<uint8_t>(unorm(I[o + 19], 0, swayMax, 255));
    bytes[b + 19] = static_cast<uint8_t>(unorm(I[o + 20], 0, 1, 255));
    put<uint16_t>(bytes, b + 20, static_cast<uint16_t>(unorm(I[o + 21], pLo, pHi - pLo, 65535)));
    bytes[b + 22] = static_cast<uint8_t>(js::min(255, js::max(0, js::round(I[o + 17] * 20))));
    if (bends) bendMax = js::max(bendMax, I[o + 14]);
  }
  S.pmin = lo3;
  S.prange = range3;
  S.cLo = cLo; S.cHi = cHi; S.swayMax = swayMax; S.pLo = pLo; S.pHi = pHi; S.normalUp = normalUp;
  if (timed) {
    S.hasTimeline = true;
    auto at = [&](size_t i, size_t k) { const Row& r = rows[i]; return r.tl ? (*r.tl)[r.j * 4 + k] : ALWAYS_AT; };
    bool same = true;
    for (size_t i = 1; i < n && same; i++)
      for (size_t k = 0; k < 4; k++)
        if (at(i, k) != at(0, k)) { same = false; break; }
    if (same) {
      for (size_t k = 0; k < 4; k++) {
        const double v = at(0, k);
        const int c = timeKind(v);
        S.tmin[k] = c == 0 ? TIME_ALWAYS : c == 255 ? TIME_NEVER : v;
        S.trange[k] = 0;
      }
    } else {
      std::array<double, 4> tmin{js::Infinity, js::Infinity, js::Infinity, js::Infinity}, tmax{-js::Infinity, -js::Infinity, -js::Infinity, -js::Infinity};
      for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < 4; k++) {
          const double v = at(i, k);
          if (timeKind(v) < 0) { tmin[k] = js::min(tmin[k], v); tmax[k] = js::max(tmax[k], v); }
        }
      for (size_t k = 0; k < 4; k++)
        if (!(tmin[k] <= tmax[k])) { tmin[k] = 0; tmax[k] = 0; }
      S.tmin = tmin;
      for (size_t k = 0; k < 4; k++) S.trange[k] = tmax[k] - tmin[k];
      S.t8.assign(n * 4, 0);
      for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < 4; k++) {
          const double v = at(i, k);
          const int c = timeKind(v);
          S.t8[i * 4 + k] = static_cast<uint8_t>(c >= 0 ? c : 1 + unorm(v, tmin[k], S.trange[k], 253, k % 2 ? 1 : -1));
        }
      S.timelineStream = true;
    }
  }
  auto lifeOf = [&](size_t i) -> std::array<double, 2> {
    const Row& r = rows[i];
    return r.life ? std::array<double, 2>{(*r.life)[r.j * 2], (*r.life)[r.j * 2 + 1]} : std::array<double, 2>{0, js::Infinity};
  };
  bool anyLife = false;
  for (size_t i = 0; i < n && !anyLife; i++) {
    const auto l = lifeOf(i);
    if (l[0] > 0 || std::isfinite(l[1])) anyLife = true;
  }
  if (anyLife && age > 0) {
    S.life.assign(n * 2, 0);
    for (size_t i = 0; i < n; i++) {
      const auto l = lifeOf(i);
      S.life[i * 2] = static_cast<uint16_t>(js::min(65534, unorm(l[0], 0, age, 65534, -1)));
      S.life[i * 2 + 1] = static_cast<uint16_t>(std::isfinite(l[1]) ? js::min(65534, unorm(l[1], 0, age, 65534, 1)) : 65535);
    }
    S.hasLife = true;
    S.lifeMax = age;
  }
  bool anyAnchor = false;
  for (const Row& r : rows)
    if (r.anchor && (*r.anchor)[r.j] >= 0) anyAnchor = true;
  if (anyAnchor) {
    S.anchor.assign(n, 0);
    for (size_t i = 0; i < n; i++) {
      const double t = rows[i].anchor ? (*rows[i].anchor)[rows[i].j] : -1;
      S.anchor[i] = t >= 0 ? static_cast<uint32_t>(t) : 0xffffffffu;
    }
    S.hasAnchor = true;
  }
  if (bendMax > 0) {
    S.bend.assign(n * 4, 0);
    for (size_t i = 0; i < n; i++) {
      const std::vector<double>& I = *rows[i].inst;
      const size_t o = rows[i].j * STRIDE;
      put<int8_t>(S.bend, i * 4, static_cast<int8_t>(snorm(I[o + 12], 127)));
      put<int8_t>(S.bend, i * 4 + 1, static_cast<int8_t>(snorm(I[o + 13], 127)));
      put<uint16_t>(S.bend, i * 4 + 2, static_cast<uint16_t>(unorm(I[o + 14], 0, bendMax, 65535)));
    }
    S.bendMax = bendMax;
  }
  for (const Row& r : rows)
    if (r.lo)
      for (size_t k = 0; k < 3; k++) loadMax = js::max(loadMax, js::abs((*r.lo)[r.j * 3 + k]));
  if (loadMax > 0) {
    S.load.assign(n * 3, 0);
    for (size_t i = 0; i < n; i++)
      if (rows[i].lo)
        for (size_t k = 0; k < 3; k++) S.load[i * 3 + k] = static_cast<int16_t>(snorm((*rows[i].lo)[rows[i].j * 3 + k] / loadMax, 32767));
    S.loadMax = loadMax;
  }
  return S;
}

// ---- tubes ----
constexpr int TP_R = 6 + TUBE_KEYS, TP_AO = 6 + 2 * TUBE_KEYS, TUBE_POINT_BYTES = 28;
constexpr int TUBE_RADIUS_AT[TUBE_KEYS] = {17, 18, 19, 20, 21, 27};
std::array<int, 2> octEncode(double x, double y, double z) {
  double l = js::abs(x) + js::abs(y) + js::abs(z);
  if (l == 0 || std::isnan(l)) l = 1;
  double u = x / l, v = y / l;
  if (z < 0) {
    const double ou = u;
    u = (1 - js::abs(v)) * (ou < 0 ? -1 : 1);
    v = (1 - js::abs(ou)) * (v < 0 ? -1 : 1);
  }
  return {static_cast<int>(snorm(u, 127)), static_cast<int>(snorm(v, 127))};
}
struct PackedTubes {
  uint32_t nt = 0, np = 0;
  std::vector<uint8_t> tb, pb;
  Vec3 lo{}, range{};
  double age = 0, years = 0, timeMax = 0, radiusMax = 0, swayMax = 0, phLo = 0, phHi = 0;
  bool hasLoad = false;
  std::vector<int16_t> load;
  double loadMax = 0;
  bool hasAoKeys = false;
  std::vector<uint8_t> aoKeys;
};
PackedTubes packTubes(const TubeSet& ct) {
  PackedTubes R;
  const std::vector<float>&T = ct.tubes, &P = ct.points;
  const size_t nt = T.size() / TUBE_STRIDE, np = P.size() / TUBE_POINT_STRIDE;
  const double age = ct.age;
  Vec3 lo{js::Infinity, js::Infinity, js::Infinity}, hi{-js::Infinity, -js::Infinity, -js::Infinity};
  double timeMax = age, radiusMax = 0, swayMax = 0, phLo = js::Infinity, phHi = -js::Infinity;
  for (size_t i = 0; i < np; i++) {
    const size_t o = i * TUBE_POINT_STRIDE;
    for (size_t k = 0; k < 3; k++) { lo[k] = js::min(lo[k], P[o + k]); hi[k] = js::max(hi[k], P[o + k]); }
    timeMax = js::max(timeMax, P[o + 6]);
    for (size_t k = 0; k < TUBE_KEYS; k++) radiusMax = js::max(radiusMax, P[o + TP_R + k]);
    swayMax = js::max(swayMax, P[o + TP_AO + 2]);
    phLo = js::min(phLo, P[o + TP_AO + 4]);
    phHi = js::max(phHi, P[o + TP_AO + 4]);
  }
  if (!np) { lo = {0, 0, 0}; hi = {0, 0, 0}; phLo = phHi = 0; }
  const Vec3 range = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
  R.tb.assign(nt * 16, 0);
  R.pb.assign(np * TUBE_POINT_BYTES, 0);
  for (size_t i = 0; i < nt; i++) {
    const size_t o = i * TUBE_STRIDE, b = i * 16;
    const double death = T[o + 4];
    put<uint32_t>(R.tb, b, static_cast<uint32_t>(T[o]));
    put<uint16_t>(R.tb, b + 4, static_cast<uint16_t>(T[o + 1]));
    put<uint32_t>(R.tb, b + 6, T[o + 2] < 0 ? 0xffffffffu : static_cast<uint32_t>(T[o + 2]));
    put<uint16_t>(R.tb, b + 10, static_cast<uint16_t>(T[o + 3]));
    put<uint16_t>(R.tb, b + 12, static_cast<uint16_t>(death > age ? 65535 : unorm(death, 0, age, 65534, -1)));
    R.tb[b + 14] = static_cast<uint8_t>(T[o + 5]);
    R.tb[b + 15] = static_cast<uint8_t>((static_cast<int>(T[o + 6]) & 3) | ((static_cast<int>(T[o + 7]) & 3) << 2));
    const double end = js::min(age, death);
    const size_t first = static_cast<size_t>(T[o]), count = static_cast<size_t>(T[o + 1]);
    for (size_t j = first; j < first + count; j++) {
      const size_t q = j * TUBE_POINT_STRIDE, c = j * TUBE_POINT_BYTES;
      for (size_t k = 0; k < 3; k++) put<uint16_t>(R.pb, c + k * 2, static_cast<uint16_t>(unorm(P[q + k], lo[k], range[k], 65535)));
      const auto nn = octEncode(P[q + 3], P[q + 4], P[q + 5]);
      put<int8_t>(R.pb, c + 6, static_cast<int8_t>(nn[0]));
      put<int8_t>(R.pb, c + 7, static_cast<int8_t>(nn[1]));
      const double f0 = unorm(P[q + 6], 0, timeMax, 65535), t0 = f0 / 65535 * timeMax;
      put<uint16_t>(R.pb, c + 8, static_cast<uint16_t>(f0));
      double rTop = 0;
      for (size_t k = 0; k < TUBE_KEYS; k++) rTop = js::max(rTop, P[q + TP_R + k]);
      const double rl = radiusMax > 0 ? js::min(65535, js::ceil(rTop / radiusMax * 65535)) : 0, rlv = rl / 65535 * radiusMax;
      put<uint16_t>(R.pb, c + 10, static_cast<uint16_t>(rl));
      for (size_t k = 1; k < TUBE_KEYS; k++) R.pb[c + 11 + k] = static_cast<uint8_t>(unorm(P[q + 6 + k], t0, js::max(0, end - t0), 255));
      for (size_t k = 0; k < TUBE_KEYS; k++)
        R.pb[c + size_t(TUBE_RADIUS_AT[k])] =
            static_cast<uint8_t>(rlv > 0 ? js::round(js::sqrt(js::min(1, js::max(0, P[q + TP_R + k] / rlv))) * 255) : 0);
      R.pb[c + 22] = static_cast<uint8_t>(unorm(P[q + TP_AO], 0, 1, 255));
      R.pb[c + 23] = static_cast<uint8_t>(unorm(P[q + TP_AO + 1], 0, 1, 255));
      R.pb[c + 24] = static_cast<uint8_t>(unorm(P[q + TP_AO + 2], 0, swayMax, 255));
      R.pb[c + 25] = static_cast<uint8_t>(unorm(P[q + TP_AO + 3], 0, 1, 255));
      R.pb[c + 26] = static_cast<uint8_t>(unorm(P[q + TP_AO + 4], phLo, phHi - phLo, 255));
    }
  }
  if (ct.hasLo) {
    double m = 0;
    for (float v : ct.lo) m = js::max(m, js::abs(v));
    if (m > 0) {
      R.load.resize(ct.lo.size());
      for (size_t i = 0; i < ct.lo.size(); i++) R.load[i] = static_cast<int16_t>(snorm(ct.lo[i] / m, 32767));
      R.hasLoad = true;
      R.loadMax = m;
    }
  }
  if (ct.hasAoK && ct.aoK.size() == np * 4) {
    R.aoKeys.resize(np * 4);
    for (size_t i = 0; i < R.aoKeys.size(); i++) R.aoKeys[i] = static_cast<uint8_t>(unorm(ct.aoK[i], 0, 1, 255));
    R.hasAoKeys = true;
  }
  R.nt = static_cast<uint32_t>(nt);
  R.np = static_cast<uint32_t>(np);
  R.lo = lo;
  R.range = range;
  R.age = age;
  R.years = ct.years;
  R.timeMax = timeMax;
  R.radiusMax = radiusMax;
  R.swayMax = swayMax;
  R.phLo = phLo;
  R.phHi = phHi;
  return R;
}
void writeTubes(Tape& T, PackedTubes& R, const TubeSet& ct) {
  T.obj(13 + (R.hasLoad ? 2 : 0) + R.hasAoKeys);
  if (R.hasLoad) {
    T.key("loadOffset"); T.buf(Tape::I16, R.load.data(), R.load.size());
    T.key("loadOffsetMax"); T.num(R.loadMax);
  }
  if (R.hasAoKeys) { T.key("aoKeys"); T.buf(Tape::U8, R.aoKeys.data(), R.aoKeys.size()); }
  T.key("tubeCount"); T.num(R.nt);
  T.key("pointCount"); T.num(R.np);
  T.key("tubes"); T.buf(Tape::U8, R.tb.data(), R.tb.size());
  T.key("points"); T.buf(Tape::U8, R.pb.data(), R.pb.size());
  T.key("positionMin"); T.vec3(R.lo);
  T.key("positionRange"); T.vec3(R.range);
  T.key("age"); T.num(R.age);
  T.key("years"); T.num(R.years);
  T.key("timeMax"); T.num(R.timeMax);
  T.key("radiusMax"); T.num(R.radiusMax);
  T.key("swayMax"); T.num(R.swayMax);
  T.key("phaseRange"); T.nums({R.phLo, R.phHi});
  T.key("tintColors");
  T.arr(4);
  for (const Vec3& c : ct.tintColors) T.vec3(c);
}

// ---- organ sets ----
void writeCol(Tape& T, const Col& c) { T.nums(c.v.begin(), c.v.begin() + c.n); }
void writeLin(Tape& T, const Lin& l) { T.nums({l[0], l[1]}); }
void writeScene(Tape& T, const OrganSet& os, bool tendril) {
  const OrganSet::Scene& sc = os.scene;
  if (tendril) {
    T.obj(4);
    T.key("S");
    if (!sc.S) T.nul();
    else {
      const Support& S = *sc.S;
      static const char* const MODES[] = {"none", "stake", "trellis", "mesh", "pergola", "pillar", "wall", "pod"};
      static const char* const KINDS[] = {"post", "wire", "beam"};
      T.obj(4);
      T.key("mode"); T.str(MODES[int(S.mode)]);
      T.key("caps");
      T.arr(S.caps.size());
      for (const Support::Cap& c : S.caps) {
        T.obj(7);
        T.key("a"); T.vec3(c.a);
        T.key("b"); T.vec3(c.b);
        T.key("r"); T.num(c.r);
        T.key("kind"); T.str(KINDS[int(c.kind)]);
        T.key("len"); T.num(c.len);
        T.key("ax"); T.vec3(c.ax);
        T.key("draw");
        if (c.hasDraw) { T.arr(2); T.vec3(c.draw0); T.vec3(c.draw1); } else T.nul();
      }
      T.key("wall");
      if (S.wall) { T.obj(3); T.key("x"); T.num(S.wall->x); T.key("h"); T.num(S.wall->h); T.key("w"); T.num(S.wall->w); } else T.nul();
      T.key("pod");
      if (S.pod) { T.obj(2); T.key("cy"); T.num(S.pod->cy); T.key("R"); T.num(S.pod->R); } else T.nul();
    }
    T.key("s_g"); T.num(sc.s_g);
    T.key("gravDir"); T.vec3(sc.gravDir);
    T.key("upAxis"); T.vec3(sc.upAxis);
    return;
  }
  T.obj(5);
  T.key("s_g"); T.num(sc.s_g);
  T.key("gravDir"); T.vec3(sc.gravDir);
  T.key("upAxis"); T.vec3(sc.upAxis);
  T.key("waterY"); T.num(sc.waterY);
  T.key("floor"); T.num(sc.floor);
}
void writeLight(Tape& T, const LightKeys* K) {
  if (!K) { T.nul(); return; }
  T.obj(9);
  T.key("ext"); T.num(K->ext);
  T.key("res"); T.num(K->res);
  T.key("k"); T.num(K->k);
  T.key("dir"); T.vec3(K->dir);
  T.key("sky");
  T.arr(K->sky.size());
  for (const Vec3& s : K->sky) T.vec3(s);
  T.key("skyF"); T.num(K->skyF);
  T.key("end"); T.num(K->end);
  T.key("last"); T.f32(K->snaps[size_t(K->last)]);
  T.key("iv");
  T.arr(K->iv.size());
  for (const auto& q : K->iv) {
    T.obj(4);
    T.key("t0"); T.num(q.t0);
    T.key("t1"); T.num(q.t1);
    T.key("a"); T.f32(K->snaps[size_t(q.a)]);
    T.key("b"); T.f32(K->snaps[size_t(q.b)]);
  }
}
void writeAnchor(Tape& T, const CrownAnchor& a) {
  T.obj(9);
  T.key("t"); T.nums(a.t.begin(), a.t.end());
  auto vs = [&](const char* k, const std::vector<Vec3>& v) {
    T.key(k);
    T.arr(v.size());
    for (const Vec3& x : v) T.vec3(x);
  };
  vs("pos", a.pos);
  vs("dir", a.dir);
  vs("normal", a.normal);
  vs("wind", a.wind);
  T.key("radius"); T.nums(a.radius.begin(), a.radius.end());
  T.key("ao"); T.nums(a.ao.begin(), a.ao.end());
  T.key("r"); T.num(a.r);
  T.key("upTo"); T.num(a.upTo);
}
void writeLayout(Tape& T, const std::vector<std::array<int, 6>>& L) {
  T.arr(L.size());
  for (const auto& r : L) T.nums(r.begin(), r.end());
}
void writeTl(Tape& T, const std::optional<Timeline>& tl) {
  if (tl) T.nums(tl->begin(), tl->end());
  else T.nul();
}
enum class SetSite { rosetteBlade, rosetteFrond, crown, axis, tendril, linear };
SetSite siteOf(const OrganSet& os) {
  if (os.kind == OrganKind::linear) return SetSite::linear;
  if (os.kind == OrganKind::tendril) return SetSite::tendril;
  if (os.anchor) return SetSite::crown;
  if (os.axis) return SetSite::axis;
  return os.kind == OrganKind::frond ? SetSite::rosetteFrond : SetSite::rosetteBlade;
}
// one organ as the JavaScript core keeps it (its fields by where it was made)
void writeOrgan(Tape& T, const OrganSet& os, SetSite site, const Organ& o) {
  // (the fields, counted first)
  struct F { const char* k; int what; };
  std::vector<F> f;
  enum { KEY, BASE, LEN, DIR, SIDE, ASPECT, ARCH, CAMBER, RUFFLE, PET, WIND, ORD, TINT, COL, LIGHT, PHASE, TL, DRAWS, LK, AGEF, CROWN, FURL, WILT,
         SHEATH, LIFE, LAYOUT, RV, RK, BEND, POS, RAD, COILS, R, AO };
  auto add = [&](const char* k, int w) { f.push_back({k, w}); };
  const bool frond = os.kind == OrganKind::frond;
  switch (site) {
    case SetSite::rosetteBlade:
      add("base", BASE); add("len", LEN); add("dir", DIR); add("side", SIDE); add("aspect", ASPECT); add("arch", ARCH); add("camber", CAMBER);
      add("ruffle", RUFFLE); add("pet", PET); add("wind", WIND); add("ord", ORD); add("tint", TINT); add("col", COL); add("light", LIGHT);
      add("phase", PHASE); add("tl", TL);
      if (o.hasDraws) add("draws", DRAWS);
      break;
    case SetSite::rosetteFrond:
      add("base", BASE); add("len", LEN); add("dir", DIR); add("side", SIDE); add("arch", ARCH); add("tint", TINT); add("wind", WIND);
      add("ageF", AGEF); add("col", COL); add("light", LIGHT); add("draws", DRAWS); add("tl", TL);
      break;
    case SetSite::crown:
      add("crown", CROWN); add("len", LEN); add("arch", ARCH); add("tint", TINT); add("ord", ORD); add("ageF", AGEF); add("col", COL);
      add("light", LIGHT); add("draws", DRAWS); add("tl", TL);
      if (o.furl) add("furl", FURL);
      if (o.wilt) add("wilt", WILT);
      if (o.sheath) add("sheath", SHEATH);
      if (o.life) add("life", LIFE);
      if (frond) add("layout", LAYOUT);
      else { add("aspect", ASPECT); add("camber", CAMBER); add("ruffle", RUFFLE); add("pet", PET); add("phase", PHASE); }
      break;
    case SetSite::axis:
      if (o.key) add("key", KEY);
      add("base", BASE); add("len", LEN); add("dir", DIR); add("side", SIDE); add("aspect", ASPECT); add("arch", ARCH); add("camber", CAMBER);
      add("ruffle", RUFFLE); add("pet", PET); add("wind", WIND); add("ord", ORD); add("tint", TINT); add("col", COL); add("light", LIGHT);
      add("phase", PHASE); add("tl", TL); add("life", LIFE);
      if (o.hasRk) { add("rv", RV); add("rk", RK); }
      if (o.hasDraws) add("draws", DRAWS);
      if (o.hasLk) add("lk", LK);
      if (o.hasBend) add("bend", BEND);
      break;
    case SetSite::tendril:
      if (o.key) add("key", KEY);
      add("pos", POS); add("rad", RAD); add("dir", DIR); add("len", LEN); add("coils", COILS); add("r", R); add("col", COL); add("wind", WIND);
      add("ord", ORD); add("ao", AO); add("life", LIFE);
      if (o.hasRk) add("rk", RK);
      if (o.hasLk) add("lk", LK);
      if (o.hasBend) add("bend", BEND);
      break;
    case SetSite::linear: break;
  }
  if (o.hasLk && site != SetSite::axis && site != SetSite::tendril) add("lk", LK);
  T.obj(f.size());
  for (const F& x : f) {
    T.key(x.k);
    switch (x.what) {
      case KEY: {
        // (kind, the numbers ':' between, 's' for a spur's, '@', the placement)
        const InstTag& tg = o.key->tag;
        const char kind[2] = {tg.kind, 0};
        const bool at = o.key->seq >= 0;
        T.cat(size_t(2 * tg.n + tg.spur + (at ? 2 : 0)));
        T.str(kind, 1);
        for (int q = 0; q < tg.n; q++) {
          if (q) T.str(":");
          T.num(tg.v[size_t(q)]);
        }
        if (tg.spur) T.str("s");
        if (at) {
          T.str("@");
          T.num(o.key->seq);
        }
        break;
      }
      case BASE: T.arr(2); T.vec3(o.base[0]); T.vec3(o.base[1]); break;
      case LEN: writeLin(T, o.len); break;
      case DIR: T.vec3(o.dir); break;
      case SIDE: T.vec3(o.side); break;
      case ASPECT: T.num(o.aspect); break;
      case ARCH: T.num(o.arch); break;
      case CAMBER: T.num(o.camber); break;
      case RUFFLE: T.num(o.ruffle); break;
      case PET: T.num(o.pet); break;
      case WIND: T.vec3(o.wind); break;
      case ORD: T.num(o.ord); break;
      case TINT: T.num(o.tint); break;
      case COL: writeCol(T, o.col); break;
      case LIGHT: T.num(o.light); break;
      case PHASE: T.num(o.phase); break;
      case TL: writeTl(T, o.tl); break;
      case DRAWS: T.nums(o.draws.begin(), o.draws.end()); break;
      case LK: T.nums(o.lk.begin(), o.lk.end()); break;
      case AGEF: T.num(o.ageF); break;
      case CROWN: T.obj(2); T.key("az"); T.num(o.crown->az); T.key("pitch"); T.num(o.crown->pitch); break;
      case FURL: T.num(o.furl); break;
      case WILT: T.num(o.wilt); break;
      case SHEATH:
        T.obj(3); T.key("sl"); writeLin(T, o.sheath->sl); T.key("f"); T.num(o.sheath->f); T.key("col"); writeCol(T, o.sheath->col);
        break;
      case LIFE: if (o.life) writeLin(T, *o.life); else T.nums({0, js::Infinity}); break;
      case LAYOUT: writeLayout(T, o.layout); break;
      case RV: T.vec3(o.rv); break;
      case RK: T.nums(o.rk.begin(), o.rk.end()); break;
      case BEND: T.nums(o.bend.begin(), o.bend.end()); break;
      case POS: T.vec3(o.pos); break;
      case RAD: T.vec3(o.rad); break;
      case COILS: T.num(o.coils); break;
      case R: T.num(o.r); break;
      case AO: T.num(o.ao); break;
    }
  }
}
void writeBlade(Tape& T, const OrganSet& os, bool frond) {
  if (!frond) { T.params(os.blade, BLADE_KEYS, N_BLADE); return; }
  T.obj(N_BLADE + N_FROND - 1);  // (petioleRatio in both: once)
  for (size_t k = 0; k < N_BLADE; k++) { T.key(BLADE_KEYS[k]); T.param(os.blade, paramIndex(BLADE_KEYS[k])); }
  for (size_t k = 0; k < N_FROND; k++) {
    if (!std::strcmp(FROND_KEYS[k], "petioleRatio")) continue;
    T.key(FROND_KEYS[k]);
    T.param(os.blade, paramIndex(FROND_KEYS[k]));
  }
}
void writeDerived(Tape& T, const OrganSet& os, bool stipe) {
  T.obj(4 + stipe);
  T.key("peakPow"); T.num(os.derived.peakPow);
  T.key("vFoldRad"); T.num(os.derived.vFoldRad);
  T.key("varCol"); writeCol(T, os.derived.varCol);
  T.key("abaxCol"); writeCol(T, os.derived.abaxCol);
  if (stipe) { T.key("stipeCol"); writeCol(T, os.derived.stipeCol); }
}
// the core's organ set as the JavaScript core keeps it (RecordedOrganSet.form)
void writeForm(Tape& T, const OrganSet& os) {
  const SetSite site = siteOf(os);
  const bool frond = os.kind == OrganKind::frond;
  static const char* const KIND[] = {"blade", "frond", "linear", "tendril"};
  size_t n = 0;
  switch (site) {
    case SetSite::rosetteBlade: n = 12; break;  // kind gpu rows cols years x blade derived coilK coilRows scene organs
    case SetSite::rosetteFrond: n = 11; break;  // kind years x blade derived coilK coilRows scene organs layout
    case SetSite::crown: n = 14; break;         // + anchor light
    case SetSite::axis: n = 14; break;          // + axis light
    case SetSite::tendril: n = 8; break;        // kind axis gpu years x light scene organs
    case SetSite::linear: n = 5; break;
  }
  n += os.hasLightK;
  T.obj(n);
  T.key("kind"); T.str(KIND[int(os.kind)]);
  if (site == SetSite::linear) {
    T.key("years"); T.num(os.years);
    T.key("x"); T.num(os.x);
    T.key("mesh"); writeStream(T, stream(os.mesh));
    T.key("rate"); T.nums(os.rate.begin(), os.rate.end());
    return;
  }
  if (site == SetSite::tendril) { T.key("axis"); T.boolean(true); }
  if (site != SetSite::rosetteFrond) { T.key("gpu"); T.boolean(os.gpu); }
  if (site == SetSite::axis) { T.key("axis"); T.boolean(true); }
  if (site != SetSite::rosetteFrond && site != SetSite::tendril) {
    T.key("rows"); T.num(os.rows);
    T.key("cols"); T.num(os.cols);
  }
  T.key("years"); T.num(os.years);
  T.key("x"); T.num(os.x);
  if (site == SetSite::crown) { T.key("anchor"); writeAnchor(T, *os.anchor); }
  if (site == SetSite::crown || site == SetSite::axis || site == SetSite::tendril) { T.key("light"); writeLight(T, os.light); }
  if (site != SetSite::tendril) {
    T.key("blade"); writeBlade(T, os, frond);
    T.key("derived"); writeDerived(T, os, frond || site == SetSite::crown);
    T.key("coilK"); T.num(os.coilK);
    T.key("coilRows"); T.num(os.coilRows);
  }
  T.key("scene"); writeScene(T, os, site == SetSite::tendril);
  T.key("organs");
  T.arr(os.organs.size());
  for (const Organ& o : os.organs) writeOrgan(T, os, site, o);
  if (site == SetSite::rosetteFrond) { T.key("layout"); writeLayout(T, os.layout); }
  if (os.hasLightK) { T.key("lightK"); T.nums(os.lightK.begin(), os.lightK.end()); }
}

void writeBladeShape(Tape& T, const OrganSet& os) {
  const Params& L = os.blade;
  T.obj(20);
  T.key("peakPow"); T.num(os.derived.peakPow);
  T.key("vFoldRad"); T.num(os.derived.vFoldRad);
  T.key("normalBias"); T.num(L.normalBias);
  T.key("sag"); T.num(L.sag);
  T.key("apexShape"); T.num(L.laminaApexShape);
  T.key("baseShape"); T.num(L.laminaBaseShape);
  T.key("lobes"); T.num(js::max(0, js::round(js::orElse(L.marginLobes, 0))));
  T.key("lobeDepth"); T.num(L.marginLobeDepth);
  T.key("serration"); T.num(L.marginSerration);
  T.key("teeth"); T.num(!isNull(L.marginTeeth) ? js::max(1, L.marginTeeth) : 10);
  T.key("bendDeg"); T.num(js::orElse(L.laminaBendDeg, 0));
  T.key("variegation"); T.num(L.variegation);
  T.key("variegationColor"); T.nums({os.derived.varCol[0], os.derived.varCol[1], os.derived.varCol[2]});
  T.key("coil"); T.num(os.coilK);
  T.key("gravity"); T.num(os.scene.s_g);
  T.key("gravityDir"); T.vec3(os.scene.gravDir);
  T.key("up"); T.vec3(os.scene.upAxis);
  T.key("floor"); T.num(os.scene.floor);
  T.key("thickness"); T.num(js::max(0, js::orElse(L.laminaThickness, 0)) > 0.002 ? js::max(0, L.laminaThickness) : 0);
  T.key("abaxialColor"); T.nums({os.derived.abaxCol[0], os.derived.abaxCol[1], os.derived.abaxCol[2]});
}
constexpr int ORGAN_STRIDE = 44, FROND_STRIDE = 40;
void packBlade(Tape& T, const OrganSet& os) {
  const size_t n = os.organs.size();
  std::vector<float> a(n * ORGAN_STRIDE, 0.0f);
  for (size_t i = 0; i < n; i++) {
    const Organ& o = os.organs[i];
    const size_t b = i * ORGAN_STRIDE;
    for (size_t k = 0; k < 3; k++) {
      a[b + k] = float(o.base[0][k]); a[b + 3 + k] = float(o.base[1][k]); a[b + 6 + k] = float(o.dir[k]); a[b + 9 + k] = float(o.side[k]);
      a[b + 20 + k] = float(o.wind[k]);
    }
    a[b + 12] = float(o.len[0]); a[b + 13] = float(o.len[1]); a[b + 14] = float(o.aspect); a[b + 15] = float(o.arch);
    a[b + 16] = float(o.camber); a[b + 17] = float(o.ruffle); a[b + 18] = float(o.pet); a[b + 19] = float(o.tint);
    a[b + 23] = float(o.light); a[b + 24] = float(o.phase); a[b + 25] = float(o.ord);
    a[b + 26] = o.tl ? 1.0f : 0.0f;
    if (o.tl)
      for (size_t k = 0; k < 4; k++) a[b + 28 + k] = float((*o.tl)[k]);
    for (size_t k = 0; k < 9; k++) a[b + 32 + k] = float(o.col[int(o.col.n >= 9 ? k : k % 3)]);
  }
  T.obj(8);
  T.key("kind"); T.str("blade");
  T.key("material"); T.str("leaves");
  T.key("rows"); T.num(os.rows);
  T.key("cols"); T.num(os.cols);
  T.key("years"); T.num(os.years);
  T.key("organCount"); T.num(double(n));
  T.key("organs"); T.f32(a);
  T.key("blade"); writeBladeShape(T, os);
}
void packFrond(Tape& T, const OrganSet& os) {
  const size_t n = os.organs.size();
  const Params& L = os.blade;
  std::vector<float> a(n * FROND_STRIDE, 0.0f);
  const size_t D = n ? os.organs[0].draws.size() : 0;
  std::vector<float> draws(n * D, 0.0f);
  for (size_t i = 0; i < n; i++) {
    const Organ& o = os.organs[i];
    const size_t b = i * FROND_STRIDE;
    for (size_t k = 0; k < 3; k++) {
      a[b + k] = float(o.base[0][k]); a[b + 3 + k] = float(o.base[1][k]); a[b + 6 + k] = float(o.dir[k]); a[b + 9 + k] = float(o.side[k]);
      a[b + 16 + k] = float(o.wind[k]);
    }
    a[b + 12] = float(o.len[0]); a[b + 13] = float(o.len[1]); a[b + 14] = float(o.arch); a[b + 15] = float(o.tint);
    a[b + 19] = float(o.light); a[b + 20] = float(o.ageF); a[b + 21] = o.tl ? 1.0f : 0.0f;
    if (o.tl)
      for (size_t k = 0; k < 4; k++) a[b + 24 + k] = float((*o.tl)[k]);
    for (size_t k = 0; k < 9; k++) a[b + 28 + k] = float(o.col[int(o.col.n >= 9 ? k : k % 3)]);
    for (size_t k = 0; k < D && k < o.draws.size(); k++) draws[i * D + k] = float(o.draws[k]);
  }
  const double pairs = js::min(60, js::max(1, js::round(L.pinnaePairs))), stipe = js::min(0.8, js::max(0, L.petioleRatio));
  const double nSeg = js::max(pairs + 2, js::ceil(pairs / js::max(0.2, 1 - stipe)));
  double stipeEnd = 0;
  for (double si = 0; si < nSeg; si++)
    if (((si + 0.5) / nSeg - stipe) / js::max(0.05, 1 - stipe) <= 0) stipeEnd = si + 1;
  const double co = js::round(js::orElse(L.compoundOrder, 1));
  T.obj(10);
  T.key("kind"); T.str("frond");
  T.key("material"); T.str("leaves");
  T.key("years"); T.num(os.years);
  T.key("organCount"); T.num(double(n));
  T.key("organs"); T.f32(a);
  T.key("drawCount"); T.num(double(D));
  T.key("draws"); T.f32(draws);
  T.key("blade"); writeBladeShape(T, os);
  T.key("frond");
  T.obj(15);
  T.key("pairs"); T.num(pairs);
  T.key("bipinnate"); T.boolean(co >= 2);
  T.key("subPairs"); T.num(js::max(1, js::round(L.subPinnaePairs)));
  T.key("terminal"); T.boolean(L.pinnaTerminal);
  T.key("pinnaLength"); T.num(L.pinnaLengthFrac > 0 ? L.pinnaLengthFrac : (co >= 2 ? 0.30 : 0.24));
  T.key("angleDeg"); T.num(L.pinnaAngleDeg);
  T.key("apexSweepDeg"); T.num(L.pinnaApexSweepDeg);
  T.key("droopDeg"); T.num(L.pinnaDroopDeg);
  T.key("circinateCoil"); T.num(L.circinateCoil);
  T.key("rachisRadius"); T.num(L.rachisRadiusFrac);
  T.key("aspect"); T.num(L.laminaAspect);
  T.key("stipe"); T.num(stipe);
  T.key("segments"); T.num(nSeg);
  T.key("stipeEnd"); T.num(stipeEnd);
  T.key("stipeColor"); T.nums({os.derived.stipeCol[0], os.derived.stipeCol[1], os.derived.stipeCol[2]});
  T.key("blades");
  T.arr(os.layout.size());
  for (const auto& e : os.layout) {
    T.obj(6);
    T.key("pinna"); T.num(e[0]);
    T.key("side"); T.num(e[1]);
    T.key("sub"); T.num(e[2]);
    T.key("subSide"); T.num(e[3]);
    T.key("rows"); T.num(e[4]);
    T.key("cols"); T.num(e[5]);
  }
}
void packOrgans(Tape& T, const Grower& g) {
  T.arr(g.bladeOrgans.size());
  for (const auto& osp : g.bladeOrgans) {
    const OrganSet& os = *osp;
    if (os.kind == OrganKind::tendril || (os.kind == OrganKind::blade && !os.gpu) || os.anchor || os.axis) {
      T.obj(4);
      T.key("kind"); T.str("recorded");
      T.key("material"); T.str("leaves");
      T.key("years"); T.num(os.years);
      T.key("form"); writeForm(T, os);
    } else if (os.kind == OrganKind::frond) packFrond(T, os);
    else if (os.kind == OrganKind::linear) {
      T.obj(5);
      T.key("kind"); T.str("linear");
      T.key("material"); T.str("leaves");
      T.key("years"); T.num(os.years);
      T.key("mesh"); writeStream(T, stream(os.mesh));
      T.key("rate"); T.f32(os.rate);
    } else packBlade(T, os);
  }
}

// ---- materials (plantMaterials) ----
void material(Tape& T, const char* name, double roughness, bool doubleSided, double transmission, const Vec3& transColor, double hairs = 0,
              double bloom = 0, double gloss = 0) {
  const double t = clamp(js::orElse(transmission, 0), 0, 1), h = clamp(js::orElse(hairs, 0), 0, 1), b = clamp(js::orElse(bloom, 0), 0, 1),
               gl = clamp(js::orElse(gloss, 0), 0, 1);
  const int nExt = (t > 0) + (h > 0 || b > 0) + (gl > 0);
  T.obj(4 + (nExt > 0));
  T.key("name"); T.str(name);
  T.key("pbrMetallicRoughness");
  T.obj(3);
  T.key("baseColorFactor"); T.nums({1, 1, 1, 1});
  T.key("metallicFactor"); T.num(0);
  T.key("roughnessFactor"); T.num(clamp(roughness, 0, 1));
  T.key("doubleSided"); T.boolean(doubleSided);
  T.key("alphaMode"); T.str("OPAQUE");
  if (!nExt) return;
  T.key("extensions");
  T.obj(size_t(nExt));
  if (t > 0) {
    T.key("KHR_materials_diffuse_transmission");
    T.obj(2);
    T.key("diffuseTransmissionFactor"); T.num(t);
    T.key("diffuseTransmissionColorFactor"); T.vec3(transColor);
  }
  if (h > 0 || b > 0) {
    const Vec3 hairC = linRgb(0.86, 0.88, 0.82), bloomC = linRgb(0.72, 0.80, 0.88);
    T.key("KHR_materials_sheen");
    T.obj(2);
    T.key("sheenColorFactor");
    T.nums({clamp(hairC[0] * h + bloomC[0] * b * (1 - 0.5 * h), 0, 1), clamp(hairC[1] * h + bloomC[1] * b * (1 - 0.5 * h), 0, 1),
            clamp(hairC[2] * h + bloomC[2] * b * (1 - 0.5 * h), 0, 1)});
    T.key("sheenRoughnessFactor"); T.num((h * 0.55 + b * 0.35) / (h + b));
  }
  if (gl > 0) {
    T.key("KHR_materials_clearcoat");
    T.obj(2);
    T.key("clearcoatFactor"); T.num(gl);
    T.key("clearcoatRoughnessFactor"); T.num(mix(0.3, 0.06, gl));
  }
}
void materials(Tape& T, const Params& cfg) {
  T.obj(4);
  T.key("wood"); material(T, "wood", cfg.woodRoughness, false, 0, {0, 0, 0});
  T.key("leaves");
  material(T, "leaves", cfg.leafRoughness, cfg.leafTwoSided, cfg.leafTranslucency, hexRgb(cfg.leafSubsurfaceColor.view()), cfg.leafPubescence,
           cfg.leafGlaucousness, cfg.leafCuticleGloss);
  T.key("reproductive");
  material(T, "reproductive", cfg.reproRoughness, true, cfg.reproTranslucency, hexRgb(cfg.reproSubsurfaceColor.view()), 0, cfg.reproBloom,
           cfg.reproCuticleGloss);
  T.key("support"); material(T, "support", 0.7, false, 0, {0, 0, 0});
}

}  // namespace

void packPlant(Tape& T, Grower& g) {
  const Params& cfg = g.cfg;
  // (the organs' box first)
  Vec3 omin{js::Infinity, js::Infinity, js::Infinity}, omax{-js::Infinity, -js::Infinity, -js::Infinity};
  for (const auto& os : g.bladeOrgans) organSetBounds(*os, os->x, omin, omax);
  std::vector<Templ> templs;
  std::map<uint64_t, int> byKey;
  struct Chunk {
    const std::vector<double>* inst;
    int n;
    const std::vector<double>* tl;
    const std::vector<double>* lo;
    const std::vector<double>* life;
    const std::vector<double>* anchor;
  };
  struct SetAcc { int templ; bool timed, bends; std::vector<Chunk> chunks; };
  std::vector<SetAcc> sets;
  std::map<int, size_t> setOf;
  auto templOf = [&](Templ&& t) {
    finishTempl(t);
    auto it = byKey.find(t.key);
    if (it != byKey.end()) return it->second;
    templs.push_back(std::move(t));
    return byKey[templs.back().key] = static_cast<int>(templs.size() - 1);
  };
  auto addTo = [&](int id, bool timed, bool bends, const Chunk& c) {
    auto it = setOf.find(id);
    if (it == setOf.end()) {
      it = setOf.emplace(id, sets.size()).first;
      sets.push_back({id, timed, bends, {}});
    }
    sets[it->second].chunks.push_back(c);
  };
  auto opt = [](const std::vector<double>& v, bool has) { return has && !v.empty() ? &v : nullptr; };
  // leaf sets (those there at the age, then those wholly gone by it)
  struct Gone { int id; const Grower::LeafSet::Gone* g; };
  std::vector<Gone> goneRows;
  std::vector<int> leafList = g.outLeafSets;
  leafList.insert(leafList.end(), g.goneLeafSets.begin(), g.goneLeafSets.end());
  for (int li : leafList) {
    const Grower::LeafSet& st = g.leafSets[size_t(li)];
    Templ t;
    t.kind = !isUndef(st.needleW) ? "needles" : "leaf";
    Part p{"leaves", {}};
    for (const MeshBuf& m : st.lods) {
      if (m.idx.empty()) p.lods.push_back(std::nullopt);
      else p.lods.push_back(stream(m));
    }
    t.parts.push_back(std::move(p));
    t.lodKind = st.bladeLods ? "rows" : "needles";
    t.hasLodRows = st.bladeLods;
    t.lodSize = st.lodSize;
    t.needleWidth = st.needleW;
    t.timeline = "organ";
    const int id = templOf(std::move(t));
    if (st.n) addTo(id, true, false, {&st.inst, st.n, opt(st.timeline, true), opt(st.lo, st.hasLo), opt(st.life, true), nullptr});
    if (st.gone && st.gone->n) goneRows.push_back({id, &*st.gone});
  }
  for (const Gone& gr : goneRows)
    addTo(gr.id, true, false, {&gr.g->inst, gr.g->n, opt(gr.g->timeline, true), opt(gr.g->lo, gr.g->hasLo), opt(gr.g->life, true), nullptr});
  // twig clusters
  for (const Grower::ClusterSet& st : g.clusterSets) {
    const ClusterTemplate& tp = (*g.clusterCtx->pool)[size_t(st.tmpl)];
    Templ t;
    t.kind = "cluster";
    t.parts.push_back({"wood", {stream(tp.wood)}});
    Part lv{"leaves", {}};
    for (const MeshBuf& m : tp.levels) {
      if (m.idx.empty()) lv.lods.push_back(std::nullopt);
      else lv.lods.push_back(stream(m));
    }
    t.parts.push_back(std::move(lv));
    t.lodKind = tp.needles ? "needles" : "rows";
    t.lodSize = tp.lodSize;
    t.sizeFirst = true;
    t.hasLodRows = !tp.needles;
    const int id = templOf(std::move(t));
    addTo(id, false, false, {&st.inst, st.n, nullptr, opt(st.lo, st.hasLo), opt(st.life, true), nullptr});
  }
  // flowers and fruit
  for (int ri : g.outReproSets) {
    const Grower::ReproSet& st = g.reproSets[size_t(ri)];
    Templ t;
    t.kind = st.kind == 1 ? "fruit" : "flower";
    t.parts.push_back({"reproductive", {stream(st.tmpl)}});
    t.lodKind = "none";
    t.timeline = st.kind == 1 ? "fruit" : "organ";
    if (st.hasCollider) {
      t.hasCollider = true;
      t.colR = st.colR;
      t.colH = st.colH;
      t.colM = st.massKg;
    }
    const int id = templOf(std::move(t));
    bool anyAnchor = false;
    for (double a : st.anchor) if (a >= 0) anyAnchor = true;
    addTo(id, true, true, {&st.inst, st.n, opt(st.timeline, true), opt(st.lo, st.hasLo), opt(st.life, true), anyAnchor ? &st.anchor : nullptr});
  }
  // one set per template and normal up-bias, in the order they first appear
  const double tubeAge = g.tubes.age;
  std::vector<QSet> qsets;
  for (const SetAcc& s : sets) {
    std::vector<double> ups;
    std::vector<std::vector<Row>> byUp;
    for (const Chunk& c : s.chunks)
      for (int j = 0; j < c.n; j++) {
        const double up = (*c.inst)[size_t(j) * STRIDE + 15];
        size_t u = 0;
        while (u < ups.size() && !(ups[u] == up || (std::isnan(ups[u]) && std::isnan(up)))) u++;
        if (u == ups.size()) { ups.push_back(up); byUp.emplace_back(); }
        byUp[u].push_back({c.inst, size_t(j), c.tl, c.lo, c.life, c.anchor});
      }
    for (size_t u = 0; u < ups.size(); u++) qsets.push_back(quantiseSet(s.templ, byUp[u], s.timed, s.bends, ups[u], tubeAge));
  }
  // the meshes, tubes
  const MeshBuf support = supportMesh(g.SUP, cfg);
  const Stream mw = stream(g.wood), ml = stream(*g.leaves), mr = stream(*g.repro), ms = stream(support);
  PackedTubes pt = packTubes(g.tubes);
  // the plant's box
  Vec3 lo{js::Infinity, js::Infinity, js::Infinity}, hi{-js::Infinity, -js::Infinity, -js::Infinity};
  for (const Stream* s : {&mw, &ml, &mr, &ms}) streamBounds(*s, lo, hi);
  if (pt.np) {
    for (uint32_t j = 0; j < pt.np; j++) {
      const size_t c = size_t(j) * TUBE_POINT_BYTES;
      const double r = get<uint16_t>(pt.pb, c + 10) / 65535.0 * pt.radiusMax;
      for (size_t k = 0; k < 3; k++) {
        const double v = pt.lo[k] + get<uint16_t>(pt.pb, c + k * 2) / 65535.0 * pt.range[k];
        const double w = pt.hasLoad ? v + js::max(-1, pt.load[j * 3 + k] / 32767.0) * pt.loadMax : v;
        lo[k] = js::min({lo[k], v - r, w - r});
        hi[k] = js::max({hi[k], v + r, w + r});
      }
    }
  }
  const double age = pt.age;
  for (const QSet& set : qsets) {
    const Templ& tb = templs[size_t(set.templ)];
    const Vec3 c = {(tb.bmin[0] + tb.bmax[0]) / 2, (tb.bmin[1] + tb.bmax[1]) / 2, (tb.bmin[2] + tb.bmax[2]) / 2};
    const Vec3 h = {(tb.bmax[0] - tb.bmin[0]) / 2, (tb.bmax[1] - tb.bmin[1]) / 2, (tb.bmax[2] - tb.bmin[2]) / 2};
    for (uint32_t i = 0; i < set.count; i++) {
      if (set.hasLife && set.lifeMax) {
        const double a = set.life[i * 2] / 65534.0 * set.lifeMax;
        const uint16_t gg = set.life[i * 2 + 1];
        if (a > age || (gg != 65535 && gg / 65534.0 * set.lifeMax <= age)) continue;
      }
      const size_t o = size_t(i) * 24;
      const double s = fromHalf(get<uint16_t>(set.inst, o + 6));
      double x = get<int16_t>(set.inst, o + 8) / 32767.0, y = get<int16_t>(set.inst, o + 10) / 32767.0, z = get<int16_t>(set.inst, o + 12) / 32767.0,
             w = get<int16_t>(set.inst, o + 14) / 32767.0;
      double ql = js::hypot({x, y, z, w});
      if (ql == 0 || std::isnan(ql)) ql = 1;
      x /= ql; y /= ql; z /= ql; w /= ql;
      const double R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                              {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                              {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
      for (size_t k = 0; k < 3; k++) {
        const double p = set.pmin[k] + get<uint16_t>(set.inst, o + k * 2) / 65535.0 * set.prange[k];
        const double cw = p + s * (R[k][0] * c[0] + R[k][1] * c[1] + R[k][2] * c[2]);
        const double hw = s * (js::abs(R[k][0]) * h[0] + js::abs(R[k][1]) * h[1] + js::abs(R[k][2]) * h[2]);
        const double dl = set.loadMax ? js::max(-1, set.load[i * 3 + k] / 32767.0) * set.loadMax : 0;
        lo[k] = js::min({lo[k], cw - hw, cw + dl - hw});
        hi[k] = js::max({hi[k], cw + hw, cw + dl + hw});
      }
    }
  }
  for (size_t k = 0; k < 3; k++) { lo[k] = js::min(lo[k], omin[k]); hi[k] = js::max(hi[k], omax[k]); }
  if (!(lo[0] <= hi[0])) { lo = {0, 0, 0}; hi = {0, 0, 0}; }

  // ---- the tape: { plant, templates } (the plant without its key; templates without ids:
  // each instance set's template is its index into templates) ----
  T.obj(2);
  T.key("templates");
  T.arr(templs.size());
  for (const Templ& t : templs) writeTempl(T, t);
  T.key("plant");
  T.obj(11 + (g.hasCropLoad ? 2 : 0));
  T.key("meshes");
  T.obj(4);
  T.key("wood"); writeStream(T, mw);
  T.key("leaves"); writeStream(T, ml);
  T.key("reproductive"); writeStream(T, mr);
  T.key("support"); writeStream(T, ms);
  T.key("tubes"); writeTubes(T, pt, g.tubes);
  T.key("instanceSets");
  T.arr(qsets.size());
  for (QSet& set : qsets) {
    T.obj(9 + (set.hasTimeline ? 2 + set.timelineStream : 0) + (set.hasLife ? 2 : 0) + set.hasAnchor + (set.bendMax > 0 ? 2 : 0) + (set.loadMax > 0 ? 2 : 0));
    T.key("template"); T.num(set.templ);
    T.key("count"); T.num(set.count);
    T.key("instances"); T.buf(Tape::U8, set.inst.data(), set.inst.size());
    T.key("positionMin"); T.vec3(set.pmin);
    T.key("positionRange"); T.vec3(set.prange);
    T.key("colorRange"); T.nums({set.cLo, set.cHi});
    T.key("swayMax"); T.num(set.swayMax);
    T.key("phaseRange"); T.nums({set.pLo, set.pHi});
    T.key("normalUp"); T.num(set.normalUp);
    if (set.hasTimeline) {
      T.key("timelineMin"); T.nums(set.tmin.begin(), set.tmin.end());
      T.key("timelineRange"); T.nums(set.trange.begin(), set.trange.end());
      if (set.timelineStream) { T.key("timeline"); T.buf(Tape::U8, set.t8.data(), set.t8.size()); }
    }
    if (set.hasLife) {
      T.key("life"); T.buf(Tape::U16, set.life.data(), set.life.size());
      T.key("lifeMax"); T.num(set.lifeMax);
    }
    if (set.hasAnchor) { T.key("anchorTube"); T.buf(Tape::U32, set.anchor.data(), set.anchor.size()); }
    if (set.bendMax > 0) {
      T.key("bend"); T.buf(Tape::U8, set.bend.data(), set.bend.size());
      T.key("bendMax"); T.num(set.bendMax);
    }
    if (set.loadMax > 0) {
      T.key("loadOffset"); T.buf(Tape::I16, set.load.data(), set.load.size());
      T.key("loadOffsetMax"); T.num(set.loadMax);
    }
  }
  T.key("organSets"); packOrgans(T, g);
  T.key("lightDir"); T.vec3(g.lightDir);
  T.key("season"); T.num(cfg.season);
  T.key("seasonKeys"); T.nums(g.seasonKeys.begin(), g.seasonKeys.end());
  T.key("collider");
  T.obj(3);
  T.key("type"); T.str(g.collider.capsule ? "capsule" : "cylinder");
  T.key("radius"); T.num(g.collider.radius);
  T.key("height"); T.num(g.collider.height);
  T.key("materials"); materials(T, cfg);
  if (g.hasCropLoad) {
    T.key("cropLoad"); T.nums(g.cropLoad.begin(), g.cropLoad.end());
    T.key("cropMassKg"); T.num(g.cropMassKg);
  }
  T.key("stats");
  T.obj(3);
  T.key("triangles"); T.num(g.stats.tris);
  T.key("branches"); T.num(g.stats.branches);
  T.key("leaves"); T.num(g.stats.leaves);
  T.key("bounds"); writeBounds(T, lo, hi);
}

}  // namespace verdant
