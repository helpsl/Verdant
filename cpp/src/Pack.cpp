// The plant as the API's PlantOutput and its Templates, written to a Tape the glue
// (spider-net's verdant-host/VerdantWasm.js) reads: meshes as streams, instances quantised, tubes packed, organ
// sets as BladeOrganSets, FrondOrganSets, LinearOrganSets or a recorded form. The glue adds
// each template's content id (templateId), the plant's key (plantKey), and which templates
// the receiver already holds.
#include "Pack.hpp"

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "ParamEnums.hpp"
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
#include <set>
#include <string_view>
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
  void number(double value) { bytes(&value, 8); }
  void string(const char* text) { bytes(text, std::strlen(text) + 1); }
};

struct Stream {
  uint32_t vertexCount = 0;
  std::vector<float> position, normal, uv, color, color2, color3, timeline, origin, loadOffset, wind, order, occlusion;
  bool hasColor2 = false, hasColor3 = false, hasTimeline = false, hasOrigin = false, hasLoad = false;
  std::vector<uint32_t> index;
};
std::vector<float> F32(const std::vector<double>& values) { return {values.begin(), values.end()}; }
Stream ToStream(const MeshBuffer& mesh) {
  Stream stream;
  stream.vertexCount = mesh.count;
  stream.position = F32(mesh.positions);
  stream.normal = F32(mesh.normals);
  stream.uv = F32(mesh.uv);
  stream.color = F32(mesh.colors);
  stream.wind = F32(mesh.wind);
  stream.order = F32(mesh.order);
  stream.occlusion = F32(mesh.occlusion);
  stream.index = mesh.indices;
  if (!mesh.colorKeys.empty()) {
    stream.color2 = F32(mesh.colorKeys[0]);
    stream.hasColor2 = true;
    if (mesh.colorKeys.size() > 1) {
      stream.color3 = F32(mesh.colorKeys[1]);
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
// a template level's stream: the mesh's without the vertices no triangle uses (where a
// row closes to a point, all but one of its vertices)
Stream TemplateStream(const MeshBuffer& mesh) {
  Stream stream = ToStream(mesh);
  constexpr uint32_t UNUSED = UINT32_MAX;
  std::vector<uint32_t> keptIndex(stream.vertexCount, UNUSED);
  for (const uint32_t vertex : stream.index) keptIndex[vertex] = 0;
  uint32_t keptCount = 0;
  for (uint32_t& kept : keptIndex)
    if (kept != UNUSED) kept = keptCount++;
  if (keptCount == stream.vertexCount) return stream;
  for (std::vector<float>* values : {&stream.position, &stream.normal, &stream.uv, &stream.color, &stream.color2, &stream.color3, &stream.timeline, &stream.origin, &stream.loadOffset, &stream.wind, &stream.order, &stream.occlusion}) {
    const size_t width = values->size() / stream.vertexCount;
    for (uint32_t vertex = 0; vertex < stream.vertexCount; vertex++) {
      const uint32_t kept = keptIndex[vertex];
      if (kept != UNUSED && kept != vertex) std::copy_n(values->begin() + static_cast<std::ptrdiff_t>(vertex * width), width, values->begin() + static_cast<std::ptrdiff_t>(kept * width));
    }
    values->resize(keptCount * width);
  }
  for (uint32_t& vertex : stream.index) vertex = keptIndex[vertex];
  stream.vertexCount = keptCount;
  return stream;
}
void HashStream(Fnv& hasher, const Stream* stream) {
  if (!stream) {
    hasher.string("null");
    return;
  }
  hasher.number(stream->vertexCount);
  auto hashArray = [&](const char* k, const std::vector<float>& values, bool has) {
    hasher.string(k);
    hasher.number(has ? double(values.size()) : -1);
    if (has) hasher.bytes(values.data(), values.size() * 4);
  };
  hashArray("position", stream->position, true);
  hashArray("normal", stream->normal, true);
  hashArray("uv", stream->uv, true);
  hashArray("color", stream->color, true);
  hashArray("color2", stream->color2, stream->hasColor2);
  hashArray("color3", stream->color3, stream->hasColor3);
  hashArray("timeline", stream->timeline, stream->hasTimeline);
  hashArray("origin", stream->origin, stream->hasOrigin);
  hashArray("loadOffset", stream->loadOffset, stream->hasLoad);
  hashArray("wind", stream->wind, true);
  hashArray("order", stream->order, true);
  hashArray("ao", stream->occlusion, true);
  hasher.string("index");
  hasher.number(double(stream->index.size()));
  hasher.bytes(stream->index.data(), stream->index.size() * 4);
}
void WriteStream(Tape& tape, const Stream& stream) {
  const size_t fieldCount = 9 + static_cast<int>(stream.hasColor2) + static_cast<int>(stream.hasColor3) + static_cast<int>(stream.hasTimeline) + static_cast<int>(stream.hasOrigin) + static_cast<int>(stream.hasLoad);
  tape.writeObject(fieldCount);
  tape.writeKey("vertexCount");
  tape.writeNumber(stream.vertexCount);
  tape.writeKey("position");
  tape.writeFloat32Array(stream.position);
  tape.writeKey("normal");
  tape.writeFloat32Array(stream.normal);
  tape.writeKey("uv");
  tape.writeFloat32Array(stream.uv);
  tape.writeKey("color");
  tape.writeFloat32Array(stream.color);
  tape.writeKey("wind");
  tape.writeFloat32Array(stream.wind);
  tape.writeKey("order");
  tape.writeFloat32Array(stream.order);
  tape.writeKey("ao");
  tape.writeFloat32Array(stream.occlusion);
  tape.writeKey("index");
  tape.writeTypedArray(BufferType::U32, stream.index.data(), stream.index.size());
  if (stream.hasColor2) {
    tape.writeKey("color2");
    tape.writeFloat32Array(stream.color2);
  }
  if (stream.hasColor3) {
    tape.writeKey("color3");
    tape.writeFloat32Array(stream.color3);
  }
  if (stream.hasTimeline) {
    tape.writeKey("timeline");
    tape.writeFloat32Array(stream.timeline);
  }
  if (stream.hasOrigin) {
    tape.writeKey("origin");
    tape.writeFloat32Array(stream.origin);
  }
  if (stream.hasLoad) {
    tape.writeKey("loadOffset");
    tape.writeFloat32Array(stream.loadOffset);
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

void WriteTemplateStream(Tape& tape, const Stream& stream);

struct Part {
  const char* material;
  std::vector<std::optional<Stream>> lods;
};
struct PackTemplate {
  const char* kind{};
  std::vector<Part> parts;
  const char* lodKind{};
  bool hasLodRows = false, sizeFirst = false; // sizeFirst: lodSize written before lodRows (a cluster's)
  double lodSize = UNDEFINED_NUMBER, needleWidth = UNDEFINED_NUMBER;
  const char* timeline = nullptr;
  bool hasCollider = false;
  const char* colliderType = "capsule";
  double colliderRadius = 0, colliderHeight = 0, colliderMass = 0;
  Vec3 boundsMin{}, boundsMax{};
  uint64_t key = 0;
};
void FinishTempl(PackTemplate& packTemplate) {
  Fnv hasher;
  hasher.string(packTemplate.kind);
  hasher.string(packTemplate.lodKind);
  hasher.number(static_cast<double>(packTemplate.hasLodRows));
  hasher.number(packTemplate.needleWidth);
  hasher.number(double(packTemplate.parts.size()));
  hasher.number(packTemplate.lodSize);
  hasher.string(packTemplate.timeline ? packTemplate.timeline : "-");
  hasher.number(static_cast<double>(packTemplate.hasCollider));
  if (packTemplate.hasCollider) {
    hasher.number(packTemplate.colliderRadius);
    hasher.number(packTemplate.colliderHeight);
    hasher.number(packTemplate.colliderMass);
  }
  for (const Part& part : packTemplate.parts) {
    hasher.string(part.material);
    hasher.number(double(part.lods.size()));
    for (const auto& lod : part.lods) HashStream(hasher, lod ? &*lod : nullptr);
  }
  packTemplate.key = hasher.hash;
  Vec3 boundsMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boundsMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const Part& part : packTemplate.parts) {
    if (part.lods.empty()) continue;
    if (const auto& first = part.lods[0]) StreamBounds(*first, boundsMin, boundsMax);
  }
  if (boundsMin[0] <= boundsMax[0]) {
    packTemplate.boundsMin = boundsMin;
    packTemplate.boundsMax = boundsMax;
  } else {
    packTemplate.boundsMin = {0, 0, 0};
    packTemplate.boundsMax = {0, 0, 0};
  }
}
void WriteBounds(Tape& tape, const Vec3& boundsMin, const Vec3& boundsMax) {
  tape.writeObject(2);
  tape.writeKey("min");
  tape.writeVec3(boundsMin);
  tape.writeKey("max");
  tape.writeVec3(boundsMax);
}
void WriteTempl(Tape& tape, const PackTemplate& packTemplate) {
  tape.writeObject(4 + static_cast<int>(packTemplate.hasLodRows) + static_cast<int>(!IsUndef(packTemplate.lodSize)) + static_cast<int>(!IsUndef(packTemplate.needleWidth)) + static_cast<int>(packTemplate.timeline != nullptr) + static_cast<int>(packTemplate.hasCollider));
  tape.writeKey("kind");
  tape.writeString(packTemplate.kind);
  tape.writeKey("parts");
  tape.writeArray(packTemplate.parts.size());
  for (const Part& part : packTemplate.parts) {
    tape.writeObject(2);
    tape.writeKey("material");
    tape.writeString(part.material);
    tape.writeKey("lods");
    tape.writeArray(part.lods.size());
    for (const auto& lod : part.lods) {
      if (lod)
        WriteTemplateStream(tape, *lod);
      else
        tape.writeNull();
    }
  }
  tape.writeKey("lodKind");
  tape.writeString(packTemplate.lodKind);
  if (packTemplate.sizeFirst && !IsUndef(packTemplate.lodSize)) {
    tape.writeKey("lodSize");
    tape.writeNumber(packTemplate.lodSize);
  }
  if (packTemplate.hasLodRows) {
    tape.writeKey("lodRows");
    const size_t levelCount = std::clamp(packTemplate.parts.back().lods.size(), size_t{BLADE_LOD_LEVELS}, size_t{TEMPLATE_LOD_LEVELS_MAX});
    tape.writeNumbers(TEMPLATE_LOD_ROWS, TEMPLATE_LOD_ROWS + levelCount);
  }
  if (!packTemplate.sizeFirst && !IsUndef(packTemplate.lodSize)) {
    tape.writeKey("lodSize");
    tape.writeNumber(packTemplate.lodSize);
  }
  if (!IsUndef(packTemplate.needleWidth)) {
    tape.writeKey("needleWidth");
    tape.writeNumber(packTemplate.needleWidth);
  }
  if (packTemplate.timeline) {
    tape.writeKey("timeline");
    tape.writeString(packTemplate.timeline);
  }
  if (packTemplate.hasCollider) {
    tape.writeKey("collider");
    tape.writeObject(4);
    tape.writeKey("type");
    tape.writeString(packTemplate.colliderType);
    tape.writeKey("radius");
    tape.writeNumber(packTemplate.colliderRadius);
    tape.writeKey("height");
    tape.writeNumber(packTemplate.colliderHeight);
    tape.writeKey("massKg");
    tape.writeNumber(packTemplate.colliderMass);
  }
  tape.writeKey("bounds");
  WriteBounds(tape, packTemplate.boundsMin, packTemplate.boundsMax);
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
double Unorm(double value, double low, double span, double max, int roundDirection = 0) {
  if (!(span > 0)) return 0;
  const double scaled = js::Min(1, js::Max(0, (value - low) / span)) * max;
  return roundDirection < 0 ? js::Floor(scaled + 1e-9) : roundDirection > 0 ? js::Ceil(scaled - 1e-9)
                                                                            : js::Round(scaled);
}
double Snorm(double value, double max) { return js::Round(js::Min(1, js::Max(-1, value)) * max); }
constexpr double ALWAYS_AT = -1, NEVER_AT = 1e6;
int TimeKind(double time) { return time <= ALWAYS_AT ? 0 : time >= NEVER_AT ? 255
                                                                            : -1; }

// A template level as integers (api/Verdant.d.ts TemplateMesh): positions and uv over the
// level's own ranges, a unit normal folded onto an octahedron, colours as square roots (so
// the dark ones keep their steps), times as an instance set's are (InstanceSet.timeline)
constexpr double TEMPLATE_ORDER_STEPS = 20;
void WriteTemplateStream(Tape& tape, const Stream& stream) {
  const size_t count = stream.vertexCount;
  auto rangeOf = [&](const std::vector<float>& values, size_t width, std::vector<double>& low, std::vector<double>& span) {
    low.assign(width, js::POSITIVE_INFINITY);
    std::vector<double> high(width, -js::POSITIVE_INFINITY);
    for (size_t i = 0; i < values.size(); i++) {
      low[i % width] = js::Min(low[i % width], values[i]);
      high[i % width] = js::Max(high[i % width], values[i]);
    }
    span.assign(width, 0);
    for (size_t k = 0; k < width; k++) {
      if (!(low[k] <= high[k])) low[k] = high[k] = 0;
      span[k] = high[k] - low[k];
    }
  };
  auto unorm16 = [&](const std::vector<float>& values, size_t width, const std::vector<double>& low, const std::vector<double>& span) {
    std::vector<uint16_t> codes(values.size());
    for (size_t i = 0; i < values.size(); i++) codes[i] = static_cast<uint16_t>(Unorm(values[i], low[i % width], span[i % width], 65535));
    return codes;
  };
  std::vector<double> positionMin, positionRange, uvMin, uvRange, windMin, windRange;
  rangeOf(stream.position, 3, positionMin, positionRange);
  rangeOf(stream.uv, 2, uvMin, uvRange);
  rangeOf(stream.wind, 3, windMin, windRange);
  double colorMax = 1;
  for (const std::vector<float>* colors : {&stream.color, &stream.color2, &stream.color3})
    for (const float value : *colors) colorMax = js::Max(colorMax, value);
  auto colorCodes = [&](const std::vector<float>& values) {
    std::vector<uint8_t> codes(values.size());
    for (size_t i = 0; i < values.size(); i++) codes[i] = static_cast<uint8_t>(js::Round(js::Sqrt(Clamp(values[i] / colorMax, 0, 1)) * 255));
    return codes;
  };
  std::vector<int8_t> normals(count * 2);
  for (size_t i = 0; i < count; i++) {
    const double x = stream.normal[i * 3], y = stream.normal[i * 3 + 1], z = stream.normal[i * 3 + 2], sum = js::Abs(x) + js::Abs(y) + js::Abs(z);
    double u = sum > 0 ? x / sum : 0, v = sum > 0 ? y / sum : 0;
    if (z < 0) {
      const double foldedU = (1 - js::Abs(v)) * (u >= 0 ? 1 : -1), foldedV = (1 - js::Abs(u)) * (v >= 0 ? 1 : -1);
      u = foldedU;
      v = foldedV;
    }
    normals[i * 2] = static_cast<int8_t>(Snorm(u, 127));
    normals[i * 2 + 1] = static_cast<int8_t>(Snorm(v, 127));
  }
  std::vector<uint8_t> wind(stream.wind.size()), order(count), occlusion(count);
  for (size_t i = 0; i < stream.wind.size(); i++) wind[i] = static_cast<uint8_t>(Unorm(stream.wind[i], windMin[i % 3], windRange[i % 3], 255));
  for (size_t i = 0; i < count; i++) {
    order[i] = static_cast<uint8_t>(Clamp(js::Round(stream.order[i] * TEMPLATE_ORDER_STEPS), 0, 255));
    occlusion[i] = static_cast<uint8_t>(Unorm(stream.occlusion[i], 0, 1, 255));
  }
  std::array<double, 4> timelineMin{}, timelineRange{};
  std::vector<uint8_t> timeline;
  if (stream.hasTimeline) {
    std::array<double, 4> timelineMax{};
    timelineMin.fill(js::POSITIVE_INFINITY);
    timelineMax.fill(-js::POSITIVE_INFINITY);
    for (size_t i = 0; i < stream.timeline.size(); i++)
      if (TimeKind(stream.timeline[i]) < 0) {
        timelineMin[i % 4] = js::Min(timelineMin[i % 4], stream.timeline[i]);
        timelineMax[i % 4] = js::Max(timelineMax[i % 4], stream.timeline[i]);
      }
    for (size_t k = 0; k < 4; k++) {
      if (!(timelineMin[k] <= timelineMax[k])) timelineMin[k] = timelineMax[k] = 0;
      timelineRange[k] = timelineMax[k] - timelineMin[k];
    }
    timeline.resize(stream.timeline.size());
    for (size_t i = 0; i < timeline.size(); i++) {
      const int timeKind = TimeKind(stream.timeline[i]);
      timeline[i] = static_cast<uint8_t>(timeKind >= 0 ? timeKind : 1 + Unorm(stream.timeline[i], timelineMin[i % 4], timelineRange[i % 4], 253, (i % 4) % 2 ? 1 : -1));
    }
  }
  const size_t fieldCount = 16 + static_cast<int>(stream.hasColor2) + static_cast<int>(stream.hasColor3) + 3 * static_cast<int>(stream.hasTimeline) + static_cast<int>(stream.hasOrigin) + static_cast<int>(stream.hasLoad);
  tape.writeObject(fieldCount);
  tape.writeKey("vertexCount");
  tape.writeNumber(stream.vertexCount);
  tape.writeKey("position");
  const std::vector<uint16_t> positions = unorm16(stream.position, 3, positionMin, positionRange);
  tape.writeTypedArray(BufferType::U16, positions.data(), positions.size());
  tape.writeKey("positionMin");
  tape.writeNumbers(positionMin.begin(), positionMin.end());
  tape.writeKey("positionRange");
  tape.writeNumbers(positionRange.begin(), positionRange.end());
  tape.writeKey("normal");
  tape.writeTypedArray(BufferType::I8, normals.data(), normals.size());
  tape.writeKey("uv");
  const std::vector<uint16_t> uvs = unorm16(stream.uv, 2, uvMin, uvRange);
  tape.writeTypedArray(BufferType::U16, uvs.data(), uvs.size());
  tape.writeKey("uvMin");
  tape.writeNumbers(uvMin.begin(), uvMin.end());
  tape.writeKey("uvRange");
  tape.writeNumbers(uvRange.begin(), uvRange.end());
  tape.writeKey("color");
  const std::vector<uint8_t> colors = colorCodes(stream.color);
  tape.writeTypedArray(BufferType::U8, colors.data(), colors.size());
  tape.writeKey("colorMax");
  tape.writeNumber(colorMax);
  tape.writeKey("wind");
  tape.writeTypedArray(BufferType::U8, wind.data(), wind.size());
  tape.writeKey("windMin");
  tape.writeNumbers(windMin.begin(), windMin.end());
  tape.writeKey("windRange");
  tape.writeNumbers(windRange.begin(), windRange.end());
  tape.writeKey("order");
  tape.writeTypedArray(BufferType::U8, order.data(), order.size());
  tape.writeKey("ao");
  tape.writeTypedArray(BufferType::U8, occlusion.data(), occlusion.size());
  tape.writeKey("index");
  if (count <= 65536) {
    const std::vector<uint16_t> narrow(stream.index.begin(), stream.index.end());
    tape.writeTypedArray(BufferType::U16, narrow.data(), narrow.size());
  } else
    tape.writeTypedArray(BufferType::U32, stream.index.data(), stream.index.size());
  if (stream.hasColor2) {
    tape.writeKey("color2");
    const std::vector<uint8_t> codes = colorCodes(stream.color2);
    tape.writeTypedArray(BufferType::U8, codes.data(), codes.size());
  }
  if (stream.hasColor3) {
    tape.writeKey("color3");
    const std::vector<uint8_t> codes = colorCodes(stream.color3);
    tape.writeTypedArray(BufferType::U8, codes.data(), codes.size());
  }
  if (stream.hasTimeline) {
    tape.writeKey("timeline");
    tape.writeTypedArray(BufferType::U8, timeline.data(), timeline.size());
    tape.writeKey("timelineMin");
    tape.writeNumbers(timelineMin.begin(), timelineMin.end());
    tape.writeKey("timelineRange");
    tape.writeNumbers(timelineRange.begin(), timelineRange.end());
  }
  if (stream.hasOrigin) {
    tape.writeKey("origin");
    tape.writeFloat32Array(stream.origin);
  }
  if (stream.hasLoad) {
    tape.writeKey("loadOffset");
    tape.writeFloat32Array(stream.loadOffset);
  }
}

template <class T>
void Put(std::vector<uint8_t>& buffer, size_t offset, T value) { std::memcpy(buffer.data() + offset, &value, sizeof(T)); }
template <class T>
T Get(const std::vector<uint8_t>& buffer, size_t offset) {
  T value;
  std::memcpy(&value, buffer.data() + offset, sizeof(T));
  return value;
}

struct Row {
  const std::vector<double>* instances;
  size_t j;
  const std::vector<double>* timeline;
  const std::vector<double>* cropOffsets;
  const std::vector<double>* life;
  const std::vector<double>* anchor;
};
// a quantised set as written (for the plant's box) and its tape
struct QuantisedSet {
  int templateIndex{};
  uint32_t count{};
  std::vector<uint8_t> instances;
  Vec3 positionMin{}, positionRange{};
  double colorMin{}, colorMax{}, swayMax{}, phaseMin{}, phaseMax{}, normalUp{};
  bool hasTimeline = false, timelineStream = false;
  std::array<double, 4> timelineMin{}, timelineRange{};
  std::vector<uint8_t> timelineBytes;
  bool hasLife = false, swells = false;
  std::vector<uint16_t> life;
  double lifeMax = 0;
  bool hasAnchor = false;
  std::vector<uint32_t> anchor;
  double bendMax = 0;
  std::vector<uint8_t> bend;
  double loadMax = 0;
  std::vector<int16_t> load;
};
QuantisedSet QuantiseSet(int templateIndex, const std::vector<Row>& rows, bool timed, bool bends, double normalUp, double age) {
  QuantisedSet quantised;
  quantised.templateIndex = templateIndex;
  const size_t rowCount = rows.size();
  quantised.count = static_cast<uint32_t>(rowCount);
  Vec3 positionMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, positionMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double colorMin = js::POSITIVE_INFINITY, colorMax = -js::POSITIVE_INFINITY, swayMax = 0, phaseMin = js::POSITIVE_INFINITY, phaseMax = -js::POSITIVE_INFINITY, bendMax = 0, loadMax = 0;
  for (const Row& row : rows) {
    const std::vector<double>& instanceData = *row.instances;
    const size_t dataOffset = row.j * STRIDE;
    for (size_t k = 0; k < 3; k++) {
      positionMin[k] = js::Min(positionMin[k], instanceData[dataOffset + k]);
      positionMax[k] = js::Max(positionMax[k], instanceData[dataOffset + k]);
    }
    colorMin = js::Min(colorMin, instanceData[dataOffset + 16]);
    colorMax = js::Max(colorMax, instanceData[dataOffset + 16]);
    swayMax = js::Max(swayMax, instanceData[dataOffset + 19]);
    phaseMin = js::Min(phaseMin, instanceData[dataOffset + 21]);
    phaseMax = js::Max(phaseMax, instanceData[dataOffset + 21]);
  }
  const Vec3 range3 = {positionMax[0] - positionMin[0], positionMax[1] - positionMin[1], positionMax[2] - positionMin[2]};
  std::vector<uint8_t>& bytes = quantised.instances;
  bytes.assign(rowCount * 24, 0);
  for (size_t i = 0; i < rowCount; i++) {
    const std::vector<double>& instanceData = *rows[i].instances;
    const size_t dataOffset = rows[i].j * STRIDE, byteOffset = i * 24;
    for (size_t k = 0; k < 3; k++) Put<uint16_t>(bytes, byteOffset + k * 2, static_cast<uint16_t>(Unorm(instanceData[dataOffset + k], positionMin[k], range3[k], 65535)));
    const Vec3 axisX{instanceData[dataOffset + 3], instanceData[dataOffset + 4], instanceData[dataOffset + 5]}, axisY{instanceData[dataOffset + 6], instanceData[dataOffset + 7], instanceData[dataOffset + 8]}, axisZ{instanceData[dataOffset + 9], instanceData[dataOffset + 10], instanceData[dataOffset + 11]};
    const double scale = js::Hypot(axisZ[0], axisZ[1], axisZ[2]);
    if (!(scale > 1e-12) && js::Hypot({axisX[0], axisX[1], axisX[2], axisY[0], axisY[1], axisY[2]}) <= 1e-12)
      Put<int16_t>(bytes, byteOffset + 14, 32767);
    else {
      Put<uint16_t>(bytes, byteOffset + 6, ToHalf(scale));
      const double rotation00 = axisX[0] / scale, rotation10 = axisX[1] / scale, rotation20 = axisX[2] / scale, rotation01 = axisY[0] / scale, rotation11 = axisY[1] / scale, rotation21 = axisY[2] / scale, rotation02 = axisZ[0] / scale, rotation12 = axisZ[1] / scale,
                   rotation22 = axisZ[2] / scale;
      double quaternionX = NAN, quaternionY = NAN, quaternionZ = NAN, quaternionW = NAN;
      const double trace = rotation00 + rotation11 + rotation22;
      if (trace > 0) {
        const double divisor = js::Sqrt(trace + 1) * 2;
        quaternionW = divisor / 4;
        quaternionX = (rotation21 - rotation12) / divisor;
        quaternionY = (rotation02 - rotation20) / divisor;
        quaternionZ = (rotation10 - rotation01) / divisor;
      } else if (rotation00 > rotation11 && rotation00 > rotation22) {
        const double divisor = js::Sqrt(1 + rotation00 - rotation11 - rotation22) * 2;
        quaternionW = (rotation21 - rotation12) / divisor;
        quaternionX = divisor / 4;
        quaternionY = (rotation01 + rotation10) / divisor;
        quaternionZ = (rotation02 + rotation20) / divisor;
      } else if (rotation11 > rotation22) {
        const double divisor = js::Sqrt(1 + rotation11 - rotation00 - rotation22) * 2;
        quaternionW = (rotation02 - rotation20) / divisor;
        quaternionX = (rotation01 + rotation10) / divisor;
        quaternionY = divisor / 4;
        quaternionZ = (rotation12 + rotation21) / divisor;
      } else {
        const double divisor = js::Sqrt(1 + rotation22 - rotation00 - rotation11) * 2;
        quaternionW = (rotation10 - rotation01) / divisor;
        quaternionX = (rotation02 + rotation20) / divisor;
        quaternionY = (rotation12 + rotation21) / divisor;
        quaternionZ = divisor / 4;
      }
      const double quaternionLength = js::Hypot({quaternionX, quaternionY, quaternionZ, quaternionW}) * (quaternionW < 0 ? -1 : 1);
      Put<int16_t>(bytes, byteOffset + 8, static_cast<int16_t>(Snorm(quaternionX / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 10, static_cast<int16_t>(Snorm(quaternionY / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 12, static_cast<int16_t>(Snorm(quaternionZ / quaternionLength, 32767)));
      Put<int16_t>(bytes, byteOffset + 14, static_cast<int16_t>(Snorm(quaternionW / quaternionLength, 32767)));
    }
    bytes[byteOffset + 16] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 18], 0, 1, 255));
    bytes[byteOffset + 17] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 16], colorMin, colorMax - colorMin, 255));
    bytes[byteOffset + 18] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 19], 0, swayMax, 255));
    bytes[byteOffset + 19] = static_cast<uint8_t>(Unorm(instanceData[dataOffset + 20], 0, 1, 255));
    Put<uint16_t>(bytes, byteOffset + 20, static_cast<uint16_t>(Unorm(instanceData[dataOffset + 21], phaseMin, phaseMax - phaseMin, 65535)));
    bytes[byteOffset + 22] = static_cast<uint8_t>(js::Min(255, js::Max(0, js::Round(instanceData[dataOffset + 17] * 20))));
    if (bends) bendMax = js::Max(bendMax, instanceData[dataOffset + 14]);
  }
  quantised.positionMin = positionMin;
  quantised.positionRange = range3;
  quantised.colorMin = colorMin;
  quantised.colorMax = colorMax;
  quantised.swayMax = swayMax;
  quantised.phaseMin = phaseMin;
  quantised.phaseMax = phaseMax;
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
        quantised.timelineMin[k] = timeKind == 0 ? TIME_ALWAYS : timeKind == 255 ? TIME_NEVER
                                                                                 : time;
        quantised.timelineRange[k] = 0;
      }
    } else {
      std::array<double, 4> timelineMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, timelineMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
      for (size_t i = 0; i < rowCount; i++)
        for (size_t k = 0; k < 4; k++) {
          const double time = timeAt(i, k);
          if (TimeKind(time) < 0) {
            timelineMin[k] = js::Min(timelineMin[k], time);
            timelineMax[k] = js::Max(timelineMax[k], time);
          }
        }
      for (size_t k = 0; k < 4; k++)
        if (!(timelineMin[k] <= timelineMax[k])) {
          timelineMin[k] = 0;
          timelineMax[k] = 0;
        }
      quantised.timelineMin = timelineMin;
      for (size_t k = 0; k < 4; k++) quantised.timelineRange[k] = timelineMax[k] - timelineMin[k];
      quantised.timelineBytes.assign(rowCount * 4, 0);
      for (size_t i = 0; i < rowCount; i++)
        for (size_t k = 0; k < 4; k++) {
          const double time = timeAt(i, k);
          const int timeKind = TimeKind(time);
          quantised.timelineBytes[i * 4 + k] = static_cast<uint8_t>(timeKind >= 0 ? timeKind : 1 + Unorm(time, timelineMin[k], quantised.timelineRange[k], 253, k % 2 ? 1 : -1));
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
      const std::vector<double>& instanceData = *rows[i].instances;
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

constexpr int TP_R = 6 + TUBE_KEYS, TP_AO = 6 + 2 * TUBE_KEYS;
// a tube record, a point record, and with the growth stream each one's record there (bytes)
constexpr int TUBE_BYTES = 16, TUBE_POINT_BYTES = 16, TUBE_GROWTH_BYTES = 4, TUBE_GROWTH_POINT_BYTES = 16;
constexpr uint32_t NO_POINT = 0xffffffffu;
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
  double age = 0, years = 0, radiusMax = 0, swayMax = 0, phaseMin = 0, phaseMax = 0, junctionSwell = 0, rootJunctionSwell = 0;
  bool hasLoad = false;
  std::vector<int16_t> load;
  double loadMax = 0;
  // the growth stream (TubeGrowth): each tube's and each point's history
  std::vector<uint8_t> growthTubeBytes, growthPointBytes;
  double timeMax = 0, growthRadiusMax = 0;
  bool hasOcclusionKeys = false;
  std::vector<uint8_t> occlusionKeys;
  std::vector<uint32_t> tubeIndexOf; // each of the grower's tubes' place in tubeBytes
};
// A point's radius at a time: linear between its keys, held before the first and after the last
double TubeRadiusAt(const std::vector<float>& points, size_t pointOffset, double time) {
  if (time <= points[pointOffset + 6]) return points[pointOffset + TP_R];
  for (size_t k = 0; k + 1 < TUBE_KEYS; k++) {
    const double from = points[pointOffset + 6 + k], until = points[pointOffset + 7 + k];
    if (time <= until) {
      const double span = until - from, radius = points[pointOffset + TP_R + k], next = points[pointOffset + TP_R + k + 1];
      return span > 1e-12 ? radius + (next - radius) * (time - from) / span : next;
    }
  }
  return points[pointOffset + TP_R + TUBE_KEYS - 1];
}
// The points of each of the grower's tubes that go out: all of a tube shed by the age
// (drawn only in growth playback), and of one standing those formed by then with the one
// its tip is growing toward
std::vector<size_t> TubePointsOut(const TubeSet& tubeSet) {
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  const size_t tubeCount = tubes.size() / TUBE_STRIDE;
  std::vector<size_t> pointsOut(tubeCount, 0);
  for (size_t tube = 0; tube < tubeCount; tube++) {
    const auto first = static_cast<size_t>(tubes[tube * TUBE_STRIDE]), count = static_cast<size_t>(tubes[tube * TUBE_STRIDE + 1]);
    size_t formed = 0;
    while (formed < count && points[(first + formed) * TUBE_POINT_STRIDE + 6] <= tubeSet.age) formed++;
    pointsOut[tube] = tubes[tube * TUBE_STRIDE + 4] > tubeSet.age ? std::min(count, formed + 1) : count;
  }
  return pointsOut;
}
// The grower's tubes in the order they go out: the thickest first (the widest of its
// points, at the age or at its death), a tube never before its parent
std::vector<uint32_t> TubeOutputOrder(const TubeSet& tubeSet, const std::vector<size_t>& pointsOut) {
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  const size_t tubeCount = tubes.size() / TUBE_STRIDE;
  struct Ready {
    double radius;
    float order;
    uint32_t tube;
    bool operator<(const Ready& other) const {
      if (radius != other.radius) return radius > other.radius;
      if (order != other.order) return order < other.order;
      return tube < other.tube;
    }
  };
  auto readyOf = [&](uint32_t tube) {
    const size_t tubeOffset = size_t(tube) * TUBE_STRIDE, first = static_cast<size_t>(tubes[tubeOffset]);
    const double end = js::Min(tubeSet.age, tubes[tubeOffset + 4]);
    double radius = 0;
    for (size_t j = first; j < first + pointsOut[tube]; j++) radius = js::Max(radius, TubeRadiusAt(points, j * TUBE_POINT_STRIDE, end));
    return Ready{radius, tubes[tubeOffset + 5], tube};
  };
  std::vector<std::vector<uint32_t>> children(tubeCount);
  std::set<Ready> ready;
  for (uint32_t tube = 0; tube < tubeCount; tube++) {
    const float parent = tubes[size_t(tube) * TUBE_STRIDE + 2];
    if (parent < 0)
      ready.insert(readyOf(tube));
    else
      children[static_cast<size_t>(parent)].push_back(tube);
  }
  std::vector<uint32_t> outputOrder;
  outputOrder.reserve(tubeCount);
  while (!ready.empty()) {
    const uint32_t tube = ready.begin()->tube;
    ready.erase(ready.begin());
    outputOrder.push_back(tube);
    for (const uint32_t child : children[tube]) ready.insert(readyOf(child));
  }
  return outputOrder;
}
// The tubes as they stand at the age (TubeSet: a place, a radius and a frame a point) and
// how they came to (TubeGrowth: when each point formed, its radius over time, when a tube
// was shed). A standing tube's tip, growing toward a point not yet formed, goes out where
// it has got to, formed at the age: the same line on the way there.
PackedTubes PackTubes(const TubeSet& tubeSet) {
  PackedTubes packed;
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  const size_t tubeCount = tubes.size() / TUBE_STRIDE;
  const std::vector<size_t> pointsOut = TubePointsOut(tubeSet);
  const std::vector<uint32_t> outputOrder = TubeOutputOrder(tubeSet, pointsOut);
  if (outputOrder.size() != tubeCount) Trap(); // a tube whose parent is not before it
  packed.tubeIndexOf.assign(tubeCount, 0);
  for (size_t i = 0; i < tubeCount; i++) packed.tubeIndexOf[outputOrder[i]] = static_cast<uint32_t>(i);
  // each point's place in pointBytes: its tube's points stay together, base first
  std::vector<uint32_t> pointIndexOf(points.size() / TUBE_POINT_STRIDE, NO_POINT);
  uint32_t pointCount = 0;
  for (const uint32_t tube : outputOrder) {
    const auto first = static_cast<size_t>(tubes[size_t(tube) * TUBE_STRIDE]);
    for (size_t j = first; j < first + pointsOut[tube]; j++) pointIndexOf[j] = pointCount++;
  }
  const double age = tubeSet.age;
  // each point as it goes out: its place and the time it formed (a growing tip's: where it is at the age)
  std::vector<double> place(size_t(pointCount) * 3, 0), formedAt(pointCount, 0);
  for (size_t tube = 0; tube < tubeCount; tube++) {
    const auto first = static_cast<size_t>(tubes[tube * TUBE_STRIDE]);
    for (size_t j = first; j < first + pointsOut[tube]; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE, out = pointIndexOf[j];
      const double formed = points[pointOffset + 6];
      double reached = 1;
      if (formed > age && j > first) {
        const double before = points[pointOffset - TUBE_POINT_STRIDE + 6];
        reached = formed > before ? Clamp((age - before) / (formed - before), 0, 1) : 1;
        formedAt[out] = age;
      } else {
        formedAt[out] = formed;
      }
      for (size_t k = 0; k < 3; k++) place[out * 3 + k] = reached < 1 ? Mix(points[pointOffset - TUBE_POINT_STRIDE + k], points[pointOffset + k], reached) : points[pointOffset + k];
    }
  }
  Vec3 positionMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, positionMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double timeMax = age, radiusMax = 0, growthRadiusMax = 0, swayMax = 0, phaseMin = js::POSITIVE_INFINITY, phaseMax = -js::POSITIVE_INFINITY;
  for (size_t tube = 0; tube < tubeCount; tube++) {
    const auto first = static_cast<size_t>(tubes[tube * TUBE_STRIDE]);
    const double end = js::Min(age, tubes[tube * TUBE_STRIDE + 4]);
    for (size_t j = first; j < first + pointsOut[tube]; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE, out = pointIndexOf[j];
      for (size_t k = 0; k < 3; k++) {
        positionMin[k] = js::Min(positionMin[k], place[out * 3 + k]);
        positionMax[k] = js::Max(positionMax[k], place[out * 3 + k]);
      }
      timeMax = js::Max(timeMax, formedAt[out]);
      radiusMax = js::Max(radiusMax, TubeRadiusAt(points, pointOffset, end));
      for (size_t k = 0; k < TUBE_KEYS; k++) growthRadiusMax = js::Max(growthRadiusMax, points[pointOffset + TP_R + k]);
      swayMax = js::Max(swayMax, points[pointOffset + TP_AO + 2]);
      phaseMin = js::Min(phaseMin, points[pointOffset + TP_AO + 4]);
      phaseMax = js::Max(phaseMax, points[pointOffset + TP_AO + 4]);
    }
  }
  if (!pointCount) {
    positionMin = {0, 0, 0};
    positionMax = {0, 0, 0};
    phaseMin = phaseMax = 0;
  }
  const Vec3 range = {positionMax[0] - positionMin[0], positionMax[1] - positionMin[1], positionMax[2] - positionMin[2]};
  packed.tubeBytes.assign(tubeCount * TUBE_BYTES, 0);
  packed.pointBytes.assign(size_t(pointCount) * TUBE_POINT_BYTES, 0);
  packed.growthTubeBytes.assign(tubeCount * TUBE_GROWTH_BYTES, 0);
  packed.growthPointBytes.assign(size_t(pointCount) * TUBE_GROWTH_POINT_BYTES, 0);
  for (size_t i = 0; i < tubeCount; i++) {
    const size_t tubeOffset = i * TUBE_STRIDE, tubeByteOffset = size_t(packed.tubeIndexOf[i]) * TUBE_BYTES, growthByteOffset = size_t(packed.tubeIndexOf[i]) * TUBE_GROWTH_BYTES;
    const double death = tubes[tubeOffset + 4];
    const auto first = static_cast<size_t>(tubes[tubeOffset]), count = pointsOut[i];
    // (standing at the age, and begun by then: its points are drawn)
    const bool stands = death > age && count > 0 && points[first * TUBE_POINT_STRIDE + 6] <= age;
    Put<uint32_t>(packed.tubeBytes, tubeByteOffset, count ? pointIndexOf[first] : 0);
    Put<uint16_t>(packed.tubeBytes, tubeByteOffset + 4, static_cast<uint16_t>(stands ? count : 0));
    Put<uint32_t>(packed.tubeBytes, tubeByteOffset + 6, tubes[tubeOffset + 2] < 0 ? 0xffffffffu : packed.tubeIndexOf[static_cast<size_t>(tubes[tubeOffset + 2])]);
    Put<uint16_t>(packed.tubeBytes, tubeByteOffset + 10, static_cast<uint16_t>(tubes[tubeOffset + 3]));
    packed.tubeBytes[tubeByteOffset + 14] = static_cast<uint8_t>(tubes[tubeOffset + 5]);
    packed.tubeBytes[tubeByteOffset + 15] = static_cast<uint8_t>((static_cast<int>(tubes[tubeOffset + 6]) & 3) | ((static_cast<int>(tubes[tubeOffset + 7]) & 3) << 2) | (static_cast<int>(tubes[tubeOffset + 7]) & (TUBE_ROOT | TUBE_PROFILED)));
    Put<uint16_t>(packed.growthTubeBytes, growthByteOffset, static_cast<uint16_t>(count));
    Put<uint16_t>(packed.growthTubeBytes, growthByteOffset + 2, static_cast<uint16_t>(death > age ? 65535 : Unorm(death, 0, age, 65534, -1)));
    const double end = js::Min(age, death);
    for (size_t j = first; j < first + count; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE, out = pointIndexOf[j], pointByteOffset = out * TUBE_POINT_BYTES, growthPointOffset = out * TUBE_GROWTH_POINT_BYTES;
      for (size_t k = 0; k < 3; k++) Put<uint16_t>(packed.pointBytes, pointByteOffset + k * 2, static_cast<uint16_t>(Unorm(place[out * 3 + k], positionMin[k], range[k], 65535)));
      const auto octNormal = OctEncode(points[pointOffset + 3], points[pointOffset + 4], points[pointOffset + 5]);
      Put<int8_t>(packed.pointBytes, pointByteOffset + 6, static_cast<int8_t>(octNormal[0]));
      Put<int8_t>(packed.pointBytes, pointByteOffset + 7, static_cast<int8_t>(octNormal[1]));
      Put<uint16_t>(packed.pointBytes, pointByteOffset + 8, static_cast<uint16_t>(radiusMax > 0 ? js::Min(65535, js::Round(TubeRadiusAt(points, pointOffset, end) / radiusMax * 65535)) : 0));
      packed.pointBytes[pointByteOffset + 10] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 11] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 1], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 12] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 2], 0, swayMax, 255));
      packed.pointBytes[pointByteOffset + 13] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 3], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 14] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 4], phaseMin, phaseMax - phaseMin, 255));
      const double startCode = Unorm(formedAt[out], 0, timeMax, 65535), startTime = startCode / 65535 * timeMax;
      Put<uint16_t>(packed.growthPointBytes, growthPointOffset, static_cast<uint16_t>(startCode));
      double peakRadius = 0;
      for (size_t k = 0; k < TUBE_KEYS; k++) peakRadius = js::Max(peakRadius, points[pointOffset + TP_R + k]);
      const double radiusCode = growthRadiusMax > 0 ? js::Min(65535, js::Ceil(peakRadius / growthRadiusMax * 65535)) : 0, decodedRadius = radiusCode / 65535 * growthRadiusMax;
      Put<uint16_t>(packed.growthPointBytes, growthPointOffset + 2, static_cast<uint16_t>(radiusCode));
      for (size_t k = 1; k < TUBE_KEYS; k++) packed.growthPointBytes[growthPointOffset + 3 + k] = static_cast<uint8_t>(Unorm(points[pointOffset + 6 + k], startTime, js::Max(0, end - startTime), 255));
      for (size_t k = 0; k < TUBE_KEYS; k++)
        packed.growthPointBytes[growthPointOffset + 9 + k] = static_cast<uint8_t>(decodedRadius > 0 ? js::Round(js::Sqrt(js::Min(1, js::Max(0, points[pointOffset + TP_R + k] / decodedRadius))) * 255) : 0);
    }
  }
  if (tubeSet.hasCropOffsets) {
    double offsetMax = 0;
    for (const float offset : tubeSet.cropOffsets) offsetMax = js::Max(offsetMax, js::Abs(offset));
    if (offsetMax > 0) {
      packed.load.assign(size_t(pointCount) * 3, 0);
      for (size_t i = 0; i < tubeSet.cropOffsets.size(); i++)
        if (pointIndexOf[i / 3] != NO_POINT) packed.load[size_t(pointIndexOf[i / 3]) * 3 + i % 3] = static_cast<int16_t>(Snorm(tubeSet.cropOffsets[i] / offsetMax, 32767));
      packed.hasLoad = true;
      packed.loadMax = offsetMax;
    }
  }
  if (tubeSet.hasOcclusionKeys && tubeSet.occlusionKeys.size() == pointIndexOf.size() * 4) {
    packed.occlusionKeys.assign(size_t(pointCount) * 4, 0);
    for (size_t i = 0; i < tubeSet.occlusionKeys.size(); i++)
      if (pointIndexOf[i / 4] != NO_POINT) packed.occlusionKeys[size_t(pointIndexOf[i / 4]) * 4 + i % 4] = static_cast<uint8_t>(Unorm(tubeSet.occlusionKeys[i], 0, 1, 255));
    packed.hasOcclusionKeys = true;
  }
  packed.tubeCount = static_cast<uint32_t>(tubeCount);
  packed.pointCount = pointCount;
  packed.positionMin = positionMin;
  packed.range = range;
  packed.age = age;
  packed.years = tubeSet.years;
  packed.timeMax = timeMax;
  packed.radiusMax = radiusMax;
  packed.growthRadiusMax = growthRadiusMax;
  packed.swayMax = swayMax;
  packed.phaseMin = phaseMin;
  packed.phaseMax = phaseMax;
  packed.junctionSwell = tubeSet.junctionSwell;
  packed.rootJunctionSwell = tubeSet.rootJunctionSwell;
  return packed;
}
void WriteTubes(Tape& tape, PackedTubes& packed, const TubeSet& tint) {
  tape.writeObject(15 + (packed.hasLoad ? 2 : 0));
  if (packed.hasLoad) {
    tape.writeKey("loadOffset");
    tape.writeTypedArray(BufferType::I16, packed.load.data(), packed.load.size());
    tape.writeKey("loadOffsetMax");
    tape.writeNumber(packed.loadMax);
  }
  tape.writeKey("growth");
  tape.writeObject(5 + static_cast<int>(packed.hasOcclusionKeys));
  if (packed.hasOcclusionKeys) {
    tape.writeKey("aoKeys");
    tape.writeTypedArray(BufferType::U8, packed.occlusionKeys.data(), packed.occlusionKeys.size());
  }
  tape.writeKey("age");
  tape.writeNumber(packed.age);
  tape.writeKey("timeMax");
  tape.writeNumber(packed.timeMax);
  tape.writeKey("radiusMax");
  tape.writeNumber(packed.growthRadiusMax);
  tape.writeKey("tubes");
  tape.writeTypedArray(BufferType::U8, packed.growthTubeBytes.data(), packed.growthTubeBytes.size());
  tape.writeKey("points");
  tape.writeTypedArray(BufferType::U8, packed.growthPointBytes.data(), packed.growthPointBytes.size());
  tape.writeKey("tubeCount");
  tape.writeNumber(packed.tubeCount);
  tape.writeKey("pointCount");
  tape.writeNumber(packed.pointCount);
  tape.writeKey("tubes");
  tape.writeTypedArray(BufferType::U8, packed.tubeBytes.data(), packed.tubeBytes.size());
  tape.writeKey("points");
  tape.writeTypedArray(BufferType::U8, packed.pointBytes.data(), packed.pointBytes.size());
  tape.writeKey("positionMin");
  tape.writeVec3(packed.positionMin);
  tape.writeKey("positionRange");
  tape.writeVec3(packed.range);
  tape.writeKey("radiusMax");
  tape.writeNumber(packed.radiusMax);
  tape.writeKey("swayMax");
  tape.writeNumber(packed.swayMax);
  tape.writeKey("phaseRange");
  tape.writeNumbers({packed.phaseMin, packed.phaseMax});
  tape.writeKey("junctionSwell");
  tape.writeNumber(packed.junctionSwell);
  tape.writeKey("rootJunctionSwell");
  tape.writeNumber(packed.rootJunctionSwell);
  tape.writeKey("tintColors");
  tape.writeArray(4);
  for (const Vec3& tubeSet : tint.tintColors) tape.writeVec3(tubeSet);
  tape.writeKey("dieDown");
  if (tint.dieDown)
    tape.writeNumbers(tint.dieDown->begin(), tint.dieDown->end());
  else
    tape.writeNull();
  tape.writeKey("crossSection");
  tape.writeObject(7);
  tape.writeKey("ribCount");
  tape.writeNumber(tint.ribCount);
  tape.writeKey("ribDepth");
  tape.writeNumber(tint.ribDepth);
  tape.writeKey("padWidth");
  tape.writeNumber(tint.padWidth);
  tape.writeKey("padThickness");
  tape.writeNumber(tint.padThickness);
  tape.writeKey("padRadius");
  tape.writeNumber(tint.padRadius);
  tape.writeKey("buttressCount");
  tape.writeNumber(tint.buttressCount);
  tape.writeKey("buttressReach");
  tape.writeNumber(tint.buttressReach);
}

