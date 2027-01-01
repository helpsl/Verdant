// The plant as api/PlantOutput.vdef's records, written to a block: meshes as streams,
// instances quantised, tubes packed, organ sets as BladeOrganSets, FrondOrganSets,
// LinearOrganSets or a recorded form, each template with its content id.
#include "Pack.hpp"

#include "BarkTexture.hpp"
#include "Base.hpp"
#include "Block.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "LeafCards.hpp"
#include "LeafTone.hpp"
#include "LeafVeins.hpp"
#include "LightField.hpp"
#include "LitterMap.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "OrganSet.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "ReproductiveSurface.hpp"
#include "Support.hpp"
#include "VerdantConstants.hpp"
#include "VerdantOutput.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace verdant {

namespace {

constexpr int STRIDE = 22;
constexpr uint32_t NO_ATTACH = 0xffffffffu; // an instance on no tube point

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
  bool hasColor2 = false, hasColor3 = false, hasTimeline = false, hasOrigin = false, hasLoad = false, hasAttach = false;
  std::vector<uint32_t> index, attach;
};
template <class Real>
std::vector<float> F32(const std::vector<Real>& values) { return {values.begin(), values.end()}; }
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
  if (mesh.hasAttach) {
    stream.attach = mesh.attachPoints;
    stream.hasAttach = true;
  }
  return stream;
}
// b's vertices and triangles after a's; an attribute only one side has takes, on the other,
// what a vertex without it stands for (its colour as each key, ALWAYS, its own position as
// origin, no move, no tube point)
void AppendStream(Stream& a, const Stream& b) {
  const auto fill = [](std::vector<float>& values, bool& has, bool otherHas, uint32_t count, const std::vector<float>& standIn, std::initializer_list<float> constant) {
    if (has || !otherHas) return;
    has = true;
    if (constant.size() == 0)
      values = standIn;
    else
      for (uint32_t i = 0; i < count; i++) values.insert(values.end(), constant);
  };
  Stream other = b;
  fill(a.color2, a.hasColor2, other.hasColor2, a.vertexCount, a.color, {});
  fill(other.color2, other.hasColor2, a.hasColor2, other.vertexCount, other.color, {});
  fill(a.color3, a.hasColor3, other.hasColor3, a.vertexCount, a.color, {});
  fill(other.color3, other.hasColor3, a.hasColor3, other.vertexCount, other.color, {});
  const auto never = static_cast<float>(YEARS_NEVER);
  fill(a.timeline, a.hasTimeline, other.hasTimeline, a.vertexCount, {}, {-1, -1, never, never});
  fill(other.timeline, other.hasTimeline, a.hasTimeline, other.vertexCount, {}, {-1, -1, never, never});
  fill(a.origin, a.hasOrigin, other.hasOrigin, a.vertexCount, a.position, {});
  fill(other.origin, other.hasOrigin, a.hasOrigin, other.vertexCount, other.position, {});
  fill(a.loadOffset, a.hasLoad, other.hasLoad, a.vertexCount, {}, {0, 0, 0});
  fill(other.loadOffset, other.hasLoad, a.hasLoad, other.vertexCount, {}, {0, 0, 0});
  if (a.hasAttach != other.hasAttach) {
    Stream& lacking = a.hasAttach ? other : a;
    lacking.attach.assign(lacking.vertexCount, NO_ATTACH);
    lacking.hasAttach = true;
  }
  for (const auto& [to, from] : std::initializer_list<std::pair<std::vector<float>*, const std::vector<float>*>>{
           {&a.position, &other.position}, {&a.normal, &other.normal}, {&a.uv, &other.uv}, {&a.color, &other.color}, {&a.color2, &other.color2}, {&a.color3, &other.color3}, {&a.timeline, &other.timeline}, {&a.origin, &other.origin}, {&a.loadOffset, &other.loadOffset}, {&a.wind, &other.wind}, {&a.order, &other.order}, {&a.occlusion, &other.occlusion}})
    to->insert(to->end(), from->begin(), from->end());
  a.attach.insert(a.attach.end(), other.attach.begin(), other.attach.end());
  for (const uint32_t vertex : other.index) a.index.push_back(vertex + a.vertexCount);
  a.vertexCount += other.vertexCount;
}
// a stream without the vertices no triangle uses (where a row closes to a point, all but
// one of its vertices)
void Compact(Stream& stream) {
  constexpr uint32_t UNUSED = UINT32_MAX;
  std::vector<uint32_t> keptIndex(stream.vertexCount, UNUSED);
  for (const uint32_t vertex : stream.index) keptIndex[vertex] = 0;
  uint32_t keptCount = 0;
  for (uint32_t& kept : keptIndex)
    if (kept != UNUSED) kept = keptCount++;
  if (keptCount == stream.vertexCount) return;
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
}
Stream TemplateStream(const MeshBuffer& mesh) {
  Stream stream = ToStream(mesh);
  Compact(stream);
  return stream;
}
// A reproductive mesh's surfaces, by where the grower started their u (ReproductiveSurface):
// each surface's triangles as a stream of its own, its u from 0 (a tube's round it a lobe a
// unit); none where it has no triangles.
enum class Surface { Plain,
                     Skin,
                     Petal,
                     Tube };
Surface SurfaceOf(double u) { return u >= COROLLA_TUBE_U ? Surface::Tube : u >= PETAL_U    ? Surface::Petal
                                                                       : u >= FRUIT_SKIN_U ? Surface::Skin
                                                                                           : Surface::Plain; }
