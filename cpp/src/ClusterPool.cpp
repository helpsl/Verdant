// Twig-cluster pools. A pool takes a reference tree's growth to bake and serves every seed
// and season of the same settings, so the module keeps the last CLUSTER_POOLS_KEPT. As
// bytes, a host keeps them for a module that replaces this one.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "ByteStream.hpp"
#include "Grower.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"

namespace verdant {

namespace {

struct Fnv {
  uint64_t hash = 0xcbf29ce484222325ull;
  void bytes(const void* data, size_t byteCount) {
    const auto* byteArray = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < byteCount; i++) hash = (hash ^ byteArray[i]) * 0x100000001b3ull;
  }
  void number(double value) { bytes(&value, 8); }
};

struct Kept {
  uint64_t key;
  std::unique_ptr<std::vector<ClusterTemplate>> pool;
};
// oldest first
std::deque<Kept>& KeptPools() {
  static std::deque<Kept> k;
  return k;
}

// Bytes of another layout are refused.
constexpr uint32_t POOL_MAGIC = 0x6c6f6f70; // 'pool'
constexpr uint32_t POOL_FORMAT = 4;

void SerializeSite(ByteWriter& writer, const ClusterTemplate::LocalSite& site) {
  writer.raw(site.position);
  writer.raw(site.direction);
  writer.raw(site.wind);
  writer.f64(site.order);
  writer.f64(site.occlusion);
  writer.optional(site.stem);
}
void SerializeSite(ByteReader& reader, ClusterTemplate::LocalSite& site) {
  reader.raw(site.position);
  reader.raw(site.direction);
  reader.raw(site.wind);
  site.order = reader.f64();
  site.occlusion = reader.f64();
  reader.optional(site.stem);
}

} // namespace

uint64_t ClusterPoolKey(const PlantParams& referenceParams) {
  Fnv hasher;
  auto value = [&](int i, double numberValue, const Str* stringValue) {
    hasher.number(i);
    if (stringValue) {
      hasher.number(-1);
      hasher.bytes(stringValue->s, stringValue->n);
      hasher.number(stringValue->n);
    } else
      hasher.number(numberValue);
  };
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const Str* stringValue = nullptr;
    const double numberValue = GetParam(referenceParams.cfg, i, &stringValue);
    value(i, numberValue, stringValue);
  }
  hasher.number(double(referenceParams.perOrder.size()));
  for (const ParamOverride& orderOverride : referenceParams.perOrder) {
    hasher.number(orderOverride.present ? double(orderOverride.sets.size()) : -1);
    for (const ParamOverride::Set& setting : orderOverride.sets) value(setting.field, setting.numberValue, PARAM_FIELDS[setting.field].kind == ParamKind::String && !setting.stringValue.null ? &setting.stringValue : nullptr);
  }
  return hasher.hash;
}

const std::vector<ClusterTemplate>* FindClusterPool(uint64_t key) {
  auto& keptPools = KeptPools();
  for (size_t i = 0; i < keptPools.size(); i++)
    if (keptPools[i].key == key) {
      Kept k = std::move(keptPools[i]);
      keptPools.erase(keptPools.begin() + static_cast<std::ptrdiff_t>(i));
      keptPools.push_back(std::move(k));
      return keptPools.back().pool.get();
    }
  return nullptr;
}

const std::vector<ClusterTemplate>* KeepClusterPool(uint64_t key, std::vector<ClusterTemplate>&& pool) {
  auto& keptPools = KeptPools();
  for (size_t i = 0; i < keptPools.size(); i++)
    if (keptPools[i].key == key) {
      keptPools.erase(keptPools.begin() + static_cast<std::ptrdiff_t>(i));
      break;
    }
  keptPools.push_back({key, std::make_unique<std::vector<ClusterTemplate>>(std::move(pool))});
  while (keptPools.size() > size_t(CLUSTER_POOLS_KEPT)) keptPools.pop_front();
  return keptPools.back().pool.get();
}

void ClearClusterPools() { KeptPools().clear(); }