void WriteBladeShape(Tape& tape, const OrganSet& organSet) {
  const Params& leafSettings = organSet.blade;
  tape.writeObject(21);
  tape.writeKey("peakPow");
  tape.writeNumber(organSet.derived.peakPow);
  tape.writeKey("vFoldRad");
  tape.writeNumber(organSet.derived.vFoldAngle);
  tape.writeKey("normalBias");
  tape.writeNumber(leafSettings.normalBias);
  tape.writeKey("sag");
  tape.writeNumber(LaminaSag(leafSettings));
  tape.writeKey("apexShape");
  tape.writeNumber(leafSettings.laminaApexShape);
  tape.writeKey("baseShape");
  tape.writeNumber(leafSettings.laminaBaseShape);
  tape.writeKey("lobes");
  tape.writeNumber(leafSettings.lobing == Lobing::Palmate ? 0 : js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0))));
  tape.writeKey("lobeDepth");
  tape.writeNumber(leafSettings.marginLobeDepth);
  tape.writeKey("serration");
  tape.writeNumber(leafSettings.marginSerration);
  tape.writeKey("teeth");
  tape.writeNumber(!IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10);
  tape.writeKey("ruffleRad");
  tape.writeNumber(RuffleRad(leafSettings));
  tape.writeKey("bendDeg");
  tape.writeNumber(js::OrElse(leafSettings.laminaBendDeg, 0));
  tape.writeKey("variegation");
  tape.writeNumber(leafSettings.variegation);
  tape.writeKey("variegationColor");
  tape.writeNumbers({organSet.derived.variegationColor[0], organSet.derived.variegationColor[1], organSet.derived.variegationColor[2]});
  tape.writeKey("coil");
  tape.writeNumber(organSet.initialCoil);
  tape.writeKey("gravity");
  tape.writeNumber(organSet.scene.gravityScale);
  tape.writeKey("gravityDir");
  tape.writeVec3(organSet.scene.gravityDirection);
  tape.writeKey("up");
  tape.writeVec3(organSet.scene.upAxis);
  tape.writeKey("floor");
  tape.writeNumber(organSet.scene.floor);
  tape.writeKey("thickness");
  tape.writeNumber(js::Max(0, js::OrElse(leafSettings.laminaThickness, 0)) > 0.002 ? js::Max(0, leafSettings.laminaThickness) : 0);
  tape.writeKey("abaxialColor");
  tape.writeNumbers({organSet.derived.abaxialColor[0], organSet.derived.abaxialColor[1], organSet.derived.abaxialColor[2]});
}
} // namespace

