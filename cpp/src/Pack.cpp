// The plant as the API's PlantOutput and its Templates, written to a Tape the glue
// (src/VerdantWasm.js) reads: meshes as streams, instances quantised, tubes packed, organ
// sets as BladeOrganSets, FrondOrganSets, LinearOrganSets or a recorded form. The glue adds
// each template's content id (templateId), the plant's key (plantKey), and which templates
// the receiver already holds.
#include "Pack.hpp"

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"
#include "Support.hpp"
#include "Tape.hpp"
#include "VerdantConstants.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

namespace {

constexpr int STRIDE = 22;

// FNV-1a 64: the grouping key of a template's content.
struct Fnv {
  uint64_t h = 0xcbf29ce484222325ull;
  void bytes(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
  }
  void num(double v) { bytes(&v, 8); }
  void str(const char* s) { bytes(s, std::strlen(s) + 1); }
};

struct Stream {
  uint32_t vertexCount = 0;
  std::vector<float> position, normal, uv, color, color2, color3, timeline, origin, loadOffset, wind, order, ao;
  bool hasColor2 = false, hasColor3 = false, hasTimeline = false, hasOrigin = false, hasLoad = false;
  std::vector<uint32_t> index;
};
std::vector<float> F32(const std::vector<double>& v) { return {v.begin(), v.end()}; }
Stream ToStream(const MeshBuf& m) {
  Stream s;
  s.vertexCount = m.count;
  s.position = F32(m.pos);
  s.normal = F32(m.norm);
  s.uv = F32(m.uv);
  s.color = F32(m.col);
  s.wind = F32(m.wind);
  s.order = F32(m.order);
  s.ao = F32(m.occlusion);
  s.index = m.idx;
  if (!m.colK.empty()) {
    s.color2 = F32(m.colK[0]);
    s.hasColor2 = true;
    if (m.colK.size() > 1) {
      s.color3 = F32(m.colK[1]);
      s.hasColor3 = true;
    }
  }
  if (m.hasTl) {
    s.timeline = F32(m.timelines);
    s.hasTimeline = true;
  }
  if (m.hasOrg) {
    s.origin = F32(m.org);
    s.hasOrigin = true;
  }
  if (m.hasLo) {
    s.loadOffset = F32(m.cropOffsets);
    s.hasLoad = true;
  }
  return s;
}
void HashStream(Fnv& h, const Stream* s) {
  if (!s) {
    h.str("null");
    return;
  }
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
void WriteStream(Tape& tape, const Stream& s) {
  const size_t n = 9 + static_cast<int>(s.hasColor2) + static_cast<int>(s.hasColor3) + static_cast<int>(s.hasTimeline) + static_cast<int>(s.hasOrigin) + static_cast<int>(s.hasLoad);
  tape.obj(n);
  tape.key("vertexCount");
  tape.num(s.vertexCount);
  tape.key("position");
  tape.f32(s.position);
  tape.key("normal");
  tape.f32(s.normal);
  tape.key("uv");
  tape.f32(s.uv);
  tape.key("color");
  tape.f32(s.color);
  tape.key("wind");
  tape.f32(s.wind);
  tape.key("order");
  tape.f32(s.order);
  tape.key("ao");
  tape.f32(s.ao);
  tape.key("index");
  tape.buf(BufferType::U32, s.index.data(), s.index.size());
  if (s.hasColor2) {
    tape.key("color2");
    tape.f32(s.color2);
  }
  if (s.hasColor3) {
    tape.key("color3");
    tape.f32(s.color3);
  }
  if (s.hasTimeline) {
    tape.key("timeline");
    tape.f32(s.timeline);
  }
  if (s.hasOrigin) {
    tape.key("origin");
    tape.f32(s.origin);
  }
  if (s.hasLoad) {
    tape.key("loadOffset");
    tape.f32(s.loadOffset);
  }
}
// a box round a stream's vertices and where the full crop moves them
void StreamBounds(const Stream& s, Vec3& lo, Vec3& hi) {
  const auto& p = s.position;
  for (size_t i = 0; i < p.size(); i += 3)
    for (size_t k = 0; k < 3; k++) {
      const double v = p[i + k], w = s.hasLoad ? v + double(s.loadOffset[i + k]) : v;
      lo[k] = js::Min({lo[k], v, w});
      hi[k] = js::Max({hi[k], v, w});
    }
}

struct Part {
  const char* material;
  std::vector<std::optional<Stream>> lods;
};
struct Templ {
  const char* kind{};
  std::vector<Part> parts;
  const char* lodKind{};
  bool hasLodRows = false, sizeFirst = false; // sizeFirst: lodSize written before lodRows (a cluster's)
  double lodSize = UNDEFINED_NUMBER, needleWidth = UNDEFINED_NUMBER;
  const char* timeline = nullptr;
  bool hasCollider = false;
  const char* colType = "capsule";
  double colR = 0, colH = 0, colM = 0;
  Vec3 bmin{}, bmax{};
  uint64_t key = 0;
};
void FinishTempl(Templ& t) {
  Fnv h;
  h.str(t.kind);
  h.str(t.lodKind);
  h.num(static_cast<double>(t.hasLodRows));
  h.num(t.needleWidth);
  h.num(double(t.parts.size()));
  h.num(t.lodSize);
  h.str(t.timeline ? t.timeline : "-");
  h.num(static_cast<double>(t.hasCollider));
  if (t.hasCollider) {
    h.num(t.colR);
    h.num(t.colH);
    h.num(t.colM);
  }
  for (const Part& p : t.parts) {
    h.str(p.material);
    h.num(double(p.lods.size()));
    for (const auto& s : p.lods) HashStream(h, s ? &*s : nullptr);
  }
  t.key = h.h;
  Vec3 lo{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const Part& p : t.parts) {
    if (p.lods.empty()) continue;
    if (const auto& first = p.lods[0]) StreamBounds(*first, lo, hi);
  }
  if (lo[0] <= hi[0]) {
    t.bmin = lo;
    t.bmax = hi;
  } else {
    t.bmin = {0, 0, 0};
    t.bmax = {0, 0, 0};
  }
}
void WriteBounds(Tape& tape, const Vec3& a, const Vec3& b) {
  tape.obj(2);
  tape.key("min");
  tape.vec3(a);
  tape.key("max");
  tape.vec3(b);
}
void WriteTempl(Tape& tape, const Templ& t) {
  tape.obj(4 + static_cast<int>(t.hasLodRows) + static_cast<int>(!IsUndef(t.lodSize)) + static_cast<int>(!IsUndef(t.needleWidth)) + static_cast<int>(t.timeline != nullptr) + static_cast<int>(t.hasCollider));
  tape.key("kind");
  tape.str(t.kind);
  tape.key("parts");
  tape.arr(t.parts.size());
  for (const Part& p : t.parts) {
    tape.obj(2);
    tape.key("material");
    tape.str(p.material);
    tape.key("lods");
    tape.arr(p.lods.size());
    for (const auto& s : p.lods) {
      if (s)
        WriteStream(tape, *s);
      else
        tape.nul();
    }
  }
  tape.key("lodKind");
  tape.str(t.lodKind);
  if (t.sizeFirst && !IsUndef(t.lodSize)) {
    tape.key("lodSize");
    tape.num(t.lodSize);
  }
  if (t.hasLodRows) {
    tape.key("lodRows");
    tape.nums({0, 8, 4, 2, 1});
  }
  if (!t.sizeFirst && !IsUndef(t.lodSize)) {
    tape.key("lodSize");
    tape.num(t.lodSize);
  }
  if (!IsUndef(t.needleWidth)) {
    tape.key("needleWidth");
    tape.num(t.needleWidth);
  }
  if (t.timeline) {
    tape.key("timeline");
    tape.str(t.timeline);
  }
  if (t.hasCollider) {
    tape.key("collider");
    tape.obj(4);
    tape.key("type");
    tape.str(t.colType);
    tape.key("radius");
    tape.num(t.colR);
    tape.key("height");
    tape.num(t.colH);
    tape.key("massKg");
    tape.num(t.colM);
  }
  tape.key("bounds");
  WriteBounds(tape, t.bmin, t.bmax);
}

uint16_t ToHalf(double v) {
  const auto f = static_cast<float>(v);
  uint32_t x = 0;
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
double FromHalf(uint16_t h) {
  const int e = (h >> 10) & 0x1f, m = h & 0x3ff;
  const double sg = (h & 0x8000) ? -1 : 1;
  return sg * (e == 0 ? m * std::ldexp(1.0, -24) : e == 31 ? (m ? js::NOT_A_NUMBER : js::POSITIVE_INFINITY)
                                                           : (1 + m / 1024.0) * std::ldexp(1.0, e - 15));
}
double Unorm(double v, double lo, double span, double max, int dir = 0) {
  if (!(span > 0)) return 0;
  const double t = js::Min(1, js::Max(0, (v - lo) / span)) * max;
  return dir < 0 ? js::Floor(t + 1e-9) : dir > 0 ? js::Ceil(t - 1e-9)
                                                 : js::Round(t);
}
double Snorm(double v, double max) { return js::Round(js::Min(1, js::Max(-1, v)) * max); }
constexpr double ALWAYS_AT = -1, NEVER_AT = 1e6;
int TimeKind(double v) { return v <= ALWAYS_AT ? 0 : v >= NEVER_AT ? 255
                                                                   : -1; }

template <class T>
void Put(std::vector<uint8_t>& b, size_t at, T v) { std::memcpy(b.data() + at, &v, sizeof(T)); }
template <class T>
T Get(const std::vector<uint8_t>& b, size_t at) {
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
  int templ{};
  uint32_t count{};
  std::vector<uint8_t> inst;
  Vec3 pmin{}, prange{};
  double cLo{}, cHi{}, swayMax{}, pLo{}, pHi{}, normalUp{};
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
QSet QuantiseSet(int templ, const std::vector<Row>& rows, bool timed, bool bends, double normalUp, double age) {
  QSet quantised;
  quantised.templ = templ;
  const size_t n = rows.size();
  quantised.count = static_cast<uint32_t>(n);
  Vec3 lo3{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi3{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double cLo = js::POSITIVE_INFINITY, cHi = -js::POSITIVE_INFINITY, swayMax = 0, pLo = js::POSITIVE_INFINITY, pHi = -js::POSITIVE_INFINITY, bendMax = 0, loadMax = 0;
  for (const Row& r : rows) {
    const std::vector<double>& instanceData = *r.inst;
    const size_t o = r.j * STRIDE;
    for (size_t k = 0; k < 3; k++) {
      lo3[k] = js::Min(lo3[k], instanceData[o + k]);
      hi3[k] = js::Max(hi3[k], instanceData[o + k]);
    }
    cLo = js::Min(cLo, instanceData[o + 16]);
    cHi = js::Max(cHi, instanceData[o + 16]);
    swayMax = js::Max(swayMax, instanceData[o + 19]);
    pLo = js::Min(pLo, instanceData[o + 21]);
    pHi = js::Max(pHi, instanceData[o + 21]);
  }
  const Vec3 range3 = {hi3[0] - lo3[0], hi3[1] - lo3[1], hi3[2] - lo3[2]};
  std::vector<uint8_t>& bytes = quantised.inst;
  bytes.assign(n * 24, 0);
  for (size_t i = 0; i < n; i++) {
    const std::vector<double>& instanceData = *rows[i].inst;
    const size_t o = rows[i].j * STRIDE, b = i * 24;
    for (size_t k = 0; k < 3; k++) Put<uint16_t>(bytes, b + k * 2, static_cast<uint16_t>(Unorm(instanceData[o + k], lo3[k], range3[k], 65535)));
    const Vec3 axisX{instanceData[o + 3], instanceData[o + 4], instanceData[o + 5]}, axisY{instanceData[o + 6], instanceData[o + 7], instanceData[o + 8]}, axisZ{instanceData[o + 9], instanceData[o + 10], instanceData[o + 11]};
    const double s = js::Hypot(axisZ[0], axisZ[1], axisZ[2]);
    if (!(s > 1e-12) && js::Hypot({axisX[0], axisX[1], axisX[2], axisY[0], axisY[1], axisY[2]}) <= 1e-12)
      Put<int16_t>(bytes, b + 14, 32767);
    else {
      Put<uint16_t>(bytes, b + 6, ToHalf(s));
      const double m00 = axisX[0] / s, m10 = axisX[1] / s, m20 = axisX[2] / s, m01 = axisY[0] / s, m11 = axisY[1] / s, m21 = axisY[2] / s, m02 = axisZ[0] / s, m12 = axisZ[1] / s,
                   m22 = axisZ[2] / s;
      double qx = NAN, qy = NAN, qz = NAN, qw = NAN;
      const double tr = m00 + m11 + m22;
      if (tr > 0) {
        const double t = js::Sqrt(tr + 1) * 2;
        qw = t / 4;
        qx = (m21 - m12) / t;
        qy = (m02 - m20) / t;
        qz = (m10 - m01) / t;
      } else if (m00 > m11 && m00 > m22) {
        const double t = js::Sqrt(1 + m00 - m11 - m22) * 2;
        qw = (m21 - m12) / t;
        qx = t / 4;
        qy = (m01 + m10) / t;
        qz = (m02 + m20) / t;
      } else if (m11 > m22) {
        const double t = js::Sqrt(1 + m11 - m00 - m22) * 2;
        qw = (m02 - m20) / t;
        qx = (m01 + m10) / t;
        qy = t / 4;
        qz = (m12 + m21) / t;
      } else {
        const double t = js::Sqrt(1 + m22 - m00 - m11) * 2;
        qw = (m10 - m01) / t;
        qx = (m02 + m20) / t;
        qy = (m12 + m21) / t;
        qz = t / 4;
      }
      const double ql = js::Hypot({qx, qy, qz, qw}) * (qw < 0 ? -1 : 1);
      Put<int16_t>(bytes, b + 8, static_cast<int16_t>(Snorm(qx / ql, 32767)));
      Put<int16_t>(bytes, b + 10, static_cast<int16_t>(Snorm(qy / ql, 32767)));
      Put<int16_t>(bytes, b + 12, static_cast<int16_t>(Snorm(qz / ql, 32767)));
      Put<int16_t>(bytes, b + 14, static_cast<int16_t>(Snorm(qw / ql, 32767)));
    }
    bytes[b + 16] = static_cast<uint8_t>(Unorm(instanceData[o + 18], 0, 1, 255));
    bytes[b + 17] = static_cast<uint8_t>(Unorm(instanceData[o + 16], cLo, cHi - cLo, 255));
    bytes[b + 18] = static_cast<uint8_t>(Unorm(instanceData[o + 19], 0, swayMax, 255));
    bytes[b + 19] = static_cast<uint8_t>(Unorm(instanceData[o + 20], 0, 1, 255));
    Put<uint16_t>(bytes, b + 20, static_cast<uint16_t>(Unorm(instanceData[o + 21], pLo, pHi - pLo, 65535)));
    bytes[b + 22] = static_cast<uint8_t>(js::Min(255, js::Max(0, js::Round(instanceData[o + 17] * 20))));
    if (bends) bendMax = js::Max(bendMax, instanceData[o + 14]);
  }
  quantised.pmin = lo3;
  quantised.prange = range3;
  quantised.cLo = cLo;
  quantised.cHi = cHi;
  quantised.swayMax = swayMax;
  quantised.pLo = pLo;
  quantised.pHi = pHi;
  quantised.normalUp = normalUp;
  if (timed) {
    quantised.hasTimeline = true;
    auto at = [&](size_t i, size_t k) { const Row& r = rows[i]; return r.tl ? (*r.tl)[r.j * 4 + k] : ALWAYS_AT; };
    bool same = true;
    for (size_t i = 1; i < n && same; i++)
      for (size_t k = 0; k < 4; k++)
        if (at(i, k) != at(0, k)) {
          same = false;
          break;
        }
    if (same) {
      for (size_t k = 0; k < 4; k++) {
        const double v = at(0, k);
        const int c = TimeKind(v);
        quantised.tmin[k] = c == 0 ? TIME_ALWAYS : c == 255 ? TIME_NEVER
                                                            : v;
        quantised.trange[k] = 0;
      }
    } else {
      std::array<double, 4> tmin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, tmax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
      for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < 4; k++) {
          const double v = at(i, k);
          if (TimeKind(v) < 0) {
            tmin[k] = js::Min(tmin[k], v);
            tmax[k] = js::Max(tmax[k], v);
          }
        }
      for (size_t k = 0; k < 4; k++)
        if (!(tmin[k] <= tmax[k])) {
          tmin[k] = 0;
          tmax[k] = 0;
        }
      quantised.tmin = tmin;
      for (size_t k = 0; k < 4; k++) quantised.trange[k] = tmax[k] - tmin[k];
      quantised.t8.assign(n * 4, 0);
      for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < 4; k++) {
          const double v = at(i, k);
          const int c = TimeKind(v);
          quantised.t8[i * 4 + k] = static_cast<uint8_t>(c >= 0 ? c : 1 + Unorm(v, tmin[k], quantised.trange[k], 253, k % 2 ? 1 : -1));
        }
      quantised.timelineStream = true;
    }
  }
  auto lifeOf = [&](size_t i) -> std::array<double, 2> {
    const Row& r = rows[i];
    return r.life ? std::array<double, 2>{(*r.life)[r.j * 2], (*r.life)[r.j * 2 + 1]} : std::array<double, 2>{0, js::POSITIVE_INFINITY};
  };
  bool anyLife = false;
  for (size_t i = 0; i < n && !anyLife; i++) {
    const auto l = lifeOf(i);
    if (l[0] > 0 || std::isfinite(l[1])) anyLife = true;
  }
  if (anyLife && age > 0) {
    quantised.life.assign(n * 2, 0);
    for (size_t i = 0; i < n; i++) {
      const auto l = lifeOf(i);
      quantised.life[i * 2] = static_cast<uint16_t>(js::Min(65534, Unorm(l[0], 0, age, 65534, -1)));
      quantised.life[i * 2 + 1] = static_cast<uint16_t>(std::isfinite(l[1]) ? js::Min(65534, Unorm(l[1], 0, age, 65534, 1)) : 65535);
    }
    quantised.hasLife = true;
    quantised.lifeMax = age;
  }
  bool anyAnchor = false;
  for (const Row& r : rows)
    if (r.anchor && (*r.anchor)[r.j] >= 0) anyAnchor = true;
  if (anyAnchor) {
    quantised.anchor.assign(n, 0);
    for (size_t i = 0; i < n; i++) {
      const double t = rows[i].anchor ? (*rows[i].anchor)[rows[i].j] : -1;
      quantised.anchor[i] = t >= 0 ? static_cast<uint32_t>(t) : 0xffffffffu;
    }
    quantised.hasAnchor = true;
  }
  if (bendMax > 0) {
    quantised.bend.assign(n * 4, 0);
    for (size_t i = 0; i < n; i++) {
      const std::vector<double>& instanceData = *rows[i].inst;
      const size_t o = rows[i].j * STRIDE;
      Put<int8_t>(quantised.bend, i * 4, static_cast<int8_t>(Snorm(instanceData[o + 12], 127)));
      Put<int8_t>(quantised.bend, i * 4 + 1, static_cast<int8_t>(Snorm(instanceData[o + 13], 127)));
      Put<uint16_t>(quantised.bend, i * 4 + 2, static_cast<uint16_t>(Unorm(instanceData[o + 14], 0, bendMax, 65535)));
    }
    quantised.bendMax = bendMax;
  }
  for (const Row& r : rows)
    if (r.lo)
      for (size_t k = 0; k < 3; k++) loadMax = js::Max(loadMax, js::Abs((*r.lo)[r.j * 3 + k]));
  if (loadMax > 0) {
    quantised.load.assign(n * 3, 0);
    for (size_t i = 0; i < n; i++)
      if (rows[i].lo)
        for (size_t k = 0; k < 3; k++) quantised.load[i * 3 + k] = static_cast<int16_t>(Snorm((*rows[i].lo)[rows[i].j * 3 + k] / loadMax, 32767));
    quantised.loadMax = loadMax;
  }
  return quantised;
}

constexpr int TP_R = 6 + TUBE_KEYS, TP_AO = 6 + 2 * TUBE_KEYS, TUBE_POINT_BYTES = 28;
constexpr int TUBE_RADIUS_AT[TUBE_KEYS] = {17, 18, 19, 20, 21, 27};
std::array<int, 2> OctEncode(double x, double y, double z) {
  double l = js::Abs(x) + js::Abs(y) + js::Abs(z);
  if (l == 0 || std::isnan(l)) l = 1;
  double u = x / l, v = y / l;
  if (z < 0) {
    const double ou = u;
    u = (1 - js::Abs(v)) * (ou < 0 ? -1 : 1);
    v = (1 - js::Abs(ou)) * (v < 0 ? -1 : 1);
  }
  return {static_cast<int>(Snorm(u, 127)), static_cast<int>(Snorm(v, 127))};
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
PackedTubes PackTubes(const TubeSet& ct) {
  PackedTubes packed;
  const std::vector<float>&tubes = ct.tubes, &points = ct.points;
  const size_t nt = tubes.size() / TUBE_STRIDE, np = points.size() / TUBE_POINT_STRIDE;
  const double age = ct.age;
  Vec3 lo{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double timeMax = age, radiusMax = 0, swayMax = 0, phLo = js::POSITIVE_INFINITY, phHi = -js::POSITIVE_INFINITY;
  for (size_t i = 0; i < np; i++) {
    const size_t o = i * TUBE_POINT_STRIDE;
    for (size_t k = 0; k < 3; k++) {
      lo[k] = js::Min(lo[k], points[o + k]);
      hi[k] = js::Max(hi[k], points[o + k]);
    }
    timeMax = js::Max(timeMax, points[o + 6]);
    for (size_t k = 0; k < TUBE_KEYS; k++) radiusMax = js::Max(radiusMax, points[o + TP_R + k]);
    swayMax = js::Max(swayMax, points[o + TP_AO + 2]);
    phLo = js::Min(phLo, points[o + TP_AO + 4]);
    phHi = js::Max(phHi, points[o + TP_AO + 4]);
  }
  if (!np) {
    lo = {0, 0, 0};
    hi = {0, 0, 0};
    phLo = phHi = 0;
  }
  const Vec3 range = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
  packed.tb.assign(nt * 16, 0);
  packed.pb.assign(np * TUBE_POINT_BYTES, 0);
  for (size_t i = 0; i < nt; i++) {
    const size_t o = i * TUBE_STRIDE, b = i * 16;
    const double death = tubes[o + 4];
    Put<uint32_t>(packed.tb, b, static_cast<uint32_t>(tubes[o]));
    Put<uint16_t>(packed.tb, b + 4, static_cast<uint16_t>(tubes[o + 1]));
    Put<uint32_t>(packed.tb, b + 6, tubes[o + 2] < 0 ? 0xffffffffu : static_cast<uint32_t>(tubes[o + 2]));
    Put<uint16_t>(packed.tb, b + 10, static_cast<uint16_t>(tubes[o + 3]));
    Put<uint16_t>(packed.tb, b + 12, static_cast<uint16_t>(death > age ? 65535 : Unorm(death, 0, age, 65534, -1)));
    packed.tb[b + 14] = static_cast<uint8_t>(tubes[o + 5]);
    packed.tb[b + 15] = static_cast<uint8_t>((static_cast<int>(tubes[o + 6]) & 3) | ((static_cast<int>(tubes[o + 7]) & 3) << 2));
    const double end = js::Min(age, death);
    const auto first = static_cast<size_t>(tubes[o]), count = static_cast<size_t>(tubes[o + 1]);
    for (size_t j = first; j < first + count; j++) {
      const size_t q = j * TUBE_POINT_STRIDE, c = j * TUBE_POINT_BYTES;
      for (size_t k = 0; k < 3; k++) Put<uint16_t>(packed.pb, c + k * 2, static_cast<uint16_t>(Unorm(points[q + k], lo[k], range[k], 65535)));
      const auto nn = OctEncode(points[q + 3], points[q + 4], points[q + 5]);
      Put<int8_t>(packed.pb, c + 6, static_cast<int8_t>(nn[0]));
      Put<int8_t>(packed.pb, c + 7, static_cast<int8_t>(nn[1]));
      const double f0 = Unorm(points[q + 6], 0, timeMax, 65535), t0 = f0 / 65535 * timeMax;
      Put<uint16_t>(packed.pb, c + 8, static_cast<uint16_t>(f0));
      double rTop = 0;
      for (size_t k = 0; k < TUBE_KEYS; k++) rTop = js::Max(rTop, points[q + TP_R + k]);
      const double rl = radiusMax > 0 ? js::Min(65535, js::Ceil(rTop / radiusMax * 65535)) : 0, rlv = rl / 65535 * radiusMax;
      Put<uint16_t>(packed.pb, c + 10, static_cast<uint16_t>(rl));
      for (size_t k = 1; k < TUBE_KEYS; k++) packed.pb[c + 11 + k] = static_cast<uint8_t>(Unorm(points[q + 6 + k], t0, js::Max(0, end - t0), 255));
      for (size_t k = 0; k < TUBE_KEYS; k++)
        packed.pb[c + size_t(TUBE_RADIUS_AT[k])] =
            static_cast<uint8_t>(rlv > 0 ? js::Round(js::Sqrt(js::Min(1, js::Max(0, points[q + TP_R + k] / rlv))) * 255) : 0);
      packed.pb[c + 22] = static_cast<uint8_t>(Unorm(points[q + TP_AO], 0, 1, 255));
      packed.pb[c + 23] = static_cast<uint8_t>(Unorm(points[q + TP_AO + 1], 0, 1, 255));
      packed.pb[c + 24] = static_cast<uint8_t>(Unorm(points[q + TP_AO + 2], 0, swayMax, 255));
      packed.pb[c + 25] = static_cast<uint8_t>(Unorm(points[q + TP_AO + 3], 0, 1, 255));
      packed.pb[c + 26] = static_cast<uint8_t>(Unorm(points[q + TP_AO + 4], phLo, phHi - phLo, 255));
    }
  }
  if (ct.hasLo) {
    double m = 0;
    for (const float v : ct.cropOffsets) m = js::Max(m, js::Abs(v));
    if (m > 0) {
      packed.load.resize(ct.cropOffsets.size());
      for (size_t i = 0; i < ct.cropOffsets.size(); i++) packed.load[i] = static_cast<int16_t>(Snorm(ct.cropOffsets[i] / m, 32767));
      packed.hasLoad = true;
      packed.loadMax = m;
    }
  }
  if (ct.hasAoK && ct.aoK.size() == np * 4) {
    packed.aoKeys.resize(np * 4);
    for (size_t i = 0; i < packed.aoKeys.size(); i++) packed.aoKeys[i] = static_cast<uint8_t>(Unorm(ct.aoK[i], 0, 1, 255));
    packed.hasAoKeys = true;
  }
  packed.nt = static_cast<uint32_t>(nt);
  packed.np = static_cast<uint32_t>(np);
  packed.lo = lo;
  packed.range = range;
  packed.age = age;
  packed.years = ct.years;
  packed.timeMax = timeMax;
  packed.radiusMax = radiusMax;
  packed.swayMax = swayMax;
  packed.phLo = phLo;
  packed.phHi = phHi;
  return packed;
}
void WriteTubes(Tape& tape, PackedTubes& packed, const TubeSet& ct) {
  tape.obj(13 + (packed.hasLoad ? 2 : 0) + static_cast<int>(packed.hasAoKeys));
  if (packed.hasLoad) {
    tape.key("loadOffset");
    tape.buf(BufferType::I16, packed.load.data(), packed.load.size());
    tape.key("loadOffsetMax");
    tape.num(packed.loadMax);
  }
  if (packed.hasAoKeys) {
    tape.key("aoKeys");
    tape.buf(BufferType::U8, packed.aoKeys.data(), packed.aoKeys.size());
  }
  tape.key("tubeCount");
  tape.num(packed.nt);
  tape.key("pointCount");
  tape.num(packed.np);
  tape.key("tubes");
  tape.buf(BufferType::U8, packed.tb.data(), packed.tb.size());
  tape.key("points");
  tape.buf(BufferType::U8, packed.pb.data(), packed.pb.size());
  tape.key("positionMin");
  tape.vec3(packed.lo);
  tape.key("positionRange");
  tape.vec3(packed.range);
  tape.key("age");
  tape.num(packed.age);
  tape.key("years");
  tape.num(packed.years);
  tape.key("timeMax");
  tape.num(packed.timeMax);
  tape.key("radiusMax");
  tape.num(packed.radiusMax);
  tape.key("swayMax");
  tape.num(packed.swayMax);
  tape.key("phaseRange");
  tape.nums({packed.phLo, packed.phHi});
  tape.key("tintColors");
  tape.arr(4);
  for (const Vec3& c : ct.tintColors) tape.vec3(c);
}

void WriteBladeShape(Tape& tape, const OrganSet& os) {
  const Params& leafSettings = os.blade;
  tape.obj(20);
  tape.key("peakPow");
  tape.num(os.derived.peakPow);
  tape.key("vFoldRad");
  tape.num(os.derived.vFoldRad);
  tape.key("normalBias");
  tape.num(leafSettings.normalBias);
  tape.key("sag");
  tape.num(leafSettings.sag);
  tape.key("apexShape");
  tape.num(leafSettings.laminaApexShape);
  tape.key("baseShape");
  tape.num(leafSettings.laminaBaseShape);
  tape.key("lobes");
  tape.num(js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0))));
  tape.key("lobeDepth");
  tape.num(leafSettings.marginLobeDepth);
  tape.key("serration");
  tape.num(leafSettings.marginSerration);
  tape.key("teeth");
  tape.num(!IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10);
  tape.key("bendDeg");
  tape.num(js::OrElse(leafSettings.laminaBendDeg, 0));
  tape.key("variegation");
  tape.num(leafSettings.variegation);
  tape.key("variegationColor");
  tape.nums({os.derived.varCol[0], os.derived.varCol[1], os.derived.varCol[2]});
  tape.key("coil");
  tape.num(os.coilK);
  tape.key("gravity");
  tape.num(os.scene.gravityScale);
  tape.key("gravityDir");
  tape.vec3(os.scene.gravDir);
  tape.key("up");
  tape.vec3(os.scene.upAxis);
  tape.key("floor");
  tape.num(os.scene.floor);
  tape.key("thickness");
  tape.num(js::Max(0, js::OrElse(leafSettings.laminaThickness, 0)) > 0.002 ? js::Max(0, leafSettings.laminaThickness) : 0);
  tape.key("abaxialColor");
  tape.nums({os.derived.abaxCol[0], os.derived.abaxCol[1], os.derived.abaxCol[2]});
}
} // namespace

void BladeRow(const Organ& o, float* a) {
  std::fill(a, a + ORGAN_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    a[k] = float(o.base[0][k]);
    a[3 + k] = float(o.base[1][k]);
    a[6 + k] = float(o.dir[k]);
    a[9 + k] = float(o.side[k]);
    a[20 + k] = float(o.wind[k]);
  }
  a[12] = float(o.len[0]);
  a[13] = float(o.len[1]);
  a[14] = float(o.aspect);
  a[15] = float(o.arch);
  a[16] = float(o.camber);
  a[17] = float(o.ruffle);
  a[18] = float(o.pet);
  a[19] = float(o.tint);
  a[23] = float(o.light);
  a[24] = float(o.phase);
  a[25] = float(o.ord);
  a[26] = o.timeline ? 1.0f : 0.0f;
  if (o.timeline)
    for (size_t k = 0; k < 4; k++) a[28 + k] = float((*o.timeline)[k]);
  for (size_t k = 0; k < 9; k++) a[32 + k] = float(o.col[int(o.col.count >= 9 ? k : k % 3)]);
}
void FrondRow(const Organ& o, float* a) {
  std::fill(a, a + FROND_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    a[k] = float(o.base[0][k]);
    a[3 + k] = float(o.base[1][k]);
    a[6 + k] = float(o.dir[k]);
    a[9 + k] = float(o.side[k]);
    a[16 + k] = float(o.wind[k]);
  }
  a[12] = float(o.len[0]);
  a[13] = float(o.len[1]);
  a[14] = float(o.arch);
  a[15] = float(o.tint);
  a[19] = float(o.light);
  a[20] = float(o.ageF);
  a[21] = o.timeline ? 1.0f : 0.0f;
  if (o.timeline)
    for (size_t k = 0; k < 4; k++) a[24 + k] = float((*o.timeline)[k]);
  for (size_t k = 0; k < 9; k++) a[28 + k] = float(o.col[int(o.col.count >= 9 ? k : k % 3)]);
}
void PackBlade(Tape& tape, const OrganSet& os, const std::vector<const Organ*>& organs) {
  const size_t n = organs.size();
  std::vector<float> a(n * ORGAN_STRIDE, 0.0f);
  for (size_t i = 0; i < n; i++) BladeRow(*organs[i], a.data() + i * ORGAN_STRIDE);
  tape.obj(8);
  tape.key("kind");
  tape.str("blade");
  tape.key("material");
  tape.str("leaves");
  tape.key("rows");
  tape.num(os.rows);
  tape.key("cols");
  tape.num(os.cols);
  tape.key("years");
  tape.num(os.years);
  tape.key("organCount");
  tape.num(double(n));
  tape.key("organs");
  tape.f32(a);
  tape.key("blade");
  WriteBladeShape(tape, os);
}
void PackFrond(Tape& tape, const OrganSet& os, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout) {
  const size_t n = organs.size();
  const Params& leafSettings = os.blade;
  std::vector<float> a(n * FROND_STRIDE, 0.0f);
  const size_t drawsPerOrgan = n ? organs[0]->draws.size() : 0;
  std::vector<float> draws(n * drawsPerOrgan, 0.0f);
  for (size_t i = 0; i < n; i++) {
    const Organ& o = *organs[i];
    FrondRow(o, a.data() + i * FROND_STRIDE);
    for (size_t k = 0; k < drawsPerOrgan && k < o.draws.size(); k++) draws[i * drawsPerOrgan + k] = float(o.draws[k]);
  }
  const double pairs = js::Min(60, js::Max(1, js::Round(leafSettings.pinnaePairs))), stipe = js::Min(0.8, js::Max(0, leafSettings.petioleRatio));
  const double nSeg = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe)));
  double stipeEnd = 0;
  for (double si = 0; si < nSeg; si++)
    if (((si + 0.5) / nSeg - stipe) / js::Max(0.05, 1 - stipe) <= 0) stipeEnd = si + 1;
  const double co = js::Round(js::OrElse(leafSettings.compoundOrder, 1));
  tape.obj(10);
  tape.key("kind");
  tape.str("frond");
  tape.key("material");
  tape.str("leaves");
  tape.key("years");
  tape.num(os.years);
  tape.key("organCount");
  tape.num(double(n));
  tape.key("organs");
  tape.f32(a);
  tape.key("drawCount");
  tape.num(double(drawsPerOrgan));
  tape.key("draws");
  tape.f32(draws);
  tape.key("blade");
  WriteBladeShape(tape, os);
  tape.key("frond");
  tape.obj(15);
  tape.key("pairs");
  tape.num(pairs);
  tape.key("bipinnate");
  tape.boolean(co >= 2);
  tape.key("subPairs");
  tape.num(js::Max(1, js::Round(leafSettings.subPinnaePairs)));
  tape.key("terminal");
  tape.boolean(leafSettings.pinnaTerminal);
  tape.key("pinnaLength");
  tape.num(leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (co >= 2 ? 0.30 : 0.24));
  tape.key("angleDeg");
  tape.num(leafSettings.pinnaAngleDeg);
  tape.key("apexSweepDeg");
  tape.num(leafSettings.pinnaApexSweepDeg);
  tape.key("droopDeg");
  tape.num(leafSettings.pinnaDroopDeg);
  tape.key("circinateCoil");
  tape.num(leafSettings.circinateCoil);
  tape.key("rachisRadius");
  tape.num(leafSettings.rachisRadiusFrac);
  tape.key("aspect");
  tape.num(leafSettings.laminaAspect);
  tape.key("stipe");
  tape.num(stipe);
  tape.key("segments");
  tape.num(nSeg);
  tape.key("stipeEnd");
  tape.num(stipeEnd);
  tape.key("stipeColor");
  tape.nums({os.derived.stipeCol[0], os.derived.stipeCol[1], os.derived.stipeCol[2]});
  tape.key("blades");
  tape.arr(layout.size());
  for (const auto& e : layout) {
    tape.obj(6);
    tape.key("pinna");
    tape.num(e[0]);
    tape.key("side");
    tape.num(e[1]);
    tape.key("sub");
    tape.num(e[2]);
    tape.key("subSide");
    tape.num(e[3]);
    tape.key("rows");
    tape.num(e[4]);
    tape.key("cols");
    tape.num(e[5]);
  }
}
void WriteMesh(Tape& tape, const MeshBuf& m) { WriteStream(tape, ToStream(m)); }

