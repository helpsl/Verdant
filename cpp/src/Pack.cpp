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
  uint64_t hash = 0xcbf29ce484222325ull;
  void bytes(const void* data, size_t size) {
    const auto* byteData = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; i++) hash = (hash ^ byteData[i]) * 0x100000001b3ull;
  }
  void num(double value) { bytes(&value, 8); }
  void str(const char* text) { bytes(text, std::strlen(text) + 1); }
};

struct Stream {
  uint32_t vertexCount = 0;
  std::vector<float> position, normal, uv, color, color2, color3, timeline, origin, loadOffset, wind, order, occlusion;
  bool hasColor2 = false, hasColor3 = false, hasTimeline = false, hasOrigin = false, hasLoad = false;
  std::vector<uint32_t> index;
};
std::vector<float> F32(const std::vector<double>& values) { return {values.begin(), values.end()}; }
Stream ToStream(const MeshBuf& mesh) {
  Stream stream;
  stream.vertexCount = mesh.count;
  stream.position = F32(mesh.pos);
  stream.normal = F32(mesh.norm);
  stream.uv = F32(mesh.uv);
  stream.color = F32(mesh.col);
  stream.wind = F32(mesh.wind);
  stream.order = F32(mesh.order);
  stream.occlusion = F32(mesh.occlusion);
  stream.index = mesh.idx;
  if (!mesh.colK.empty()) {
    stream.color2 = F32(mesh.colK[0]);
    stream.hasColor2 = true;
    if (mesh.colK.size() > 1) {
      stream.color3 = F32(mesh.colK[1]);
      stream.hasColor3 = true;
    }
  }
  if (mesh.hasTimelines) {
    stream.timeline = F32(mesh.timelines);
    stream.hasTimeline = true;
  }
  if (mesh.hasOrigins) {
    stream.origin = F32(mesh.origins);
    stream.hasOrigin = true;
  }
  if (mesh.hasCropOffsets) {
    stream.loadOffset = F32(mesh.cropOffsets);
    stream.hasLoad = true;
  }
  return stream;
}
void HashStream(Fnv& hasher, const Stream* stream) {
  if (!stream) {
    hasher.str("null");
    return;
  }
  hasher.num(stream->vertexCount);
  auto arr = [&](const char* k, const std::vector<float>& values, bool has) {
    hasher.str(k);
    hasher.num(has ? double(values.size()) : -1);
    if (has) hasher.bytes(values.data(), values.size() * 4);
  };
  arr("position", stream->position, true);
  arr("normal", stream->normal, true);
  arr("uv", stream->uv, true);
  arr("color", stream->color, true);
  arr("color2", stream->color2, stream->hasColor2);
  arr("color3", stream->color3, stream->hasColor3);
  arr("timeline", stream->timeline, stream->hasTimeline);
  arr("origin", stream->origin, stream->hasOrigin);
  arr("loadOffset", stream->loadOffset, stream->hasLoad);
  arr("wind", stream->wind, true);
  arr("order", stream->order, true);
  arr("ao", stream->occlusion, true);
  hasher.str("index");
  hasher.num(double(stream->index.size()));
  hasher.bytes(stream->index.data(), stream->index.size() * 4);
}
void WriteStream(Tape& tape, const Stream& stream) {
  const size_t fieldCount = 9 + static_cast<int>(stream.hasColor2) + static_cast<int>(stream.hasColor3) + static_cast<int>(stream.hasTimeline) + static_cast<int>(stream.hasOrigin) + static_cast<int>(stream.hasLoad);
  tape.obj(fieldCount);
  tape.key("vertexCount");
  tape.num(stream.vertexCount);
  tape.key("position");
  tape.f32(stream.position);
  tape.key("normal");
  tape.f32(stream.normal);
  tape.key("uv");
  tape.f32(stream.uv);
  tape.key("color");
  tape.f32(stream.color);
  tape.key("wind");
  tape.f32(stream.wind);
  tape.key("order");
  tape.f32(stream.order);
  tape.key("ao");
  tape.f32(stream.occlusion);
  tape.key("index");
  tape.buf(BufferType::U32, stream.index.data(), stream.index.size());
  if (stream.hasColor2) {
    tape.key("color2");
    tape.f32(stream.color2);
  }
  if (stream.hasColor3) {
    tape.key("color3");
    tape.f32(stream.color3);
  }
  if (stream.hasTimeline) {
    tape.key("timeline");
    tape.f32(stream.timeline);
  }
  if (stream.hasOrigin) {
    tape.key("origin");
    tape.f32(stream.origin);
  }
  if (stream.hasLoad) {
    tape.key("loadOffset");
    tape.f32(stream.loadOffset);
  }
}
// a box round a stream's vertices and where the full crop moves them
void StreamBounds(const Stream& stream, Vec3& boundsMin, Vec3& boundsMax) {
  const auto& positions = stream.position;
  for (size_t i = 0; i < positions.size(); i += 3)
    for (size_t k = 0; k < 3; k++) {
      const double restPosition = positions[i + k], loadedPosition = stream.hasLoad ? restPosition + double(stream.loadOffset[i + k]) : restPosition;
      boundsMin[k] = js::Min({boundsMin[k], restPosition, loadedPosition});
      boundsMax[k] = js::Max({boundsMax[k], restPosition, loadedPosition});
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
void FinishTempl(Templ& templ) {
  Fnv hasher;
  hasher.str(templ.kind);
  hasher.str(templ.lodKind);
  hasher.num(static_cast<double>(templ.hasLodRows));
  hasher.num(templ.needleWidth);
  hasher.num(double(templ.parts.size()));
  hasher.num(templ.lodSize);
  hasher.str(templ.timeline ? templ.timeline : "-");
  hasher.num(static_cast<double>(templ.hasCollider));
  if (templ.hasCollider) {
    hasher.num(templ.colR);
    hasher.num(templ.colH);
    hasher.num(templ.colM);
  }
  for (const Part& part : templ.parts) {
    hasher.str(part.material);
    hasher.num(double(part.lods.size()));
    for (const auto& lod : part.lods) HashStream(hasher, lod ? &*lod : nullptr);
  }
  templ.key = hasher.hash;
  Vec3 boundsMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boundsMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const Part& part : templ.parts) {
    if (part.lods.empty()) continue;
    if (const auto& first = part.lods[0]) StreamBounds(*first, boundsMin, boundsMax);
  }
  if (boundsMin[0] <= boundsMax[0]) {
    templ.bmin = boundsMin;
    templ.bmax = boundsMax;
  } else {
    templ.bmin = {0, 0, 0};
    templ.bmax = {0, 0, 0};
  }
}
void WriteBounds(Tape& tape, const Vec3& boundsMin, const Vec3& boundsMax) {
  tape.obj(2);
  tape.key("min");
  tape.vec3(boundsMin);
  tape.key("max");
  tape.vec3(boundsMax);
}
void WriteTempl(Tape& tape, const Templ& templ) {
  tape.obj(4 + static_cast<int>(templ.hasLodRows) + static_cast<int>(!IsUndef(templ.lodSize)) + static_cast<int>(!IsUndef(templ.needleWidth)) + static_cast<int>(templ.timeline != nullptr) + static_cast<int>(templ.hasCollider));
  tape.key("kind");
  tape.str(templ.kind);
  tape.key("parts");
  tape.arr(templ.parts.size());
  for (const Part& part : templ.parts) {
    tape.obj(2);
    tape.key("material");
    tape.str(part.material);
    tape.key("lods");
    tape.arr(part.lods.size());
    for (const auto& lod : part.lods) {
      if (lod)
        WriteStream(tape, *lod);
      else
        tape.nul();
    }
  }
  tape.key("lodKind");
  tape.str(templ.lodKind);
  if (templ.sizeFirst && !IsUndef(templ.lodSize)) {
    tape.key("lodSize");
    tape.num(templ.lodSize);
  }
  if (templ.hasLodRows) {
    tape.key("lodRows");
    tape.nums({0, 8, 4, 2, 1});
  }
  if (!templ.sizeFirst && !IsUndef(templ.lodSize)) {
    tape.key("lodSize");
    tape.num(templ.lodSize);
  }
  if (!IsUndef(templ.needleWidth)) {
    tape.key("needleWidth");
    tape.num(templ.needleWidth);
  }
  if (templ.timeline) {
    tape.key("timeline");
    tape.str(templ.timeline);
  }
  if (templ.hasCollider) {
    tape.key("collider");
    tape.obj(4);
    tape.key("type");
    tape.str(templ.colType);
    tape.key("radius");
    tape.num(templ.colR);
    tape.key("height");
    tape.num(templ.colH);
    tape.key("massKg");
    tape.num(templ.colM);
  }
  tape.key("bounds");
  WriteBounds(tape, templ.bmin, templ.bmax);
}

uint16_t ToHalf(double value) {
  const auto single = static_cast<float>(value);
  uint32_t bits = 0;
  std::memcpy(&bits, &single, 4);
  const uint32_t sign = (bits >> 16) & 0x8000, exponent = (bits >> 23) & 0xff, mantissa = bits & 0x7fffff;
  if (exponent == 0xff) return static_cast<uint16_t>(sign | 0x7c00 | (mantissa ? 0x200 : 0));
  const int halfExponent = static_cast<int>(exponent) - 127 + 15;
  if (halfExponent >= 0x1f) return static_cast<uint16_t>(sign | 0x7c00);
  if (halfExponent <= 0) {
    if (halfExponent < -10) return static_cast<uint16_t>(sign);
    const uint32_t fullMantissa = mantissa | 0x800000, shift = static_cast<uint32_t>(14 - halfExponent), half = 1u << (shift - 1);
    uint32_t halfBits = fullMantissa >> shift;
    const uint32_t rest = fullMantissa & ((1u << shift) - 1);
    if (rest > half || (rest == half && (halfBits & 1))) halfBits++;
    return static_cast<uint16_t>(sign | halfBits);
  }
  uint32_t halfBits = (static_cast<uint32_t>(halfExponent) << 10) | (mantissa >> 13);
  const uint32_t rest = mantissa & 0x1fff;
  if (rest > 0x1000 || (rest == 0x1000 && (halfBits & 1))) halfBits++;
  return static_cast<uint16_t>(sign | halfBits);
}
double FromHalf(uint16_t halfBits) {
  const int exponent = (halfBits >> 10) & 0x1f, mantissa = halfBits & 0x3ff;
  const double sign = (halfBits & 0x8000) ? -1 : 1;
  return sign * (exponent == 0 ? mantissa * std::ldexp(1.0, -24) : exponent == 31 ? (mantissa ? js::NOT_A_NUMBER : js::POSITIVE_INFINITY)
                                                                                  : (1 + mantissa / 1024.0) * std::ldexp(1.0, exponent - 15));
}
double Unorm(double value, double low, double span, double max, int dir = 0) {
  if (!(span > 0)) return 0;
  const double scaled = js::Min(1, js::Max(0, (value - low) / span)) * max;
  return dir < 0 ? js::Floor(scaled + 1e-9) : dir > 0 ? js::Ceil(scaled - 1e-9)
                                                      : js::Round(scaled);
}
double Snorm(double value, double max) { return js::Round(js::Min(1, js::Max(-1, value)) * max); }
constexpr double ALWAYS_AT = -1, NEVER_AT = 1e6;
int TimeKind(double time) { return time <= ALWAYS_AT ? 0 : time >= NEVER_AT ? 255
                                                                            : -1; }

template <class T>
void Put(std::vector<uint8_t>& buffer, size_t offset, T value) { std::memcpy(buffer.data() + offset, &value, sizeof(T)); }
template <class T>
T Get(const std::vector<uint8_t>& buffer, size_t offset) {
  T value;
  std::memcpy(&value, buffer.data() + offset, sizeof(T));
  return value;
}

struct Row {
  const std::vector<double>* inst;
  size_t j;
  const std::vector<double>* timeline;
  const std::vector<double>* cropOffsets;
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
  std::vector<uint8_t> timelineBytes;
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
  const size_t rowCount = rows.size();
  quantised.count = static_cast<uint32_t>(rowCount);
  Vec3 lo3{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, hi3{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double cLo = js::POSITIVE_INFINITY, cHi = -js::POSITIVE_INFINITY, swayMax = 0, pLo = js::POSITIVE_INFINITY, pHi = -js::POSITIVE_INFINITY, bendMax = 0, loadMax = 0;
  for (const Row& row : rows) {
    const std::vector<double>& instanceData = *row.inst;
    const size_t dataOffset = row.j * STRIDE;
    for (size_t k = 0; k < 3; k++) {
      lo3[k] = js::Min(lo3[k], instanceData[dataOffset + k]);
      hi3[k] = js::Max(hi3[k], instanceData[dataOffset + k]);
    }
    cLo = js::Min(cLo, instanceData[dataOffset + 16]);
    cHi = js::Max(cHi, instanceData[dataOffset + 16]);
    swayMax = js::Max(swayMax, instanceData[dataOffset + 19]);
    pLo = js::Min(pLo, instanceData[dataOffset + 21]);
    pHi = js::Max(pHi, instanceData[dataOffset + 21]);
  }
  const Vec3 range3 = {hi3[0] - lo3[0], hi3[1] - lo3[1], hi3[2] - lo3[2]};
  std::vector<uint8_t>& bytes = quantised.inst;
  bytes.assign(rowCount * 24, 0);
  for (size_t i = 0; i < rowCount; i++) {
    const std::vector<double>& instanceData = *rows[i].inst;
    const size_t dataOffset = rows[i].j * STRIDE, byteOffset = i * 24;
    for (size_t k = 0; k < 3; k++) Put<uint16_t>(bytes, byteOffset + k * 2, static_cast<uint16_t>(Unorm(instanceData[dataOffset + k], lo3[k], range3[k], 65535)));
    const Vec3 axisX{instanceData[dataOffset + 3], instanceData[dataOffset + 4], instanceData[dataOffset + 5]}, axisY{instanceData[dataOffset + 6], instanceData[dataOffset + 7], instanceData[dataOffset + 8]}, axisZ{instanceData[dataOffset + 9], instanceData[dataOffset + 10], instanceData[dataOffset + 11]};
    const double scale = js::Hypot(axisZ[0], axisZ[1], axisZ[2]);
    if (!(scale > 1e-12) && js::Hypot({axisX[0], axisX[1], axisX[2], axisY[0], axisY[1], axisY[2]}) <= 1e-12)
      Put<int16_t>(bytes, byteOffset + 14, 32767);
    else {
      Put<uint16_t>(bytes, byteOffset + 6, ToHalf(scale));
      const double m00 = axisX[0] / scale, m10 = axisX[1] / scale, m20 = axisX[2] / scale, m01 = axisY[0] / scale, m11 = axisY[1] / scale, m21 = axisY[2] / scale, m02 = axisZ[0] / scale, m12 = axisZ[1] / scale,
                   m22 = axisZ[2] / scale;
      double quaternionX = NAN, quaternionY = NAN, quaternionZ = NAN, quaternionW = NAN;
      const double trace = m00 + m11 + m22;
      if (trace > 0) {
        const double divisor = js::Sqrt(trace + 1) * 2;
        quaternionW = divisor / 4;
        quaternionX = (m21 - m12) / divisor;
        quaternionY = (m02 - m20) / divisor;
        quaternionZ = (m10 - m01) / divisor;
      } else if (m00 > m11 && m00 > m22) {
        const double divisor = js::Sqrt(1 + m00 - m11 - m22) * 2;
        quaternionW = (m21 - m12) / divisor;
        quaternionX = divisor / 4;
        quaternionY = (m01 + m10) / divisor;
        quaternionZ = (m02 + m20) / divisor;
      } else if (m11 > m22) {
        const double divisor = js::Sqrt(1 + m11 - m00 - m22) * 2;
        quaternionW = (m02 - m20) / divisor;
        quaternionX = (m01 + m10) / divisor;
        quaternionY = divisor / 4;
        quaternionZ = (m12 + m21) / divisor;
      } else {
        const double divisor = js::Sqrt(1 + m22 - m00 - m11) * 2;
        quaternionW = (m10 - m01) / divisor;
        quaternionX = (m02 + m20) / divisor;
        quaternionY = (m12 + m21) / divisor;
        quaternionZ = divisor / 4;
      }
      const double quaternionLength = js::Hypot({quaternionX, quaternionY, quaternionZ, quaternionW}) * (quaternionW < 0 ? -1 : 1);
      Put<int16_t>(bytes, byteOffset + 8, static_cast<int16_t>(Snorm(quaternionX / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 10, static_cast<int16_t>(Snorm(quaternionY / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 12, static_cast<int16_t>(Snorm(quaternionZ / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 14, static_cast<int16_t>(Snorm(quaternionW / quaternionLength, 32767)));
    }
    bytes[byteOffset + 16] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 18], 0, 1, 255));
    bytes[byteOffset + 17] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 16], cLo, cHi - cLo, 255));
    bytes[byteOffset + 18] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 19], 0, swayMax, 255));
    bytes[byteOffset + 19] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 20], 0, 1, 255));
    Put<uint16_t>(bytes, byteOffset + 20, static_cast<uint16_t>(Unorm(instanceData[dataOffset + 21], pLo, pHi - pLo, 65535)));
    bytes[byteOffset + 22] = static_cast<uint8_t>(js::Min(255, js::Max(0, js::Round(instanceData[dataOffset + 17] * 20))));
    if (bends) bendMax = js::Max(bendMax, instanceData[dataOffset + 14]);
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
    auto timeAt = [&](size_t i, size_t k) { const Row& row = rows[i]; return row.timeline ? (*row.timeline)[row.j * 4 + k] : ALWAYS_AT; };
    bool same = true;
    for (size_t i = 1; i < rowCount && same; i++)
      for (size_t k = 0; k < 4; k++)
        if (timeAt(i, k) != timeAt(0, k)) {
          same = false;
          break;
        }
    if (same) {
      for (size_t k = 0; k < 4; k++) {
        const double time = timeAt(0, k);
        const int timeKind = TimeKind(time);
        quantised.tmin[k] = timeKind == 0 ? TIME_ALWAYS : timeKind == 255 ? TIME_NEVER
                                                                          : time;
        quantised.trange[k] = 0;
      }
    } else {
      std::array<double, 4> tmin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, tmax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
      for (size_t i = 0; i < rowCount; i++)
        for (size_t k = 0; k < 4; k++) {
          const double time = timeAt(i, k);
          if (TimeKind(time) < 0) {
            tmin[k] = js::Min(tmin[k], time);
            tmax[k] = js::Max(tmax[k], time);
          }
        }
      for (size_t k = 0; k < 4; k++)
        if (!(tmin[k] <= tmax[k])) {
          tmin[k] = 0;
          tmax[k] = 0;
        }
      quantised.tmin = tmin;
      for (size_t k = 0; k < 4; k++) quantised.trange[k] = tmax[k] - tmin[k];
      quantised.timelineBytes.assign(rowCount * 4, 0);
      for (size_t i = 0; i < rowCount; i++)
        for (size_t k = 0; k < 4; k++) {
          const double time = timeAt(i, k);
          const int timeKind = TimeKind(time);
          quantised.timelineBytes[i * 4 + k] = static_cast<uint8_t>(timeKind >= 0 ? timeKind : 1 + Unorm(time, tmin[k], quantised.trange[k], 253, k % 2 ? 1 : -1));
        }
      quantised.timelineStream = true;
    }
  }
  auto lifeOf = [&](size_t i) -> std::array<double, 2> {
    const Row& row = rows[i];
    return row.life ? std::array<double, 2>{(*row.life)[row.j * 2], (*row.life)[row.j * 2 + 1]} : std::array<double, 2>{0, js::POSITIVE_INFINITY};
  };
  bool anyLife = false;
  for (size_t i = 0; i < rowCount && !anyLife; i++) {
    const auto lifespan = lifeOf(i);
    if (lifespan[0] > 0 || std::isfinite(lifespan[1])) anyLife = true;
  }
  if (anyLife && age > 0) {
    quantised.life.assign(rowCount * 2, 0);
    for (size_t i = 0; i < rowCount; i++) {
      const auto lifespan = lifeOf(i);
      quantised.life[i * 2] = static_cast<uint16_t>(js::Min(65534, Unorm(lifespan[0], 0, age, 65534, -1)));
      quantised.life[i * 2 + 1] = static_cast<uint16_t>(std::isfinite(lifespan[1]) ? js::Min(65534, Unorm(lifespan[1], 0, age, 65534, 1)) : 65535);
    }
    quantised.hasLife = true;
    quantised.lifeMax = age;
  }
  bool anyAnchor = false;
  for (const Row& row : rows)
    if (row.anchor && (*row.anchor)[row.j] >= 0) anyAnchor = true;
  if (anyAnchor) {
    quantised.anchor.assign(rowCount, 0);
    for (size_t i = 0; i < rowCount; i++) {
      const double anchorTube = rows[i].anchor ? (*rows[i].anchor)[rows[i].j] : -1;
      quantised.anchor[i] = anchorTube >= 0 ? static_cast<uint32_t>(anchorTube) : 0xffffffffu;
    }
    quantised.hasAnchor = true;
  }
  if (bendMax > 0) {
    quantised.bend.assign(rowCount * 4, 0);
    for (size_t i = 0; i < rowCount; i++) {
      const std::vector<double>& instanceData = *rows[i].inst;
      const size_t dataOffset = rows[i].j * STRIDE;
      Put<int8_t>(quantised.bend, i * 4, static_cast<int8_t>(Snorm(instanceData[dataOffset + 12], 127)));
      Put<int8_t>(quantised.bend, i * 4 + 1, static_cast<int8_t>(Snorm(instanceData[dataOffset + 13], 127)));
      Put<uint16_t>(quantised.bend, i * 4 + 2, static_cast<uint16_t>(Unorm(instanceData[dataOffset + 14], 0, bendMax, 65535)));
    }
    quantised.bendMax = bendMax;
  }
  for (const Row& row : rows)
    if (row.cropOffsets)
      for (size_t k = 0; k < 3; k++) loadMax = js::Max(loadMax, js::Abs((*row.cropOffsets)[row.j * 3 + k]));
  if (loadMax > 0) {
    quantised.load.assign(rowCount * 3, 0);
    for (size_t i = 0; i < rowCount; i++)
      if (rows[i].cropOffsets)
        for (size_t k = 0; k < 3; k++) quantised.load[i * 3 + k] = static_cast<int16_t>(Snorm((*rows[i].cropOffsets)[rows[i].j * 3 + k] / loadMax, 32767));
    quantised.loadMax = loadMax;
  }
  return quantised;
}

