// The last few twig-cluster pools (src/verdant-core.js: clusterPools, keepClusterPool,
// adoptClusterPool): a pool takes a reference tree's growth to bake, and serves every seed
// and season of the same settings, so a module keeps the last CLUSTER_POOLS_KEPT; as
// bytes, a host keeps them for a module that replaces this one.
#include <cstring>
#include <deque>
#include <memory>

#include "grow.hpp"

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
std::deque<Kept>& kept() {
  static std::deque<Kept> k;
  return k;
}

// ---- bytes ----
// (a pool's bytes start with these: bytes of another layout aren't taken)
constexpr uint32_t POOL_MAGIC = 0x6c6f6f70;  // 'pool'
constexpr uint32_t POOL_FORMAT = 1;

struct Writer {
  std::vector<uint8_t>& out;
  template <class T>
  void raw(const T& v) {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
    out.insert(out.end(), b, b + sizeof(T));
  }
  void u32(uint32_t v) { raw(v); }
  void f64(double v) { raw(v); }
  void flag(bool b) { out.push_back(b ? 1 : 0); }
  template <class T>
  void vec(const std::vector<T>& v) {
    u32(static_cast<uint32_t>(v.size()));
    const uint8_t* b = reinterpret_cast<const uint8_t*>(v.data());
    out.insert(out.end(), b, b + v.size() * sizeof(T));
  }
  void v3(const Vec3& v) { for (double x : v) f64(x); }
  void mesh(const MeshBuf& m) {
    vec(m.pos); vec(m.norm); vec(m.uv); vec(m.col); vec(m.wind); vec(m.order); vec(m.ao); vec(m.idx);
    u32(m.count);
    flag(m.hasColK);
    u32(static_cast<uint32_t>(m.colK.size()));
    for (const auto& k : m.colK) vec(k);
    flag(m.hasTl); vec(m.tl);
    flag(m.hasOrg); vec(m.org);
    flag(m.hasLo); vec(m.lo);
    flag(m.hasCarRuns); vec(m.carRuns);
  }
  void site(const ClusterTemplate::SiteL& s) {
    v3(s.pos); v3(s.dir); v3(s.wind); f64(s.order); f64(s.ao);
    flag(s.stem.has_value());
    if (s.stem) { v3(s.stem->pos); v3(s.stem->dir); f64(s.stem->r); }
  }
};

struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  bool ok = true;
  template <class T>
  T raw() {
    T v{};
    if (size_t(end - p) < sizeof(T)) { ok = false; return v; }
    std::memcpy(&v, p, sizeof(T));
    p += sizeof(T);
    return v;
  }
  uint32_t u32() { return raw<uint32_t>(); }
  double f64() { return raw<double>(); }
  bool flag() { return raw<uint8_t>() != 0; }
  template <class T>
  void vec(std::vector<T>& v) {
    const uint32_t n = u32();
    if (!ok || size_t(end - p) / sizeof(T) < n) { ok = false; return; }
    v.resize(n);
    if (n) std::memcpy(v.data(), p, n * sizeof(T));
    p += n * sizeof(T);
  }
  void v3(Vec3& v) { for (double& x : v) x = f64(); }
  void mesh(MeshBuf& m) {
    vec(m.pos); vec(m.norm); vec(m.uv); vec(m.col); vec(m.wind); vec(m.order); vec(m.ao); vec(m.idx);
    m.count = u32();
    m.hasColK = flag();
    const uint32_t nk = u32();
    if (!ok || nk > 8) { ok = false; return; }
    m.colK.resize(nk);
    for (auto& k : m.colK) vec(k);
    m.hasTl = flag(); vec(m.tl);
    m.hasOrg = flag(); vec(m.org);
    m.hasLo = flag(); vec(m.lo);
    m.hasCarRuns = flag(); vec(m.carRuns);
  }
  void site(ClusterTemplate::SiteL& s) {
    v3(s.pos); v3(s.dir); v3(s.wind); s.order = f64(); s.ao = f64();
    if (flag()) {
      Grower::Stem st{};
      v3(st.pos); v3(st.dir); st.r = f64();
      s.stem = st;
    }
  }
};

}  // namespace

uint64_t clusterPoolKey(const PlantParams& ref) {
  Fnv h;
  auto value = [&](int i, double v, const Str* s) {
    h.num(i);
    if (s) { h.num(-1); h.bytes(s->s, s->n); h.num(s->n); }
    else h.num(v);
  };
  for (int i = 0; i < kParamsFieldCount; i++) {
    const Str* s = nullptr;
    const double v = getParam(ref.cfg, i, &s);
    value(i, v, s);
  }
  h.num(double(ref.perOrder.size()));
  for (const ParamOverride& o : ref.perOrder) {
    h.num(o.present ? double(o.sets.size()) : -1);
    for (const ParamOverride::Set& st : o.sets) value(st.field, st.v, kParamFields[st.field].kind == ParamKind::str && !st.s.null ? &st.s : nullptr);
  }
  return h.h;
}

const std::vector<ClusterTemplate>* findClusterPool(uint64_t key) {
  auto& K = kept();
  for (size_t i = 0; i < K.size(); i++)
    if (K[i].key == key) {
      Kept k = std::move(K[i]);
      K.erase(K.begin() + static_cast<std::ptrdiff_t>(i));
      K.push_back(std::move(k));
      return K.back().pool.get();
    }
  return nullptr;
}

const std::vector<ClusterTemplate>* keepClusterPool(uint64_t key, std::vector<ClusterTemplate>&& pool) {
  auto& K = kept();
  for (size_t i = 0; i < K.size(); i++)
    if (K[i].key == key) { K.erase(K.begin() + static_cast<std::ptrdiff_t>(i)); break; }
  K.push_back({key, std::make_unique<std::vector<ClusterTemplate>>(std::move(pool))});
  while (K.size() > size_t(CLUSTER_POOLS_KEPT)) K.pop_front();
  return K.back().pool.get();
}

void clearClusterPools() { kept().clear(); }

void writeClusterPool(const std::vector<ClusterTemplate>& pool, std::vector<uint8_t>& out) {
  Writer w{out};
  w.u32(POOL_MAGIC);
  w.u32(POOL_FORMAT);
  w.u32(static_cast<uint32_t>(pool.size()));
  for (const ClusterTemplate& t : pool) {
    w.mesh(t.wood);
    w.u32(static_cast<uint32_t>(t.levels.size()));
    for (const MeshBuf& m : t.levels) w.mesh(m);
    w.flag(t.needles);
    w.f64(t.bound); w.f64(t.lodSize); w.f64(t.S); w.f64(t.r0);
    for (double d : t.desc) w.f64(d);
    w.v3(t.dir0);
    w.u32(static_cast<uint32_t>(t.sites.size()));
    for (const auto& s : t.sites) { w.site(s.site); w.site(s.ly); }
  }
}

bool readClusterPool(const uint8_t* p, size_t n, std::vector<ClusterTemplate>& out) {
  Reader r{p, p + n};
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
    t.bound = r.f64(); t.lodSize = r.f64(); t.S = r.f64(); t.r0 = r.f64();
    for (double& d : t.desc) d = r.f64();
    r.v3(t.dir0);
    const uint32_t ns = r.u32();
    if (!r.ok || size_t(r.end - r.p) < ns) return false;
    t.sites.resize(ns);
    for (auto& s : t.sites) { r.site(s.site); r.site(s.ly); }
    if (!r.ok) return false;
  }
  return r.ok && r.p == r.end;
}

}  // namespace verdant