struct SurfaceStreams {
  std::optional<Stream> plain, skin, petals;
};
SurfaceStreams SplitSurfaces(const MeshBuffer& mesh, double lobes) {
  const Stream whole = ToStream(mesh);
  auto keep = [&](bool (*on)(Surface)) -> std::optional<Stream> {
    Stream stream = whole;
    stream.index.clear();
    for (size_t k = 0; k + 2 < whole.index.size(); k += 3)
      if (on(SurfaceOf(whole.uv[size_t(whole.index[k]) * 2])))
        stream.index.insert(stream.index.end(), {whole.index[k], whole.index[k + 1], whole.index[k + 2]});
    if (stream.index.empty()) return std::nullopt;
    Compact(stream);
    for (size_t vertex = 0; vertex < stream.vertexCount; vertex++) {
      float& u = stream.uv[vertex * 2];
      switch (SurfaceOf(u)) {
      case Surface::Skin:
        u = static_cast<float>(u - FRUIT_SKIN_U);
        break;
      case Surface::Petal:
        u = static_cast<float>(u - PETAL_U);
        break;
      case Surface::Tube:
        u = static_cast<float>((u - COROLLA_TUBE_U) * lobes);
        break;
      case Surface::Plain:
        break;
      }
    }
    return stream;
  };
  SurfaceStreams out;
  out.plain = keep([](Surface surface) { return surface == Surface::Plain; });
  out.skin = keep([](Surface surface) { return surface == Surface::Skin; });
  out.petals = keep([](Surface surface) { return surface == Surface::Petal || surface == Surface::Tube; });
  return out;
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
  if (stream->hasAttach) {
    hasher.string("attachPoint");
    hasher.bytes(stream->attach.data(), stream->attach.size() * 4);
  }
  hashArray("wind", stream->wind, true);
  hashArray("order", stream->order, true);
  hashArray("ao", stream->occlusion, true);
  hasher.string("index");
  hasher.number(double(stream->index.size()));
  hasher.bytes(stream->index.data(), stream->index.size() * 4);
}
VerdantMeshStream WriteStream(BlockWriter& block, const Stream& stream) {
  VerdantMeshStream out{};
  out.vertexCount = stream.vertexCount;
  out.position = block.list(stream.position);
  out.normal = block.list(stream.normal);
  out.uv = block.list(stream.uv);
  out.color = block.list(stream.color);
  out.wind = block.list(stream.wind);
  out.order = block.list(stream.order);
  out.ao = block.list(stream.occlusion);
  out.index = block.list(stream.index);
  if (stream.hasColor2) out.color2 = block.list(stream.color2);
  if (stream.hasColor3) out.color3 = block.list(stream.color3);
  if (stream.hasTimeline) out.timeline = block.list(stream.timeline);
  if (stream.hasOrigin) out.origin = block.list(stream.origin);
  if (stream.hasLoad) out.loadOffset = block.list(stream.loadOffset);
  if (stream.hasAttach) out.attachPoint = block.list(stream.attach);
  return out;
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

VerdantTemplateMesh WriteTemplateStream(BlockWriter& block, const Stream& stream);

// a leaves part's card levels (LeafCards): from lods[fromLevel], count cards, their mask
struct Cards {
  uint32_t fromLevel = 0, count = 0, maskWidth = 0, maskHeight = 0;
  std::vector<uint8_t> mask;
};
struct Part {
  VerdantPartMaterial material;
  std::vector<std::optional<Stream>> lods;
  std::optional<Cards> cards;
};
// the first level a leaves part's cards take: the first whose rows are at most this many
constexpr double CARD_ROWS = 2;
// a card is drawn where its mask covers at least this share of a texel (the full level's edge)
constexpr double LEAF_CARD_ALPHA_CUTOFF = 0.5;
struct PackTemplate {
  VerdantTemplateKind kind{};
  std::vector<Part> parts;
  VerdantLodKind lodKind{};
  bool hasLodRows = false;
  // HostOptions.outlineToleranceM: each full level's distance from the shape (m), lods' first
  // levels (Template.lodDeviationM); empty: lods[0] alone full
  std::vector<double> lodDeviation;
  double lodSize = UNDEFINED_NUMBER, needleWidth = UNDEFINED_NUMBER;
  std::optional<VerdantTimelineKind> timeline;
  bool hasCollider = false;
  double colliderRadius = 0, colliderHeight = 0, colliderMass = 0;
  Vec3 boundsMin{}, boundsMax{};
  uint64_t key = 0;
};
void FinishTempl(PackTemplate& packTemplate) {
  Fnv hasher;
  hasher.number(packTemplate.kind);
  hasher.number(packTemplate.lodKind);
  hasher.number(static_cast<double>(packTemplate.hasLodRows));
  hasher.number(packTemplate.needleWidth);
  hasher.number(double(packTemplate.parts.size()));
  hasher.number(packTemplate.lodSize);
  hasher.number(packTemplate.timeline ? *packTemplate.timeline : -1);
  if (!packTemplate.lodDeviation.empty()) {
    hasher.string("lodDeviation");
    for (const double deviation : packTemplate.lodDeviation) hasher.number(deviation);
  }
  hasher.number(static_cast<double>(packTemplate.hasCollider));
  if (packTemplate.hasCollider) {
    hasher.number(packTemplate.colliderRadius);
    hasher.number(packTemplate.colliderHeight);
    hasher.number(packTemplate.colliderMass);
  }
  for (const Part& part : packTemplate.parts) {
    hasher.number(part.material);
    hasher.number(double(part.lods.size()));
    for (const auto& lod : part.lods) HashStream(hasher, lod ? &*lod : nullptr);
    if (part.cards) {
      hasher.string("cards");
      hasher.number(part.cards->fromLevel);
      hasher.number(part.cards->count);
      hasher.number(part.cards->maskWidth);
      hasher.bytes(part.cards->mask.data(), part.cards->mask.size());
    }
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
// HostOptions.leafCards: a "rows" template's leaves part's coarse levels as cards, one for a
// leaf, three planes for a twig cluster (each in groups by when its leaves fall)
void AddCards(PackTemplate& packTemplate) {
  if (!packTemplate.hasLodRows) return;
  uint32_t fromLevel = 1;
  while (fromLevel + 1 < TEMPLATE_LOD_LEVELS_MAX && TEMPLATE_LOD_ROWS[fromLevel] > CARD_ROWS) fromLevel++;
  // (past the full levels)
  if (!packTemplate.lodDeviation.empty()) fromLevel += static_cast<uint32_t>(packTemplate.lodDeviation.size()) - 1;
  for (Part& part : packTemplate.parts) {
    if (part.material != VerdantPartMaterialLeaves || part.lods.empty() || !part.lods[0] || part.lods[0]->index.empty()) continue;
    const Stream& full = *part.lods[0];
    const auto present = [](const std::vector<float>& values, bool has) { return has ? std::span<const float>(values) : std::span<const float>(); };
    CardSource source;
    source.vertexCount = full.vertexCount;
    source.position = full.position;
    source.normal = full.normal;
    source.color = full.color;
    source.color2 = present(full.color2, full.hasColor2);
    source.color3 = present(full.color3, full.hasColor3);
    source.timeline = present(full.timeline, full.hasTimeline);
    source.origin = present(full.origin, full.hasOrigin);
    source.loadOffset = present(full.loadOffset, full.hasLoad);
    source.wind = full.wind;
    source.order = full.order;
    source.occlusion = full.occlusion;
    source.index = full.index;
    if (full.hasAttach) source.attach = full.attach;
    const int count = packTemplate.kind == VerdantTemplateKindCluster ? 3 : 1;
    // (no more triangles than the coarsest level the cards stand in for)
    size_t budget = full.index.size() / 3;
    for (const auto& lod : part.lods)
      if (lod && !lod->index.empty()) budget = std::min(budget, lod->index.size() / 3);
    CardLevel level = LeafCards(source, count, budget);
    if (level.vertexCount == 0) continue;
    Stream cards;
    cards.vertexCount = level.vertexCount;
    cards.position = std::move(level.position);
    cards.normal = std::move(level.normal);
    cards.uv = std::move(level.uv);
    cards.color = std::move(level.color);
    cards.wind = std::move(level.wind);
    cards.order = std::move(level.order);
    cards.occlusion = std::move(level.occlusion);
    cards.index = std::move(level.index);
    cards.color2 = std::move(level.color2);
    cards.hasColor2 = full.hasColor2;
    cards.color3 = std::move(level.color3);
    cards.hasColor3 = full.hasColor3;
    cards.timeline = std::move(level.timeline);
    cards.hasTimeline = full.hasTimeline;
    cards.origin = std::move(level.origin);
    cards.hasOrigin = full.hasOrigin;
    cards.loadOffset = std::move(level.loadOffset);
    cards.hasLoad = full.hasLoad;
    cards.attach = std::move(level.attach);
    cards.hasAttach = full.hasAttach;
    if (part.lods.size() <= fromLevel) part.lods.resize(fromLevel + 1);
    part.lods[fromLevel] = std::move(cards);
    for (size_t later = fromLevel + 1; later < part.lods.size(); later++) part.lods[later].reset();
    part.cards = Cards{fromLevel, level.cardCount, level.maskWidth, level.maskHeight, std::move(level.mask)};
  }
}
VerdantBounds Bounds(const Vec3& boundsMin, const Vec3& boundsMax) {
  VerdantBounds bounds{};
  Fill(bounds.min, boundsMin);
  Fill(bounds.max, boundsMax);
  return bounds;
}
VerdantTemplate WriteTempl(BlockWriter& block, const PackTemplate& packTemplate) {
  VerdantTemplate out{};
  out.id = packTemplate.key;
  out.kind = static_cast<uint8_t>(packTemplate.kind);
  out.parts = block.records<VerdantTemplatePart>(packTemplate.parts.size());
  for (size_t i = 0; i < packTemplate.parts.size(); i++) {
    const Part& part = packTemplate.parts[i];
    VerdantTemplatePart written{};
    written.material = static_cast<uint8_t>(part.material);
    written.lods = block.records<uint32_t>(part.lods.size());
    for (size_t level = 0; level < part.lods.size(); level++) {
      if (const std::optional<Stream>& lod = part.lods[level]; lod.has_value()) block.putAt(written.lods.offset, level, block.add(WriteTemplateStream(block, lod.value())));
    }
    if (part.cards) {
      VerdantLeafCards cards{};
      cards.fromLevel = part.cards->fromLevel;
      cards.count = part.cards->count;
      cards.mask.width = part.cards->maskWidth;
      cards.mask.height = part.cards->maskHeight;
      cards.mask.pixels = block.list(part.cards->mask);
      written.cards = block.add(cards);
    }
    block.putAt(out.parts.offset, i, written);
  }
  out.lodKind = static_cast<uint8_t>(packTemplate.lodKind);
  // (each full level all rows, 0, then the coarse levels')
  const size_t moreFull = packTemplate.lodDeviation.empty() ? 0 : packTemplate.lodDeviation.size() - 1;
  if (packTemplate.hasLodRows) {
    const size_t levelCount = std::clamp(packTemplate.parts.back().lods.size() - std::min(moreFull, packTemplate.parts.back().lods.size()), size_t{BLADE_LOD_LEVELS}, size_t{TEMPLATE_LOD_LEVELS_MAX});
    std::vector<double> rows(moreFull, 0);
    rows.insert(rows.end(), TEMPLATE_LOD_ROWS, TEMPLATE_LOD_ROWS + levelCount);
    out.lodRows = block.list(rows);
  }
  if (!packTemplate.lodDeviation.empty()) out.lodDeviationM = block.list(packTemplate.lodDeviation);
  if (!IsUndef(packTemplate.lodSize)) out.lodSize = block.add(packTemplate.lodSize);
  if (!IsUndef(packTemplate.needleWidth)) out.needleWidth = block.add(packTemplate.needleWidth);
  if (packTemplate.timeline) out.timeline = block.add(static_cast<uint8_t>(*packTemplate.timeline));
  if (packTemplate.hasCollider) out.collider = block.add(VerdantFruitCollider{packTemplate.colliderRadius, packTemplate.colliderHeight, packTemplate.colliderMass});
  out.bounds = Bounds(packTemplate.boundsMin, packTemplate.boundsMax);
  return out;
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

// A template level as integers (TemplateMesh): positions and uv over the
// level's own ranges, a unit normal folded onto an octahedron, colours as square roots (so
// the dark ones keep their steps), times as an instance set's are (InstanceSet.timeline)
constexpr double TEMPLATE_ORDER_STEPS = 20;
VerdantTemplateMesh WriteTemplateStream(BlockWriter& block, const Stream& stream) {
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
  VerdantTemplateMesh out{};
  out.vertexCount = stream.vertexCount;
  out.position = block.list(unorm16(stream.position, 3, positionMin, positionRange));
  Fill(out.positionMin, positionMin);
  Fill(out.positionRange, positionRange);
  out.normal = block.list(normals);
  out.uv = block.list(unorm16(stream.uv, 2, uvMin, uvRange));
  Fill(out.uvMin, uvMin);
  Fill(out.uvRange, uvRange);
  out.color = block.list(colorCodes(stream.color));
  out.colorMax = colorMax;
  out.wind = block.list(wind);
  Fill(out.windMin, windMin);
  Fill(out.windRange, windRange);
  out.order = block.list(order);
  out.ao = block.list(occlusion);
  out.index = block.index(stream.index, count <= 65536);
  if (stream.hasColor2) out.color2 = block.list(colorCodes(stream.color2));
  if (stream.hasColor3) out.color3 = block.list(colorCodes(stream.color3));
  if (stream.hasTimeline) {
    out.timeline = block.list(timeline);
    out.timelineMin = block.add(timelineMin);
    out.timelineRange = block.add(timelineRange);
  }
  if (stream.hasOrigin) out.origin = block.list(stream.origin);
  if (stream.hasLoad) out.loadOffset = block.list(stream.loadOffset);
  return out;
}

template <class T>
void Put(std::vector<uint8_t>& buffer, size_t offset, T value) { std::memcpy(buffer.data() + offset, &value, sizeof(T)); }
template <class T>
T Get(const std::vector<uint8_t>& buffer, size_t offset) {
  T value;
  std::memcpy(&value, buffer.data() + offset, sizeof(T));
  return value;
}

// a grower's instance set's streams (those it has; packing gives them back once read), and one instance of them
// (instances, compact or gone: its rows as floats, CompactRows or GoneRows; attach or attach32)
struct Chunk {
  std::vector<float>* instances;
  int instanceCount;
  std::vector<float>* timeline;
  std::vector<float>* cropOffsets;
  std::vector<float>* life;
  std::vector<float>* anchor;
  std::vector<double>* attach;
  std::vector<CompactRow>* compact = nullptr;
  std::vector<int32_t>* attach32 = nullptr;
  GoneRows* gone = nullptr;
  std::vector<float>* cropTurns = nullptr; // (flowers and fruit)
  void release() const {
    for (std::vector<float>* stream : {instances, timeline, cropOffsets, life, anchor, cropTurns})
      if (stream) *stream = {};
    if (attach) *attach = {};
    if (compact) *compact = {};
    if (attach32) *attach32 = {};
    if (gone) gone->release();
  }
  double attachOf(size_t j) const { return attach ? (*attach)[j] : attach32 ? (*attach32)[j]
                                                                            : -1; }
  double normalUpOf(size_t j) const { return gone ? gone->normalUp(j) : compact ? (*compact)[j].normalUp
                                                                                : (*instances)[j * STRIDE + 15]; }
  bool isKept() const { return compact != nullptr || gone != nullptr; } // (rows that never bend)
};
struct Row {
  const Chunk* of;
  size_t j;
};
// an instance row's record bytes that are its own (6..16, 19, 22 and 23, its pigment by tone)
void EncodeOwnBytes(const float* instanceData, uint8_t* bytes, const LeafTone* tone) {
  auto put = [&](size_t offset, auto value) { std::memcpy(bytes + offset, &value, sizeof value); };
  const Vec3 axisX{instanceData[3], instanceData[4], instanceData[5]}, axisY{instanceData[6], instanceData[7], instanceData[8]}, axisZ{instanceData[9], instanceData[10], instanceData[11]};
  const double scale = js::Hypot(axisZ[0], axisZ[1], axisZ[2]);
  if (!(scale > 1e-12) && js::Hypot({axisX[0], axisX[1], axisX[2], axisY[0], axisY[1], axisY[2]}) <= 1e-12)
    put(14, static_cast<int16_t>(32767));
  else {
    put(6, ToHalf(scale));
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
    put(8, static_cast<int16_t>(Snorm(quaternionX / quaternionLength, 32767)));
    put(10, static_cast<int16_t>(Snorm(quaternionY / quaternionLength, 32767)));
    put(12, static_cast<int16_t>(Snorm(quaternionZ / quaternionLength, 32767)));
    put(14, static_cast<int16_t>(Snorm(quaternionW / quaternionLength, 32767)));
  }
  bytes[16] = static_cast<uint8_t>(Unorm(instanceData[18], 0, 1, 255));
  bytes[19] = static_cast<uint8_t>(Unorm(instanceData[20], 0, 1, 255));
  bytes[22] = static_cast<uint8_t>(js::Min(255, js::Max(0, js::Round(instanceData[17] * 20))));
  if (tone) bytes[23] = static_cast<uint8_t>(static_cast<int8_t>(Snorm(tone->pigment(instanceData), 127)));
}
// a quantised set as written (for the plant's box)
struct QuantisedSet {
  int templateIndex{};
  uint32_t count{};
  std::vector<uint8_t> instances;
  Vec3 positionMin{}, positionRange{};
  double colorMin{}, colorMax{}, swayMax{}, phaseMin{}, phaseMax{}, normalUp{}, pigmentMax{};
  bool hasTimeline = false, timelineStream = false;
  std::array<double, 4> timelineMin{}, timelineRange{};
  std::vector<uint8_t> timelineBytes;
  bool hasLife = false, swells = false, litter = false;
  double ripeNod = 0, sizeAtSet = 0;
  std::vector<uint16_t> life;
  double lifeMax = 0;
  bool hasAnchor = false;
  std::vector<uint32_t> anchor;
  bool hasAttach = false;
  std::vector<uint32_t> attach; // the grower's tube points until the tubes are packed, then the output's
  double bendMax = 0;
  std::vector<uint8_t> bend;
  double loadMax = 0;
  std::vector<int16_t> load;
  double turnMax = 0;
  std::vector<int16_t> turn;
};
// tone (optional): each instance's pigment, at pigmentShare of the spread
QuantisedSet QuantiseSet(int templateIndex, const std::vector<Row>& rows, bool timed, bool bends, double normalUp, double age, const LeafTone* tone, double pigmentShare) {
  const double pigmentMax = tone ? tone->pigmentMax() * pigmentShare : 0;
  QuantisedSet quantised;
  quantised.templateIndex = templateIndex;
  const size_t rowCount = rows.size();
  quantised.count = static_cast<uint32_t>(rowCount);
  Vec3 positionMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, positionMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double colorMin = js::POSITIVE_INFINITY, colorMax = -js::POSITIVE_INFINITY, swayMax = 0, phaseMin = js::POSITIVE_INFINITY, phaseMax = -js::POSITIVE_INFINITY, bendMax = 0, loadMax = 0;
  // a row's values its set's ranges scale: position, colour, sway, phase
  auto scaledOf = [](const Row& row) {
    if (row.of->gone) {
      const GoneRows& gone = *row.of->gone;
      const std::array<float, 3> position = gone.position(row.j);
      return std::array<float, 6>{position[0], position[1], position[2], gone.color(row.j), gone.rows[row.j].sway, gone.rows[row.j].phase};
    }
    if (row.of->compact) {
      const CompactRow& compact = (*row.of->compact)[row.j];
      return std::array<float, 6>{compact.position[0], compact.position[1], compact.position[2], compact.color, compact.sway, compact.phase};
    }
    const float* instanceData = &(*row.of->instances)[row.j * STRIDE];
    return std::array<float, 6>{instanceData[0], instanceData[1], instanceData[2], instanceData[16], instanceData[19], instanceData[21]};
  };
  for (const Row& row : rows) {
    const std::array<float, 6> scaled = scaledOf(row);
    for (size_t k = 0; k < 3; k++) {
      positionMin[k] = js::Min(positionMin[k], scaled[k]);
      positionMax[k] = js::Max(positionMax[k], scaled[k]);
    }
    colorMin = js::Min(colorMin, scaled[3]);
    colorMax = js::Max(colorMax, scaled[3]);
    swayMax = js::Max(swayMax, scaled[4]);
    phaseMin = js::Min(phaseMin, scaled[5]);
    phaseMax = js::Max(phaseMax, scaled[5]);
  }
  const Vec3 range3 = {positionMax[0] - positionMin[0], positionMax[1] - positionMin[1], positionMax[2] - positionMin[2]};
  std::vector<uint8_t>& bytes = quantised.instances;
  bytes.assign(rowCount * 24, 0);
  for (size_t i = 0; i < rowCount; i++) {
    const Row& row = rows[i];
    const size_t byteOffset = i * 24;
    if (row.of->gone)
      std::memcpy(&bytes[byteOffset], row.of->gone->rows[row.j].record.data(), 24);
    else if (row.of->compact)
      std::memcpy(&bytes[byteOffset], (*row.of->compact)[row.j].record.data(), 24);
    else
      EncodeOwnBytes(&(*row.of->instances)[row.j * STRIDE], &bytes[byteOffset], pigmentMax > 0 ? tone : nullptr);
    if (!(pigmentMax > 0)) bytes[byteOffset + 23] = 0;
    const std::array<float, 6> scaled = scaledOf(row);
    for (size_t k = 0; k < 3; k++) Put<uint16_t>(bytes, byteOffset + k * 2, static_cast<uint16_t>(Unorm(scaled[k], positionMin[k], range3[k], 65535)));
    bytes[byteOffset + 17] = static_cast<uint8_t>(Unorm(scaled[3], colorMin, colorMax - colorMin, 255));
    bytes[byteOffset + 18] = static_cast<uint8_t>(Unorm(scaled[4], 0, swayMax, 255));
    Put<uint16_t>(bytes, byteOffset + 20, static_cast<uint16_t>(Unorm(scaled[5], phaseMin, phaseMax - phaseMin, 65535)));
    // (a compact row never bends: only leaves' are kept so)
    if (bends && !row.of->isKept()) bendMax = js::Max(bendMax, (*row.of->instances)[row.j * STRIDE + 14]);
  }
  quantised.positionMin = positionMin;
  quantised.positionRange = range3;
  quantised.colorMin = colorMin;
  quantised.colorMax = colorMax;
  quantised.swayMax = swayMax;
  quantised.phaseMin = phaseMin;
  quantised.phaseMax = phaseMax;
  quantised.normalUp = normalUp;
  quantised.pigmentMax = pigmentMax;
  if (timed) {
    quantised.hasTimeline = true;
    auto timeAt = [&](size_t i, size_t k) -> double {
      const Row& row = rows[i];
      return row.of->gone ? row.of->gone->time(row.j, k) : row.of->timeline ? (*row.of->timeline)[row.j * 4 + k]
                                                                            : ALWAYS_AT;
    };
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
    return row.of->life ? std::array<double, 2>{(*row.of->life)[row.j * 2], (*row.of->life)[row.j * 2 + 1]} : std::array<double, 2>{0, js::POSITIVE_INFINITY};
  };
  bool anyLife = false;
  for (size_t i = 0; i < rowCount && !anyLife; i++) {
    if (rows[i].of->gone) {
      anyLife = true;
      break;
    }
    const auto lifespan = lifeOf(i);
    if (lifespan[0] > 0 || std::isfinite(lifespan[1])) anyLife = true;
  }
  if (anyLife && age > 0) {
    quantised.life.assign(rowCount * 2, 0);
    for (size_t i = 0; i < rowCount; i++) {
      if (const GoneRows* gone = rows[i].of->gone) {
        quantised.life[i * 2] = gone->life[rows[i].j * 2];
        quantised.life[i * 2 + 1] = gone->life[rows[i].j * 2 + 1];
        continue;
      }
      const auto lifespan = lifeOf(i);
      quantised.life[i * 2] = static_cast<uint16_t>(js::Min(65534, Unorm(lifespan[0], 0, age, 65534, -1)));
      quantised.life[i * 2 + 1] = static_cast<uint16_t>(std::isfinite(lifespan[1]) ? js::Min(65534, Unorm(lifespan[1], 0, age, 65534, 1)) : 65535);
    }
    quantised.hasLife = true;
    quantised.lifeMax = age;
  }
  bool anyAnchor = false;
  for (const Row& row : rows)
    if (row.of->anchor && (*row.of->anchor)[row.j] >= 0) anyAnchor = true;
  if (anyAnchor) {
    quantised.anchor.assign(rowCount, 0);
    for (size_t i = 0; i < rowCount; i++) {
      const double anchorTube = rows[i].of->anchor ? (*rows[i].of->anchor)[rows[i].j] : -1;
      quantised.anchor[i] = anchorTube >= 0 ? static_cast<uint32_t>(anchorTube) : 0xffffffffu;
    }
    quantised.hasAnchor = true;
  }
  bool anyAttach = false;
  for (const Row& row : rows)
    if (row.of->attachOf(row.j) >= 0) anyAttach = true;
  if (anyAttach) {
    quantised.attach.assign(rowCount, NO_ATTACH);
    for (size_t i = 0; i < rowCount; i++) {
      const double point = rows[i].of->attachOf(rows[i].j);
      if (point >= 0) quantised.attach[i] = static_cast<uint32_t>(point);
    }
    quantised.hasAttach = true;
  }
  if (bendMax > 0) {
    quantised.bend.assign(rowCount * 4, 0);
    for (size_t i = 0; i < rowCount; i++) {
      if (rows[i].of->isKept()) continue;
      const std::vector<float>& instanceData = *rows[i].of->instances;
      const size_t dataOffset = rows[i].j * STRIDE;
      Put<int8_t>(quantised.bend, i * 4, static_cast<int8_t>(Snorm(instanceData[dataOffset + 12], 127)));
      Put<int8_t>(quantised.bend, i * 4 + 1, static_cast<int8_t>(Snorm(instanceData[dataOffset + 13], 127)));
      Put<uint16_t>(quantised.bend, i * 4 + 2, static_cast<uint16_t>(Unorm(instanceData[dataOffset + 14], 0, bendMax, 65535)));
    }
    quantised.bendMax = bendMax;
  }
  for (const Row& row : rows)
    if (row.of->cropOffsets)
      for (size_t k = 0; k < 3; k++) loadMax = js::Max(loadMax, js::Abs((*row.of->cropOffsets)[row.j * 3 + k]));
  if (loadMax > 0) {
    quantised.load.assign(rowCount * 3, 0);
    for (size_t i = 0; i < rowCount; i++)
      if (rows[i].of->cropOffsets)
        for (size_t k = 0; k < 3; k++) quantised.load[i * 3 + k] = static_cast<int16_t>(Snorm((*rows[i].of->cropOffsets)[rows[i].j * 3 + k] / loadMax, 32767));
    quantised.loadMax = loadMax;
  }
  double turnMax = 0;
  for (const Row& row : rows)
    if (row.of->cropTurns)
      for (size_t k = 0; k < 3; k++) turnMax = js::Max(turnMax, js::Abs((*row.of->cropTurns)[row.j * 3 + k]));
  if (turnMax > 0) {
    quantised.turn.assign(rowCount * 3, 0);
    for (size_t i = 0; i < rowCount; i++)
      if (rows[i].of->cropTurns)
        for (size_t k = 0; k < 3; k++) quantised.turn[i * 3 + k] = static_cast<int16_t>(Snorm((*rows[i].of->cropTurns)[rows[i].j * 3 + k] / turnMax, 32767));
    quantised.turnMax = turnMax;
  }
  return quantised;
}

constexpr int TP_R = 6 + TUBE_KEYS, TP_AO = 6 + 2 * TUBE_KEYS;
// a tube record, a point record, and with the growth stream each one's record there (bytes)
constexpr int TUBE_BYTES = 16, TUBE_POINT_BYTES = 16, TUBE_GROWTH_BYTES = 4, TUBE_GROWTH_POINT_BYTES = 16, TUBE_SHED_LOBE_BYTES = 12;
constexpr int WIND_TUBE_BYTES = 4, WIND_POINT_BYTES = 4;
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
  double age = 0, years = 0, radiusMax = 0, junctionSwell = 0, rootJunctionSwell = 0, barkRidge = 0, collarWrinkles = 0;
  double lobeMax = 0; // the scale of the points' lobe bytes (TubeCrossSection.lobeMax)
  // the wind rig (WindRig): a record a tube and a point
  std::vector<uint8_t> windTubeBytes, windPointBytes;
  double frequencyMax = 0, turnMax = 0;
  bool hasLoad = false;
  std::vector<int16_t> load;
  double loadMax = 0;
  // the growth stream (TubeGrowth): each tube's and each point's history
  std::vector<uint8_t> growthTubeBytes, growthPointBytes, shedLobeBytes;
  double timeMax = 0, growthRadiusMax = 0;
  bool hasOcclusionKeys = false;
  std::vector<uint8_t> occlusionKeys;
  std::vector<uint32_t> tubeIndexOf;  // each of the grower's tubes' place in tubeBytes
  std::vector<uint32_t> pointIndexOf; // each of the grower's points' place in pointBytes (NO_POINT: not out)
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
// Each point's frame normal as it goes out (TubeSet point bytes 6..7). A tube leaving its
// parent's last point (a fork's shoots) carries on the parent's frame: the parent's last frame
// normal carried onto the tube's first segment by the least turn, and every point's normal of
// the tube turned about its tangent by the one angle that takes its first to that, so the bark's
// line u = 0 runs on across the joint and still does not twist along the tube. Other tubes keep
// their axes' normals. Parents come before their children in outputOrder.
template <typename PlaceOut>
std::vector<Vec3> TubeFrameNormals(const TubeSet& tubeSet, const std::vector<size_t>& pointsOut, const std::vector<uint32_t>& outputOrder, const PlaceOut& placeOut) {
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  std::vector<Vec3> normals(points.size() / TUBE_POINT_STRIDE);
  for (size_t j = 0; j < normals.size(); j++) normals[j] = {points[j * TUBE_POINT_STRIDE + 3], points[j * TUBE_POINT_STRIDE + 4], points[j * TUBE_POINT_STRIDE + 5]};
  // the tangent a host draws point j of a tube with (TubeSet: from its neighbours)
  auto tangentAt = [&](size_t first, size_t count, size_t j) {
    return vector3::Norm(vector3::Sub(placeOut(first, std::min(j + 1, first + count - 1)), placeOut(first, j > first ? j - 1 : j)));
  };
  for (const uint32_t tube : outputOrder) {
    const float* record = &tubes[size_t(tube) * TUBE_STRIDE];
    const auto first = static_cast<size_t>(record[0]), count = pointsOut[tube];
    if (record[2] < 0 || count < 2) continue;
    const auto parent = static_cast<size_t>(record[2]), seat = static_cast<size_t>(record[3]);
    const auto parentFirst = static_cast<size_t>(tubes[parent * TUBE_STRIDE]), parentCount = pointsOut[parent];
    if (parentCount < 2 || seat + 1 != parentCount) continue;
    const Vec3 parentTangent = tangentAt(parentFirst, parentCount, parentFirst + seat), tangent = tangentAt(first, count, first);
    const Vec3 parentNormal = vector3::Perp(normals[parentFirst + seat], parentTangent), ownNormal = vector3::Perp(normals[first], tangent);
    if (!(vector3::Len(parentNormal) > 1e-6 && vector3::Len(ownNormal) > 1e-6)) continue;
    const Vec3 carried = Transport(parentTangent, vector3::Norm(parentNormal), tangent), own = vector3::Norm(ownNormal);
    const double turn = js::Atan2(vector3::Dot(vector3::Cross(own, carried), tangent), vector3::Dot(own, carried));
    for (size_t j = first; j < first + count; j++) {
      const Vec3 axis = tangentAt(first, count, j), across = vector3::Perp(normals[j], axis);
      if (vector3::Len(across) > 1e-6) normals[j] = vector3::RotAxis(vector3::Norm(across), axis, turn);
    }
  }
  return normals;
}
// Each point's lobes under the limbs its tube bears (TubeCrossSection; point bytes 12..15): two
// a point, each x, y across the tube (along its frame normal, and tangent × frame normal) × the
// point's radius. A limb a fifth of its parent's radius or more swells its parent under it by
// limbLobe × its radius, fading over limbLobeLength of the parent's diameters down it and one
// radius up; limbs take the two in turn up the parent, so a lobe changes smoothly along it.
// The limbs standing at the age make `lobes` (and `onset`, when a point's began); those shed by
// then make `shed`, as they were when shed, with `shedTimes`: when the point's began, were shed,
// and were grown over (the parent's radius there grown by the limb's). Empty: no lobes.
struct TubeLobeSet {
  std::vector<double> lobes, onset, shed, shedTimes;
};
template <typename PlaceOut>
TubeLobeSet TubeLobes(const TubeSet& tubeSet, const std::vector<size_t>& pointsOut, const std::vector<Vec3>& frameNormals, const PlaceOut& placeOut) {
  constexpr double LIMB_LEAST = 0.2, LIMB_FULL = 1.0 / 3, LOBE_MOST = 0.6;
  TubeLobeSet out;
  if (!(tubeSet.limbLobe > 0 && tubeSet.oldWoodFull > 0)) return out;
  const std::vector<float>&tubes = tubeSet.tubes, &points = tubeSet.points;
  const size_t tubeCount = tubes.size() / TUBE_STRIDE, pointCount = points.size() / TUBE_POINT_STRIDE;
  const double age = tubeSet.age;
  std::vector<std::vector<size_t>> limbs(tubeCount);
  for (size_t tube = 0; tube < tubeCount; tube++) {
    const float* record = &tubes[tube * TUBE_STRIDE];
    if (record[2] < 0 || (static_cast<int>(record[7]) & TUBE_ROOT) != 0 || pointsOut[tube] < 2) continue;
    const auto parent = static_cast<size_t>(record[2]);
    if ((static_cast<int>(tubes[parent * TUBE_STRIDE + 7]) & TUBE_PROFILED) != 0) limbs[parent].push_back(tube);
  }
  out.lobes.assign(pointCount * 4, 0);
  out.onset.assign(pointCount, 0);
  out.shed.assign(pointCount * 4, 0);
  out.shedTimes.assign(pointCount * 3, 0);
  auto unit = [](const Vec3& a) {
    const double length = vector3::Len(a);
    return length > 1e-12 ? vector3::Scale(a, 1 / length) : Vec3{0, 0, 0};
  };
  for (size_t parent = 0; parent < tubeCount; parent++) {
    std::vector<size_t>& borne = limbs[parent];
    const auto first = static_cast<size_t>(tubes[parent * TUBE_STRIDE]), count = pointsOut[parent];
    if (borne.empty() || count < 2) continue;
    std::sort(borne.begin(), borne.end(), [&](size_t a, size_t b) { return tubes[a * TUBE_STRIDE + 3] != tubes[b * TUBE_STRIDE + 3] ? tubes[a * TUBE_STRIDE + 3] < tubes[b * TUBE_STRIDE + 3] : a < b; });
    const double end = js::Min(age, tubes[parent * TUBE_STRIDE + 4]);
    std::vector<Vec3> place(count), across(count), side(count);
    std::vector<double> along(count, 0);
    for (size_t q = 0; q < count; q++) {
      place[q] = placeOut(first, first + q);
      if (q > 0) along[q] = along[q - 1] + vector3::Len(vector3::Sub(place[q], place[q - 1]));
    }
    for (size_t q = 0; q < count; q++) {
      // the frame the viewer draws the point with
      const Vec3 tangent = unit(vector3::Sub(place[std::min(q + 1, count - 1)], place[q > 0 ? q - 1 : q]));
      const Vec3& normal = frameNormals[first + q];
      across[q] = unit(vector3::AddScaled(normal, tangent, -vector3::Dot(normal, tangent)));
      side[q] = vector3::Cross(tangent, across[q]);
    }
    auto radiusAt = [&](size_t q, double time) { return TubeRadiusAt(points, (first + q) * TUBE_POINT_STRIDE, time); };
    size_t rank[2] = {0, 0};
    for (const size_t limb : borne) {
      const auto junction = static_cast<size_t>(tubes[limb * TUBE_STRIDE + 3]), limbFirst = static_cast<size_t>(tubes[limb * TUBE_STRIDE]);
      if (junction >= count) continue;
      const double death = tubes[limb * TUBE_STRIDE + 4], born = points[limbFirst * TUBE_POINT_STRIDE + 6];
      const bool isShed = !(death > age);
      // (a shed limb's lobe as it was when shed, the parent's radius then)
      const double when = isShed ? js::Min(death, end) : end;
      const double limbRadius = TubeRadiusAt(points, limbFirst * TUBE_POINT_STRIDE, js::Min(age, death)), seatRadius = radiusAt(junction, when);
      const double share = SmoothStep(LIMB_LEAST, LIMB_FULL, limbRadius / js::Max(1e-9, seatRadius));
      if (!(share > 0)) continue;
      const size_t slot = rank[isShed ? 1 : 0]++ % 2;
      double healed = age;
      if (isShed && radiusAt(junction, age) >= seatRadius + limbRadius) {
        double lo = when, hi = age;
        for (int step = 0; step < 24; step++) {
          const double mid = (lo + hi) / 2;
          (radiusAt(junction, mid) >= seatRadius + limbRadius ? hi : lo) = mid;
        }
        healed = hi;
      }
      const Vec3 direction = vector3::Sub(placeOut(limbFirst, limbFirst + 1), placeOut(limbFirst, limbFirst));
      const double below = tubeSet.limbLobeLength * 2 * seatRadius, above = seatRadius;
      std::vector<double>& lobes = isShed ? out.shed : out.lobes;
      for (size_t q = 0; q < count; q++) {
        const double drop = along[junction] - along[q], x = drop >= 0 ? drop / below : -drop / above;
        if (x >= 1) continue;
        const Vec3 tangent = vector3::Cross(across[q], side[q]);
        const Vec3 toward = unit(vector3::AddScaled(direction, tangent, -vector3::Dot(direction, tangent)));
        const double swell = tubeSet.limbLobe * limbRadius * share * (1 - x) * (1 - x) / js::Max(1e-9, isShed ? radiusAt(q, when) : radiusAt(q, end));
        lobes[(first + q) * 4 + slot * 2] += swell * vector3::Dot(toward, across[q]);
        lobes[(first + q) * 4 + slot * 2 + 1] += swell * vector3::Dot(toward, side[q]);
        if (!isShed) {
          out.onset[first + q] = js::Max(out.onset[first + q], born);
        } else {
          double* times = &out.shedTimes[(first + q) * 3];
          times[0] = js::Max(times[0], born);
          times[1] = js::Max(times[1], when);
          times[2] = js::Max(times[2], healed);
        }
      }
    }
    for (std::vector<double>* lobes : {&out.lobes, &out.shed})
      for (size_t q = 0; q < count; q++)
        for (size_t slot = 0; slot < 2; slot++) {
          double* lobe = &(*lobes)[(first + q) * 4 + slot * 2];
          const double size = js::Hypot(lobe[0], lobe[1]);
          if (size > LOBE_MOST) {
            lobe[0] *= LOBE_MOST / size;
            lobe[1] *= LOBE_MOST / size;
          }
        }
  }
  return out;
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
  // each point as it goes out (point j of the tube from first): the time it formed and its
  // place (a growing tip's: where it is at the age), worked out where needed rather than held
  auto formedOut = [&](size_t first, size_t j) {
    const double formed = points[j * TUBE_POINT_STRIDE + 6];
    return formed > age && j > first ? age : formed;
  };
  auto placeOut = [&](size_t first, size_t j) {
    const size_t pointOffset = j * TUBE_POINT_STRIDE;
    const double formed = points[pointOffset + 6];
    double reached = 1;
    if (formed > age && j > first) {
      const double before = points[pointOffset - TUBE_POINT_STRIDE + 6];
      reached = formed > before ? Clamp((age - before) / (formed - before), 0, 1) : 1;
    }
    Vec3 place;
    for (size_t k = 0; k < 3; k++) place[k] = reached < 1 ? Mix(points[pointOffset - TUBE_POINT_STRIDE + k], points[pointOffset + k], reached) : points[pointOffset + k];
    return place;
  };
  Vec3 positionMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, positionMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  double timeMax = age, radiusMax = 0, growthRadiusMax = 0, turnMax = 0, frequencyMax = 0;
  const std::vector<Vec3> frameNormals = TubeFrameNormals(tubeSet, pointsOut, outputOrder, placeOut);
  const TubeLobeSet lobeSet = TubeLobes(tubeSet, pointsOut, frameNormals, placeOut);
  const std::vector<double>&lobes = lobeSet.lobes, &lobeOnset = lobeSet.onset;
  for (const double lobe : lobes) packed.lobeMax = js::Max(packed.lobeMax, js::Abs(lobe));
  for (const double lobe : lobeSet.shed) packed.lobeMax = js::Max(packed.lobeMax, js::Abs(lobe));
  for (size_t tube = 0; tube < tubeCount; tube++) {
    const auto first = static_cast<size_t>(tubes[tube * TUBE_STRIDE]);
    const double end = js::Min(age, tubes[tube * TUBE_STRIDE + 4]);
    for (size_t j = first; j < first + pointsOut[tube]; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE;
      const Vec3 place = placeOut(first, j);
      for (size_t k = 0; k < 3; k++) {
        positionMin[k] = js::Min(positionMin[k], place[k]);
        positionMax[k] = js::Max(positionMax[k], place[k]);
      }
      timeMax = js::Max(timeMax, formedOut(first, j));
      radiusMax = js::Max(radiusMax, TubeRadiusAt(points, pointOffset, end));
      for (size_t k = 0; k < TUBE_KEYS; k++) growthRadiusMax = js::Max(growthRadiusMax, points[pointOffset + TP_R + k]);
      turnMax = js::Max(turnMax, points[pointOffset + TP_AO + 2]);
    }
    if (tube < tubeSet.wind.size() / 2) frequencyMax = js::Max(frequencyMax, tubeSet.wind[tube * 2]);
  }
  if (!pointCount) {
    positionMin = {0, 0, 0};
    positionMax = {0, 0, 0};
  }
  const Vec3 range = {positionMax[0] - positionMin[0], positionMax[1] - positionMin[1], positionMax[2] - positionMin[2]};
  packed.tubeBytes.assign(tubeCount * TUBE_BYTES, 0);
  packed.pointBytes.assign(size_t(pointCount) * TUBE_POINT_BYTES, 0);
  packed.growthTubeBytes.assign(tubeCount * TUBE_GROWTH_BYTES, 0);
  packed.growthPointBytes.assign(size_t(pointCount) * TUBE_GROWTH_POINT_BYTES, 0);
  packed.windTubeBytes.assign(tubeCount * WIND_TUBE_BYTES, 0);
  packed.windPointBytes.assign(size_t(pointCount) * WIND_POINT_BYTES, 0);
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
    if (i < tubeSet.tubeCorners.size()) packed.tubeBytes[tubeByteOffset + 12] = static_cast<uint8_t>(tubeSet.tubeCorners[i]);
    packed.tubeBytes[tubeByteOffset + 14] = static_cast<uint8_t>(tubes[tubeOffset + 5]);
    packed.tubeBytes[tubeByteOffset + 15] = static_cast<uint8_t>((static_cast<int>(tubes[tubeOffset + 6]) & 3) | ((static_cast<int>(tubes[tubeOffset + 7]) & 3) << 2) | (static_cast<int>(tubes[tubeOffset + 7]) & (TUBE_ROOT | TUBE_PROFILED)));
    Put<uint16_t>(packed.growthTubeBytes, growthByteOffset, static_cast<uint16_t>(count));
    Put<uint16_t>(packed.growthTubeBytes, growthByteOffset + 2, static_cast<uint16_t>(death > age ? 65535 : Unorm(death, 0, age, 65534, -1)));
    if (i < tubeSet.wind.size() / 2) {
      const size_t windByteOffset = size_t(packed.tubeIndexOf[i]) * WIND_TUBE_BYTES;
      Put<uint16_t>(packed.windTubeBytes, windByteOffset, static_cast<uint16_t>(Unorm(tubeSet.wind[i * 2], 0, frequencyMax, 65535)));
      packed.windTubeBytes[windByteOffset + 2] = static_cast<uint8_t>(Unorm(tubeSet.wind[i * 2 + 1], 0, 2 * js::PI, 255));
    }
    const double end = js::Min(age, death);
    for (size_t j = first; j < first + count; j++) {
      const size_t pointOffset = j * TUBE_POINT_STRIDE, out = pointIndexOf[j], pointByteOffset = out * TUBE_POINT_BYTES, growthPointOffset = out * TUBE_GROWTH_POINT_BYTES;
      const Vec3 place = placeOut(first, j);
      for (size_t k = 0; k < 3; k++) Put<uint16_t>(packed.pointBytes, pointByteOffset + k * 2, static_cast<uint16_t>(Unorm(place[k], positionMin[k], range[k], 65535)));
      const auto octNormal = OctEncode(frameNormals[j][0], frameNormals[j][1], frameNormals[j][2]);
      Put<int8_t>(packed.pointBytes, pointByteOffset + 6, static_cast<int8_t>(octNormal[0]));
      Put<int8_t>(packed.pointBytes, pointByteOffset + 7, static_cast<int8_t>(octNormal[1]));
      Put<uint16_t>(packed.pointBytes, pointByteOffset + 8, static_cast<uint16_t>(radiusMax > 0 ? js::Min(65535, js::Round(TubeRadiusAt(points, pointOffset, end) / radiusMax * 65535)) : 0));
      packed.pointBytes[pointByteOffset + 10] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO], 0, 1, 255));
      packed.pointBytes[pointByteOffset + 11] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 1], 0, 1, 255));
      if (packed.lobeMax > 0)
        for (size_t k = 0; k < 4; k++) Put<int8_t>(packed.pointBytes, pointByteOffset + 12 + k, static_cast<int8_t>(Snorm(lobes[j * 4 + k] / packed.lobeMax, 127)));
      Put<uint16_t>(packed.windPointBytes, out * WIND_POINT_BYTES, static_cast<uint16_t>(Unorm(points[pointOffset + TP_AO + 2], 0, turnMax, 65535)));
      packed.windPointBytes[out * WIND_POINT_BYTES + 2] = static_cast<uint8_t>(Unorm(points[pointOffset + TP_AO + 3], 0, 1, 255));
      const double startCode = Unorm(formedOut(first, j), 0, timeMax, 65535), startTime = startCode / 65535 * timeMax;
      Put<uint16_t>(packed.growthPointBytes, growthPointOffset, static_cast<uint16_t>(startCode));
      double peakRadius = 0;
      for (size_t k = 0; k < TUBE_KEYS; k++) peakRadius = js::Max(peakRadius, points[pointOffset + TP_R + k]);
      const double radiusCode = growthRadiusMax > 0 ? js::Min(65535, js::Ceil(peakRadius / growthRadiusMax * 65535)) : 0, decodedRadius = radiusCode / 65535 * growthRadiusMax;
      Put<uint16_t>(packed.growthPointBytes, growthPointOffset + 2, static_cast<uint16_t>(radiusCode));
      for (size_t k = 1; k < TUBE_KEYS; k++) packed.growthPointBytes[growthPointOffset + 3 + k] = static_cast<uint8_t>(Unorm(points[pointOffset + 6 + k], startTime, js::Max(0, end - startTime), 255));
      for (size_t k = 0; k < TUBE_KEYS; k++)
        packed.growthPointBytes[growthPointOffset + 9 + k] = static_cast<uint8_t>(decodedRadius > 0 ? js::Round(js::Sqrt(js::Min(1, js::Max(0, points[pointOffset + TP_R + k] / decodedRadius))) * 255) : 0);
      if (packed.lobeMax > 0 && age > 0) packed.growthPointBytes[growthPointOffset + 15] = static_cast<uint8_t>(js::Min(255, js::Ceil(js::Max(0, lobeOnset[j]) / age * 255)));
      int8_t shedCodes[4] = {0, 0, 0, 0};
      if (packed.lobeMax > 0)
        for (size_t k = 0; k < 4; k++) shedCodes[k] = static_cast<int8_t>(Snorm(lobeSet.shed[j * 4 + k] / packed.lobeMax, 127));
      if (age > 0 && (shedCodes[0] != 0 || shedCodes[1] != 0 || shedCodes[2] != 0 || shedCodes[3] != 0)) {
        // a shed limb's lobe (TubeGrowth.shedLobes): the point, the lobes, when they began, were shed and grown over
        const size_t record = packed.shedLobeBytes.size();
        packed.shedLobeBytes.resize(record + TUBE_SHED_LOBE_BYTES, 0);
        Put<uint32_t>(packed.shedLobeBytes, record, out);
        for (size_t k = 0; k < 4; k++) Put<int8_t>(packed.shedLobeBytes, record + 4 + k, shedCodes[k]);
        const double* times = &lobeSet.shedTimes[j * 3];
        const double began = js::Min(255, js::Ceil(js::Max(0, times[0]) / age * 255)), shed = js::Max(began, js::Min(255, js::Round(times[1] / age * 255)));
        packed.shedLobeBytes[record + 8] = static_cast<uint8_t>(began);
        packed.shedLobeBytes[record + 9] = static_cast<uint8_t>(shed);
        packed.shedLobeBytes[record + 10] = static_cast<uint8_t>(js::Max(shed, js::Min(255, js::Floor(times[2] / age * 255))));
      }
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
  packed.turnMax = turnMax;
  packed.frequencyMax = frequencyMax;
  packed.pointIndexOf = std::move(pointIndexOf);
  packed.junctionSwell = tubeSet.junctionSwell;
  packed.rootJunctionSwell = tubeSet.rootJunctionSwell;
  packed.barkRidge = tubeSet.barkRidge;
  packed.collarWrinkles = tubeSet.collarWrinkles;
  return packed;
}
// Of a set with lives, only the instances still there at the plant's age (gone 65535), in order
void KeepStanding(QuantisedSet& set) {
  std::vector<size_t> rows;
  for (size_t i = 0; i < set.count; i++)
    if (set.life[i * 2 + 1] == 65535) rows.push_back(i);
  if (rows.size() == set.count) return;
  const auto keep = [&](auto& values, size_t width) {
    if (values.empty()) return;
    std::remove_reference_t<decltype(values)> kept(rows.size() * width);
    for (size_t k = 0; k < rows.size(); k++) std::copy_n(values.begin() + static_cast<std::ptrdiff_t>(rows[k] * width), width, kept.begin() + static_cast<std::ptrdiff_t>(k * width));
    values = std::move(kept);
  };
  keep(set.instances, 24);
  keep(set.timelineBytes, 4);
  keep(set.bend, 4);
  keep(set.load, 3);
  keep(set.turn, 3);
  keep(set.attach, 1);
  set.count = static_cast<uint32_t>(rows.size());
}