void WriteClusterPool(const std::vector<ClusterTemplate>& pool, std::vector<uint8_t>& out) {
  size_t expected = out.size() + 12;
  for (const ClusterTemplate& clusterTemplate : pool) {
    expected += ByteWriter::meshBytes(clusterTemplate.wood) + 256 + clusterTemplate.sites.size() * 512 + clusterTemplate.fallen.size() * 4 + clusterTemplate.fallenSources.size() * 8;
    for (const MeshBuffer& level : clusterTemplate.woodLevels) expected += ByteWriter::meshBytes(level);
    for (const MeshBuffer& level : clusterTemplate.levels) expected += ByteWriter::meshBytes(level);
  }
  out.reserve(expected);
  ByteWriter writer{out};
  writer.u32(POOL_MAGIC);
  writer.u32(POOL_FORMAT);
  writer.u32(static_cast<uint32_t>(pool.size()));
  for (const ClusterTemplate& clusterTemplate : pool) {
    writer.mesh(clusterTemplate.wood);
    writer.u32(static_cast<uint32_t>(clusterTemplate.woodLevels.size()));
    for (const MeshBuffer& level : clusterTemplate.woodLevels) writer.mesh(level);
    writer.u32(static_cast<uint32_t>(clusterTemplate.levels.size()));
    for (const MeshBuffer& level : clusterTemplate.levels) writer.mesh(level);
    writer.flag(clusterTemplate.needles);
    writer.f64(clusterTemplate.bound);
    writer.f64(clusterTemplate.lodSize);
    writer.f64(clusterTemplate.size);
    writer.f64(clusterTemplate.baseRadius);
    for (const double component : clusterTemplate.description) writer.f64(component);
    writer.raw(clusterTemplate.baseDirection);
    writer.u32(static_cast<uint32_t>(clusterTemplate.sites.size()));
    for (const auto& sitePair : clusterTemplate.sites) {
      SerializeSite(writer, sitePair.site);
      SerializeSite(writer, sitePair.lastYear);
    }
    writer.vector(clusterTemplate.fallen);
    writer.vector(clusterTemplate.fallenSources);
  }
}

bool ReadClusterPool(std::span<const uint8_t> bytes, std::vector<ClusterTemplate>& out) {
  ByteReader reader{bytes.data(), bytes.data() + bytes.size()};
  if (reader.u32() != POOL_MAGIC || reader.u32() != POOL_FORMAT) return false;
  const uint32_t count = reader.u32();
  if (!reader.valid || count > 4096) return false;
  out.assign(count, ClusterTemplate{});
  for (ClusterTemplate& clusterTemplate : out) {
    reader.mesh(clusterTemplate.wood);
    const uint32_t woodLevelCount = reader.u32();
    if (!reader.valid || woodLevelCount > 64) return false;
    clusterTemplate.woodLevels.resize(woodLevelCount);
    for (MeshBuffer& level : clusterTemplate.woodLevels) reader.mesh(level);
    const uint32_t levelCount = reader.u32();
    if (!reader.valid || levelCount > 64) return false;
    clusterTemplate.levels.resize(levelCount);
    for (MeshBuffer& level : clusterTemplate.levels) reader.mesh(level);
    clusterTemplate.needles = reader.flag();
    clusterTemplate.bound = reader.f64();
    clusterTemplate.lodSize = reader.f64();
    clusterTemplate.size = reader.f64();
    clusterTemplate.baseRadius = reader.f64();
    for (double& component : clusterTemplate.description) component = reader.f64();
    reader.raw(clusterTemplate.baseDirection);
    const uint32_t siteCount = reader.u32();
    if (!reader.valid || size_t(reader.end - reader.cursor) < siteCount) return false;
    clusterTemplate.sites.resize(siteCount);
    for (auto& sitePair : clusterTemplate.sites) {
      SerializeSite(reader, sitePair.site);
      SerializeSite(reader, sitePair.lastYear);
    }
    reader.vector(clusterTemplate.fallen);
    reader.vector(clusterTemplate.fallenSources);
    if (!reader.valid) return false;
  }
  return reader.valid && reader.cursor == reader.end;
}

} // namespace verdant