void BladeRow(const Organ& organ, float* row) {
  std::fill(row, row + ORGAN_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    row[k] = float(organ.base[0][k]);
    row[3 + k] = float(organ.base[1][k]);
    row[6 + k] = float(organ.direction[k]);
    row[9 + k] = float(organ.side[k]);
    row[20 + k] = float(organ.wind[k]);
  }
  row[12] = float(organ.length[0]);
  row[13] = float(organ.length[1]);
  row[14] = float(organ.aspect);
  row[15] = float(organ.arch);
  row[16] = float(organ.camber);
  row[17] = float(organ.ruffle);
  row[18] = float(organ.petioleRatio);
  row[19] = float(organ.tint);
  row[23] = float(organ.light);
  row[24] = float(organ.phase);
  row[25] = float(organ.order);
  row[26] = organ.timeline ? 1.0f : 0.0f;
  if (organ.timeline)
    for (size_t k = 0; k < 4; k++) row[28 + k] = float((*organ.timeline)[k]);
  for (size_t k = 0; k < 9; k++) row[32 + k] = float(organ.color[int(organ.color.count >= 9 ? k : k % 3)]);
}
void FrondRow(const Organ& organ, float* row) {
  std::fill(row, row + FROND_STRIDE, 0.0f);
  for (size_t k = 0; k < 3; k++) {
    row[k] = float(organ.base[0][k]);
    row[3 + k] = float(organ.base[1][k]);
    row[6 + k] = float(organ.direction[k]);
    row[9 + k] = float(organ.side[k]);
    row[16 + k] = float(organ.wind[k]);
  }
  row[12] = float(organ.length[0]);
  row[13] = float(organ.length[1]);
  row[14] = float(organ.arch);
  row[15] = float(organ.tint);
  row[19] = float(organ.light);
  row[20] = float(organ.leafAge);
  row[21] = organ.timeline ? 1.0f : 0.0f;
  if (organ.timeline)
    for (size_t k = 0; k < 4; k++) row[24 + k] = float((*organ.timeline)[k]);
  for (size_t k = 0; k < 9; k++) row[28 + k] = float(organ.color[int(organ.color.count >= 9 ? k : k % 3)]);
}
void PackBlade(Tape& tape, const OrganSet& organSet, const std::vector<const Organ*>& organs) {
  const size_t organCount = organs.size();
  std::vector<float> rows(organCount * ORGAN_STRIDE, 0.0f);
  for (size_t i = 0; i < organCount; i++) BladeRow(*organs[i], rows.data() + i * ORGAN_STRIDE);
  tape.writeObject(8);
  tape.writeKey("kind");
  tape.writeString("blade");
  tape.writeKey("material");
  tape.writeString("leaves");
  tape.writeKey("rows");
  tape.writeNumber(organSet.rows);
  tape.writeKey("cols");
  tape.writeNumber(organSet.columns);
  tape.writeKey("years");
  tape.writeNumber(organSet.years);
  tape.writeKey("organCount");
  tape.writeNumber(double(organCount));
  tape.writeKey("organs");
  tape.writeFloat32Array(rows);
  tape.writeKey("blade");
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
  const double segmentCount = js::Max(pairs + 2, js::Ceil(pairs / js::Max(0.2, 1 - stipe)));
  double stipeEnd = 0;
  for (double segment = 0; segment < segmentCount; segment++)
    if (((segment + 0.5) / segmentCount - stipe) / js::Max(0.05, 1 - stipe) <= 0) stipeEnd = segment + 1;
  const double compoundOrder = js::Round(js::OrElse(leafSettings.compoundOrder, 1));
  tape.writeObject(10);
  tape.writeKey("kind");
  tape.writeString("frond");
  tape.writeKey("material");
  tape.writeString("leaves");
  tape.writeKey("years");
  tape.writeNumber(organSet.years);
  tape.writeKey("organCount");
  tape.writeNumber(double(organCount));
  tape.writeKey("organs");
  tape.writeFloat32Array(rows);
  tape.writeKey("drawCount");
  tape.writeNumber(double(drawsPerOrgan));
  tape.writeKey("draws");
  tape.writeFloat32Array(draws);
  tape.writeKey("blade");
  WriteBladeShape(tape, organSet);
  tape.writeKey("frond");
  tape.writeObject(15);
  tape.writeKey("pairs");
  tape.writeNumber(pairs);
  tape.writeKey("bipinnate");
  tape.writeBoolean(compoundOrder >= 2);
  tape.writeKey("subPairs");
  tape.writeNumber(js::Max(1, js::Round(leafSettings.subPinnaePairs)));
  tape.writeKey("terminal");
  tape.writeBoolean(leafSettings.pinnaTerminal);
  tape.writeKey("pinnaLength");
  tape.writeNumber(leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (compoundOrder >= 2 ? 0.30 : 0.24));
  tape.writeKey("angleDeg");
  tape.writeNumber(leafSettings.pinnaAngleDeg);
  tape.writeKey("apexSweepDeg");
  tape.writeNumber(leafSettings.pinnaApexSweepDeg);
  tape.writeKey("droopDeg");
  tape.writeNumber(leafSettings.pinnaDroopDeg);
  tape.writeKey("circinateCoil");
  tape.writeNumber(leafSettings.circinateCoil);
  tape.writeKey("rachisRadius");
  tape.writeNumber(leafSettings.rachisRadiusFrac);
  tape.writeKey("aspect");
  tape.writeNumber(leafSettings.laminaAspect);
  tape.writeKey("stipe");
  tape.writeNumber(stipe);
  tape.writeKey("segments");
  tape.writeNumber(segmentCount);
  tape.writeKey("stipeEnd");
  tape.writeNumber(stipeEnd);
  tape.writeKey("stipeColor");
  tape.writeNumbers({organSet.derived.stipeColor[0], organSet.derived.stipeColor[1], organSet.derived.stipeColor[2]});
  tape.writeKey("blades");
  tape.writeArray(layout.size());
  for (const auto& blade : layout) {
    tape.writeObject(6);
    tape.writeKey("pinna");
    tape.writeNumber(blade[0]);
    tape.writeKey("side");
    tape.writeNumber(blade[1]);
    tape.writeKey("sub");
    tape.writeNumber(blade[2]);
    tape.writeKey("subSide");
    tape.writeNumber(blade[3]);
    tape.writeKey("rows");
    tape.writeNumber(blade[4]);
    tape.writeKey("cols");
    tape.writeNumber(blade[5]);
  }
}
void WriteMesh(Tape& tape, const MeshBuffer& mesh) { WriteStream(tape, ToStream(mesh)); }