// Only the tubes standing at the plant's age (those drawing a point) and their points; the
// rest keep their order. A standing tube's parent stands (a tube dies with its parent).
void StandingTubes(PackedTubes& packed) {
  constexpr uint32_t NO_TUBE = 0xffffffffu;
  std::vector<uint32_t> newIndex(packed.tubeCount, NO_TUBE);
  uint32_t tubeCount = 0, pointCount = 0;
  for (uint32_t i = 0; i < packed.tubeCount; i++) {
    const auto count = Get<uint16_t>(packed.tubeBytes, size_t(i) * TUBE_BYTES + 4);
    if (!count) continue;
    newIndex[i] = tubeCount++;
    pointCount += count;
  }
  if (tubeCount == packed.tubeCount && pointCount == packed.pointCount) return;
  std::vector<uint8_t> tubeBytes(size_t(tubeCount) * TUBE_BYTES), pointBytes(size_t(pointCount) * TUBE_POINT_BYTES);
  std::vector<uint8_t> windTubeBytes(size_t(tubeCount) * WIND_TUBE_BYTES), windPointBytes(size_t(pointCount) * WIND_POINT_BYTES);
  std::vector<uint32_t> pointMoved(packed.pointCount, NO_POINT);
  std::vector<int16_t> load(packed.hasLoad ? size_t(pointCount) * 3 : 0);
  uint32_t first = 0;
  for (uint32_t i = 0; i < packed.tubeCount; i++) {
    if (newIndex[i] == NO_TUBE) continue;
    const size_t from = size_t(i) * TUBE_BYTES, to = size_t(newIndex[i]) * TUBE_BYTES;
    const auto oldFirst = Get<uint32_t>(packed.tubeBytes, from);
    const auto parent = Get<uint32_t>(packed.tubeBytes, from + 6);
    const auto count = Get<uint16_t>(packed.tubeBytes, from + 4);
    std::copy_n(packed.tubeBytes.begin() + static_cast<std::ptrdiff_t>(from), TUBE_BYTES, tubeBytes.begin() + static_cast<std::ptrdiff_t>(to));
    Put<uint32_t>(tubeBytes, to, first);
    if (parent != NO_TUBE) Put<uint32_t>(tubeBytes, to + 6, newIndex[parent]);
    std::copy_n(packed.pointBytes.begin() + static_cast<std::ptrdiff_t>(size_t(oldFirst) * TUBE_POINT_BYTES), size_t(count) * TUBE_POINT_BYTES, pointBytes.begin() + static_cast<std::ptrdiff_t>(size_t(first) * TUBE_POINT_BYTES));
    std::copy_n(packed.windTubeBytes.begin() + static_cast<std::ptrdiff_t>(size_t(i) * WIND_TUBE_BYTES), WIND_TUBE_BYTES, windTubeBytes.begin() + static_cast<std::ptrdiff_t>(size_t(newIndex[i]) * WIND_TUBE_BYTES));
    std::copy_n(packed.windPointBytes.begin() + static_cast<std::ptrdiff_t>(size_t(oldFirst) * WIND_POINT_BYTES), size_t(count) * WIND_POINT_BYTES, windPointBytes.begin() + static_cast<std::ptrdiff_t>(size_t(first) * WIND_POINT_BYTES));
    for (uint32_t k = 0; k < count; k++) pointMoved[oldFirst + k] = first + k;
    if (packed.hasLoad) std::copy_n(packed.load.begin() + static_cast<std::ptrdiff_t>(size_t(oldFirst) * 3), size_t(count) * 3, load.begin() + static_cast<std::ptrdiff_t>(size_t(first) * 3));
    first += count;
  }
  packed.tubeBytes = std::move(tubeBytes);
  packed.pointBytes = std::move(pointBytes);
  packed.windTubeBytes = std::move(windTubeBytes);
  packed.windPointBytes = std::move(windPointBytes);
  for (uint32_t& point : packed.pointIndexOf)
    if (point != NO_POINT) point = pointMoved[point];
  if (packed.hasLoad) packed.load = std::move(load);
  packed.tubeCount = tubeCount;
  packed.pointCount = pointCount;
}