constexpr int TP_R = 6 + TUBE_KEYS, TP_AO = 6 + 2 * TUBE_KEYS, TUBE_POINT_BYTES = 28;
constexpr int TUBE_RADIUS_AT[TUBE_KEYS] = {17, 18, 19, 20, 21, 27};
std::array<int, 2> OctEncode(double x, double y, double z) {
  double absoluteSum = js::Abs(x) + js::Abs(y) + js::Abs(z);
  if (absoluteSum == 0 || std::isnan(absoluteSum)) absoluteSum = 1;
  double u = x / absoluteSum, v = y / absoluteSum;
  if (z < 0) {
    const double originalU = u;
    u = (1 - js::Abs(v)) * (originalU < 0 ? -1 : 1);
    v = (1 - js::Abs(originalU)) * (v < 0 ? -1 : 1);
  }
  return {static_cast<int>(Snorm(u, 127)), static_cast<int>(Snorm(v, 127))};
}
struct PackedTubes {
  uint32_t tubeCount = 0, pointCount = 0;
  std::vector<uint8_t> tubeBytes, pointBytes;
  Vec3 positionMin{}, range{};
  double age = 0, years = 0, timeMax = 0, radiusMax = 0, swayMax = 0, phLo = 0, phHi = 0;
  bool hasLoad = false;
  std::vector<int16_t> load;
  double loadMax = 0;
  bool hasAoKeys = false;
  std::vector<uint8_t> aoKeys;
};
PackedTubes PackTubes(const TubeSet& tubeSet) {
  PackedTubes packed;
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  const size_t tubeCount = tubes.size() / TUBE_STRIDE, pointCount = points.size() / TUBE_POINT_STRIDE;
  const double age = tubeSet.age;
  Vec3 positionMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, positionMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double timeMax = age, radiusMax = 0, swayMax = 0, phLo = js::POSITIVE_INFINITY, phHi = -js::POSITIVE_INFINITY;
  for (size_t i = 0; i < pointCount; i++) {
    const size_t pointOffset = i * TUBE_POINT_STRIDE;
    for (size_t k = 0; k < 3; k++) {
      positionMin[k] = js::Min(positionMin[k], points[pointOffset + k]);
      positionMax[k] = js::Max(positionMax[k], points[pointOffset + k]);
    }
    timeMax = js::Max(timeMax, points[pointOffset + 6]);
    for (size_t k = 0; k < TUBE_KEYS; k++) radiusMax = js::Max(radiusMax, points[pointOffset + TP_R + k]);
    swayMax = js::Max(swayMax, points[pointOffset + TP_AO + 2]);
    phLo = js::Min(phLo, points[pointOffset + TP_AO + 4]);
    phHi = js::Max(phHi, points[pointOffset + TP_AO + 4]);
  }
  if (!pointCount) {
    positionMin = {0, 0, 0};
    positionMax = {0, 0, 0};
    phLo = phHi = 0;
  }
  const Vec3 range = {positionMax[0] - positionMin[0], positionMax[1] - positionMin[1], positionMax[2] - positionMin[2]};
  packed.tubeBytes.assign(tubeCount * 16, 0);
  packed.pointBytes.assign(pointCount * TUBE_POINT_BYTES, 0);
  for (size_t i = 0; i < tubeCount; i++) {
    const size_t tubeOffset = i * TUBE_STRIDE, tubeByteOffset = i * 16;
    const double death = tubes[tubeOffset + 4];
    Put<uint32_t>(packed.tubeBytes, tubeByteOffset, static_cast<uint32_t>(tubes[tubeOffset]));
    Put<uint16_t>(packed.tubeBytes, tubeByteOffset + 4, static_cast<uint16_t>(tubes[tubeOffset + 1]));
    Put<uint32_t>(packed.tubeBytes, tubeByteOffset + 6, tubes[tubeOffset + 2] < 0 ? 0xffffffffu : static_cast<uint32_t>(tubes[tubeOffset + 2]));
    Put<uint16_t>(packed.tubeBytes, tubeByteOffset + 10, static_cast<uint16_t>(tubes[tubeOffset + 3]));
    Put<uint16_t>(packed.tubeBytes, tubeByteOffset + 12, static_cast<uint16_t>(death > age ? 65535 : Unorm(death, 0, age, 65534, -1)));
    packed.tubeBytes[tubeByteOffset + 14] = static_cast<uint8_t>(tubes[tubeOffset + 5]);
    packed.tubeBytes[tubeByteOffset + 15] = static_cast<uint8_t>((static_cast<int>(tubes[tubeOffset + 6]) & 3) | ((static_cast<int>(tubes[tubeOffset + 7]) & 3) << 2));
    const double end = js::Min(age, death);
    const auto first = static_cast<size_t>(tubes[tubeOffset]), count = static_cast<size_t>(tubes[tubeOffset + 1]);
    for (size_t j = first; j < first + count; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE, pointByteOffset = j * TUBE_POINT_BYTES;
      for (size_t k = 0; k < 3; k++) Put<uint16_t>(packed.pointBytes, pointByteOffset + k * 2, static_cast<uint16_t>(Unorm(points[pointOffset + k], positionMin[k], range[k], 65535)));
      const auto octNormal = OctEncode(points[pointOffset + 3], points[pointOffset + 4], points[pointOffset + 5]);
      Put<int8_t>(packed.pointBytes, pointByteOffset + 6, static_cast<int8_t>(octNormal[0]));
      Put<int8_t>(packed.pointBytes, pointByteOffset + 7, static_cast<int8_t>(octNormal[1]));
      const double startCode = Unorm(points[pointOffset + 6], 0, timeMax, 65535), startTime = startCode / 65535 * timeMax;
      Put<uint16_t>(packed.pointBytes, pointByteOffset + 8, static_cast<uint16_t>(startCode));
      double rTop = 0;
      for (size_t k = 0; k < TUBE_KEYS; k++) rTop = js::Max(rTop, points[pointOffset + TP_R + k]);
      const double radiusCode = radiusMax > 0 ? js::Min(65535, js::Ceil(rTop / radiusMax * 65535)) : 0, rlv = radiusCode / 65535 * radiusMax;
      Put<uint16_t>(packed.pointBytes, pointByteOffset + 10, static_cast<uint16_t>(radiusCode));
      for (size_t k = 1; k < TUBE_KEYS; k++) packed.pointBytes[pointByteOffset + 11 + k] = static_cast<uint8_t>(Unorm(points[pointOffset + 6 + k], startTime, js::Max(0, end - startTime), 255));
      for (size_t k = 0; k < TUBE_KEYS; k++)
        packed.pointBytes[pointByteOffset + size_t(TUBE_RADIUS_AT[k])] =
            static_cast<uint8_t>(rlv > 0 ? js::Round(js::Sqrt(js::Min(1, js::Max(0, points[pointOffset + TP_R + k] / rlv))) * 255) : 0);
      packed.pointBytes[pointByteOffset + 22] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 23] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 1], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 24] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 2], 0, swayMax, 255));
      packed.pointBytes[pointByteOffset + 25] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 3], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 26] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 4], phLo, phHi - phLo, 255));
    }
  }
  if (tubeSet.hasCropOffsets) {
    double offsetMax = 0;
    for (const float offset : tubeSet.cropOffsets) offsetMax = js::Max(offsetMax, js::Abs(offset));
    if (offsetMax > 0) {
      packed.load.resize(tubeSet.cropOffsets.size());
      for (size_t i = 0; i < tubeSet.cropOffsets.size(); i++) packed.load[i] = static_cast<int16_t>(Snorm(tubeSet.cropOffsets[i] / offsetMax, 32767));
      packed.hasLoad = true;
      packed.loadMax = offsetMax;
    }
  }
  if (tubeSet.hasOcclusionKeys && tubeSet.occlusionKeys.size() == pointCount * 4) {
    packed.aoKeys.resize(pointCount * 4);
    for (size_t i = 0; i < packed.aoKeys.size(); i++) packed.aoKeys[i] = static_cast<uint8_t>(Unorm(tubeSet.occlusionKeys[i], 0, 1, 255));
    packed.hasAoKeys = true;
  }
  packed.tubeCount = static_cast<uint32_t>(tubeCount);
  packed.pointCount = static_cast<uint32_t>(pointCount);
  packed.positionMin = positionMin;
  packed.range = range;
  packed.age = age;
  packed.years = tubeSet.years;
  packed.timeMax = timeMax;
  packed.radiusMax = radiusMax;
  packed.swayMax = swayMax;
  packed.phLo = phLo;
  packed.phHi = phHi;
  return packed;
}
void WriteTubes(Tape& tape, PackedTubes& packed, const TubeSet& tint) {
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
  tape.num(packed.tubeCount);
  tape.key("pointCount");
  tape.num(packed.pointCount);
  tape.key("tubes");
  tape.buf(BufferType::U8, packed.tubeBytes.data(), packed.tubeBytes.size());
  tape.key("points");
  tape.buf(BufferType::U8, packed.pointBytes.data(), packed.pointBytes.size());
  tape.key("positionMin");
  tape.vec3(packed.positionMin);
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
  for (const Vec3& tubeSet : tint.tintColors) tape.vec3(tubeSet);
}

