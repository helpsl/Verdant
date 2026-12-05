// The last few twig-cluster pools (src/verdant-core.js: clusterPools, keepClusterPool,
// adoptClusterPool): a pool takes a reference tree's growth to bake, and serves every seed
// and season of the same settings, so a module keeps the last CLUSTER_POOLS_KEPT; as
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
  uint64_t h = 0xcbf29ce484222325ull;
  void bytes(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
  }
  void num(double v) { bytes(&v, 8); }
};

struct Kept {
  uint64_t key;
  std::unique_ptr<std::vector<ClusterTemplate>> pool;
};
// (oldest first)
std::deque<Kept>& KeptPools() {
  static std::deque<Kept> k;
  return k;
}

// ---- bytes ----
// (a pool's bytes start with these: bytes of another layout aren't taken)
constexpr uint32_t POOL_MAGIC = 0x6c6f6f70; // 'pool'
constexpr uint32_t POOL_FORMAT = 1;

void SerializeSite(ByteWriter& w, const ClusterTemplate::SiteL& s) {
  w.raw(s.pos);
  w.raw(s.dir);
  w.raw(s.wind);
  w.f64(s.order);
  w.f64(s.ao);
  w.opt(s.stem);
}
void SerializeSite(ByteReader& r, ClusterTemplate::SiteL& s) {
  r.raw(s.pos);
  r.raw(s.dir);
  r.raw(s.wind);
  s.order = r.f64();
  s.ao = r.f64();
  r.opt(s.stem);
}

} // namespace

uint64_t ClusterPoolKey(const PlantParams& ref) {
  Fnv h;
  auto value = [&](int i, double v, const Str* s) {
    h.num(i);
    if (s) {
      h.num(-1);
      h.bytes(s->s, s->n);
      h.num(s->n);
    } else
      h.num(v);
  };
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const Str* s = nullptr;
    const double v = GetParam(ref.cfg, i, &s);
    value(i, v, s);
  }
  h.num(double(ref.perOrder.size()));
  for (const ParamOverride& o : ref.perOrder) {
    h.num(o.present ? double(o.sets.size()) : -1);
    for (const ParamOverride::Set& st : o.sets) value(st.field, st.v, PARAM_FIELDS[st.field].kind == ParamKind::String && !st.s.null ? &st.s : nullptr);
  }
  return h.h;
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
  ByteWriter w{out};
  w.u32(POOL_MAGIC);
  w.u32(POOL_FORMAT);
  w.u32(static_cast<uint32_t>(pool.size()));
  for (const ClusterTemplate& t : pool) {
    w.mesh(t.wood);
    w.u32(static_cast<uint32_t>(t.levels.size()));
    for (const MeshBuf& m : t.levels) w.mesh(m);
    w.flag(t.needles);
    w.f64(t.bound);
    w.f64(t.lodSize);
    w.f64(t.size);
    w.f64(t.r0);
    for (double d : t.desc) w.f64(d);
    w.raw(t.dir0);
    w.u32(static_cast<uint32_t>(t.sites.size()));
    for (const auto& s : t.sites) {
      SerializeSite(w, s.site);
      SerializeSite(w, s.ly);
    }
  }
}

bool ReadClusterPool(std::span<const uint8_t> bytes, std::vector<ClusterTemplate>& out) {
  ByteReader r{bytes.data(), bytes.data() + bytes.size()};
  if (r.u32() != POOL_MAGIC || r.u32() != POOL_FORMAT) return false;
  const uint32_t count = r.u32();
  if (!r.ok || count > 4096) return false;
  out.assign(count, ClusterTemplate{});
  for (ClusterTemplate& t : out) {
    r.mesh(t.wood);
    const uint32_t nl = r.u32();
    if (!r.ok || nl > 64) return false;
    t.levels.resize(nl);
    for (MeshBuf& m : t.levels) r.mesh(m);
    t.needles = r.flag();
    t.bound = r.f64();
    t.lodSize = r.f64();
    t.size = r.f64();
    t.r0 = r.f64();
    for (double& d : t.desc) d = r.f64();
    r.raw(t.dir0);
    const uint32_t ns = r.u32();
    if (!r.ok || size_t(r.end - r.p) < ns) return false;
    t.sites.resize(ns);
    for (auto& s : t.sites) {
      SerializeSite(r, s.site);
      SerializeSite(r, s.ly);
    }
    if (!r.ok) return false;
  }
  return r.ok && r.p == r.end;
}

} // namespace verdant