VerdantTubeSet WriteTubes(BlockWriter& block, const PackedTubes& packed, const TubeSet& tint, bool growth) {
  VerdantTubeSet out{};
  if (packed.hasLoad) {
    out.loadOffset = block.list(packed.load);
    out.loadOffsetMax = block.add(packed.loadMax);
  }
  if (growth) {
    VerdantTubeGrowth written{};
    if (packed.hasOcclusionKeys) written.aoKeys = block.list(packed.occlusionKeys);
    if (!packed.shedLobeBytes.empty()) written.shedLobes = block.list(packed.shedLobeBytes);
    written.age = packed.age;
    written.timeMax = packed.timeMax;
    written.radiusMax = packed.growthRadiusMax;
    written.tubes = block.list(packed.growthTubeBytes);
    written.points = block.list(packed.growthPointBytes);
    out.growth = block.add(written);
  }
  out.tubeCount = packed.tubeCount;
  out.pointCount = packed.pointCount;
  out.tubes = block.list(packed.tubeBytes);
  out.points = block.list(packed.pointBytes);
  Fill(out.positionMin, packed.positionMin);
  Fill(out.positionRange, packed.range);
  out.radiusMax = packed.radiusMax;
  out.junctionSwell = packed.junctionSwell;
  out.rootJunctionSwell = packed.rootJunctionSwell;
  out.barkRidge = packed.barkRidge;
  out.collarWrinkles = packed.collarWrinkles;
  std::vector<double> tintColors;
  for (const Vec3& color : tint.tintColors) tintColors.insert(tintColors.end(), color.begin(), color.end());
  out.tintColors = block.list(tintColors);
  out.tintColors.count /= 3;
  if (tint.dieDown) out.dieDown = block.add(*tint.dieDown);
  out.crossSection = {tint.ribCount, tint.ribDepth, tint.padWidth, tint.padThickness, tint.padRadius, tint.buttressCount, tint.buttressReach, tint.cornerRounding, {tint.cornerRoundRadius[0], tint.cornerRoundRadius[1]}, tint.fluteCount, tint.fluteDepth, tint.fluteTwist, tint.lumpDepth, tint.lumpLength, packed.lobeMax, {tint.oldWoodOnset, tint.oldWoodFull}};
  return out;
}

VerdantBladeShape WriteBladeShape(const OrganSet& organSet) {
  const Params& leafSettings = organSet.blade;
  VerdantBladeShape out{};
  out.peakPow = organSet.derived.peakPow;
  out.vFoldRad = organSet.derived.vFoldAngle;
  out.normalBias = leafSettings.normalBias;
  out.sag = LaminaSag(leafSettings);
  out.apexShape = leafSettings.laminaApexShape;
  out.baseShape = leafSettings.laminaBaseShape;
  out.falcate = leafSettings.laminaFalcate;
  out.lobes = leafSettings.lobing == Lobing::Palmate ? 0 : js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0)));
  out.lobeDepth = leafSettings.marginLobeDepth;
  out.serration = leafSettings.marginSerration;
  out.teeth = !IsNull(leafSettings.marginTeeth) ? js::Max(1, leafSettings.marginTeeth) : 10;
  out.ruffleRad = RuffleRad(leafSettings);
  out.bullate = Clamp(leafSettings.bladeBullate, 0, 1);
  out.bullaeAlong = Clamp(leafSettings.bullaeAlong, 2, 30);
  out.bullaeAcross = Clamp(leafSettings.bullaeAcross, 1, 5);
  out.bendDeg = js::OrElse(leafSettings.laminaBendDeg, 0);
  out.variegation = leafSettings.variegation;
  Fill(out.variegationColor, {organSet.derived.variegationColor[0], organSet.derived.variegationColor[1], organSet.derived.variegationColor[2]});
  out.coil = organSet.initialCoil;
  out.gravity = organSet.scene.gravityScale;
  Fill(out.gravityDir, organSet.scene.gravityDirection);
  Fill(out.up, organSet.scene.upAxis);
  out.floor = organSet.scene.floor;
  out.thickness = js::Max(0, js::OrElse(leafSettings.laminaThickness, 0)) > 0.002 ? js::Max(0, leafSettings.laminaThickness) : 0;
  Fill(out.abaxialColor, {organSet.derived.abaxialColor[0], organSet.derived.abaxialColor[1], organSet.derived.abaxialColor[2]});
  return out;
}
} // namespace

CompactRow CompactInstanceRow(const float* row, const LeafTone* tone) {
  CompactRow compact{{row[0], row[1], row[2]}, row[16], row[19], row[21], row[15], {}};
  EncodeOwnBytes(row, compact.record.data(), tone);
  return compact;
}

namespace {
// a gone row's times (of a year: the seasons) in 16 bits over this span; 0 always, 65535 never
constexpr double GONE_TIME_LOW = -0.5, GONE_TIME_SPAN = 3, GONE_TIME_STEPS = 65533;
template <class T>
T RunValue(const std::vector<std::pair<uint32_t, T>>& runs, size_t j) {
  auto after = std::upper_bound(runs.begin(), runs.end(), j, [](size_t index, const std::pair<uint32_t, T>& run) { return index < run.first; });
  return after == runs.begin() ? T{} : std::prev(after)->second;
}
template <class T>
void AddRun(std::vector<std::pair<uint32_t, T>>& runs, size_t j, T value) {
  if (runs.empty() || !(runs.back().second == value || (std::isnan(runs.back().second) && std::isnan(value)))) runs.emplace_back(uint32_t(j), value);
}
} // namespace

void GoneRows::add(const float* row, const float* times, const std::array<float, 2>& lifespan, const LeafTone* tone) {
  const size_t j = rows.size();
  Room(rows, 1);
  Row& kept = rows.emplace_back();
  EncodeOwnBytes(row, kept.record.data(), tone);
  for (size_t k = 0; k < 3; k++) {
    const auto code = static_cast<uint16_t>(Unorm(row[k], boxMin[k], boxSpan[k], 65535));
    std::memcpy(kept.record.data() + k * 2, &code, sizeof code);
  }
  kept.sway = row[19];
  kept.phase = row[21];
  AddRun(colors, j, row[16]);
  AddRun(normalUps, j, row[15]);
  Room(timeline, 4);
  for (size_t k = 0; k < 4; k++) {
    const int timeKind = TimeKind(times[k]);
    timeline.push_back(static_cast<uint16_t>(timeKind == 0 ? 0 : timeKind == 255 ? 65535
                                                                                 : 1 + Unorm(times[k], GONE_TIME_LOW, GONE_TIME_SPAN, GONE_TIME_STEPS)));
  }
  // (the codes PackPlant gives a life over the plant's age)
  Room(life, 2);
  life.push_back(static_cast<uint16_t>(js::Min(65534, Unorm(lifespan[0], 0, age, 65534, -1))));
  life.push_back(static_cast<uint16_t>(std::isfinite(lifespan[1]) ? js::Min(65534, Unorm(lifespan[1], 0, age, 65534, 1)) : 65535));
}
std::array<float, 3> GoneRows::position(size_t j) const {
  std::array<float, 3> position{};
  for (size_t k = 0; k < 3; k++) {
    uint16_t code = 0;
    std::memcpy(&code, rows[j].record.data() + k * 2, sizeof code);
    position[k] = static_cast<float>(boxMin[k] + code / 65535.0 * boxSpan[k]);
  }
  return position;
}
float GoneRows::color(size_t j) const { return RunValue(colors, j); }
float GoneRows::normalUp(size_t j) const { return RunValue(normalUps, j); }
float GoneRows::time(size_t j, size_t k) const {
  const uint16_t code = timeline[j * 4 + k];
  return static_cast<float>(code == 0 ? ALWAYS_AT : code == 65535 ? NEVER_AT
                                                                  : GONE_TIME_LOW + (code - 1) / GONE_TIME_STEPS * GONE_TIME_SPAN);
}
void GoneRows::release() {
  std::vector<Row>().swap(rows);
  std::vector<uint16_t>().swap(timeline);
  std::vector<uint16_t>().swap(life);
  colors = {};
  normalUps = {};
}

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
VerdantBladeOrganSet PackBlade(BlockWriter& block, const OrganSet& organSet, const std::vector<const Organ*>& organs) {
  const size_t organCount = organs.size();
  std::vector<float> rows(organCount * ORGAN_STRIDE, 0.0f);
  for (size_t i = 0; i < organCount; i++) BladeRow(*organs[i], rows.data() + i * ORGAN_STRIDE);
  VerdantBladeOrganSet out{};
  out.rows = static_cast<uint32_t>(organSet.rows);
  out.cols = static_cast<uint32_t>(organSet.columns);
  out.years = organSet.years;
  out.blade = WriteBladeShape(organSet);
  if (!organSet.blade.petioleColor.null && organSet.blade.petioleColor.n > 0) out.blade.petioleColor = block.add(HexRgb(organSet.blade.petioleColor.view()));
  out.organCount = static_cast<uint32_t>(organCount);
  out.organs = block.list(rows);
  return out;
}
VerdantFrondOrganSet PackFrond(BlockWriter& block, const OrganSet& organSet, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout) {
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
  VerdantFrondOrganSet out{};
  out.years = organSet.years;
  out.blade = WriteBladeShape(organSet);
  VerdantFrondShape& frond = out.frond;
  frond.pairs = pairs;
  frond.bipinnate = static_cast<uint8_t>(compoundOrder >= 2);
  frond.subPairs = js::Max(1, js::Round(leafSettings.subPinnaePairs));
  frond.terminal = static_cast<uint8_t>(leafSettings.pinnaTerminal);
  frond.pinnaLength = leafSettings.pinnaLengthFrac > 0 ? leafSettings.pinnaLengthFrac : (compoundOrder >= 2 ? 0.30 : 0.24);
  frond.pinnaExp = PinnaExponent(leafSettings);
  frond.angleDeg = leafSettings.pinnaAngleDeg;
  frond.apexSweepDeg = leafSettings.pinnaApexSweepDeg;
  frond.droopDeg = leafSettings.pinnaDroopDeg;
  frond.circinateCoil = leafSettings.circinateCoil;
  frond.rachisRadius = leafSettings.rachisRadiusFrac;
  frond.rachisTip = Clamp(leafSettings.rachisTipRatio, 0, 1);
  frond.rachillaRadius = compoundOrder >= 2 ? js::Max(0, leafSettings.rachillaRadiusFrac) : 0;
  frond.aspect = leafSettings.laminaAspect;
  frond.stipe = stipe;
  frond.segments = segmentCount;
  frond.stipeEnd = stipeEnd;
  Fill(frond.stipeColor, {organSet.derived.stipeColor[0], organSet.derived.stipeColor[1], organSet.derived.stipeColor[2]});
  std::vector<VerdantFrondBlade> blades;
  blades.reserve(layout.size());
  for (const auto& blade : layout) blades.push_back({blade[0], blade[1], blade[2], blade[3], blade[4], blade[5]});
  out.blades = block.list(blades);
  out.organCount = static_cast<uint32_t>(organCount);
  out.organs = block.list(rows);
  out.drawCount = static_cast<uint32_t>(drawsPerOrgan);
  out.draws = block.list(draws);
  return out;
}
VerdantMeshStream WriteMesh(BlockWriter& block, const MeshBuffer& mesh) { return WriteStream(block, ToStream(mesh)); }