void WriteBladeShape(Tape& tape, const OrganSet& organSet) {
  const Params& leafSettings = organSet.blade;
  tape.obj(20);
  tape.key("peakPow");
  tape.num(organSet.derived.peakPow);
  tape.key("vFoldRad");
  tape.num(organSet.derived.vFoldRad);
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
  tape.nums({organSet.derived.varCol[0], organSet.derived.varCol[1], organSet.derived.varCol[2]});
  tape.key("coil");
  tape.num(organSet.coilK);
  tape.key("gravity");
  tape.num(organSet.scene.gravityScale);
  tape.key("gravityDir");
  tape.vec3(organSet.scene.gravDir);
  tape.key("up");
  tape.vec3(organSet.scene.upAxis);
  tape.key("floor");
  tape.num(organSet.scene.floor);
  tape.key("thickness");
  tape.num(js::Max(0, js::OrElse(leafSettings.laminaThickness, 0)) > 0.002 ? js::Max(0, leafSettings.laminaThickness) : 0);
  tape.key("abaxialColor");
  tape.nums({organSet.derived.abaxCol[0], organSet.derived.abaxCol[1], organSet.derived.abaxCol[2]});
}
} // namespace

void BladeRow(const Organ& organ, float* row) {
  std::fill(row, row + ORGAN_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    row[k] = float(organ.base[0][k]);
    row[3 + k] = float(organ.base[1][k]);
    row[6 + k] = float(organ.dir[k]);
    row[9 + k] = float(organ.side[k]);
    row[20 + k] = float(organ.wind[k]);
  }
  row[12] = float(organ.len[0]);
  row[13] = float(organ.len[1]);
  row[14] = float(organ.aspect);
  row[15] = float(organ.arch);
  row[16] = float(organ.camber);
  row[17] = float(organ.ruffle);
  row[18] = float(organ.pet);
  row[19] = float(organ.tint);
  row[23] = float(organ.light);
  row[24] = float(organ.phase);
  row[25] = float(organ.ord);
  row[26] = organ.timeline ? 1.0f : 0.0f;
  if (organ.timeline)
    for (size_t k = 0; k < 4; k++) row[28 + k] = float((*organ.timeline)[k]);
  for (size_t k = 0; k < 9; k++) row[32 + k] = float(organ.col[int(organ.col.count >= 9 ? k : k % 3)]);
}
void FrondRow(const Organ& organ, float* row) {
  std::fill(row, row + FROND_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    row[k] = float(organ.base[0][k]);
    row[3 + k] = float(organ.base[1][k]);
    row[6 + k] = float(organ.dir[k]);
    row[9 + k] = float(organ.side[k]);
    row[16 + k] = float(organ.wind[k]);
  }
  row[12] = float(organ.len[0]);
  row[13] = float(organ.len[1]);
  row[14] = float(organ.arch);
  row[15] = float(organ.tint);
  row[19] = float(organ.light);
  row[20] = float(organ.ageF);
  row[21] = organ.timeline ? 1.0f : 0.0f;
  if (organ.timeline)
    for (size_t k = 0; k < 4; k++) row[24 + k] = float((*organ.timeline)[k]);
  for (size_t k = 0; k < 9; k++) row[28 + k] = float(organ.col[int(organ.col.count >= 9 ? k : k % 3)]);
}
void PackBlade(Tape& tape, const OrganSet& organSet, const std::vector<const Organ*>& organs) {
  const size_t organCount = organs.size();
  std::vector<float> rows(organCount * ORGAN_STRIDE, 0.0f);
  for (size_t i = 0; i < organCount; i++) BladeRow(*organs[i], rows.data() + i * ORGAN_STRIDE);
  tape.obj(8);
  tape.key("kind");
  tape.str("blade");
  tape.key("material");
  tape.str("leaves");
  tape.key("rows");
  tape.num(organSet.rows);
  tape.key("cols");
  tape.num(organSet.cols);
  tape.key("years");
  tape.num(organSet.years);
  tape.key("organCount");
  tape.num(double(organCount));
  tape.key("organs");
  tape.f32(rows);
  tape.key("blade");
  WriteBladeShape(tape, organSet);
}
void PackFrond(Tape& tape, const OrganSet& organSet, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout) {
  const size_t organCount = organs.size();
  const Params& leafSettings = organSet.blade;
  std::vector<float> rows(organCount * FROND_STRIDE, 0.0f);
  const size_t drawsPerOrgan = organCount ? organs[0]->draws.size() : 0;
  std::vector<float> draws(organCount * drawsPerOrgan, 0.0f);
  for (size_t i = 0; i < organCount; i++) {
    const Organ& organ = *organs[i];
    FrondRow(organ, rows.data() + i * FROND_STRIDE);
    for (size_t k = 0; k < drawsPerOrgan && k < organ.draws.size(); k++) draws[i * drawsPerOrgan + k] = float(organ.draws[k]);
  }
  const double pairs = js::Min(60, js::Max(1, js::Round(leafSettings.pinnaePairs))), stipe = js::Min(0.8, js::Max(0, leafSettings.petioleRatio));
  const double nSeg = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe)));
  double stipeEnd = 0;
  for (double segment = 0; segment < nSeg; segment++)
    if (((segment + 0.5) / nSeg - stipe) / js::Max(0.05, 1 - stipe) <= 0) stipeEnd = segment + 1;
  const double compoundOrder = js::Round(js::OrElse(leafSettings.compoundOrder, 1));
  tape.obj(10);
  tape.key("kind");
  tape.str("frond");
  tape.key("material");
  tape.str("leaves");
  tape.key("years");
  tape.num(organSet.years);
  tape.key("organCount");
  tape.num(double(organCount));
  tape.key("organs");
  tape.f32(rows);
  tape.key("drawCount");
  tape.num(double(drawsPerOrgan));
  tape.key("draws");
  tape.f32(draws);
  tape.key("blade");
  WriteBladeShape(tape, organSet);
  tape.key("frond");
  tape.obj(15);
  tape.key("pairs");
  tape.num(pairs);
  tape.key("bipinnate");
  tape.boolean(compoundOrder >= 2);
  tape.key("subPairs");
  tape.num(js::Max(1, js::Round(leafSettings.subPinnaePairs)));
  tape.key("terminal");
  tape.boolean(leafSettings.pinnaTerminal);
  tape.key("pinnaLength");
  tape.num(leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (compoundOrder >= 2 ? 0.30 : 0.24));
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
  tape.nums({organSet.derived.stipeCol[0], organSet.derived.stipeCol[1], organSet.derived.stipeCol[2]});
  tape.key("blades");
  tape.arr(layout.size());
  for (const auto& blade : layout) {
    tape.obj(6);
    tape.key("pinna");
    tape.num(blade[0]);
    tape.key("side");
    tape.num(blade[1]);
    tape.key("sub");
    tape.num(blade[2]);
    tape.key("subSide");
    tape.num(blade[3]);
    tape.key("rows");
    tape.num(blade[4]);
    tape.key("cols");
    tape.num(blade[5]);
  }
}
void WriteMesh(Tape& tape, const MeshBuf& mesh) { WriteStream(tape, ToStream(mesh)); }