namespace {

std::vector<const Organ*> All(const OrganSet& os) {
  std::vector<const Organ*> v;
  v.reserve(os.organs.size());
  for (const Organ& o : os.organs) v.push_back(&o);
  return v;
}
void PackOrgans(Tape& tape, const Grower& g) {
  tape.arr(g.bladeOrgans.size());
  for (const auto& osp : g.bladeOrgans) {
    const OrganSet& os = *osp;
    if (os.kind == OrganKind::Tendril || (os.kind == OrganKind::Blade && !os.gpu) || os.anchor || os.axis) {
      tape.obj(4);
      tape.key("kind");
      tape.str("recorded");
      tape.key("material");
      tape.str("leaves");
      tape.key("years");
      tape.num(os.years);
      tape.key("form");
      std::vector<uint8_t> bytes;
      WriteOrganSet(os, bytes);
      tape.bufBytes(BufferType::U8, std::move(bytes), 0);
      tape.bufs.back().count = static_cast<uint32_t>(tape.bufs.back().bytes.size());
    } else if (os.kind == OrganKind::Frond)
      PackFrond(tape, os, All(os), os.layout);
    else if (os.kind == OrganKind::Linear) {
      tape.obj(5);
      tape.key("kind");
      tape.str("linear");
      tape.key("material");
      tape.str("leaves");
      tape.key("years");
      tape.num(os.years);
      tape.key("mesh");
      WriteStream(tape, ToStream(os.mesh));
      tape.key("rate");
      tape.f32(os.rate);
    } else
      PackBlade(tape, os, All(os));
  }
}

void Material(Tape& tape, const char* name, double roughness, bool doubleSided, double transmission, const Vec3& transColor, double hairs = 0,
              double bloom = 0, double gloss = 0) {
  const double t = Clamp(js::OrElse(transmission, 0), 0, 1), h = Clamp(js::OrElse(hairs, 0), 0, 1), b = Clamp(js::OrElse(bloom, 0), 0, 1),
               gl = Clamp(js::OrElse(gloss, 0), 0, 1);
  const int nExt = static_cast<int>(t > 0) + static_cast<int>(h > 0 || b > 0) + static_cast<int>(gl > 0);
  tape.obj(4 + static_cast<int>(nExt > 0));
  tape.key("name");
  tape.str(name);
  tape.key("pbrMetallicRoughness");
  tape.obj(3);
  tape.key("baseColorFactor");
  tape.nums({1, 1, 1, 1});
  tape.key("metallicFactor");
  tape.num(0);
  tape.key("roughnessFactor");
  tape.num(Clamp(roughness, 0, 1));
  tape.key("doubleSided");
  tape.boolean(doubleSided);
  tape.key("alphaMode");
  tape.str("OPAQUE");
  if (!nExt) return;
  tape.key("extensions");
  tape.obj(size_t(nExt));
  if (t > 0) {
    tape.key("KHR_materials_diffuse_transmission");
    tape.obj(2);
    tape.key("diffuseTransmissionFactor");
    tape.num(t);
    tape.key("diffuseTransmissionColorFactor");
    tape.vec3(transColor);
  }
  if (h > 0 || b > 0) {
    const Vec3 hairC = LinRgb(0.86, 0.88, 0.82), bloomC = LinRgb(0.72, 0.80, 0.88);
    tape.key("KHR_materials_sheen");
    tape.obj(2);
    tape.key("sheenColorFactor");
    tape.nums({Clamp(hairC[0] * h + bloomC[0] * b * (1 - 0.5 * h), 0, 1), Clamp(hairC[1] * h + bloomC[1] * b * (1 - 0.5 * h), 0, 1),
               Clamp(hairC[2] * h + bloomC[2] * b * (1 - 0.5 * h), 0, 1)});
    tape.key("sheenRoughnessFactor");
    tape.num((h * 0.55 + b * 0.35) / (h + b));
  }
  if (gl > 0) {
    tape.key("KHR_materials_clearcoat");
    tape.obj(2);
    tape.key("clearcoatFactor");
    tape.num(gl);
    tape.key("clearcoatRoughnessFactor");
    tape.num(Mix(0.3, 0.06, gl));
  }
}
void Materials(Tape& tape, const Params& cfg) {
  tape.obj(4);
  tape.key("wood");
  Material(tape, "wood", cfg.woodRoughness, false, 0, {0, 0, 0});
  tape.key("leaves");
  Material(tape, "leaves", cfg.leafRoughness, cfg.leafTwoSided, cfg.leafTranslucency, HexRgb(cfg.leafSubsurfaceColor.view()), cfg.leafPubescence,
           cfg.leafGlaucousness, cfg.leafCuticleGloss);
  tape.key("reproductive");
  Material(tape, "reproductive", cfg.reproRoughness, true, cfg.reproTranslucency, HexRgb(cfg.reproSubsurfaceColor.view()), 0, cfg.reproBloom,
           cfg.reproCuticleGloss);
  tape.key("support");
  Material(tape, "support", 0.7, false, 0, {0, 0, 0});
}

} // namespace