namespace {

std::vector<const Organ*> All(const OrganSet& organSet) {
  std::vector<const Organ*> organs;
  organs.reserve(organSet.organs.size());
  for (const Organ& organ : organSet.organs) organs.push_back(&organ);
  return organs;
}
// (pointIndexOf: each of the grower's tube points' index in the output's, as an instance's
// attach point is turned into; a stalk's is turned the same way before its form is written)
VerdantList PackOrgans(BlockWriter& block, const Grower& grower, const std::vector<uint32_t>& pointIndexOf) {
  const VerdantList sets = block.records<VerdantOrganSet>(grower.bladeOrgans.size());
  for (size_t i = 0; i < grower.bladeOrgans.size(); i++) {
    std::optional<OrganSet> attached;
    if (std::ranges::any_of(grower.bladeOrgans[i]->organs, [](const Organ& organ) { return organ.attachPoint >= 0; })) {
      attached = *grower.bladeOrgans[i];
      for (Organ& organ : attached->organs)
        if (organ.attachPoint >= 0) {
          const auto point = static_cast<size_t>(organ.attachPoint);
          organ.attachPoint = point < pointIndexOf.size() && pointIndexOf[point] != NO_POINT ? static_cast<double>(pointIndexOf[point]) : -1;
        }
    }
    const OrganSet& organSet = attached ? *attached : *grower.bladeOrgans[i];
    const bool hasLives = std::ranges::any_of(organSet.organs, [](const Organ& organ) { return organ.life.has_value(); });
    VerdantOrganSet tagged{};
    if (organSet.kind == OrganKind::Tendril || organSet.kind == OrganKind::Stolon || organSet.kind == OrganKind::Stalk || hasLives || (organSet.kind == OrganKind::Blade && !organSet.gpu) || organSet.anchor || organSet.axis) {
      VerdantRecordedOrganSet recorded{};
      recorded.material = static_cast<uint8_t>(organSet.kind == OrganKind::Stalk ? VerdantOrganMaterialReproductive : VerdantOrganMaterialLeaves);
      recorded.years = organSet.years;
      std::vector<uint8_t> bytes;
      WriteOrganSet(organSet, bytes);
      recorded.form = block.list(bytes);
      tagged = {VerdantOrganSetKindRecordedOrganSet, block.add(recorded)};
    } else if (organSet.kind == OrganKind::Frond) {
      tagged = {VerdantOrganSetKindFrondOrganSet, block.add(PackFrond(block, organSet, All(organSet), organSet.layout))};
    } else if (organSet.kind == OrganKind::Linear) {
      VerdantLinearOrganSet linear{};
      linear.material = static_cast<uint8_t>(organSet.reproductive ? VerdantOrganMaterialReproductive : VerdantOrganMaterialLeaves);
      linear.years = organSet.years;
      linear.mesh = WriteStream(block, ToStream(organSet.mesh));
      linear.rate = block.floats(organSet.rate);
      tagged = {VerdantOrganSetKindLinearOrganSet, block.add(linear)};
    } else {
      tagged = {VerdantOrganSetKindBladeOrganSet, block.add(PackBlade(block, organSet, All(organSet)))};
    }
    block.putAt(sets.offset, i, tagged);
  }
  return sets;
}

// The bark's maps in PlantMaterials.images: the pattern's and the old bark's (NO_IMAGE: none)
struct BarkImages {
  static constexpr uint32_t NO_IMAGE = UINT32_MAX;
  uint32_t normal = NO_IMAGE, detail = NO_IMAGE, oldNormal = NO_IMAGE, oldDetail = NO_IMAGE;
};
VerdantBarkTexture BarkTextureOf(uint32_t normal, uint32_t detail, double scale) {
  VerdantBarkTexture out{};
  out.normal = normal;
  out.detail = detail;
  out.tileM[0] = BARK_TILE_ACROSS * scale;
  out.tileM[1] = BARK_TILE_ALONG * scale;
  return out;
}

// A patterned surface's glTF maps (PlantMaterials.images; NO_IMAGE: none): the base colour's,
// the roughness's (over roughnessFactor), the relief's, the clear coat's, and the
// transmission's (its factor times transmissionScale).
struct SurfaceImages {
  static constexpr uint32_t NO_IMAGE = UINT32_MAX;
  uint32_t baseColor = NO_IMAGE, roughness = NO_IMAGE, normal = NO_IMAGE, coat = NO_IMAGE, transmission = NO_IMAGE;
  double roughnessFactor = 0, transmissionScale = 1;
};
// How the reference viewer draws the bark (BarkExtras): the pattern from this share of its size
// in a stem's radius, full from this; the old bark's band (of its radius) and its raggedness, a
// noise with features its size over this; the young bark's band; moss's and lichen's grain
constexpr double PATTERN_FROM_RADIUS = 0.2, PATTERN_FULL_RADIUS = 0.8, OLD_BARK_BAND_FROM = 0.85, OLD_BARK_BAND_TO = 1.15, OLD_BARK_RAGGED = 0.3, OLD_BARK_RAGGED_SIZE = 1 / 0.6;
constexpr double MOSS_SHOOT_M = 0.0015, LICHEN_AREOLE_M = 0.0012;
// moss cushions a few cm across on old wood; lichen crusts smaller, on twigs too: the stem
// radius each covers fully from, and its patches' size (m)
constexpr double MOSS_FULL_FROM_RADIUS_M = 0.015, MOSS_PATCH_M = 0.04, LICHEN_FULL_FROM_RADIUS_M = 0.004, LICHEN_PATCH_M = 0.02;
// a bark shape as the output has it: the controls, and the measures of the pattern drawn
VerdantBarkShape BarkShapeRecord(const BarkShape& controls, const BarkShape& drawn) {
  VerdantBarkShape shape{};
  shape.twistDeg = controls.twistDeg;
  shape.ridgeInterlace01 = controls.interlace;
  shape.ridgeBreak01 = controls.ridgeBreak;
  shape.furrowToRidgeRatio = controls.furrowToRidge;
  shape.ridgeFlat01 = controls.ridgeFlat;
  shape.plateAspectRatio = controls.plateAspect;
  shape.crackDepth01 = controls.crackDepth;
  shape.lenticelLengthRatio = controls.lenticelLength;
  shape.lenticelSpacingRatio = controls.lenticelSpacing;
  shape.peelCurl01 = controls.peelCurl;
  shape.peelShare01 = controls.peelShare;
  shape.irregularity01 = controls.irregularity;
  shape.crackSpacingRatio = controls.crackSpacing;
  const BarkMeasures measures = BarkMeasuresOf(drawn);
  VerdantBarkMeasures& out = shape.measures;
  out.unitWidthRatio = measures.unitWidth;
  out.unitLengthRatio = measures.unitLength;
  out.blockWidthRatio = measures.blockWidth;
  out.blockLengthRatio = measures.blockLength;
  out.crossCrackDepth01 = measures.crossCrackDepth;
  out.crossCrackHalfWidthRatio = measures.crossCrackHalfWidth;
  out.fissureSpacingRatio = measures.fissureSpacing;
  out.fissureLengthRatio = measures.fissureLength;
  out.fissureDepth01 = measures.fissureDepth;
  out.lensWidthRatio = measures.lensWidth;
  out.lensLengthRatio = measures.lensLength;
  out.layerCount = measures.layerCount;
  out.flakeLift01 = measures.flakeLift;
  out.strandWidthRatio = measures.strandWidth;
  out.heightSpread01 = measures.heightSpread;
  out.toneSpread01 = measures.toneSpread;
  out.lenticelShare01 = measures.lenticelShare;
  out.smallLenticelRatio = measures.smallLenticel;
  out.smallLenticelShare01 = measures.smallLenticelShare;
  out.shedShare01 = measures.shedShare;
  out.curlReach01 = measures.curlReach;
  out.ringScarWidthRatio = measures.ringScarWidth;
  out.parastichyLeanRatio = measures.parastichyLean;
  out.weatheringWidthRatio = measures.weatheringWidth;
  out.weatheringLengthRatio = measures.weatheringLength;
  return shape;
}
// bark: the wood's, its pattern written as extras.bark, its maps barkImages; veins: the vein
// texture (images[0]) its normal map and its transmission's; surface: a patterned surface's maps;
// hairTint: the sheen's colour (silvery when none)
Vec3 SilveryHairs() { return LinRgb(0.86, 0.88, 0.82); }
VerdantMaterial Material(BlockWriter& block, VerdantMaterialName name, double roughness, bool doubleSided, double transmission, const Vec3& transmissionColor, double hairs = 0,
                         double bloom = 0, double gloss = 0, const Params* bark = nullptr, bool veins = false, const BarkImages& barkImages = {},
                         const SurfaceImages& surface = {}, const Vec3* hairTint = nullptr) {
  constexpr uint32_t NO_IMAGE = SurfaceImages::NO_IMAGE;
  const double transmissionFactor = Clamp(js::OrElse(transmission, 0) * (surface.transmission != NO_IMAGE ? surface.transmissionScale : 1), 0, 1),
               hairFactor = Clamp(js::OrElse(hairs, 0), 0, 1), bloomFactor = Clamp(js::OrElse(bloom, 0), 0, 1), glossFactor = Clamp(js::OrElse(gloss, 0), 0, 1);
  const bool aged = bark != nullptr && bark->oldBarkFromRadius > 0;
  const bool young = bark != nullptr && bark->youngBarkToRadius > 0;
  const bool mossy = bark != nullptr && bark->mossCover > 0, lichened = bark != nullptr && bark->lichenCover > 0;
  const bool patterned = bark != nullptr && (bark->barkPattern != BarkPattern::Smooth || aged || young || mossy || lichened);
  VerdantMaterial out{};
  out.name = static_cast<uint8_t>(name);
  Fill(out.pbrMetallicRoughness.baseColorFactor, {1, 1, 1, 1});
  out.pbrMetallicRoughness.metallicFactor = 0;
  out.pbrMetallicRoughness.roughnessFactor = Clamp(roughness, 0, 1);
  out.doubleSided = static_cast<uint8_t>(doubleSided);
  out.alphaMode = VerdantAlphaModeOPAQUE;
  if (surface.baseColor != NO_IMAGE) out.pbrMetallicRoughness.baseColorTexture = block.add(VerdantTextureInfo{surface.baseColor});
  if (surface.roughness != NO_IMAGE) {
    out.pbrMetallicRoughness.roughnessFactor = surface.roughnessFactor;
    out.pbrMetallicRoughness.metallicRoughnessTexture = block.add(VerdantTextureInfo{surface.roughness});
  }
  if (surface.normal != NO_IMAGE) {
    VerdantNormalTextureInfo normal{};
    normal.index = surface.normal;
    normal.scale = 1;
    out.normalTexture = block.add(normal);
  }
  if (veins) {
    VerdantNormalTextureInfo normal{};
    normal.index = 0;
    normal.scale = 1;
    out.normalTexture = block.add(normal);
  }
  if (barkImages.normal != BarkImages::NO_IMAGE) {
    VerdantNormalTextureInfo normal{};
    normal.index = barkImages.normal;
    normal.scale = Clamp(bark->barkRelief, 0, 1);
    out.normalTexture = block.add(normal);
    VerdantOcclusionTextureInfo occlusion{};
    occlusion.index = barkImages.detail;
    occlusion.strength = Clamp(bark->barkRelief, 0, 1);
    out.occlusionTexture = block.add(occlusion);
  }
  if (patterned) {
    VerdantMaterialExtras extras{};
    VerdantBarkExtras& written = extras.bark;
    written.pattern = static_cast<uint8_t>(bark->barkPattern);
    written.scaleM = Clamp(bark->barkPatternScale, 0.002, 0.5);
    written.relief01 = Clamp(bark->barkRelief, 0, 1);
    if (barkImages.normal != BarkImages::NO_IMAGE) written.texture = block.add(BarkTextureOf(barkImages.normal, barkImages.detail, written.scaleM));
    Fill(written.secondaryColor, HexRgb(bark->barkSecondaryColor.view()));
    written.shape = BarkShapeRecord(BarkControlsOf(*bark, false), BarkShapeOf(*bark, bark->barkPattern));
    Fill(written.color, HexRgb(bark->barkColor.view()));
    Fill(written.deadColor, HexRgb(bark->deadBarkColor.view()));
    written.furrowDepthM = BARK_DEPTH * written.scaleM * written.relief01;
    written.patternFromRadiusRatio = PATTERN_FROM_RADIUS;
    written.patternFullRadiusRatio = PATTERN_FULL_RADIUS;
    written.seed = BarkSeed(*bark);
    if (!bark->barkOuterColor.null && bark->barkOuterColor.n > 0) {
      VerdantOuterBark outer{};
      Fill(outer.color, HexRgb(bark->barkOuterColor.view()));
      written.outer = block.add(outer);
    }
    if (aged) {
      VerdantOldBark old{};
      old.pattern = static_cast<uint8_t>(bark->oldBarkPattern);
      old.fromRadiusM = Clamp(bark->oldBarkFromRadius, 0, 1);
      Fill(old.color, HexRgb(bark->oldBarkColor.view()));
      if (barkImages.oldNormal != BarkImages::NO_IMAGE) old.texture = block.add(BarkTextureOf(barkImages.oldNormal, barkImages.oldDetail, written.scaleM));
      old.shape = BarkShapeRecord(BarkControlsOf(*bark, true), BarkShapeOf(*bark, bark->oldBarkPattern, true));
      old.bandFromRatio = OLD_BARK_BAND_FROM;
      old.bandToRatio = OLD_BARK_BAND_TO;
      old.bandRaggedRatio = OLD_BARK_RAGGED;
      old.bandRaggedSizeRatio = OLD_BARK_RAGGED_SIZE;
      written.old = block.add(old);
    }
    if (young) {
      VerdantYoungBark youngBark{};
      youngBark.toRadiusM = Clamp(bark->youngBarkToRadius, 0, 0.2);
      Fill(youngBark.color, HexRgb(bark->youngBarkColor.view()));
      youngBark.bandFromRatio = YOUNG_BARK_BAND_FROM;
      youngBark.bandToRatio = YOUNG_BARK_BAND_TO;
      written.young = block.add(youngBark);
    }
    auto epiphyte = [&](double cover, std::string_view color, double upward, double shade, double fullFromRadius, double patch, double furrowToRidge, double halfHeight, double patchiness,
                        double detail) {
      VerdantBarkEpiphyte layer{};
      Fill(layer.color, HexRgb(color));
      layer.cover01 = Clamp(cover, 0, 1);
      layer.upward01 = Clamp(upward, 0, 1);
      layer.shade01 = Clamp(shade, 0, 1);
      layer.fullFromRadiusM = fullFromRadius;
      layer.patchM = patch;
      layer.furrowToRidgeRatio = Clamp(furrowToRidge, 0, 6);
      layer.halfHeightM = Clamp(halfHeight, 0, 30);
      layer.patchiness01 = Clamp(patchiness, 0, 1);
      layer.detailM = detail;
      return block.add(layer);
    };
    if (mossy)
      written.moss = epiphyte(bark->mossCover, bark->mossColor.view(), bark->mossUpward, bark->mossShade, MOSS_FULL_FROM_RADIUS_M, MOSS_PATCH_M, bark->mossFurrowToRidge, bark->mossHalfHeight,
                              bark->mossPatchiness, MOSS_SHOOT_M);
    if (lichened)
      written.lichen = epiphyte(bark->lichenCover, bark->lichenColor.view(), bark->lichenUpward, bark->lichenShade, LICHEN_FULL_FROM_RADIUS_M, LICHEN_PATCH_M, bark->lichenFurrowToRidge,
                                bark->lichenHalfHeight, bark->lichenPatchiness, LICHEN_AREOLE_M);
    out.extras = block.add(extras);
  }
  if (transmissionFactor <= 0 && hairFactor <= 0 && bloomFactor <= 0 && glossFactor <= 0) return out;
  VerdantMaterialExtensions extensions{};
  if (transmissionFactor > 0) {
    VerdantDiffuseTransmission diffuse{};
    diffuse.diffuseTransmissionFactor = transmissionFactor;
    Fill(diffuse.diffuseTransmissionColorFactor, transmissionColor);
    if (veins) diffuse.diffuseTransmissionTexture = block.add(VerdantTextureInfo{0});
    if (surface.transmission != NO_IMAGE) diffuse.diffuseTransmissionTexture = block.add(VerdantTextureInfo{surface.transmission});
    extensions.KHR_materials_diffuse_transmission = block.add(diffuse);
  }
  if (hairFactor > 0 || bloomFactor > 0) {
    const Vec3 hairColor = hairTint ? *hairTint : SilveryHairs(), bloomColor = LinRgb(0.72, 0.80, 0.88);
    VerdantSheen sheen{};
    for (size_t k = 0; k < 3; k++) sheen.sheenColorFactor[k] = Clamp(hairColor[k] * hairFactor + bloomColor[k] * bloomFactor * (1 - 0.5 * hairFactor), 0, 1);
    sheen.sheenRoughnessFactor = (hairFactor * 0.55 + bloomFactor * 0.35) / (hairFactor + bloomFactor);
    extensions.KHR_materials_sheen = block.add(sheen);
  }
  if (glossFactor > 0) {
    VerdantClearcoat coat{glossFactor, Mix(0.3, 0.06, glossFactor)};
    if (surface.coat != NO_IMAGE) coat.clearcoatTexture = block.add(VerdantTextureInfo{surface.coat});
    extensions.KHR_materials_clearcoat = block.add(coat);
  }
  out.extensions = block.add(extensions);
  return out;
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
  template <class Real>
  void organ(const Real* times) {
    add(times[0], times[1]);
    add(times[2], times[3]);
  }
  template <class Real>
  void fruit(const Real* times) {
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
// A leaf passes light of much the colour it reflects: unless given, its transmittance is its
// albedo at the season (as its colour keys give it; only the leaves that fall turn) times
// leafTransmittanceRatio (a red maple glows red against the sun, an autumn crown orange)
Vec3 LeafTransmittance(const Params& config) {
  if (!config.leafTransmittance.null && config.leafTransmittance.n > 0) return HexRgb(config.leafTransmittance.view());
  const std::array<double, 4> seasonKeys = LeafSeasonKeys(config);
  const auto ramp = [](double from, double to, double x) { return to > from ? Clamp((x - from) / (to - from), 0, 1) : (x >= from ? 1.0 : 0.0); };
  const Vec3 summer = HexRgb(config.leafSummerColor.view()), fall = vector3::Lerp(summer, HexRgb(config.leafAutumnColor.view()), config.abscission);
  const Vec3 leaf = config.season < seasonKeys[2] ? vector3::Lerp(HexRgb(config.leafSpringColor.view()), summer, ramp(seasonKeys[0], seasonKeys[1], config.season))
                                                  : vector3::Lerp(summer, fall, ramp(seasonKeys[2], seasonKeys[3], config.season));
  const double ratio = Clamp(js::OrElse(config.leafTransmittanceRatio, 0), 0, 1);
  return {leaf[0] * ratio, leaf[1] * ratio, leaf[2] * ratio};
}
// glTF's diffuse transmission: its factor the greatest channel, its colour the channels over that
struct Transmission {
  double factor = 0;
  Vec3 color{0, 0, 0};
};
Transmission TransmissionOf(const Vec3& transmittance) {
  const double greatest = js::Max(transmittance[0], js::Max(transmittance[1], transmittance[2]));
  if (!(greatest > 0)) return {};
  return {Clamp(greatest, 0, 1), {transmittance[0] / greatest, transmittance[1] / greatest, transmittance[2] / greatest}};
}
VerdantPlantMaterials Materials(BlockWriter& block, const Params& config) {
  VerdantPlantMaterials out{};
  // the images (HostOptions.bakeSurfaceImages; else none): the leaves' veins, then the bark's
  // maps, then the old bark's (its own pattern's or shape's)
  const bool bake = config.bakeSurfaceImages;
  std::vector<const std::vector<uint8_t>*> pixels;
  std::vector<std::array<uint32_t, 2>> sizes;
  std::vector<bool> repeats;
  const LeafVeinTexture veins = bake ? LeafVeins(config) : LeafVeinTexture{};
  if (veins.width > 0) {
    pixels.push_back(&veins.pixels);
    sizes.push_back({veins.width, veins.height});
    repeats.push_back(false);
  }
  const auto undersideImage = static_cast<uint32_t>(pixels.size());
  if (!veins.undersidePixels.empty()) {
    pixels.push_back(&veins.undersidePixels);
    sizes.push_back({veins.width, veins.height});
    repeats.push_back(false);
  }
  const bool aged = config.oldBarkFromRadius > 0;
  static const BarkTexture NO_MAPS;
  const BarkShape barkShape = BarkShapeOf(config, config.barkPattern), oldShape = BarkShapeOf(config, config.oldBarkPattern, true);
  const BarkTexture& barkMaps = bake ? BarkMaps(barkShape) : NO_MAPS;
  const BarkTexture& oldMaps = bake && aged && !(oldShape == barkShape) ? BarkMaps(oldShape) : NO_MAPS;
  BarkImages barkImages;
  auto addMaps = [&](const BarkTexture& maps, uint32_t& normal, uint32_t& detail) {
    if (maps.width == 0) return;
    normal = static_cast<uint32_t>(pixels.size());
    detail = normal + 1;
    for (const std::vector<uint8_t>* image : {&maps.normal, &maps.detail}) {
      pixels.push_back(image);
      sizes.push_back({maps.width, maps.height});
      repeats.push_back(true);
    }
  };
  addMaps(barkMaps, barkImages.normal, barkImages.detail);
  if (oldMaps.width > 0)
    addMaps(oldMaps, barkImages.oldNormal, barkImages.oldDetail);
  else if (bake && aged && config.oldBarkPattern != BarkPattern::Smooth) {
    barkImages.oldNormal = barkImages.normal;
    barkImages.oldDetail = barkImages.detail;
  }
  out.wood = Material(block, VerdantMaterialNameWood, config.woodRoughness, false, 0, {0, 0, 0}, 0, 0, 0, &config, false, barkImages);
  Transmission leaf = TransmissionOf(LeafTransmittance(config));
  if (config.leafCards) {
    // (no veins: a card passes the blade's share as a whole)
    VerdantMaterial cards = Material(block, VerdantMaterialNameLeaves, config.leafRoughness, config.leafTwoSided, leaf.factor, leaf.color, config.leafPubescence, config.leafGlaucousness,
                                     config.leafCuticleGloss);
    cards.alphaMode = VerdantAlphaModeMASK;
    cards.alphaCutoff = block.add(LEAF_CARD_ALPHA_CUTOFF);
    out.leafCards = block.add(cards);
  }
  // (the veins hold back some light: the lamina passes the more, so the blade passes the given share)
  if (veins.width > 0 && leaf.factor > 0) leaf.factor = js::Min(1, leaf.factor / js::Max(0.05, veins.meanPassed));
  out.leaves = Material(block, VerdantMaterialNameLeaves, config.leafRoughness, config.leafTwoSided, leaf.factor, leaf.color, config.leafPubescence, config.leafGlaucousness,
                        config.leafCuticleGloss, nullptr, veins.width > 0);
  const LeafVenationLayout venation = LeafVenationOf(config);
  if (config.leafVenation != LeafVenation::None) {
    VerdantLeafVenation written{};
    written.kind = static_cast<uint8_t>(config.leafVenation);
    written.laminaAspectRatio = venation.aspect;
    written.laminaPeakPos01 = venation.peak;
    written.veinCount = venation.pairs;
    written.secondaryAngleDeg = venation.angleDeg;
    written.relief01 = venation.relief;
    written.shade01 = venation.shade;
    written.net01 = venation.net;
    written.grooveDepthRatio = venation.grooveDepth;
    written.midribHalfWidthRatio = venation.midribWidth;
    written.midribTipRatio = venation.midribTip;
    written.parallelMidribRatio = venation.parallelMidrib;
    written.secondaryHalfWidthRatio = venation.secondaryWidth;
    written.secondaryMarginRatio = venation.secondaryMargin;
    written.parallelHalfWidthRatio = venation.parallelWidth;
    written.netHalfWidthRatio = venation.netWidth;
    written.midribShade01 = venation.midribShade;
    written.secondaryShade01 = venation.secondaryShade;
    written.netShade01 = venation.netShade;
    written.secondaryFrom01 = venation.secondaryStart;
    written.secondarySpan01 = venation.secondarySpan;
    written.secondaryStagger01 = venation.secondaryStagger;
    written.secondaryJitter01 = venation.secondaryJitter;
    written.secondaryArch = venation.secondaryArch;
    written.secondaryFadeFrom01 = venation.secondaryFadeFrom;
    written.secondaryFadeTo01 = venation.secondaryFadeTo;
    written.forkFrom01 = venation.forkStart;
    written.forkSpan01 = venation.forkSpan;
    written.areoleSizeRatio = venation.areoleSize;
    written.crossVeinletShare01 = venation.crossVeinletShare;
    written.meanLightPassed01 = venation.meanPassed;
    written.seed = venation.seed;
    out.leaves.venation = block.add(written);
  }
  // then the fruit skin's pattern and relief, then the petals'
  auto addImage = [&](const std::vector<uint8_t>& image, uint32_t width, uint32_t height, bool repeat) {
    pixels.push_back(&image);
    sizes.push_back({width, height});
    repeats.push_back(repeat);
    return static_cast<uint32_t>(pixels.size() - 1);
  };
  const Transmission reproductive = TransmissionOf(HexRgb(config.reproTransmittance.view()));
  const bool tinted = !config.reproHairColor.null && config.reproHairColor.n > 0;
  const Vec3 reproHairs = tinted ? HexRgb(config.reproHairColor.view()) : SilveryHairs();
  auto hairs = [&](VerdantMaterial& material, double length, double cover, const Vec3& color) {
    if (!(length > 0) || !(cover > 0)) return;
    VerdantHairs written{};
    written.lengthM = length;
    written.cover01 = Clamp(cover, 0, 1);
    Fill(written.color, color);
    material.hairs = block.add(written);
  };
  auto reproductiveMaterial = [&](VerdantMaterialName name, const SurfaceImages& surface) {
    VerdantMaterial material = Material(block, name, config.reproRoughness, true, reproductive.factor, reproductive.color, config.reproPubescence, config.reproBloom,
                                        config.reproCuticleGloss, nullptr, false, {}, surface, &reproHairs);
    hairs(material, config.reproHairLength, config.reproPubescence, reproHairs);
    return material;
  };
  FruitSkinImages skinImages;
  PetalImage petalImage;
  if (FruitSkinPatterned(config)) {
    static const FruitSkinTexture NO_MAPS;
    const FruitSkinTexture& maps = bake ? FruitSkinMaps(config) : NO_MAPS;
    VerdantFruitSkin skin{};
    skin.blush01 = Clamp(config.fruitBlush, 0, 1);
    Fill(skin.blushColor, HexRgb(config.fruitBlushColor.view()));
    skin.blushStreaks01 = Clamp(config.fruitBlushStreaks, 0, 1);
    const Lighting lighting = LightingOf(config);
    Fill(skin.blushToward, LightToward({0, 0, 0}, lighting.sun, lighting.samples));
    skin.stripeContrast01 = Clamp(config.fruitStripeContrast, 0, 1);
    Fill(skin.russetColor, HexRgb(config.fruitRussetColor.view()));
    Fill(skin.lenticelColor, HexRgb(config.fruitLenticelColor.view()));
    Fill(skin.nettingColor, HexRgb(config.fruitNettingColor.view()));
    Fill(skin.skinColor, HexRgb(config.fruitMatureColor.view()));
    const FruitSkinLayout layout = FruitSkinLayoutOf(config);
    skin.skinLengthM = layout.meridian;
    skin.arcM = block.list(layout.arcs);
    skin.girthM = block.list(layout.girths);
    skin.stripeCount = layout.stripes;
    skin.stripeShare01 = layout.stripeShare;
    skin.fineStripesFromCount = layout.fineFrom;
    skin.fineStripesFullCount = layout.fineFull;
    skin.stripeWander01 = layout.stripeWander;
    skin.russet01 = layout.russet;
    skin.russetStalkEnd01 = layout.russetStalkEnd;
    skin.russetStalkBias01 = layout.russetStalkBias;
    skin.lenticelSpacingM = layout.lenticelSpacing;
    skin.lenticelRadiusRatio = layout.lenticelRadius;
    skin.lenticelSizeSpread01 = layout.lenticelSpread;
    skin.lenticelRiseRatio = layout.lenticelRise;
    skin.oilGlandSpacingM = layout.glandSpacing;
    skin.glandPitRadiusRatio = layout.glandRadius;
    skin.glandPitDepthRatio = layout.glandDepth;
    skin.glandDepthSpread01 = layout.glandSpread;
    skin.nettingSpacingM = layout.netSpacing;
    skin.nettingRidgeHalfWidthRatio = layout.netHalfWidth;
    skin.nettingRidgeHeightRatio = layout.netHeight;
    skin.nettingCrossShare01 = layout.netCrossShare;
    skin.nettingCrossSizeRatio = layout.netCrossSize;
    skin.nettingCrossStrength01 = layout.netCrossStrength;
    skin.corkRoughness01 = layout.corkRoughness;
    skin.seed = layout.seed;
    SurfaceImages surface;
    if (bake) {
      if (maps.width > 0) skin.pattern = block.add(addImage(maps.pattern, maps.width, maps.height, true));
      skinImages = FruitSkinGltf(config, maps);
      surface.baseColor = addImage(skinImages.albedo, skinImages.width, skinImages.height, true);
      if (!skinImages.surface.empty()) {
        surface.roughness = surface.coat = addImage(skinImages.surface, skinImages.width, skinImages.height, true);
        surface.roughnessFactor = skinImages.roughnessFactor;
      }
      if (!maps.normal.empty()) {
        surface.normal = addImage(maps.normal, maps.width, maps.height, true);
        skin.normal = block.add(surface.normal);
      }
    }
    skin.material = reproductiveMaterial(VerdantMaterialNameFruitSkin, surface);
    out.fruitSkin = block.add(skin);
  }
  if (PetalsPatterned(config)) {
    VerdantPetalPattern petals{};
    Fill(petals.veinColor, HexRgb(config.petalVeinColor.view()));
    Fill(petals.eyeColor, HexRgb(config.petalEyeColor.view()));
    Fill(petals.spotColor, HexRgb(config.petalSpotColor.view()));
    petals.edgeTranslucency01 = Clamp(config.petalEdgeTranslucency, 0, 1);
    petals.lobeCount = PetalLobes(config);
    const PetalShades shades = PetalColors(config);
    Fill(petals.baseColor, shades.base);
    Fill(petals.tipColor, shades.tip);
    const PetalLayout layout = PetalLayoutOf(config);
    petals.veinCount = layout.veins;
    petals.veinReach01 = layout.veinReach;
    petals.veinFadeFrom01 = layout.veinFadeFrom;
    petals.veinHalfWidth01 = layout.veinHalfWidth;
    petals.veinWaver01 = layout.veinWaver;
    petals.eyeReach01 = layout.eye;
    petals.eyeRounding01 = layout.eyeRounding;
    petals.eyeSoftness01 = layout.eyeSoftness;
    petals.spotCount = layout.spots;
    petals.spotReach01 = layout.spotReach;
    petals.spotFrom01 = layout.spotFrom;
    petals.spotAcrossFrom01 = layout.spotAcrossFrom;
    petals.spotAcrossTo01 = layout.spotAcrossTo;
    petals.spotRadiusRatio = layout.spotRadius;
    petals.marginFrom01 = layout.marginFrom;
    petals.marginTipFrom01 = layout.marginTipFrom;
    petals.widthRatio = layout.widthRatio;
    petals.seed = layout.seed;
    SurfaceImages surface;
    if (bake) {
      const PetalTexture& petalMaps = PetalMaps(config);
      petals.texture = block.add(addImage(petalMaps.pixels, petalMaps.width, petalMaps.height, true));
      petalImage = PetalGltf(config, petalMaps);
      surface.baseColor = surface.transmission = addImage(petalImage.pixels, petalMaps.width, petalMaps.height, true);
      surface.transmissionScale = petalImage.transmissionScale;
    }
    petals.material = reproductiveMaterial(VerdantMaterialNamePetals, surface);
    out.petals = block.add(petals);
  }
  {
    VerdantLeafUnderside underside{};
    if (!veins.undersidePixels.empty()) {
      VerdantNormalTextureInfo texture{};
      texture.index = undersideImage;
      texture.scale = 1;
      underside.texture = block.add(texture);
    }
    const Vec3 sori = HexRgb(config.leafSoriColor.view());
    Fill(underside.soriColor, {sori[0], sori[1], sori[2]});
    Fill(underside.abaxialColor, HexRgb(config.abaxialColor.view()));
    underside.roughness01 = Mix(out.leaves.pbrMetallicRoughness.roughnessFactor, 1, 0.5);
    underside.sori = static_cast<uint8_t>(venation.sori);
    underside.soriSizeRatio = venation.soriSize;
    underside.soriFrom01 = venation.soriFrom;
    underside.soriTo01 = venation.soriTo;
    underside.soriRiseRatio = venation.soriRise;
    underside.soriShade01 = venation.soriShade;
    out.leaves.underside = block.add(underside);
  }
  out.images = block.records<VerdantImage>(pixels.size());
  for (size_t k = 0; k < pixels.size(); k++) {
    VerdantImage image{};
    image.width = sizes[k][0];
    image.height = sizes[k][1];
    image.pixels = block.list(*pixels[k]);
    image.repeat = static_cast<uint8_t>(repeats[k]);
    block.putAt(out.images.offset, k, image);
  }
  out.reproductive = reproductiveMaterial(VerdantMaterialNameReproductive, {});
  hairs(out.leaves, config.leafHairLength, config.leafPubescence, SilveryHairs());
  out.support = Material(block, VerdantMaterialNameSupport, 0.7, false, 0, {0, 0, 0});
  return out;
}

} // namespace

VerdantPlantMaterials WriteMaterials(BlockWriter& block, const Params& config) { return Materials(block, config); }

VerdantSiteVigor WriteSite(BlockWriter& block, const Params& config) {
  const Grower::SiteResponse site = Grower::siteResponse(config);
  VerdantSiteVigor out{};
  out.vigor = site.vigor;
  // the core's SiteLimit but its first value (None) is the output's, in order
  if (site.limitedBy != Grower::SiteLimit::None) out.limitedBy = block.add(static_cast<uint8_t>(static_cast<int>(site.limitedBy) - 1));
  out.dead = static_cast<uint8_t>(site.diebackShare >= 1);
  return out;
}

namespace {

// A substrate's measures, dry (GrowingMedium): its albedo (linear sRGB, converted from the
// Munsell colour of the dry material: soil survey charts for the soils, growers' media
// as sold), the share of it lost saturated (Lobell & Asner 2002: wet soils keep about half
// their visible reflectance; stone wool and perlite, white glass and rock, less), and its
// grains' size across (m)
struct SubstrateMeasures {
  Vec3 dryAlbedo;
  double wetDarkening, grainSize;
};
constexpr std::array<SubstrateMeasures, 8> SUBSTRATES{{
    {{0.21, 0.15, 0.095}, 0.5, 0.003},   // loam, 10YR 5/3: crumbs
    {{0.26, 0.15, 0.085}, 0.5, 0.006},   // clay, 5YR 5/4: clods
    {{0.5, 0.4, 0.27}, 0.45, 0.0004},    // quartz sand, 10YR 7/3: medium grains
    {{0.09, 0.062, 0.04}, 0.5, 0.004},   // peat compost, 10YR 3/2
    {{0.2, 0.095, 0.042}, 0.5, 0.002},   // coir, 7.5YR 4/4
    {{0.64, 0.55, 0.31}, 0.25, 0.00001}, // stone wool, a felt of fibres about 10 µm across
    {{0.115, 0.05, 0.028}, 0.45, 0.012}, // composted pine bark, 5YR 3/3: chips
    {{0.82, 0.82, 0.77}, 0.2, 0.004},    // perlite: expanded grains
}};
constexpr double MEDIUM_MARGIN = 1.1;       // the medium past the farthest and deepest root
constexpr double PLUG_COLLAR_RADII = 3;     // out of soil, a plug's radius round a stem's base
constexpr double MIN_MEDIUM_RADIUS = 0.012; // a seedling plug's (m)
constexpr double PLUG_DEPTH_RATIO = 1.5;    // out of soil, a block's depth to its radius
constexpr double MEDIUM_MOISTURE_IN_SOIL = 0.5, MEDIUM_MOISTURE_IN_MIST = 0.8;

// PlantOutput.medium: its top on the soil line under the plant's origin, sized by the roots
// (rootReach: the grower's whole roots, and the tubes as packed) or a plug's round the stems
VerdantGrowingMedium GrowingMedium(const Params& config, const Grower& grower, const Grower::RootReach& rootReach, const PackedTubes& packedTubes) {
  const Vec3 normal = grower.soilAxis;
  double spread = rootReach.spread, depth = rootReach.depth, plugSpread = 0;
  for (uint32_t i = 0; i < packedTubes.tubeCount; i++) {
    const size_t record = size_t(i) * TUBE_BYTES;
    const auto first = Get<uint32_t>(packedTubes.tubeBytes, record);
    const auto parent = Get<uint32_t>(packedTubes.tubeBytes, record + 6);
    const bool isRoot = (packedTubes.tubeBytes[record + 15] & 16) != 0;
    const bool fromStem = parent == 0xffffffffu || (packedTubes.tubeBytes[size_t(parent) * TUBE_BYTES + 15] & 16) == 0;
    const uint32_t pointCount = isRoot ? Get<uint16_t>(packedTubes.tubeBytes, record + 4) : 1;
    if (!isRoot && parent != 0xffffffffu) continue;
    for (uint32_t j = first; j < first + pointCount && j < packedTubes.pointCount; j++) {
      const size_t point = size_t(j) * TUBE_POINT_BYTES;
      Vec3 position;
      for (size_t k = 0; k < 3; k++) position[k] = packedTubes.positionMin[k] + Get<uint16_t>(packedTubes.pointBytes, point + k * 2) / 65535.0 * packedTubes.range[k];
      const double radius = Get<uint16_t>(packedTubes.pointBytes, point + 8) / 65535.0 * packedTubes.radiusMax;
      const double height = vector3::Dot(position, normal), along = vector3::Len(vector3::AddScaled(position, normal, -height));
      spread = js::Max(spread, along + radius);
      if (isRoot) depth = js::Max(depth, radius - height);
      // (a stem's base, or a root's from it)
      if (j == first && (!isRoot || fromStem)) plugSpread = js::Max(plugSpread, along + PLUG_COLLAR_RADII * radius);
    }
  }
  const bool inSoil = grower.site.inSoil();
  VerdantGrowingMedium medium{};
  // the core's MediumShape but its first value (None) is the output's, in order
  medium.shape = static_cast<uint8_t>(static_cast<int>(config.mediumShape) - 1);
  medium.substrate = static_cast<uint8_t>(config.mediumSubstrate);
  Fill(medium.normal, normal);
  medium.radiusM = !IsNull(config.mediumRadius) ? config.mediumRadius : js::Max(MIN_MEDIUM_RADIUS, inSoil ? spread * MEDIUM_MARGIN : plugSpread);
  if (config.mediumShape == MediumShape::Block) medium.depthM = !IsNull(config.mediumDepth) ? config.mediumDepth : (inSoil ? js::Max(MIN_MEDIUM_RADIUS, depth * MEDIUM_MARGIN) : medium.radiusM * PLUG_DEPTH_RATIO);
  const SubstrateMeasures& measures = SUBSTRATES[static_cast<size_t>(config.mediumSubstrate)];
  const Vec3 dry = config.mediumAlbedo.null ? measures.dryAlbedo : HexRgb(config.mediumAlbedo.view());
  double moisture = config.mediumMoisture;
  if (IsNull(moisture)) {
    switch (grower.site.medium) {
    case RootMedium::Soil:
      moisture = IsNull(config.soilMoisture) ? MEDIUM_MOISTURE_IN_SOIL : config.soilMoisture;
      break;
    case RootMedium::WaterCulture:
      moisture = 1;
      break;
    case RootMedium::Mist:
      moisture = MEDIUM_MOISTURE_IN_MIST;
      break;
    case RootMedium::None:
      moisture = 0;
      break;
    }
  }
  medium.moisture01 = moisture;
  medium.wetDarkening01 = measures.wetDarkening;
  Fill(medium.dryColor, dry);
  Fill(medium.color, vector3::Scale(dry, 1 - measures.wetDarkening * moisture));
  medium.grainSizeM = measures.grainSize;
  medium.roughness01 = 0.95 - 0.3 * moisture;
  return medium;
}

// The medium's box: its top's disc, and a block's bottom
void MediumBounds(const VerdantGrowingMedium& medium, Vec3& boundsMin, Vec3& boundsMax) {
  for (size_t k = 0; k < 3; k++) {
    const double halfExtent = medium.radiusM * js::Sqrt(js::Max(0, 1 - medium.normal[k] * medium.normal[k]));
    const double top = medium.center[k], bottom = medium.center[k] - medium.normal[k] * medium.depthM;
    boundsMin[k] = js::Min({boundsMin[k], top - halfExtent, bottom - halfExtent});
    boundsMax[k] = js::Max({boundsMax[k], top + halfExtent, bottom + halfExtent});
  }
}

} // namespace

VerdantPlantResult PackPlant(BlockWriter& block, Grower& grower, const PackOptions& options) {
  const Params& config = grower.config;
  const bool hasMedium = config.mediumShape != MediumShape::None;
  const Grower::RootReach rootReach = hasMedium ? grower.rootReach() : Grower::RootReach{};
  grower.releaseAxes();
  // the organs' box first
  Vec3 organMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, organMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (const auto& organSet : grower.bladeOrgans) OrganSetBounds(*organSet, organSet->age, organMin, organMax);
  std::vector<PackTemplate> packTemplates;
  std::map<uint64_t, int> byKey;
  struct SetAccumulator {
    int templateIndex;
    bool timed, bends;
    double pigmentShare; // of the leaves' pigment spread (0: none)
    std::vector<Chunk> chunks;
    bool swells = false, litter = false;
    double ripeNod = 0, sizeAtSet = 0;
  };
  std::vector<SetAccumulator> sets;
  std::map<int, size_t> setOf;
  auto templateIndexOf = [&](PackTemplate&& packTemplate) {
    if (config.leafCards) AddCards(packTemplate);
    FinishTempl(packTemplate);
    auto existing = byKey.find(packTemplate.key);
    if (existing != byKey.end()) return existing->second;
    packTemplates.push_back(std::move(packTemplate));
    return byKey[packTemplates.back().key] = static_cast<int>(packTemplates.size() - 1);
  };
  auto addTo = [&](int id, bool timed, bool bends, const Chunk& chunk, double pigmentShare = 0) {
    auto entry = setOf.find(id);
    if (entry == setOf.end()) {
      entry = setOf.emplace(id, sets.size()).first;
      sets.push_back({id, timed, bends, pigmentShare, {}});
    }
    sets[entry->second].chunks.push_back(chunk);
  };
  auto ifPresent = [](auto& values, bool has) { return has && !values.empty() ? &values : nullptr; };
  // leaf sets (those there at the age, then those wholly gone by it)
  struct Gone {
    int id;
    Grower::LeafSet::Gone* gone;
    double pigmentShare;
  };
  std::vector<Gone> goneRows;
  std::vector<int> leafList = grower.outLeafSets;
  leafList.insert(leafList.end(), grower.goneLeafSets.begin(), grower.goneLeafSets.end());
  for (const int leafIndex : leafList) {
    Grower::LeafSet& leafSet = grower.leafSets[size_t(leafIndex)];
    PackTemplate packTemplate;
    packTemplate.kind = !IsUndef(leafSet.needleWidth) ? VerdantTemplateKindNeedles : VerdantTemplateKindLeaf;
    Part part{leafSet.isWood ? VerdantPartMaterialWood : VerdantPartMaterialLeaves, {}};
    for (const MeshBuffer& mesh : leafSet.lods) {
      if (mesh.indices.empty())
        part.lods.emplace_back(std::nullopt);
      else
        part.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(part));
    packTemplate.lodKind = leafSet.bladeLods ? VerdantLodKindRows : VerdantLodKindNeedles;
    packTemplate.hasLodRows = leafSet.bladeLods;
    packTemplate.lodDeviation = leafSet.lodDeviation;
    packTemplate.lodSize = leafSet.lodSize;
    packTemplate.needleWidth = leafSet.needleWidth;
    packTemplate.timeline = VerdantTimelineKindOrgan;
    const int id = templateIndexOf(std::move(packTemplate));
    if (leafSet.instanceCount) addTo(id, true, false, {&leafSet.instances, leafSet.instanceCount, ifPresent(leafSet.timeline, true), ifPresent(leafSet.cropOffsets, leafSet.hasCropOffsets), ifPresent(leafSet.life, true), nullptr, ifPresent(leafSet.attach, true)}, leafSet.isWood ? 0 : 1);
    if (leafSet.gone && leafSet.gone->instanceCount) goneRows.push_back({id, &*leafSet.gone, leafSet.isWood ? 0.0 : 1.0});
  }
  for (const Gone& goneRow : goneRows)
    addTo(goneRow.id, true, false,
          {nullptr, goneRow.gone->instanceCount, nullptr, ifPresent(goneRow.gone->cropOffsets, goneRow.gone->hasCropOffsets), nullptr, nullptr, nullptr, nullptr,
           ifPresent(goneRow.gone->attach, true), &goneRow.gone->rows},
          goneRow.pigmentShare);
  for (Grower::ClusterSet& clusterSet : grower.clusterSets) {
    const ClusterTemplate& clusterTemplate = (*grower.clusterContext->pool)[size_t(clusterSet.templateIndex)];
    PackTemplate packTemplate;
    packTemplate.kind = VerdantTemplateKindCluster;
    Part woodPart{VerdantPartMaterialWood, {}};
    woodPart.lods.emplace_back(TemplateStream(clusterTemplate.wood));
    for (const MeshBuffer& mesh : clusterTemplate.woodLevels) {
      if (mesh.indices.empty())
        woodPart.lods.emplace_back(std::nullopt);
      else
        woodPart.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(woodPart));
    Part leafPart{VerdantPartMaterialLeaves, {}};
    for (const MeshBuffer& mesh : clusterTemplate.levels) {
      if (mesh.indices.empty())
        leafPart.lods.emplace_back(std::nullopt);
      else
        leafPart.lods.emplace_back(TemplateStream(mesh));
    }
    packTemplate.parts.push_back(std::move(leafPart));
    packTemplate.lodKind = clusterTemplate.needles ? VerdantLodKindNeedles : VerdantLodKindRows;
    packTemplate.lodSize = clusterTemplate.lodSize;
    packTemplate.hasLodRows = !clusterTemplate.needles;
    const int id = templateIndexOf(std::move(packTemplate));
    addTo(id, false, false, {&clusterSet.instances, clusterSet.instanceCount, nullptr, ifPresent(clusterSet.cropOffsets, clusterSet.hasCropOffsets), ifPresent(clusterSet.life, true), nullptr, ifPresent(clusterSet.attach, true)}, CLUSTER_PIGMENT_SHARE);
  }
  // the fallen leaves on the ground at the age (growth.leafLitterYears): those the plant
  // recorded, from where they grew, and each twig cluster's at each fall. Only counted here:
  // each litter set's rows are made when it is quantised, once the leaves before it are freed
  // (a dead plant's litter rots on after it died: its ground is drying.years past its age)
  const double litterYears = js::Max(0, config.leafLitterYears), litterAge = grower.tubes.age + grower.drying.years;
  std::map<int, size_t> litterCount;                                    // template -> its fallen leaves
  std::vector<float> litterGone;                                        // each recorded leaf on the ground: LITTER_GONE_STRIDE
  std::vector<int> litterGoneId;                                        // and its template
  std::vector<const Grower::ClusterSet*> litterClusters;                // the cluster sets that shed leaves
  std::map<int, std::vector<int>> clusterSourceLitter;                  // cluster template -> each fallenSource's litter template (-1: none yet)
  std::set<int> clusterLitterIds;                                       // the litter templates cluster leaves fall to
  constexpr size_t LITTER_GONE_STRIDE = Grower::LeafSet::LITTER_STRIDE; // a gone row's position, length axis, order, light; when it fell
  // the litter map (HostOptions.litterMapTexelM): each litter template's footprint, how far
  // from the plant's foot litter reaches and when the first fell, then each layer's texels
  const double litterTexelM = js::Max(0, config.litterMapTexelM);
  std::map<int, LitterFootprint> litterFootprints;
  auto litterFootprint = [&](int id) -> const LitterFootprint& {
    const auto known = litterFootprints.find(id);
    if (known != litterFootprints.end()) return known->second;
    // (a leaf lies face up, its Y up; a fruit on its side, its X up, a solid seen from above)
    const PackTemplate& packTemplate = packTemplates[size_t(id)];
    const bool fruit = packTemplate.kind == VerdantTemplateKindFruit;
    Stream joined;
    for (const Part& part : packTemplate.parts) {
      if (part.lods.empty() || !part.lods[0]) continue;
      const Stream& level = *part.lods[0];
      const auto base = uint32_t(joined.position.size() / 3);
      joined.position.insert(joined.position.end(), level.position.begin(), level.position.end());
      joined.normal.insert(joined.normal.end(), level.normal.begin(), level.normal.end());
      const std::vector<float>& ripe = fruit && level.hasColor2 ? level.color2 : level.color;
      joined.color.insert(joined.color.end(), ripe.begin(), ripe.end());
      joined.occlusion.insert(joined.occlusion.end(), level.occlusion.begin(), level.occlusion.end());
      for (const uint32_t vertex : level.index) joined.index.push_back(base + vertex);
    }
    return litterFootprints[id] = LitterFootprintOf(joined.position, joined.normal, joined.color, joined.occlusion, joined.index, fruit ? 0 : 1, fruit);
  };
  double litterReach = 0, leafFirstFell = js::POSITIVE_INFINITY;
  auto reachLitter = [&](const Vec3& from, double length, double drift, int id) {
    const double height = grower.heightOf(from);
    const double across = vector3::Len(vector3::AddScaled(from, grower.upAxis, -height));
    litterReach = js::Max(litterReach, across + js::Max(0, height) * drift + length * litterFootprint(id).reach);
  };
  std::optional<LitterMapFrame> litterFrame;
  std::optional<LitterLayerMap> leafLitterMap, fruitLitterMap;
  // a leaf that fell from `from` lies flat, up to 0.3 of its fall from under it
  // the litter, kept compact (its rows never bend) in pieces that fit room already freed
  struct LitterPiece {
    std::vector<CompactRow> rows;
    std::vector<float> life;
  };
  constexpr size_t LITTER_PIECE_ROWS = size_t(1) << 18;
  const LeafTone litterTone(config);
  auto fall = [&](std::vector<LitterPiece>& pieces, int id, const Vec3& from, double length, double order, double light, double fell, double salt) {
    auto chance = [&](uint32_t k) { return Hash32(from[0], from[1], from[2], length, salt, k) / 4294967296.0; };
    const double drift = js::Max(0, grower.heightOf(from)) * 0.3 * js::Sqrt(chance(1)), driftTurn = chance(2) * 2 * js::PI, lieTurn = chance(3) * 2 * js::PI;
    const Vec3 place = grower.liftTo(vector3::Add(from, vector3::Add(vector3::Scale(grower.sideAxisX, js::Cos(driftTurn) * drift), vector3::Scale(grower.sideAxisZ, js::Sin(driftTurn) * drift))), Grower::LEAF_FLOOR);
    const Vec3 along = vector3::Add(vector3::Scale(grower.sideAxisX, js::Cos(lieTurn)), vector3::Scale(grower.sideAxisZ, js::Sin(lieTurn)));
    // (face up: the leaves material's underside is a live leaf's)
    const Vec3 normal = grower.upAxis, across = vector3::Cross(normal, along);
    // (dead leaves differ more in brightness than live ones: an estimate)
    std::vector<float> row;
    row.reserve(STRIDE);
    Append(row, {place[0], place[1], place[2], across[0] * length, across[1] * length, across[2] * length, normal[0] * length, normal[1] * length, normal[2] * length, along[0] * length, along[1] * length, along[2] * length, 0, 0, 0, 0,
                 0.8 + 0.4 * chance(5), order, js::Max(0.22, light * 0.6), 0, 0, 0});
    if (pieces.empty() || pieces.back().rows.size() == LITTER_PIECE_ROWS) {
      pieces.emplace_back();
      pieces.back().rows.reserve(LITTER_PIECE_ROWS);
      pieces.back().life.reserve(LITTER_PIECE_ROWS * 2);
    }
    pieces.back().rows.push_back(CompactInstanceRow(row.data(), &litterTone));
    Append(pieces.back().life, {fell, js::POSITIVE_INFINITY}); // (on the ground still at the age)
    if (leafLitterMap) leafLitterMap->add(row.data(), litterFootprint(id), row[16], row[18], fell, fell - js::Floor(fell));
  };
  // each twig cluster leaf's falls on the ground at the age: onFall(from, length, order, light,
  // fell, salt, source), source its leaf set's index in the template's fallenSources
  auto clusterFalls = [&](const Grower::ClusterSet& clusterSet, auto&& onFall) {
    const std::vector<float>& fallen = (*grower.clusterContext->pool)[size_t(clusterSet.templateIndex)].fallen;
    for (size_t i = 0; i < size_t(clusterSet.instanceCount); i++) {
      const float* row = &clusterSet.instances[i * STRIDE];
      const double appear = clusterSet.life.empty() ? 0 : clusterSet.life[i * 2], gone = clusterSet.life.empty() ? js::POSITIVE_INFINITY : clusterSet.life[i * 2 + 1], size = js::Hypot(row[3], row[4], row[5]);
      for (size_t f = 0; f + ClusterTemplate::FALLEN_STRIDE <= fallen.size(); f += ClusterTemplate::FALLEN_STRIDE) {
        const Vec3 from{row[0] + row[3] * fallen[f] + row[6] * fallen[f + 1] + row[9] * fallen[f + 2], row[1] + row[4] * fallen[f] + row[7] * fallen[f + 1] + row[10] * fallen[f + 2],
                        row[2] + row[5] * fallen[f] + row[8] * fallen[f + 1] + row[11] * fallen[f + 2]};
        const double length = fallen[f + 3] * size, fallsAt = fallen[f + 4], light = fallen[f + 5];
        const auto source = size_t(fallen[f + 6]);
        if (fallsAt >= 0) {
          // each autumn, at its time in the year
          for (double year = js::Floor(litterAge - litterYears - fallsAt) + 1; year + fallsAt <= litterAge; year++) {
            const double fell = year + fallsAt;
            if (fell >= appear && fell < gone && fell <= grower.tubes.age && litterAge < fell + litterYears) onFall(from, length, row[17], light, fell, year, source);
          }
        } else {
          // an evergreen's: each once in its foliageSeasons, at a time of its own
          const double falls = litterYears / js::Max(0.5, config.foliageSeasons);
          for (int k = 0; k < int(js::Ceil(falls)); k++) {
            const double share = Hash32(from[0], from[1], from[2], k, 31) / 4294967296.0, fell = litterAge - litterYears * Hash32(from[0], from[1], from[2], k, 37) / 4294967296.0;
            if (share < falls - k && fell >= appear && fell < gone && fell <= grower.tubes.age) onFall(from, length, row[17], light, fell, k, source);
          }
        }
      }
    }
  };
  // (none at 0 g, where nothing lands)
  if (litterYears > 0 && grower.upAxis[1] > 0.3 && !grower.isWeightless) {
    std::map<int, int> litterTemplateOf; // leaf set -> template
    auto litterTemplate = [&](int leafIndex) {
      const auto known = litterTemplateOf.find(leafIndex);
      if (known != litterTemplateOf.end()) return known->second;
      const Grower::LeafSet& leafSet = grower.leafSets[size_t(leafIndex)];
      PackTemplate packTemplate;
      packTemplate.kind = !IsUndef(leafSet.needleWidth) ? VerdantTemplateKindNeedles : VerdantTemplateKindLeaf;
      Part part{VerdantPartMaterialLeaves, {}};
      const Vec3 dead = HexRgb(config.senescentColor.view());
      for (const MeshBuffer& mesh : leafSet.lods) {
        if (mesh.indices.empty()) {
          part.lods.emplace_back(std::nullopt);
          continue;
        }
        MeshBuffer fallen = mesh;
        for (size_t k = 0; k < fallen.colors.size(); k++) fallen.colors[k] = float(dead[k % 3]);
        fallen.colorKeys.clear();
        fallen.hasColorKeys = false;
        fallen.timelines.clear();
        fallen.hasTimelines = false;
        std::fill(fallen.wind.begin(), fallen.wind.end(), 0.0F);
        part.lods.emplace_back(TemplateStream(fallen));
      }
      packTemplate.parts.push_back(std::move(part));
      packTemplate.lodKind = leafSet.bladeLods ? VerdantLodKindRows : VerdantLodKindNeedles;
      packTemplate.hasLodRows = leafSet.bladeLods;
      packTemplate.lodDeviation = leafSet.lodDeviation;
      packTemplate.lodSize = leafSet.lodSize;
      packTemplate.needleWidth = leafSet.needleWidth;
      return litterTemplateOf[leafIndex] = templateIndexOf(std::move(packTemplate));
    };
    // a twig cluster's fallen leaf takes the plant's own leaf set of its leaf (by LeafSetKey),
    // else the plant's commonest leaf
    int clusterLeaves = -1;
    double clusterLeavesCount = -1;
    std::map<uint64_t, int> leafSetOfKey;
    for (size_t leafIndex = 0; leafIndex < grower.leafSets.size(); leafIndex++) {
      const Grower::LeafSet& leafSet = grower.leafSets[leafIndex];
      if (leafSet.isWood || leafSet.lods.empty() || leafSet.lods[0].indices.empty()) continue;
      const double count = leafSet.instanceCount + (leafSet.gone ? leafSet.gone->instanceCount : 0);
      if (count > clusterLeavesCount) {
        clusterLeavesCount = count;
        clusterLeaves = int(leafIndex);
      }
      leafSetOfKey.emplace(LeafSetKey(leafSet), int(leafIndex));
    }
    for (const int leafIndex : leafList) {
      const Grower::LeafSet& leafSet = grower.leafSets[size_t(leafIndex)];
      if (leafSet.isWood || !leafSet.gone) continue;
      const std::vector<float>& litter = leafSet.gone->litter;
      for (size_t j = 0; j < litter.size(); j += LITTER_GONE_STRIDE) {
        const int id = litterTemplate(leafIndex);
        litterGone.insert(litterGone.end(), litter.begin() + long(j), litter.begin() + long(j + LITTER_GONE_STRIDE));
        litterGoneId.push_back(id);
        litterCount[id]++;
        if (litterTexelM > 0) {
          reachLitter({litter[j], litter[j + 1], litter[j + 2]}, js::Hypot(litter[j + 3], litter[j + 4], litter[j + 5]), 0.3, id);
          leafFirstFell = js::Min(leafFirstFell, litter[j + 8]);
        }
      }
    }
    if (clusterLeaves >= 0 && grower.clusterContext && grower.clusterContext->pool)
      for (const Grower::ClusterSet& clusterSet : grower.clusterSets) {
        const ClusterTemplate& clusterTemplate = (*grower.clusterContext->pool)[size_t(clusterSet.templateIndex)];
        if (clusterTemplate.fallen.empty()) continue;
        std::vector<int> sourceLeafSet; // each fallenSource's
        for (const uint64_t key : clusterTemplate.fallenSources) {
          const auto own = leafSetOfKey.find(key);
          sourceLeafSet.push_back(own == leafSetOfKey.end() ? clusterLeaves : own->second);
        }
        std::vector<int>& ids = clusterSourceLitter.try_emplace(clusterSet.templateIndex, sourceLeafSet.size(), -1).first->second;
        clusterFalls(clusterSet, [&](const Vec3& from, double length, double, double, double fell, double, size_t source) {
          if (ids[source] < 0) {
            ids[source] = litterTemplate(sourceLeafSet[source]);
            clusterLitterIds.insert(ids[source]);
          }
          litterCount[ids[source]]++;
          if (litterTexelM > 0) {
            reachLitter(from, length, 0.3, ids[source]);
            leafFirstFell = js::Min(leafFirstFell, fell);
          }
        });
        litterClusters.push_back(&clusterSet);
      }
    for (const auto& [id, count] : litterCount) {
      if (setOf.find(id) == setOf.end()) {
        setOf.emplace(id, sets.size());
        sets.push_back({id, false, false, 0, {}});
      }
      sets[setOf[id]].litter = true;
    }
  }
  // the litter set of template id's rows and life, in the order they fell in above
  auto makeLitter = [&](int id, std::vector<LitterPiece>& pieces) {
    pieces.reserve(litterCount[id] / LITTER_PIECE_ROWS + 1);
    for (size_t g = 0; g < litterGoneId.size(); g++) {
      if (litterGoneId[g] != id) continue;
      const float* entry = &litterGone[g * LITTER_GONE_STRIDE];
      fall(pieces, id, {entry[0], entry[1], entry[2]}, js::Hypot(entry[3], entry[4], entry[5]), entry[6], entry[7], entry[8], entry[3]);
    }
    if (clusterLitterIds.contains(id))
      for (const Grower::ClusterSet* clusterSet : litterClusters) {
        const std::vector<int>& ids = clusterSourceLitter[clusterSet->templateIndex];
        clusterFalls(*clusterSet, [&](const Vec3& from, double length, double order, double light, double fell, double salt, size_t source) {
          if (ids[source] == id) fall(pieces, id, from, length, order, light, fell, salt);
        });
      }
  };
  // the fruit on the ground at the age (fruit.groundYears): each fruit's falls, every year from
  // the first after it appears, lying on its side where it landed; ripe from the fall till gone
  // (a year or more: there all year, each year's fall that lies yet)
  struct FallenFruit {
    std::vector<float> instances, timeline, life;
    int id = -1;
  };
  std::deque<FallenFruit> fallenFruits;
  const double groundYears = js::Max(0, config.fruitGroundYears);
  auto fallenFruit = [&](const Grower::ReproductionSet& fruitSet, const PackTemplate& onTree, int treeId) {
    if (!(groundYears > 0) || grower.isWeightless || grower.upAxis[1] <= 0.3 || fruitSet.life.empty()) return;
    // (still, and drawn as they lie)
    PackTemplate packTemplate = onTree;
    packTemplate.hasCollider = false;
    for (Part& part : packTemplate.parts)
      for (std::optional<Stream>& level : part.lods)
        if (level) std::fill(level->wind.begin(), level->wind.end(), 0.0F);
    const int id = templateIndexOf(std::move(packTemplate));
    if (id == treeId) return;
    FallenFruit& fallen = fallenFruits.emplace_back();
    const double age = grower.ageYears, drift = config.fruitWingCount > 0 ? 0.3 : 0.1;
    auto lie = [&](const float* row, double fell, double salt, const std::array<double, 4>& times) {
      auto chance = [&](uint32_t k) { return Hash32(row[0], row[1], row[2], salt, k) / 4294967296.0; };
      const Vec3 from{row[0], row[1], row[2]};
      const double scale = js::Hypot(row[9], row[10], row[11]), radius = (fruitSet.hasCollider ? fruitSet.colliderRadius : config.fruitScale) * scale;
      const double reach = js::Max(0, grower.heightOf(from)) * drift * js::Sqrt(chance(1)), reachTurn = chance(2) * 2 * js::PI, lieTurn = chance(3) * 2 * js::PI;
      const Vec3 place = grower.liftTo(vector3::Add(from, vector3::Add(vector3::Scale(grower.sideAxisX, js::Cos(reachTurn) * reach), vector3::Scale(grower.sideAxisZ, js::Sin(reachTurn) * reach))),
                                       Grower::LEAF_FLOOR + radius);
      // on its side: its length along the ground, its template X up
      const Vec3 along = vector3::Add(vector3::Scale(grower.sideAxisX, js::Cos(lieTurn)), vector3::Scale(grower.sideAxisZ, js::Sin(lieTurn)));
      const Vec3 up = grower.upAxis, side = vector3::Cross(along, up);
      Append(fallen.instances, {place[0], place[1], place[2], up[0] * scale, up[1] * scale, up[2] * scale, side[0] * scale, side[1] * scale, side[2] * scale, along[0] * scale, along[1] * scale,
                                along[2] * scale, 0, 0, 0, 0, 1, row[17], js::Max(0.22, row[18] * 0.6), 0, 0, 0});
      Append(fallen.timeline, {times[0], times[1], times[2], times[3]});
      Append(fallen.life, {fell, js::POSITIVE_INFINITY}); // (on the ground still at the age)
    };
    for (size_t j = 0; j < size_t(fruitSet.instanceCount); j++) {
      const float* times = &fruitSet.timeline[j * 4];
      // (each cycle once: a cycle that crosses the year's end is also in the set a year off)
      if (times[0] < 0 || times[0] >= 1 || TimeKind(times[3]) != -1) continue;
      const float* row = &fruitSet.instances[j * STRIDE];
      const double fallsAt = times[3], firstYear = js::Ceil(fruitSet.life[j * 2] - fallsAt);
      if (groundYears >= 1) {
        for (double year = js::Max(firstYear, js::Floor(age - groundYears - fallsAt) + 1); year + fallsAt <= age; year++)
          lie(row, year + fallsAt, year, {ALWAYS_AT, ALWAYS_AT, ALWAYS_AT, NEVER_AT});
        continue;
      }
      if (firstYear + fallsAt > age) continue;
      // (each year's, at its season)
      const double season = fallsAt - js::Floor(fallsAt);
      lie(row, firstYear + fallsAt, 0, {season, season, season, season + groundYears});
      if (season + groundYears > 1 + 1e-6) lie(row, firstYear + fallsAt, 0, {season - 1, season - 1, season - 1, season + groundYears - 1});
    }
    if (fallen.life.empty()) return;
    fallen.id = id;
    const int count = int(fallen.life.size() / 2);
    addTo(id, true, false, {&fallen.instances, count, &fallen.timeline, nullptr, &fallen.life, nullptr, nullptr});
    sets[setOf[id]].litter = true;
  };
  const bool patternedSurfaces = FruitSkinPatterned(config) || PetalsPatterned(config);
  const double lobeCount = PetalLobes(config);
  for (const int reproductionIndex : grower.outReproductionSets) {
    Grower::ReproductionSet& reproductionSet = grower.reproductionSets[size_t(reproductionIndex)];
    PackTemplate packTemplate;
    packTemplate.kind = reproductionSet.kind == 1 ? VerdantTemplateKindFruit : VerdantTemplateKindFlower;
    Part reproductivePart{reproductionSet.leafMaterial ? VerdantPartMaterialLeaves : VerdantPartMaterialReproductive, {}};
    // its full levels (HostOptions.outlineToleranceM's, else templateMesh), then its coarse ones
    std::vector<const MeshBuffer*> levels;
    if (reproductionSet.fullLevels.empty()) levels.push_back(&reproductionSet.templateMesh);
    for (const MeshBuffer& mesh : reproductionSet.fullLevels) levels.push_back(&mesh);
    const size_t fullCount = levels.size();
    for (const MeshBuffer& mesh : reproductionSet.coarseLevels) levels.push_back(&mesh);
    for (size_t level = 0; level < levels.size(); level++) {
      if (level > 0 && levels[level]->indices.empty())
        reproductivePart.lods.emplace_back(std::nullopt);
      else
        reproductivePart.lods.emplace_back(TemplateStream(*levels[level]));
    }
    while (reproductivePart.lods.size() > fullCount && !reproductivePart.lods.back()) reproductivePart.lods.pop_back();
    packTemplate.lodDeviation = reproductionSet.lodDeviation;
    packTemplate.lodKind = VerdantLodKindNone;
    if (reproductivePart.lods.size() > fullCount) {
      packTemplate.lodKind = VerdantLodKindHull;
      packTemplate.lodSize = reproductionSet.lodSize;
    }
    if (!reproductionSet.leafMaterial && patternedSurfaces) {
      // its patterned surfaces each a part in its own material, at the same levels
      Part plain{VerdantPartMaterialReproductive, {}}, skin{VerdantPartMaterialFruitSkin, {}}, petals{VerdantPartMaterialPetals, {}};
      for (size_t level = 0; level < reproductivePart.lods.size(); level++) {
        SurfaceStreams split = reproductivePart.lods[level] ? SplitSurfaces(*levels[level], lobeCount) : SurfaceStreams{};
        plain.lods.push_back(std::move(split.plain));
        skin.lods.push_back(std::move(split.skin));
        petals.lods.push_back(std::move(split.petals));
      }
      reproductivePart.lods.clear();
      for (Part* part : {&plain, &skin, &petals}) {
        while (!part->lods.empty() && !part->lods.back()) part->lods.pop_back();
        if (!part->lods.empty() && part->lods[0]) packTemplate.parts.push_back(std::move(*part));
      }
    } else
      packTemplate.parts.push_back(std::move(reproductivePart));
    packTemplate.timeline = reproductionSet.kind == 1 ? VerdantTimelineKindFruit : VerdantTimelineKindOrgan;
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
    Chunk chunk{&reproductionSet.instances, reproductionSet.instanceCount, ifPresent(reproductionSet.timeline, true), ifPresent(reproductionSet.cropOffsets, reproductionSet.hasCropOffsets), ifPresent(reproductionSet.life, true), anyAnchor ? &reproductionSet.anchor : nullptr, ifPresent(reproductionSet.attach, true)};
    chunk.cropTurns = ifPresent(reproductionSet.cropTurns, reproductionSet.hasCropOffsets);
    addTo(id, true, true, chunk);
    if (reproductionSet.swells) sets[setOf[id]].swells = true;
    sets[setOf[id]].ripeNod = js::Max(sets[setOf[id]].ripeNod, reproductionSet.ripeNod);
    sets[setOf[id]].sizeAtSet = js::Max(sets[setOf[id]].sizeAtSet, reproductionSet.sizeAtSet);
    if (reproductionSet.kind == 1 && !reproductionSet.onGround && !reproductionSet.dehisces) fallenFruit(reproductionSet, packTemplates[size_t(id)], id);
  }
  const double tubeAge = grower.tubes.age;
  // the litter map's square and layers; the fruit on it now, the leaves as each set is made
  if (litterTexelM > 0) {
    double fruitFirstFell = js::POSITIVE_INFINITY;
    for (const FallenFruit& fallen : fallenFruits) {
      if (fallen.id < 0) continue;
      const LitterFootprint& footprint = litterFootprint(fallen.id);
      for (size_t j = 0; j < fallen.life.size() / 2; j++) {
        const float* row = &fallen.instances[j * STRIDE];
        const Vec3 place{row[0], row[1], row[2]};
        litterReach = js::Max(litterReach, vector3::Len(vector3::AddScaled(place, grower.upAxis, -grower.heightOf(place))) + js::Hypot(row[9], row[10], row[11]) * footprint.reach);
        fruitFirstFell = js::Min(fruitFirstFell, fallen.life[j * 2]);
      }
    }
    const bool leafLitter = !litterCount.empty(), fruitLitter = std::isfinite(fruitFirstFell);
    if (leafLitter || fruitLitter) {
      litterFrame = LitterMapFrame::of(vector3::Scale(grower.upAxis, Grower::LEAF_FLOOR), grower.sideAxisX, grower.sideAxisZ, grower.upAxis, litterReach, litterTexelM);
      if (leafLitter) leafLitterMap.emplace(*litterFrame, tubeAge, js::Min(leafFirstFell, tubeAge));
      if (fruitLitter) {
        fruitLitterMap.emplace(*litterFrame, tubeAge, js::Min(fruitFirstFell, tubeAge));
        for (const FallenFruit& fallen : fallenFruits) {
          if (fallen.id < 0) continue;
          for (size_t j = 0; j < fallen.life.size() / 2; j++) {
            // (a cycle across the year's end once: its copy a year off left out)
            const float* times = &fallen.timeline[j * 4];
            const bool seasonal = TimeKind(times[0]) == -1;
            if (seasonal && times[0] < 0) continue;
            const double fell = fallen.life[j * 2], season = seasonal ? times[0] : fell - js::Floor(fell);
            const float* row = &fallen.instances[j * STRIDE];
            fruitLitterMap->add(row, litterFootprint(fallen.id), row[16], row[18], fell, season);
          }
        }
      }
    }
  }
  // the seasons in which the plant drawn changes: of the instances there at its age
  SeasonSpans seasonSpans;
  for (const SetAccumulator& accumulated : sets) {
    const PackTemplate& packTemplate = packTemplates[size_t(accumulated.templateIndex)];
    const bool fruit = packTemplate.timeline == VerdantTimelineKindFruit;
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
  // one set per template and normal up-bias, in the order they first appear
  const LeafTone leafTone(config);
  std::vector<QuantisedSet> quantisedSets;
  size_t litterLeft = litterCount.size();
  std::vector<Chunk> keptForLitter; // the cluster sets' rows, until the litter is made from them
  for (SetAccumulator& accumulated : sets) {
    std::vector<LitterPiece> litterPieces;
    if (litterCount.contains(accumulated.templateIndex)) {
      makeLitter(accumulated.templateIndex, litterPieces);
      for (LitterPiece& piece : litterPieces) accumulated.chunks.push_back({nullptr, int(piece.rows.size()), nullptr, nullptr, &piece.life, nullptr, nullptr, &piece.rows});
      litterLeft--;
    }
    // (counted first, so each list is made at its size: one grown as it filled would want
    // ever larger room)
    std::vector<double> ups;
    std::vector<size_t> upCounts;
    auto upIndexOf = [&](double normalUp) {
      size_t upIndex = 0;
      while (upIndex < ups.size() && !(ups[upIndex] == normalUp || (std::isnan(ups[upIndex]) && std::isnan(normalUp)))) upIndex++;
      return upIndex;
    };
    for (const Chunk& chunk : accumulated.chunks)
      for (int j = 0; j < chunk.instanceCount; j++) {
        const double normalUp = chunk.normalUpOf(size_t(j));
        const size_t upIndex = upIndexOf(normalUp);
        if (upIndex == ups.size()) {
          ups.push_back(normalUp);
          upCounts.push_back(0);
        }
        upCounts[upIndex]++;
      }
    std::vector<std::vector<Row>> byUp(ups.size());
    for (size_t upIndex = 0; upIndex < ups.size(); upIndex++) byUp[upIndex].reserve(upCounts[upIndex]);
    for (const Chunk& chunk : accumulated.chunks)
      for (int j = 0; j < chunk.instanceCount; j++) byUp[upIndexOf(chunk.normalUpOf(size_t(j)))].push_back({&chunk, size_t(j)});
    for (size_t upIndex = 0; upIndex < ups.size(); upIndex++) {
      quantisedSets.push_back(QuantiseSet(accumulated.templateIndex, byUp[upIndex], accumulated.timed, accumulated.bends, ups[upIndex], tubeAge, accumulated.pigmentShare > 0 ? &leafTone : nullptr, accumulated.pigmentShare));
      quantisedSets.back().swells = accumulated.swells && quantisedSets.back().hasLife;
      quantisedSets.back().litter = accumulated.litter;
      quantisedSets.back().ripeNod = accumulated.ripeNod;
      quantisedSets.back().sizeAtSet = accumulated.sizeAtSet;
    }
    byUp = {};
    for (const Chunk& chunk : accumulated.chunks) {
      const bool litterSource = litterLeft > 0 && std::any_of(litterClusters.begin(), litterClusters.end(), [&](const Grower::ClusterSet* clusterSet) { return chunk.instances == &clusterSet->instances; });
      if (litterSource)
        keptForLitter.push_back(chunk);
      else
        chunk.release();
    }
    if (litterLeft == 0) {
      for (const Chunk& chunk : keptForLitter) chunk.release();
      keptForLitter = {};
    }
  }
  // and of the templates and the organ sets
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
  const SupportShapes supports = DrawnSupport(grower.support);
  // (the organs built into one mesh, the leaves material's triangles first: only for
  // organsAsMesh, the page's exporter)
  Stream organStream;
  uint32_t organReproductiveFirstIndex = 0;
  if (config.organsAsMesh) {
    MeshBuffer leafOrgans = *grower.leaves, reproductiveOrgans = *grower.reproduction;
    for (const auto& organSet : grower.bladeOrgans)
      // (the sets the option builds into no mesh as they grow: stalks, stolons and the organs
      // on axes, which their sets alone bend under the crop)
      if (organSet->kind == OrganKind::Stalk || organSet->kind == OrganKind::Stolon || organSet->axis) EvalOrganSet(*organSet, organSet->age, organSet->kind == OrganKind::Stalk || organSet->reproductive ? reproductiveOrgans : leafOrgans);
    organStream = ToStream(leafOrgans);
    organReproductiveFirstIndex = static_cast<uint32_t>(organStream.index.size());
    AppendStream(organStream, ToStream(reproductiveOrgans));
  }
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
  const std::optional<VerdantGrowingMedium> medium = hasMedium ? std::optional(GrowingMedium(config, grower, rootReach, packedTubes)) : std::nullopt;
  if (medium) MediumBounds(*medium, boundsMin, boundsMax);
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
        // (turned under the crop: each point of the box within its reach times the angle)
        const double loadTurn = (set.turnMax != 0.0) ? js::Hypot(set.turn[i * 3] / 32767.0, set.turn[i * 3 + 1] / 32767.0, set.turn[i * 3 + 2] / 32767.0) * set.turnMax : 0;
        const double turnReach = loadTurn * scale * (vector3::Len(center) + vector3::Len(halfExtent)), loadedHalfExtent = worldHalfExtent + turnReach;
        boundsMin[k] = js::Min({boundsMin[k], worldCenter - worldHalfExtent, worldCenter + loadOffset - loadedHalfExtent});
        boundsMax[k] = js::Max({boundsMax[k], worldCenter + worldHalfExtent, worldCenter + loadOffset + loadedHalfExtent});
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

  // playback false: only what the plant shows at its age (VerdantGenerate's playback)
  if (!options.playback) {
    std::vector<QuantisedSet> kept;
    for (QuantisedSet& set : quantisedSets) {
      if (set.hasLife) KeepStanding(set);
      set.hasLife = set.hasAnchor = false;
      if (set.count) kept.push_back(std::move(set));
    }
    quantisedSets = std::move(kept);
    StandingTubes(packedTubes);
  }
  for (QuantisedSet& quantised : quantisedSets)
    for (uint32_t& point : quantised.attach)
      if (point != NO_ATTACH) point = point < packedTubes.pointIndexOf.size() ? packedTubes.pointIndexOf[point] : NO_ATTACH;
  // the templates the sets use but the caller holds, in the order they were made
  std::vector<bool> used(packTemplates.size(), false);
  for (const QuantisedSet& set : quantisedSets) used[size_t(set.templateIndex)] = true;
  std::vector<const PackTemplate*> usedTemplates;
  for (size_t i = 0; i < packTemplates.size(); i++)
    if (used[i] && std::find(options.knownTemplates.begin(), options.knownTemplates.end(), packTemplates[i].key) == options.knownTemplates.end()) usedTemplates.push_back(&packTemplates[i]);

  VerdantPlantResult result{};
  result.templates = block.records<VerdantTemplate>(usedTemplates.size());
  for (size_t i = 0; i < usedTemplates.size(); i++) block.putAt(result.templates.offset, i, WriteTempl(block, *usedTemplates[i]));
  VerdantPlantOutput& plant = result.plant;
  plant.key = options.key;
  plant.age = packedTubes.age;
  plant.years = packedTubes.years;
  if (config.organsAsMesh) {
    for (uint32_t& point : organStream.attach)
      if (point != NO_ATTACH) point = point < packedTubes.pointIndexOf.size() ? packedTubes.pointIndexOf[point] : NO_ATTACH;
    plant.organMesh = block.add(WriteStream(block, organStream));
    plant.organMeshReproductiveFirstIndex = organReproductiveFirstIndex;
  }
  plant.bladeFeatureDroppedM = grower.bladeFeatureDropped;
  std::vector<VerdantSupportCapsule> capsules;
  for (const SupportShapes::Capsule& capsule : supports.capsules) {
    VerdantSupportCapsule written{};
    Fill(written.start, capsule.start);
    Fill(written.end, capsule.end);
    written.radius = capsule.radius;
    Fill(written.color, capsule.color);
    capsules.push_back(written);
  }
  plant.supports.capsules = block.list(capsules);
  std::vector<VerdantSupportBox> boxes;
  for (const SupportShapes::Box& box : supports.boxes) {
    VerdantSupportBox written{};
    Fill(written.center, box.center);
    for (size_t k = 0; k < 3; k++) Fill(written.halfAxes[k], box.halfAxes[k]);
    Fill(written.color, box.color);
    boxes.push_back(written);
  }
  plant.supports.boxes = block.list(boxes);
  plant.tubes = WriteTubes(block, packedTubes, grower.tubes, options.playback);
  if (packedTubes.tubeCount) {
    VerdantWindRig windRig{};
    windRig.referenceSpeedMps = config.windRefSpeed;
    windRig.tubes = block.list(packedTubes.windTubeBytes);
    windRig.frequencyMax = packedTubes.frequencyMax;
    windRig.points = block.list(packedTubes.windPointBytes);
    windRig.turnMax = packedTubes.turnMax;
    plant.windRig = block.add(windRig);
  }
  plant.instanceSets = block.records<VerdantInstanceSet>(quantisedSets.size());
  for (size_t i = 0; i < quantisedSets.size(); i++) {
    const QuantisedSet& set = quantisedSets[i];
    VerdantInstanceSet written{};
    written.templateId = packTemplates[size_t(set.templateIndex)].key;
    written.count = set.count;
    written.instances = block.list(set.instances);
    Fill(written.positionMin, set.positionMin);
    Fill(written.positionRange, set.positionRange);
    Fill(written.colorRange, {set.colorMin, set.colorMax});
    written.swayMax = set.swayMax;
    Fill(written.phaseRange, {set.phaseMin, set.phaseMax});
    written.normalUp = set.normalUp;
    written.pigmentMax = set.pigmentMax;
    if (set.hasTimeline) {
      written.timelineMin = block.add(set.timelineMin);
      written.timelineRange = block.add(set.timelineRange);
      if (set.timelineStream) written.timeline = block.list(set.timelineBytes);
    }
    if (set.hasLife) {
      written.life = block.list(set.life);
      written.lifeMax = block.add(set.lifeMax);
    }
    written.swells = static_cast<uint8_t>(set.swells);
    written.litter = static_cast<uint8_t>(set.litter);
    if (set.hasAnchor) written.anchorTube = block.list(set.anchor);
    if (set.hasAttach) written.attachPoint = block.list(set.attach);
    if (set.bendMax > 0) {
      written.bend = block.list(set.bend);
      written.bendMax = block.add(set.bendMax);
    }
    if (set.ripeNod > 0) written.ripeNod = block.add(set.ripeNod);
    if (set.sizeAtSet > 0) written.sizeAtSet = block.add(set.sizeAtSet);
    if (set.loadMax > 0) {
      written.loadOffset = block.list(set.load);
      written.loadOffsetMax = block.add(set.loadMax);
    }
    if (set.turnMax > 0) {
      written.loadTurn = block.list(set.turn);
      written.loadTurnMax = block.add(set.turnMax);
    }
    block.putAt(plant.instanceSets.offset, i, written);
    quantisedSets[i] = {};
  }
  plant.organSets = PackOrgans(block, grower, packedTubes.pointIndexOf);
  Fill(plant.lightDir, grower.lightToward({0, 0, 0}));
  plant.season = config.season;
  Fill(plant.seasonKeys, grower.seasonKeys);
  std::vector<double> changes;
  for (const auto& span : seasonChanges) changes.insert(changes.end(), span.begin(), span.end());
  plant.seasonChanges = block.list(changes);
  plant.seasonChanges.count /= 2;
  plant.collider.type = static_cast<uint8_t>(grower.collider.capsule ? VerdantColliderTypeCapsule : VerdantColliderTypeCylinder);
  plant.collider.radius = grower.collider.radius;
  plant.collider.height = grower.collider.height;
  plant.materials = Materials(block, config);
  plant.site = WriteSite(block, grower.plantParams.cfg);
  if (grower.hasCropLoad) {
    plant.cropLoad = block.list(grower.cropLoad);
    plant.cropMassKg = block.add(grower.cropMassKg);
  }
  if (medium) plant.medium = block.add(*medium);
  if (litterFrame) {
    VerdantLitterMap litterMap{};
    Fill(litterMap.center, litterFrame->center);
    Fill(litterMap.axisU, litterFrame->axisU);
    Fill(litterMap.axisV, litterFrame->axisV);
    Fill(litterMap.up, litterFrame->up);
    litterMap.texelM = litterFrame->texelM;
    litterMap.size = litterFrame->size;
    auto layerOf = [&](LitterLayerMap& layer, double seasonYears) {
      layer.finish();
      VerdantLitterLayer written{};
      written.keyYears = block.list(layer.keyYears);
      written.firstYears = layer.firstYears;
      written.coverage = block.list(layer.coverage);
      written.color = block.list(layer.color);
      written.albedoMax = layer.albedoMax;
      written.fallSeason = block.list(layer.fallSeason);
      written.seasonYears = seasonYears;
      return block.add(written);
    };
    if (leafLitterMap) litterMap.leaves = layerOf(*leafLitterMap, 0);
    if (fruitLitterMap) litterMap.fruit = layerOf(*fruitLitterMap, groundYears < 1 ? groundYears : 0);
    plant.litterMap = block.add(litterMap);
  }
  plant.stats.triangles = static_cast<uint32_t>(grower.stats.tris);
  plant.stats.branches = static_cast<uint32_t>(grower.stats.branches);
  plant.stats.leaves = static_cast<uint32_t>(grower.stats.leaves);
  plant.bounds = Bounds(boundsMin, boundsMax);
  return result;
}

} // namespace verdant