namespace {

std::vector<const Organ*> All(const OrganSet& organSet) {
  std::vector<const Organ*> organs;
  organs.reserve(organSet.organs.size());
  for (const Organ& organ : organSet.organs) organs.push_back(&organ);
  return organs;
}
void PackOrgans(Tape& tape, const Grower& grower) {
  tape.arr(grower.bladeOrgans.size());
  for (const auto& osp : grower.bladeOrgans) {
    const OrganSet& organSet = *osp;
    if (organSet.kind == OrganKind::Tendril || (organSet.kind == OrganKind::Blade && !organSet.gpu) || organSet.anchor || organSet.axis) {
      tape.obj(4);
      tape.key("kind");
      tape.str("recorded");
      tape.key("material");
      tape.str("leaves");
      tape.key("years");
      tape.num(organSet.years);
      tape.key("form");
      std::vector<uint8_t> bytes;
      WriteOrganSet(organSet, bytes);
      tape.bufBytes(BufferType::U8, std::move(bytes), 0);
      tape.bufs.back().count = static_cast<uint32_t>(tape.bufs.back().bytes.size());
    } else if (organSet.kind == OrganKind::Frond)
      PackFrond(tape, organSet, All(organSet), organSet.layout);
    else if (organSet.kind == OrganKind::Linear) {
      tape.obj(5);
      tape.key("kind");
      tape.str("linear");
      tape.key("material");
      tape.str("leaves");
      tape.key("years");
      tape.num(organSet.years);
      tape.key("mesh");
      WriteStream(tape, ToStream(organSet.mesh));
      tape.key("rate");
      tape.f32(organSet.rate);
    } else
      PackBlade(tape, organSet, All(organSet));
  }
}

void Material(Tape& tape, const char* name, double roughness, bool doubleSided, double transmission, const Vec3& transColor, double hairs = 0,
              double bloom = 0, double gloss = 0) {
  const double transmissionFactor = Clamp(js::OrElse(transmission, 0), 0, 1), hairFactor = Clamp(js::OrElse(hairs, 0), 0, 1), bloomFactor = Clamp(js::OrElse(bloom, 0), 0, 1),
               glossFactor = Clamp(js::OrElse(gloss, 0), 0, 1);
  const int nExt = static_cast<int>(transmissionFactor > 0) + static_cast<int>(hairFactor > 0 || bloomFactor > 0) + static_cast<int>(glossFactor > 0);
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
  if (transmissionFactor > 0) {
    tape.key("KHR_materials_diffuse_transmission");
    tape.obj(2);
    tape.key("diffuseTransmissionFactor");
    tape.num(transmissionFactor);
    tape.key("diffuseTransmissionColorFactor");
    tape.vec3(transColor);
  }
  if (hairFactor > 0 || bloomFactor > 0) {
    const Vec3 hairC = LinRgb(0.86, 0.88, 0.82), bloomC = LinRgb(0.72, 0.80, 0.88);
    tape.key("KHR_materials_sheen");
    tape.obj(2);
    tape.key("sheenColorFactor");
    tape.nums({Clamp(hairC[0] * hairFactor + bloomC[0] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1), Clamp(hairC[1] * hairFactor + bloomC[1] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1),
               Clamp(hairC[2] * hairFactor + bloomC[2] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1)});
    tape.key("sheenRoughnessFactor");
    tape.num((hairFactor * 0.55 + bloomFactor * 0.35) / (hairFactor + bloomFactor));
  }
  if (glossFactor > 0) {
    tape.key("KHR_materials_clearcoat");
    tape.obj(2);
    tape.key("clearcoatFactor");
    tape.num(glossFactor);
    tape.key("clearcoatRoughnessFactor");
    tape.num(Mix(0.3, 0.06, glossFactor));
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

void PackPlant(Tape& tape, Grower& grower) {
  const Params& cfg = grower.cfg;
  // the organs' box first
  Vec3 omin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, omax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const auto& organSet : grower.bladeOrgans) OrganSetBounds(*organSet, organSet->age, omin, omax);
  std::vector<Templ> templs;
  std::map<uint64_t, int> byKey;
  struct Chunk {
    const std::vector<double>* inst;
    int instanceCount;
    const std::vector<double>* timeline;
    const std::vector<double>* cropOffsets;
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
  auto templOf = [&](Templ&& templ) {
    FinishTempl(templ);
    auto existing = byKey.find(templ.key);
    if (existing != byKey.end()) return existing->second;
    templs.push_back(std::move(templ));
    return byKey[templs.back().key] = static_cast<int>(templs.size() - 1);
  };
  auto addTo = [&](int id, bool timed, bool bends, const Chunk& chunk) {
    auto entry = setOf.find(id);
    if (entry == setOf.end()) {
      entry = setOf.emplace(id, sets.size()).first;
      sets.push_back({id, timed, bends, {}});
    }
    sets[entry->second].chunks.push_back(chunk);
  };
  auto opt = [](const std::vector<double>& values, bool has) { return has && !values.empty() ? &values : nullptr; };
  // leaf sets (those there at the age, then those wholly gone by it)
  struct Gone {
    int id;
    const Grower::LeafSet::Gone* gone;
  };
  std::vector<Gone> goneRows;
  std::vector<int> leafList = grower.outLeafSets;
  leafList.insert(leafList.end(), grower.goneLeafSets.begin(), grower.goneLeafSets.end());
  for (const int leafIndex : leafList) {
    const Grower::LeafSet& leafSet = grower.leafSets[size_t(leafIndex)];
    Templ templ;
    templ.kind = !IsUndef(leafSet.needleW) ? "needles" : "leaf";
    Part part{"leaves", {}};
    for (const MeshBuf& mesh : leafSet.lods) {
      if (mesh.idx.empty())
        part.lods.emplace_back(std::nullopt);
      else
        part.lods.emplace_back(ToStream(mesh));
    }
    templ.parts.push_back(std::move(part));
    templ.lodKind = leafSet.bladeLods ? "rows" : "needles";
    templ.hasLodRows = leafSet.bladeLods;
    templ.lodSize = leafSet.lodSize;
    templ.needleWidth = leafSet.needleW;
    templ.timeline = "organ";
    const int id = templOf(std::move(templ));
    if (leafSet.instanceCount) addTo(id, true, false, {&leafSet.inst, leafSet.instanceCount, opt(leafSet.timeline, true), opt(leafSet.cropOffsets, leafSet.hasCropOffsets), opt(leafSet.life, true), nullptr});
    if (leafSet.gone && leafSet.gone->instanceCount) goneRows.push_back({id, &*leafSet.gone});
  }
  for (const Gone& goneRow : goneRows)
    addTo(goneRow.id, true, false, {&goneRow.gone->inst, goneRow.gone->instanceCount, opt(goneRow.gone->timeline, true), opt(goneRow.gone->cropOffsets, goneRow.gone->hasCropOffsets), opt(goneRow.gone->life, true), nullptr});
  for (const Grower::ClusterSet& clusterSet : grower.clusterSets) {
    const ClusterTemplate& clusterTemplate = (*grower.clusterCtx->pool)[size_t(clusterSet.tmpl)];
    Templ templ;
    templ.kind = "cluster";
    templ.parts.push_back({"wood", {ToStream(clusterTemplate.wood)}});
    Part leafPart{"leaves", {}};
    for (const MeshBuf& mesh : clusterTemplate.levels) {
      if (mesh.idx.empty())
        leafPart.lods.emplace_back(std::nullopt);
      else
        leafPart.lods.emplace_back(ToStream(mesh));
    }
    templ.parts.push_back(std::move(leafPart));
    templ.lodKind = clusterTemplate.needles ? "needles" : "rows";
    templ.lodSize = clusterTemplate.lodSize;
    templ.sizeFirst = true;
    templ.hasLodRows = !clusterTemplate.needles;
    const int id = templOf(std::move(templ));
    addTo(id, false, false, {&clusterSet.inst, clusterSet.instanceCount, nullptr, opt(clusterSet.cropOffsets, clusterSet.hasCropOffsets), opt(clusterSet.life, true), nullptr});
  }
  for (const int reproIndex : grower.outReproSets) {
    const Grower::ReproSet& reproSet = grower.reproSets[size_t(reproIndex)];
    Templ templ;
    templ.kind = reproSet.kind == 1 ? "fruit" : "flower";
    templ.parts.push_back({"reproductive", {ToStream(reproSet.tmpl)}});
    templ.lodKind = "none";
    templ.timeline = reproSet.kind == 1 ? "fruit" : "organ";
    if (reproSet.hasCollider) {
      templ.hasCollider = true;
      templ.colR = reproSet.colR;
      templ.colH = reproSet.colH;
      templ.colM = reproSet.massKg;
    }
    const int id = templOf(std::move(templ));
    bool anyAnchor = false;
    for (const double anchor : reproSet.anchor)
      if (anchor >= 0) anyAnchor = true;
    addTo(id, true, true, {&reproSet.inst, reproSet.instanceCount, opt(reproSet.timeline, true), opt(reproSet.cropOffsets, reproSet.hasCropOffsets), opt(reproSet.life, true), anyAnchor ? &reproSet.anchor : nullptr});
  }
  // one set per template and normal up-bias, in the order they first appear
  const double tubeAge = grower.tubes.age;
  std::vector<QSet> qsets;
  for (const SetAcc& accumulated : sets) {
    std::vector<double> ups;
    std::vector<std::vector<Row>> byUp;
    for (const Chunk& chunk : accumulated.chunks)
      for (int j = 0; j < chunk.instanceCount; j++) {
        const double normalUp = (*chunk.inst)[size_t(j) * STRIDE + 15];
        size_t upIndex = 0;
        while (upIndex < ups.size() && !(ups[upIndex] == normalUp || (std::isnan(ups[upIndex]) && std::isnan(normalUp)))) upIndex++;
        if (upIndex == ups.size()) {
          ups.push_back(normalUp);
          byUp.emplace_back();
        }
        byUp[upIndex].push_back({chunk.inst, size_t(j), chunk.timeline, chunk.cropOffsets, chunk.life, chunk.anchor});
      }
    for (size_t upIndex = 0; upIndex < ups.size(); upIndex++) qsets.push_back(QuantiseSet(accumulated.templ, byUp[upIndex], accumulated.timed, accumulated.bends, ups[upIndex], tubeAge));
  }
  const MeshBuf support = SupportMesh(grower.support, cfg);
  const Stream woodStream = ToStream(grower.wood), leafStream = ToStream(*grower.leaves), reproStream = ToStream(*grower.repro), supportStream = ToStream(support);
  PackedTubes packedTubes = PackTubes(grower.tubes);
  // the plant's box
  Vec3 boundsMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boundsMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const Stream* stream : {&woodStream, &leafStream, &reproStream, &supportStream}) StreamBounds(*stream, boundsMin, boundsMax);
  if (packedTubes.pointCount) {
    for (uint32_t j = 0; j < packedTubes.pointCount; j++) {
      const size_t pointByteOffset = size_t(j) * TUBE_POINT_BYTES;
      const double radius = Get<uint16_t>(packedTubes.pointBytes, pointByteOffset + 10) / 65535.0 * packedTubes.radiusMax;
      for (size_t k = 0; k < 3; k++) {
        const double restPosition = packedTubes.positionMin[k] + Get<uint16_t>(packedTubes.pointBytes, pointByteOffset + k * 2) / 65535.0 * packedTubes.range[k];
        const double loadedPosition = packedTubes.hasLoad ? restPosition + js::Max(-1, packedTubes.load[j * 3 + k] / 32767.0) * packedTubes.loadMax : restPosition;
        boundsMin[k] = js::Min({boundsMin[k], restPosition - radius, loadedPosition - radius});
        boundsMax[k] = js::Max({boundsMax[k], restPosition + radius, loadedPosition + radius});
      }
    }
  }
  const double age = packedTubes.age;
  for (const QSet& set : qsets) {
    const Templ& templ = templs[size_t(set.templ)];
    const Vec3 center = {(templ.bmin[0] + templ.bmax[0]) / 2, (templ.bmin[1] + templ.bmax[1]) / 2, (templ.bmin[2] + templ.bmax[2]) / 2};
    const Vec3 halfExtent = {(templ.bmax[0] - templ.bmin[0]) / 2, (templ.bmax[1] - templ.bmin[1]) / 2, (templ.bmax[2] - templ.bmin[2]) / 2};
    for (uint32_t i = 0; i < set.count; i++) {
      if (set.hasLife && (set.lifeMax != 0.0)) {
        const double birthTime = set.life[i * 2] / 65534.0 * set.lifeMax;
        const uint16_t deathCode = set.life[i * 2 + 1];
        if (birthTime > age || (deathCode != 65535 && deathCode / 65534.0 * set.lifeMax <= age)) continue;
      }
      const size_t byteOffset = size_t(i) * 24;
      const double scale = FromHalf(Get<uint16_t>(set.inst, byteOffset + 6));
      double x = Get<int16_t>(set.inst, byteOffset + 8) / 32767.0, y = Get<int16_t>(set.inst, byteOffset + 10) / 32767.0, z = Get<int16_t>(set.inst, byteOffset + 12) / 32767.0,
             w = Get<int16_t>(set.inst, byteOffset + 14) / 32767.0;
      double quaternionLength = js::Hypot({x, y, z, w});
      if (quaternionLength == 0 || std::isnan(quaternionLength)) quaternionLength = 1;
      x /= quaternionLength;
      y /= quaternionLength;
      z /= quaternionLength;
      w /= quaternionLength;
      const double rotation[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                                     {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                                     {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
      for (size_t k = 0; k < 3; k++) {
        const double position = set.pmin[k] + Get<uint16_t>(set.inst, byteOffset + k * 2) / 65535.0 * set.prange[k];
        const double worldCenter = position + scale * (rotation[k][0] * center[0] + rotation[k][1] * center[1] + rotation[k][2] * center[2]);
        const double worldHalfExtent = scale * (js::Abs(rotation[k][0]) * halfExtent[0] + js::Abs(rotation[k][1]) * halfExtent[1] + js::Abs(rotation[k][2]) * halfExtent[2]);
        const double loadOffset = (set.loadMax != 0.0) ? js::Max(-1, set.load[i * 3 + k] / 32767.0) * set.loadMax : 0;
        boundsMin[k] = js::Min({boundsMin[k], worldCenter - worldHalfExtent, worldCenter + loadOffset - worldHalfExtent});
        boundsMax[k] = js::Max({boundsMax[k], worldCenter + worldHalfExtent, worldCenter + loadOffset + worldHalfExtent});
      }
    }
  }
  for (size_t k = 0; k < 3; k++) {
    boundsMin[k] = js::Min(boundsMin[k], omin[k]);
    boundsMax[k] = js::Max(boundsMax[k], omax[k]);
  }
  if (!(boundsMin[0] <= boundsMax[0])) {
    boundsMin = {0, 0, 0};
    boundsMax = {0, 0, 0};
  }

  // Templates have no ids: an instance set's template is its index. The plant has no key.
  tape.obj(2);
  tape.key("templates");
  tape.arr(templs.size());
  for (const Templ& templ : templs) WriteTempl(tape, templ);
  tape.key("plant");
  tape.obj(11 + (grower.hasCropLoad ? 2 : 0));
  tape.key("meshes");
  tape.obj(4);
  tape.key("wood");
  WriteStream(tape, woodStream);
  tape.key("leaves");
  WriteStream(tape, leafStream);
  tape.key("reproductive");
  WriteStream(tape, reproStream);
  tape.key("support");
  WriteStream(tape, supportStream);
  tape.key("tubes");
  WriteTubes(tape, packedTubes, grower.tubes);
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
        tape.buf(BufferType::U8, set.timelineBytes.data(), set.timelineBytes.size());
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
  PackOrgans(tape, grower);
  tape.key("lightDir");
  tape.vec3(grower.lightDir);
  tape.key("season");
  tape.num(cfg.season);
  tape.key("seasonKeys");
  tape.nums(grower.seasonKeys.begin(), grower.seasonKeys.end());
  tape.key("collider");
  tape.obj(3);
  tape.key("type");
  tape.str(grower.collider.capsule ? "capsule" : "cylinder");
  tape.key("radius");
  tape.num(grower.collider.radius);
  tape.key("height");
  tape.num(grower.collider.height);
  tape.key("materials");
  Materials(tape, cfg);
  if (grower.hasCropLoad) {
    tape.key("cropLoad");
    tape.nums(grower.cropLoad.begin(), grower.cropLoad.end());
    tape.key("cropMassKg");
    tape.num(grower.cropMassKg);
  }
  tape.key("stats");
  tape.obj(3);
  tape.key("triangles");
  tape.num(grower.stats.tris);
  tape.key("branches");
  tape.num(grower.stats.branches);
  tape.key("leaves");
  tape.num(grower.stats.leaves);
  tape.key("bounds");
  WriteBounds(tape, boundsMin, boundsMax);
}

} // namespace verdant