namespace {

std::vector<const Organ*> All(const OrganSet& organSet) {
  std::vector<const Organ*> organs;
  organs.reserve(organSet.organs.size());
  for (const Organ& organ : organSet.organs) organs.push_back(&organ);
  return organs;
}
void PackOrgans(Tape& tape, const Grower& grower) {
  tape.writeArray(grower.bladeOrgans.size());
  for (const auto& organSetEntry : grower.bladeOrgans) {
    const OrganSet& organSet = *organSetEntry;
    const bool hasLives = std::ranges::any_of(organSet.organs, [](const Organ& organ) { return organ.life.has_value(); });
    if (organSet.kind == OrganKind::Tendril || organSet.kind == OrganKind::Stolon || organSet.kind == OrganKind::Stalk || hasLives || (organSet.kind == OrganKind::Blade && !organSet.gpu) || organSet.anchor || organSet.axis) {
      tape.writeObject(4);
      tape.writeKey("kind");
      tape.writeString("recorded");
      tape.writeKey("material");
      tape.writeString(organSet.kind == OrganKind::Stalk ? "reproductive" : "leaves");
      tape.writeKey("years");
      tape.writeNumber(organSet.years);
      tape.writeKey("form");
      std::vector<uint8_t> bytes;
      WriteOrganSet(organSet, bytes);
      tape.adoptTypedArray(BufferType::U8, std::move(bytes), 0);
      tape.buffers.back().count = static_cast<uint32_t>(tape.buffers.back().bytes.size());
    } else if (organSet.kind == OrganKind::Frond)
      PackFrond(tape, organSet, All(organSet), organSet.layout);
    else if (organSet.kind == OrganKind::Linear) {
      tape.writeObject(5);
      tape.writeKey("kind");
      tape.writeString("linear");
      tape.writeKey("material");
      tape.writeString(organSet.reproductive ? "reproductive" : "leaves");
      tape.writeKey("years");
      tape.writeNumber(organSet.years);
      tape.writeKey("mesh");
      WriteStream(tape, ToStream(organSet.mesh));
      tape.writeKey("rate");
      tape.writeFloat32Array(organSet.rate);
    } else
      PackBlade(tape, organSet, All(organSet));
  }
}

// wood.barkPattern's names, in its order
constexpr std::array<const char*, 10> BARK_PATTERN_NAMES = {"Smooth", "Furrowed", "Plated", "Scaly", "PeelingPapery", "ExfoliatingPatches", "Fibrous", "Lenticellate", "RingScarred", "LeafBases"};

// bark: the wood's, its pattern written as extras.bark
void Material(Tape& tape, const char* name, double roughness, bool doubleSided, double transmission, const Vec3& transmissionColor, double hairs = 0,
              double bloom = 0, double gloss = 0, const Params* bark = nullptr) {
  const double transmissionFactor = Clamp(js::OrElse(transmission, 0), 0, 1), hairFactor = Clamp(js::OrElse(hairs, 0), 0, 1), bloomFactor = Clamp(js::OrElse(bloom, 0), 0, 1),
               glossFactor = Clamp(js::OrElse(gloss, 0), 0, 1);
  const int extensionCount = static_cast<int>(transmissionFactor > 0) + static_cast<int>(hairFactor > 0 || bloomFactor > 0) + static_cast<int>(glossFactor > 0);
  const bool aged = bark != nullptr && bark->oldBarkFromRadius > 0;
  const bool patterned = bark != nullptr && (bark->barkPattern != BarkPattern::Smooth || aged);
  tape.writeObject(4 + static_cast<int>(patterned) + static_cast<int>(extensionCount > 0));
  tape.writeKey("name");
  tape.writeString(name);
  tape.writeKey("pbrMetallicRoughness");
  tape.writeObject(3);
  tape.writeKey("baseColorFactor");
  tape.writeNumbers({1, 1, 1, 1});
  tape.writeKey("metallicFactor");
  tape.writeNumber(0);
  tape.writeKey("roughnessFactor");
  tape.writeNumber(Clamp(roughness, 0, 1));
  tape.writeKey("doubleSided");
  tape.writeBoolean(doubleSided);
  tape.writeKey("alphaMode");
  tape.writeString("OPAQUE");
  if (patterned) {
    tape.writeKey("extras");
    tape.writeObject(1);
    tape.writeKey("bark");
    tape.writeObject(4 + static_cast<int>(aged));
    tape.writeKey("pattern");
    tape.writeString(BARK_PATTERN_NAMES.at(static_cast<size_t>(bark->barkPattern)));
    tape.writeKey("scaleM");
    tape.writeNumber(Clamp(bark->barkPatternScale, 0.002, 0.5));
    tape.writeKey("relief01");
    tape.writeNumber(Clamp(bark->barkRelief, 0, 1));
    tape.writeKey("secondaryColor");
    tape.writeVec3(HexRgb(bark->barkSecondaryColor.view()));
    if (aged) {
      tape.writeKey("old");
      tape.writeObject(3);
      tape.writeKey("pattern");
      tape.writeString(BARK_PATTERN_NAMES.at(static_cast<size_t>(bark->oldBarkPattern)));
      tape.writeKey("fromRadiusM");
      tape.writeNumber(Clamp(bark->oldBarkFromRadius, 0, 1));
      tape.writeKey("color");
      tape.writeVec3(HexRgb(bark->oldBarkColor.view()));
    }
  }
  if (!extensionCount) return;
  tape.writeKey("extensions");
  tape.writeObject(size_t(extensionCount));
  if (transmissionFactor > 0) {
    tape.writeKey("KHR_materials_diffuse_transmission");
    tape.writeObject(2);
    tape.writeKey("diffuseTransmissionFactor");
    tape.writeNumber(transmissionFactor);
    tape.writeKey("diffuseTransmissionColorFactor");
    tape.writeVec3(transmissionColor);
  }
  if (hairFactor > 0 || bloomFactor > 0) {
    const Vec3 hairColor = LinRgb(0.86, 0.88, 0.82), bloomColor = LinRgb(0.72, 0.80, 0.88);
    tape.writeKey("KHR_materials_sheen");
    tape.writeObject(2);
    tape.writeKey("sheenColorFactor");
    tape.writeNumbers({Clamp(hairColor[0] * hairFactor + bloomColor[0] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1), Clamp(hairColor[1] * hairFactor + bloomColor[1] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1),
                       Clamp(hairColor[2] * hairFactor + bloomColor[2] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1)});
    tape.writeKey("sheenRoughnessFactor");
    tape.writeNumber((hairFactor * 0.55 + bloomFactor * 0.35) / (hairFactor + bloomFactor));
  }
  if (glossFactor > 0) {
    tape.writeKey("KHR_materials_clearcoat");
    tape.writeObject(2);
    tape.writeKey("clearcoatFactor");
    tape.writeNumber(glossFactor);
    tape.writeKey("clearcoatRoughnessFactor");
    tape.writeNumber(Mix(0.3, 0.06, glossFactor));
  }
}
// The spans of the year (season units, within 0 .. 1) in which what a viewer draws of the
// plant changes: its timelines' ramps and its leaves' colour keys'
struct SeasonSpans {
  std::vector<std::array<double, 2>> spans;
  bool springToSummer = false, summerToAutumn = false; // some leaf's colour keys differ
  void add(double from, double until) {
    if (!(until >= from) || until < 0 || from > 1) return;
    spans.push_back({js::Max(0, from), js::Min(1, until)});
  }
  // (as InstanceSet.timeline's table: an organ's size, a fruit's size and ripeness, and its fall)
  void organ(const double* times) {
    add(times[0], times[1]);
    add(times[2], times[3]);
  }
  void fruit(const double* times) {
    add(times[0], js::Max(times[1], times[2]));
    add(times[3], times[3]);
  }
  void leafColors(const Color& color) {
    if (color.keys() != 3) return;
    for (int k = 0; k < 3; k++) {
      if (color[k] != color[3 + k]) springToSummer = true;
      if (color[3 + k] != color[6 + k]) summerToAutumn = true;
    }
  }
  // a mesh's per-vertex timelines (organs') and its leaves' colour keys
  void mesh(const MeshBuffer& buffer) {
    if (buffer.hasTimelines)
      for (size_t i = 0; i + 3 < buffer.timelines.size(); i += 4) organ(&buffer.timelines[i]);
    if (buffer.hasColorKeys && buffer.colorKeys.size() == 2)
      for (size_t i = 0; i < buffer.colors.size() && !(springToSummer && summerToAutumn); i++) {
        if (buffer.colors[i] != buffer.colorKeys[0][i]) springToSummer = true;
        if (buffer.colorKeys[0][i] != buffer.colorKeys[1][i]) summerToAutumn = true;
      }
  }
  // ascending, those within SEASON_SPAN_GAP of one another as one (each leaf falls at its
  // own moment: a crown's fall is the span of them)
  static constexpr double SEASON_SPAN_GAP = 1.0 / 512;
  std::vector<std::array<double, 2>> merged(const std::array<double, 4>& seasonKeys) {
    if (springToSummer) add(seasonKeys[0], seasonKeys[1]);
    if (summerToAutumn) add(seasonKeys[2], seasonKeys[3]);
    std::sort(spans.begin(), spans.end());
    std::vector<std::array<double, 2>> out;
    for (const auto& span : spans) {
      if (!out.empty() && span[0] <= out.back()[1] + SEASON_SPAN_GAP)
        out.back()[1] = js::Max(out.back()[1], span[1]);
      else
        out.push_back(span);
    }
    return out;
  }
};
// Light through a leaf takes its pigments' colour: unless set, the leaf's own at the
// season as its colour keys give it (only the leaves that fall turn), brightened (a red
// maple glows red against the sun, an autumn crown orange)
Vec3 LeafTransmissionColor(const Params& config) {
  const std::array<double, 4> seasonKeys = LeafSeasonKeys(config);
  if (!config.leafSubsurfaceColor.null && config.leafSubsurfaceColor.n > 0) return HexRgb(config.leafSubsurfaceColor.view());
  const auto ramp = [](double from, double to, double x) { return to > from ? Clamp((x - from) / (to - from), 0, 1) : (x >= from ? 1.0 : 0.0); };
  const Vec3 summer = HexRgb(config.leafSummerColor.view()), fall = vector3::Lerp(summer, HexRgb(config.leafAutumnColor.view()), config.abscission);
  const Vec3 leaf = config.season < seasonKeys[2] ? vector3::Lerp(HexRgb(config.leafSpringColor.view()), summer, ramp(seasonKeys[0], seasonKeys[1], config.season))
                                                  : vector3::Lerp(summer, fall, ramp(seasonKeys[2], seasonKeys[3], config.season));
  return {Clamp(leaf[0] * 1.5 + 0.05, 0, 1), Clamp(leaf[1] * 1.5 + 0.05, 0, 1), Clamp(leaf[2] * 1.5 + 0.05, 0, 1)};
}
void Materials(Tape& tape, const Params& config) {
  tape.writeObject(4);
  tape.writeKey("wood");
  Material(tape, "wood", config.woodRoughness, false, 0, {0, 0, 0}, 0, 0, 0, &config);
  tape.writeKey("leaves");
  Material(tape, "leaves", config.leafRoughness, config.leafTwoSided, config.leafTranslucency, LeafTransmissionColor(config), config.leafPubescence,
           config.leafGlaucousness, config.leafCuticleGloss);
  tape.writeKey("reproductive");
  Material(tape, "reproductive", config.reproRoughness, true, config.reproTranslucency, HexRgb(config.reproSubsurfaceColor.view()), 0, config.reproBloom,
           config.reproCuticleGloss);
  tape.writeKey("support");
  Material(tape, "support", 0.7, false, 0, {0, 0, 0});
}

} // namespace