void WriteMaterials(Tape& tape, const Params& cfg) { Materials(tape, cfg); }

void PackPlant(Tape& tape, Grower& g) {
  const Params& cfg = g.cfg;
  // the organs' box first
  Vec3 omin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, omax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const auto& os : g.bladeOrgans) OrganSetBounds(*os, os->age, omin, omax);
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
  struct SetAcc {
    int templ;
    bool timed, bends;
    std::vector<Chunk> chunks;
  };
  std::vector<SetAcc> sets;
  std::map<int, size_t> setOf;
  auto templOf = [&](Templ&& t) {
    FinishTempl(t);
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
  struct Gone {
    int id;
    const Grower::LeafSet::Gone* g;
  };
  std::vector<Gone> goneRows;
  std::vector<int> leafList = g.outLeafSets;
  leafList.insert(leafList.end(), g.goneLeafSets.begin(), g.goneLeafSets.end());
  for (const int li : leafList) {
    const Grower::LeafSet& st = g.leafSets[size_t(li)];
    Templ t;
    t.kind = !IsUndef(st.needleW) ? "needles" : "leaf";
    Part p{"leaves", {}};
    for (const MeshBuf& m : st.lods) {
      if (m.idx.empty())
        p.lods.emplace_back(std::nullopt);
      else
        p.lods.emplace_back(ToStream(m));
    }
    t.parts.push_back(std::move(p));
    t.lodKind = st.bladeLods ? "rows" : "needles";
    t.hasLodRows = st.bladeLods;
    t.lodSize = st.lodSize;
    t.needleWidth = st.needleW;
    t.timeline = "organ";
    const int id = templOf(std::move(t));
    if (st.instanceCount) addTo(id, true, false, {&st.inst, st.instanceCount, opt(st.timeline, true), opt(st.cropOffsets, st.hasLo), opt(st.life, true), nullptr});
    if (st.gone && st.gone->instanceCount) goneRows.push_back({id, &*st.gone});
  }
  for (const Gone& gr : goneRows)
    addTo(gr.id, true, false, {&gr.g->inst, gr.g->instanceCount, opt(gr.g->timeline, true), opt(gr.g->cropOffsets, gr.g->hasLo), opt(gr.g->life, true), nullptr});
  for (const Grower::ClusterSet& st : g.clusterSets) {
    const ClusterTemplate& tp = (*g.clusterCtx->pool)[size_t(st.tmpl)];
    Templ t;
    t.kind = "cluster";
    t.parts.push_back({"wood", {ToStream(tp.wood)}});
    Part lv{"leaves", {}};
    for (const MeshBuf& m : tp.levels) {
      if (m.idx.empty())
        lv.lods.emplace_back(std::nullopt);
      else
        lv.lods.emplace_back(ToStream(m));
    }
    t.parts.push_back(std::move(lv));
    t.lodKind = tp.needles ? "needles" : "rows";
    t.lodSize = tp.lodSize;
    t.sizeFirst = true;
    t.hasLodRows = !tp.needles;
    const int id = templOf(std::move(t));
    addTo(id, false, false, {&st.inst, st.instanceCount, nullptr, opt(st.cropOffsets, st.hasLo), opt(st.life, true), nullptr});
  }
  for (const int ri : g.outReproSets) {
    const Grower::ReproSet& st = g.reproSets[size_t(ri)];
    Templ t;
    t.kind = st.kind == 1 ? "fruit" : "flower";
    t.parts.push_back({"reproductive", {ToStream(st.tmpl)}});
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
    for (const double a : st.anchor)
      if (a >= 0) anyAnchor = true;
    addTo(id, true, true, {&st.inst, st.instanceCount, opt(st.timeline, true), opt(st.cropOffsets, st.hasLo), opt(st.life, true), anyAnchor ? &st.anchor : nullptr});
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
        if (u == ups.size()) {
          ups.push_back(up);
          byUp.emplace_back();
        }
        byUp[u].push_back({c.inst, size_t(j), c.tl, c.lo, c.life, c.anchor});
      }
    for (size_t u = 0; u < ups.size(); u++) qsets.push_back(QuantiseSet(s.templ, byUp[u], s.timed, s.bends, ups[u], tubeAge));
  }
  const MeshBuf support = SupportMesh(g.support, cfg);
  const Stream mw = ToStream(g.wood), ml = ToStream(*g.leaves), mr = ToStream(*g.repro), ms = ToStream(support);
  PackedTubes pt = PackTubes(g.tubes);
  // the plant's box
  Vec3 lo{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const Stream* s : {&mw, &ml, &mr, &ms}) StreamBounds(*s, lo, hi);
  if (pt.np) {
    for (uint32_t j = 0; j < pt.np; j++) {
      const size_t c = size_t(j) * TUBE_POINT_BYTES;
      const double r = Get<uint16_t>(pt.pb, c + 10) / 65535.0 * pt.radiusMax;
      for (size_t k = 0; k < 3; k++) {
        const double v = pt.lo[k] + Get<uint16_t>(pt.pb, c + k * 2) / 65535.0 * pt.range[k];
        const double w = pt.hasLoad ? v + js::Max(-1, pt.load[j * 3 + k] / 32767.0) * pt.loadMax : v;
        lo[k] = js::Min({lo[k], v - r, w - r});
        hi[k] = js::Max({hi[k], v + r, w + r});
      }
    }
  }
  const double age = pt.age;
  for (const QSet& set : qsets) {
    const Templ& tb = templs[size_t(set.templ)];
    const Vec3 c = {(tb.bmin[0] + tb.bmax[0]) / 2, (tb.bmin[1] + tb.bmax[1]) / 2, (tb.bmin[2] + tb.bmax[2]) / 2};
    const Vec3 h = {(tb.bmax[0] - tb.bmin[0]) / 2, (tb.bmax[1] - tb.bmin[1]) / 2, (tb.bmax[2] - tb.bmin[2]) / 2};
    for (uint32_t i = 0; i < set.count; i++) {
      if (set.hasLife && (set.lifeMax != 0.0)) {
        const double a = set.life[i * 2] / 65534.0 * set.lifeMax;
        const uint16_t gg = set.life[i * 2 + 1];
        if (a > age || (gg != 65535 && gg / 65534.0 * set.lifeMax <= age)) continue;
      }
      const size_t o = size_t(i) * 24;
      const double s = FromHalf(Get<uint16_t>(set.inst, o + 6));
      double x = Get<int16_t>(set.inst, o + 8) / 32767.0, y = Get<int16_t>(set.inst, o + 10) / 32767.0, z = Get<int16_t>(set.inst, o + 12) / 32767.0,
             w = Get<int16_t>(set.inst, o + 14) / 32767.0;
      double ql = js::Hypot({x, y, z, w});
      if (ql == 0 || std::isnan(ql)) ql = 1;
      x /= ql;
      y /= ql;
      z /= ql;
      w /= ql;
      const double rotation[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                                     {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                                     {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
      for (size_t k = 0; k < 3; k++) {
        const double p = set.pmin[k] + Get<uint16_t>(set.inst, o + k * 2) / 65535.0 * set.prange[k];
        const double cw = p + s * (rotation[k][0] * c[0] + rotation[k][1] * c[1] + rotation[k][2] * c[2]);
        const double hw = s * (js::Abs(rotation[k][0]) * h[0] + js::Abs(rotation[k][1]) * h[1] + js::Abs(rotation[k][2]) * h[2]);
        const double dl = (set.loadMax != 0.0) ? js::Max(-1, set.load[i * 3 + k] / 32767.0) * set.loadMax : 0;
        lo[k] = js::Min({lo[k], cw - hw, cw + dl - hw});
        hi[k] = js::Max({hi[k], cw + hw, cw + dl + hw});
      }
    }
  }
  for (size_t k = 0; k < 3; k++) {
    lo[k] = js::Min(lo[k], omin[k]);
    hi[k] = js::Max(hi[k], omax[k]);
  }
  if (!(lo[0] <= hi[0])) {
    lo = {0, 0, 0};
    hi = {0, 0, 0};
  }

  // Templates have no ids: an instance set's template is its index. The plant has no key.
  tape.obj(2);
  tape.key("templates");
  tape.arr(templs.size());
  for (const Templ& t : templs) WriteTempl(tape, t);
  tape.key("plant");
  tape.obj(11 + (g.hasCropLoad ? 2 : 0));
  tape.key("meshes");
  tape.obj(4);
  tape.key("wood");
  WriteStream(tape, mw);
  tape.key("leaves");
  WriteStream(tape, ml);
  tape.key("reproductive");
  WriteStream(tape, mr);
  tape.key("support");
  WriteStream(tape, ms);
  tape.key("tubes");
  WriteTubes(tape, pt, g.tubes);
  tape.key("instanceSets");
  tape.arr(qsets.size());
  for (QSet& set : qsets) {
    tape.obj(9 + (set.hasTimeline ? 2 + static_cast<int>(set.timelineStream) : 0) + (set.hasLife ? 2 : 0) + static_cast<int>(set.hasAnchor) + (set.bendMax > 0 ? 2 : 0) + (set.loadMax > 0 ? 2 : 0));
    tape.key("template");
    tape.num(set.templ);
    tape.key("count");
    tape.num(set.count);
    tape.key("instances");
    tape.buf(BufferType::U8, set.inst.data(), set.inst.size());
    tape.key("positionMin");
    tape.vec3(set.pmin);
    tape.key("positionRange");
    tape.vec3(set.prange);
    tape.key("colorRange");
    tape.nums({set.cLo, set.cHi});
    tape.key("swayMax");
    tape.num(set.swayMax);
    tape.key("phaseRange");
    tape.nums({set.pLo, set.pHi});
    tape.key("normalUp");
    tape.num(set.normalUp);
    if (set.hasTimeline) {
      tape.key("timelineMin");
      tape.nums(set.tmin.begin(), set.tmin.end());
      tape.key("timelineRange");
      tape.nums(set.trange.begin(), set.trange.end());
      if (set.timelineStream) {
        tape.key("timeline");
        tape.buf(BufferType::U8, set.t8.data(), set.t8.size());
      }
    }
    if (set.hasLife) {
      tape.key("life");
      tape.buf(BufferType::U16, set.life.data(), set.life.size());
      tape.key("lifeMax");
      tape.num(set.lifeMax);
    }
    if (set.hasAnchor) {
      tape.key("anchorTube");
      tape.buf(BufferType::U32, set.anchor.data(), set.anchor.size());
    }
    if (set.bendMax > 0) {
      tape.key("bend");
      tape.buf(BufferType::U8, set.bend.data(), set.bend.size());
      tape.key("bendMax");
      tape.num(set.bendMax);
    }
    if (set.loadMax > 0) {
      tape.key("loadOffset");
      tape.buf(BufferType::I16, set.load.data(), set.load.size());
      tape.key("loadOffsetMax");
      tape.num(set.loadMax);
    }
  }
  tape.key("organSets");
  PackOrgans(tape, g);
  tape.key("lightDir");
  tape.vec3(g.lightDir);
  tape.key("season");
  tape.num(cfg.season);
  tape.key("seasonKeys");
  tape.nums(g.seasonKeys.begin(), g.seasonKeys.end());
  tape.key("collider");
  tape.obj(3);
  tape.key("type");
  tape.str(g.collider.capsule ? "capsule" : "cylinder");
  tape.key("radius");
  tape.num(g.collider.radius);
  tape.key("height");
  tape.num(g.collider.height);
  tape.key("materials");
  Materials(tape, cfg);
  if (g.hasCropLoad) {
    tape.key("cropLoad");
    tape.nums(g.cropLoad.begin(), g.cropLoad.end());
    tape.key("cropMassKg");
    tape.num(g.cropMassKg);
  }
  tape.key("stats");
  tape.obj(3);
  tape.key("triangles");
  tape.num(g.stats.tris);
  tape.key("branches");
  tape.num(g.stats.branches);
  tape.key("leaves");
  tape.num(g.stats.leaves);
  tape.key("bounds");
  WriteBounds(tape, lo, hi);
}

} // namespace verdant