void WriteMaterials(Tape& tape, const Params& config) { Materials(tape, config); }

void WriteSite(Tape& tape, const Params& config) {
  static constexpr const char* LIMITS[] = {nullptr, "RootMedium", "CoolSummer", "HotSummer", "Frost", "MildWinter",
                                           "Drought", "Waterlogging", "ThinSoil", "PoorSoil", "AcidSoil", "LimySoil"};
  const Grower::SiteResponse site = Grower::siteResponse(config);
  tape.writeObject(3);
  tape.writeKey("vigor");
  tape.writeNumber(site.vigor);
  tape.writeKey("limitedBy");
  if (const char* limit = LIMITS[static_cast<size_t>(site.limitedBy)])
    tape.writeString(limit);
  else
    tape.writeNull();
  tape.writeKey("dead");
  tape.writeBoolean(site.diebackShare >= 1);
}

void PackPlant(Tape& tape, Grower& grower) {
  const Params& config = grower.config;
  // the organs' box first
  Vec3 organMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, organMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const auto& organSet : grower.bladeOrgans) OrganSetBounds(*organSet, organSet->age, organMin, organMax);
  std::vector<PackTemplate> packTemplates;
  std::map<uint64_t, int> byKey;
  struct Chunk {
    const std::vector<double>* instances;
    int instanceCount;
    const std::vector<double>* timeline;
    const std::vector<double>* cropOffsets;
    const std::vector<double>* life;
    const std::vector<double>* anchor;
  };
  struct SetAccumulator {
    int templateIndex;
    bool timed, bends;
    std::vector<Chunk> chunks;
    bool swells = false;
  };
  std::vector<SetAccumulator> sets;
  std::map<int, size_t> setOf;
  auto templateIndexOf = [&](PackTemplate&& packTemplate) {
    FinishTempl(packTemplate);
    auto existing = byKey.find(packTemplate.key);
    if (existing != byKey.end()) return existing->second;
    packTemplates.push_back(std::move(packTemplate));
    return byKey[packTemplates.back().key] = static_cast<int>(packTemplates.size() - 1);
  };
  auto addTo = [&](int id, bool timed, bool bends, const Chunk& chunk) {
    auto entry = setOf.find(id);
    if (entry == setOf.end()) {
      entry = setOf.emplace(id, sets.size()).first;
      sets.push_back({id, timed, bends, {}});
    }
    sets[entry->second].chunks.push_back(chunk);
  };
  auto ifPresent = [](const std::vector<double>& values, bool has) { return has && !values.empty() ? &values : nullptr; };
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
    PackTemplate packTemplate;
    packTemplate.kind = !IsUndef(leafSet.needleWidth) ? "needles" : "leaf";
    Part part{leafSet.isWood ? "wood" : "leaves", {}};
    for (const MeshBuffer& mesh : leafSet.lods) {
      if (mesh.indices.empty())
        part.lods.emplace_back(std::nullopt);
      else
        part.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(part));
    packTemplate.lodKind = leafSet.bladeLods ? "rows" : "needles";
    packTemplate.hasLodRows = leafSet.bladeLods;
    packTemplate.lodSize = leafSet.lodSize;
    packTemplate.needleWidth = leafSet.needleWidth;
    packTemplate.timeline = "organ";
    const int id = templateIndexOf(std::move(packTemplate));
    if (leafSet.instanceCount) addTo(id, true, false, {&leafSet.instances, leafSet.instanceCount, ifPresent(leafSet.timeline, true), ifPresent(leafSet.cropOffsets, leafSet.hasCropOffsets), ifPresent(leafSet.life, true), nullptr});
    if (leafSet.gone && leafSet.gone->instanceCount) goneRows.push_back({id, &*leafSet.gone});
  }
  for (const Gone& goneRow : goneRows)
    addTo(goneRow.id, true, false, {&goneRow.gone->instances, goneRow.gone->instanceCount, ifPresent(goneRow.gone->timeline, true), ifPresent(goneRow.gone->cropOffsets, goneRow.gone->hasCropOffsets), ifPresent(goneRow.gone->life, true), nullptr});
  for (const Grower::ClusterSet& clusterSet : grower.clusterSets) {
    const ClusterTemplate& clusterTemplate = (*grower.clusterContext->pool)[size_t(clusterSet.templateIndex)];
    PackTemplate packTemplate;
    packTemplate.kind = "cluster";
    Part woodPart{"wood", {}};
    woodPart.lods.emplace_back(TemplateStream(clusterTemplate.wood));
    for (const MeshBuffer& mesh : clusterTemplate.woodLevels) {
      if (mesh.indices.empty())
        woodPart.lods.emplace_back(std::nullopt);
      else
        woodPart.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(woodPart));
    Part leafPart{"leaves", {}};
    for (const MeshBuffer& mesh : clusterTemplate.levels) {
      if (mesh.indices.empty())
        leafPart.lods.emplace_back(std::nullopt);
      else
        leafPart.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(leafPart));
    packTemplate.lodKind = clusterTemplate.needles ? "needles" : "rows";
    packTemplate.lodSize = clusterTemplate.lodSize;
    packTemplate.sizeFirst = true;
    packTemplate.hasLodRows = !clusterTemplate.needles;
    const int id = templateIndexOf(std::move(packTemplate));
    addTo(id, false, false, {&clusterSet.instances, clusterSet.instanceCount, nullptr, ifPresent(clusterSet.cropOffsets, clusterSet.hasCropOffsets), ifPresent(clusterSet.life, true), nullptr});
  }
  for (const int reproductionIndex : grower.outReproductionSets) {
    const Grower::ReproductionSet& reproductionSet = grower.reproductionSets[size_t(reproductionIndex)];
    PackTemplate packTemplate;
    packTemplate.kind = reproductionSet.kind == 1 ? "fruit" : "flower";
    Part reproductivePart{"reproductive", {}};
    reproductivePart.lods.emplace_back(TemplateStream(reproductionSet.templateMesh));
    for (const MeshBuffer& mesh : reproductionSet.coarseLevels) {
      if (mesh.indices.empty())
        reproductivePart.lods.emplace_back(std::nullopt);
      else
        reproductivePart.lods.emplace_back(TemplateStream(mesh));
    }
    while (!reproductivePart.lods.back()) reproductivePart.lods.pop_back();
    packTemplate.lodKind = "none";
    if (reproductivePart.lods.size() > 1) {
      packTemplate.lodKind = "hull";
      packTemplate.lodSize = reproductionSet.lodSize;
    }
    packTemplate.parts.push_back(std::move(reproductivePart));
    packTemplate.timeline = reproductionSet.kind == 1 ? "fruit" : "organ";
    if (reproductionSet.hasCollider) {
      packTemplate.hasCollider = true;
      packTemplate.colliderRadius = reproductionSet.colliderRadius;
      packTemplate.colliderHeight = reproductionSet.colliderHeight;
      packTemplate.colliderMass = reproductionSet.massKg;
    }
    const int id = templateIndexOf(std::move(packTemplate));
    bool anyAnchor = false;
    for (const double anchor : reproductionSet.anchor)
      if (anchor >= 0) anyAnchor = true;
    addTo(id, true, true, {&reproductionSet.instances, reproductionSet.instanceCount, ifPresent(reproductionSet.timeline, true), ifPresent(reproductionSet.cropOffsets, reproductionSet.hasCropOffsets), ifPresent(reproductionSet.life, true), anyAnchor ? &reproductionSet.anchor : nullptr});
    if (reproductionSet.swells) sets[setOf[id]].swells = true;
  }
  // one set per template and normal up-bias, in the order they first appear
  const double tubeAge = grower.tubes.age;
  std::vector<QuantisedSet> quantisedSets;
  for (const SetAccumulator& accumulated : sets) {
    std::vector<double> ups;
    std::vector<std::vector<Row>> byUp;
    for (const Chunk& chunk : accumulated.chunks)
      for (int j = 0; j < chunk.instanceCount; j++) {
        const double normalUp = (*chunk.instances)[size_t(j) * STRIDE + 15];
        size_t upIndex = 0;
        while (upIndex < ups.size() && !(ups[upIndex] == normalUp || (std::isnan(ups[upIndex]) && std::isnan(normalUp)))) upIndex++;
        if (upIndex == ups.size()) {
          ups.push_back(normalUp);
          byUp.emplace_back();
        }
        byUp[upIndex].push_back({chunk.instances, size_t(j), chunk.timeline, chunk.cropOffsets, chunk.life, chunk.anchor});
      }
    for (size_t upIndex = 0; upIndex < ups.size(); upIndex++) {
      quantisedSets.push_back(QuantiseSet(accumulated.templateIndex, byUp[upIndex], accumulated.timed, accumulated.bends, ups[upIndex], tubeAge));
      quantisedSets.back().swells = accumulated.swells && quantisedSets.back().hasLife;
    }
  }
  // the seasons in which the plant drawn changes: of the instances there at its age,
  // their templates, and the organ sets
  SeasonSpans seasonSpans;
  for (const SetAccumulator& accumulated : sets) {
    const PackTemplate& packTemplate = packTemplates[size_t(accumulated.templateIndex)];
    const bool fruit = packTemplate.timeline != nullptr && std::string_view(packTemplate.timeline) == "fruit";
    for (const Chunk& chunk : accumulated.chunks) {
      if (!chunk.timeline || chunk.timeline->empty()) continue;
      for (size_t j = 0; j < size_t(chunk.instanceCount); j++) {
        if (chunk.life && !chunk.life->empty() && !((*chunk.life)[j * 2] <= tubeAge && (*chunk.life)[j * 2 + 1] > tubeAge)) continue;
        if (fruit)
          seasonSpans.fruit(&(*chunk.timeline)[j * 4]);
        else
          seasonSpans.organ(&(*chunk.timeline)[j * 4]);
      }
    }
  }
  for (const int leafIndex : grower.outLeafSets)
    if (!grower.leafSets[size_t(leafIndex)].lods.empty()) seasonSpans.mesh(grower.leafSets[size_t(leafIndex)].lods[0]);
  for (const Grower::ClusterSet& clusterSet : grower.clusterSets) seasonSpans.mesh((*grower.clusterContext->pool)[size_t(clusterSet.templateIndex)].levels[0]);
  for (const auto& organSet : grower.bladeOrgans) {
    seasonSpans.mesh(organSet->mesh);
    for (const Organ& organ : organSet->organs) {
      if (organ.timeline) seasonSpans.organ(organ.timeline->data());
      if (!organSet->reproductive) seasonSpans.leafColors(organ.color);
    }
  }
  if (config.organsAsMesh) seasonSpans.mesh(*grower.leaves);
  if (grower.tubes.dieDown) seasonSpans.add((*grower.tubes.dieDown)[0], (*grower.tubes.dieDown)[1]);
  const std::vector<std::array<double, 2>> seasonChanges = seasonSpans.merged(grower.seasonKeys);
  const SupportShapes supports = SupportPrimitives(grower.support, config);
  // (the organs built into one mesh: only for organsAsMesh, the page's exporter)
  const Stream organStream = ToStream(*grower.leaves);
  PackedTubes packedTubes = PackTubes(grower.tubes);
  for (QuantisedSet& quantised : quantisedSets)
    for (uint32_t& anchorTube : quantised.anchor)
      if (anchorTube != 0xffffffffu) anchorTube = packedTubes.tubeIndexOf[anchorTube];
  // the plant's box
  Vec3 boundsMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boundsMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  if (config.organsAsMesh) StreamBounds(organStream, boundsMin, boundsMax);
  for (const SupportShapes::Capsule& capsule : supports.capsules)
    for (size_t k = 0; k < 3; k++) {
      boundsMin[k] = js::Min({boundsMin[k], capsule.start[k] - capsule.radius, capsule.end[k] - capsule.radius});
      boundsMax[k] = js::Max({boundsMax[k], capsule.start[k] + capsule.radius, capsule.end[k] + capsule.radius});
    }
  for (const SupportShapes::Box& box : supports.boxes)
    for (size_t k = 0; k < 3; k++) {
      const double halfExtent = js::Abs(box.halfAxes[0][k]) + js::Abs(box.halfAxes[1][k]) + js::Abs(box.halfAxes[2][k]);
      boundsMin[k] = js::Min(boundsMin[k], box.center[k] - halfExtent);
      boundsMax[k] = js::Max(boundsMax[k], box.center[k] + halfExtent);
    }
  if (packedTubes.pointCount) {
    for (uint32_t j = 0; j < packedTubes.pointCount; j++) {
      const size_t pointByteOffset = size_t(j) * TUBE_POINT_BYTES;
      const double radius = Get<uint16_t>(packedTubes.pointBytes, pointByteOffset + 8) / 65535.0 * packedTubes.radiusMax;
      for (size_t k = 0; k < 3; k++) {
        const double restPosition = packedTubes.positionMin[k] + Get<uint16_t>(packedTubes.pointBytes, pointByteOffset + k * 2) / 65535.0 * packedTubes.range[k];
        const double loadedPosition = packedTubes.hasLoad ? restPosition + js::Max(-1, packedTubes.load[j * 3 + k] / 32767.0) * packedTubes.loadMax : restPosition;
        boundsMin[k] = js::Min({boundsMin[k], restPosition - radius, loadedPosition - radius});
        boundsMax[k] = js::Max({boundsMax[k], restPosition + radius, loadedPosition + radius});
      }
    }
  }
  const double age = packedTubes.age;
  for (const QuantisedSet& set : quantisedSets) {
    const PackTemplate& packTemplate = packTemplates[size_t(set.templateIndex)];
    const Vec3 center = {(packTemplate.boundsMin[0] + packTemplate.boundsMax[0]) / 2, (packTemplate.boundsMin[1] + packTemplate.boundsMax[1]) / 2, (packTemplate.boundsMin[2] + packTemplate.boundsMax[2]) / 2};
    const Vec3 halfExtent = {(packTemplate.boundsMax[0] - packTemplate.boundsMin[0]) / 2, (packTemplate.boundsMax[1] - packTemplate.boundsMin[1]) / 2, (packTemplate.boundsMax[2] - packTemplate.boundsMin[2]) / 2};
    for (uint32_t i = 0; i < set.count; i++) {
      if (set.hasLife && (set.lifeMax != 0.0)) {
        const double birthTime = set.life[i * 2] / 65534.0 * set.lifeMax;
        const uint16_t deathCode = set.life[i * 2 + 1];
        if (birthTime > age || (deathCode != 65535 && deathCode / 65534.0 * set.lifeMax <= age)) continue;
      }
      const size_t byteOffset = size_t(i) * 24;
      const double scale = FromHalf(Get<uint16_t>(set.instances, byteOffset + 6));
      double x = Get<int16_t>(set.instances, byteOffset + 8) / 32767.0, y = Get<int16_t>(set.instances, byteOffset + 10) / 32767.0, z = Get<int16_t>(set.instances, byteOffset + 12) / 32767.0,
             w = Get<int16_t>(set.instances, byteOffset + 14) / 32767.0;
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
        const double position = set.positionMin[k] + Get<uint16_t>(set.instances, byteOffset + k * 2) / 65535.0 * set.positionRange[k];
        const double worldCenter = position + scale * (rotation[k][0] * center[0] + rotation[k][1] * center[1] + rotation[k][2] * center[2]);
        const double worldHalfExtent = scale * (js::Abs(rotation[k][0]) * halfExtent[0] + js::Abs(rotation[k][1]) * halfExtent[1] + js::Abs(rotation[k][2]) * halfExtent[2]);
        const double loadOffset = (set.loadMax != 0.0) ? js::Max(-1, set.load[i * 3 + k] / 32767.0) * set.loadMax : 0;
        boundsMin[k] = js::Min({boundsMin[k], worldCenter - worldHalfExtent, worldCenter + loadOffset - worldHalfExtent});
        boundsMax[k] = js::Max({boundsMax[k], worldCenter + worldHalfExtent, worldCenter + loadOffset + worldHalfExtent});
      }
    }
  }
  for (size_t k = 0; k < 3; k++) {
    boundsMin[k] = js::Min(boundsMin[k], organMin[k]);
    boundsMax[k] = js::Max(boundsMax[k], organMax[k]);
  }
  if (!(boundsMin[0] <= boundsMax[0])) {
    boundsMin = {0, 0, 0};
    boundsMax = {0, 0, 0};
  }

  // Templates have no ids: an instance set's template is its index. The plant has no key.
  tape.writeObject(2);
  tape.writeKey("templates");
  tape.writeArray(packTemplates.size());
  for (const PackTemplate& packTemplate : packTemplates) WriteTempl(tape, packTemplate);
  tape.writeKey("plant");
  tape.writeObject(15 + (grower.hasCropLoad ? 2 : 0) + (config.organsAsMesh ? 1 : 0));
  tape.writeKey("age");
  tape.writeNumber(packedTubes.age);
  tape.writeKey("years");
  tape.writeNumber(packedTubes.years);
  if (config.organsAsMesh) {
    tape.writeKey("organMesh");
    WriteStream(tape, organStream);
  }
  tape.writeKey("supports");
  tape.writeObject(2);
  tape.writeKey("capsules");
  tape.writeArray(supports.capsules.size());
  for (const SupportShapes::Capsule& capsule : supports.capsules) {
    tape.writeObject(4);
    tape.writeKey("start");
    tape.writeVec3(capsule.start);
    tape.writeKey("end");
    tape.writeVec3(capsule.end);
    tape.writeKey("radius");
    tape.writeNumber(capsule.radius);
    tape.writeKey("color");
    tape.writeVec3(capsule.color);
  }
  tape.writeKey("boxes");
  tape.writeArray(supports.boxes.size());
  for (const SupportShapes::Box& box : supports.boxes) {
    tape.writeObject(3);
    tape.writeKey("center");
    tape.writeVec3(box.center);
    tape.writeKey("halfAxes");
    tape.writeArray(3);
    for (const Vec3& halfAxis : box.halfAxes) tape.writeVec3(halfAxis);
    tape.writeKey("color");
    tape.writeVec3(box.color);
  }
  tape.writeKey("tubes");
  WriteTubes(tape, packedTubes, grower.tubes);
  tape.writeKey("instanceSets");
  tape.writeArray(quantisedSets.size());
  for (QuantisedSet& set : quantisedSets) {
    tape.writeObject(9 + (set.hasTimeline ? 2 + static_cast<int>(set.timelineStream) : 0) + (set.hasLife ? 2 : 0) + static_cast<int>(set.swells) + static_cast<int>(set.hasAnchor) + (set.bendMax > 0 ? 2 : 0) + (set.loadMax > 0 ? 2 : 0));
    tape.writeKey("template");
    tape.writeNumber(set.templateIndex);
    tape.writeKey("count");
    tape.writeNumber(set.count);
    tape.writeKey("instances");
    tape.writeTypedArray(BufferType::U8, set.instances.data(), set.instances.size());
    tape.writeKey("positionMin");
    tape.writeVec3(set.positionMin);
    tape.writeKey("positionRange");
    tape.writeVec3(set.positionRange);
    tape.writeKey("colorRange");
    tape.writeNumbers({set.colorMin, set.colorMax});
    tape.writeKey("swayMax");
    tape.writeNumber(set.swayMax);
    tape.writeKey("phaseRange");
    tape.writeNumbers({set.phaseMin, set.phaseMax});
    tape.writeKey("normalUp");
    tape.writeNumber(set.normalUp);
    if (set.hasTimeline) {
      tape.writeKey("timelineMin");
      tape.writeNumbers(set.timelineMin.begin(), set.timelineMin.end());
      tape.writeKey("timelineRange");
      tape.writeNumbers(set.timelineRange.begin(), set.timelineRange.end());
      if (set.timelineStream) {
        tape.writeKey("timeline");
        tape.writeTypedArray(BufferType::U8, set.timelineBytes.data(), set.timelineBytes.size());
      }
    }
    if (set.hasLife) {
      tape.writeKey("life");
      tape.writeTypedArray(BufferType::U16, set.life.data(), set.life.size());
      tape.writeKey("lifeMax");
      tape.writeNumber(set.lifeMax);
    }
    if (set.swells) {
      tape.writeKey("swells");
      tape.writeBoolean(true);
    }
    if (set.hasAnchor) {
      tape.writeKey("anchorTube");
      tape.writeTypedArray(BufferType::U32, set.anchor.data(), set.anchor.size());
    }
    if (set.bendMax > 0) {
      tape.writeKey("bend");
      tape.writeTypedArray(BufferType::U8, set.bend.data(), set.bend.size());
      tape.writeKey("bendMax");
      tape.writeNumber(set.bendMax);
    }
    if (set.loadMax > 0) {
      tape.writeKey("loadOffset");
      tape.writeTypedArray(BufferType::I16, set.load.data(), set.load.size());
      tape.writeKey("loadOffsetMax");
      tape.writeNumber(set.loadMax);
    }
  }
  tape.writeKey("organSets");
  PackOrgans(tape, grower);
  tape.writeKey("lightDir");
  tape.writeVec3(grower.lightDirection);
  tape.writeKey("season");
  tape.writeNumber(config.season);
  tape.writeKey("seasonKeys");
  tape.writeNumbers(grower.seasonKeys.begin(), grower.seasonKeys.end());
  tape.writeKey("seasonChanges");
  tape.writeArray(seasonChanges.size());
  for (const auto& span : seasonChanges) tape.writeNumbers({span[0], span[1]});
  tape.writeKey("collider");
  tape.writeObject(3);
  tape.writeKey("type");
  tape.writeString(grower.collider.capsule ? "capsule" : "cylinder");
  tape.writeKey("radius");
  tape.writeNumber(grower.collider.radius);
  tape.writeKey("height");
  tape.writeNumber(grower.collider.height);
  tape.writeKey("materials");
  Materials(tape, config);
  tape.writeKey("site");
  WriteSite(tape, grower.plantParams.cfg);
  if (grower.hasCropLoad) {
    tape.writeKey("cropLoad");
    tape.writeNumbers(grower.cropLoad.begin(), grower.cropLoad.end());
    tape.writeKey("cropMassKg");
    tape.writeNumber(grower.cropMassKg);
  }
  tape.writeKey("stats");
  tape.writeObject(3);
  tape.writeKey("triangles");
  tape.writeNumber(grower.stats.tris);
  tape.writeKey("branches");
  tape.writeNumber(grower.stats.branches);
  tape.writeKey("leaves");
  tape.writeNumber(grower.stats.leaves);
  tape.writeKey("bounds");
  WriteBounds(tape, boundsMin, boundsMax);
}

} // namespace verdant
