// The module's exports: the C ABI the JavaScript glue (and later engines) call.
//
// So far the foundations only: memory exchange and the build version. The growth
// passes join as they are ported (docs/cpp-port.md has the order).
#include <cstdint>
#include <cstdlib>

#include "base.hpp"

#if defined(__wasm__)
#define VERDANT_EXPORT(name) extern "C" __attribute__((export_name(#name)))
#else
#define VERDANT_EXPORT(name) extern "C" __attribute__((visibility("default")))
#endif

namespace verdant {
// The JavaScript core's BUILD_VERSION this port follows (src/verdant-core.js). The
// port's output must equal that core's at this version.
inline constexpr int kBuildVersion = 17;
}  // namespace verdant

// Memory for the host to write inputs into and read outputs from (wasm linear memory).
VERDANT_EXPORT(vd_alloc) void* vd_alloc(uint32_t bytes) { return std::malloc(bytes ? bytes : 1); }
VERDANT_EXPORT(vd_free) void vd_free(void* p) { std::free(p); }

VERDANT_EXPORT(vd_build_version) int vd_build_version() { return verdant::kBuildVersion; }

// ---- a plant: grown from the packed parameters (cpp/js/params-pack.js), packed as the
// API's output on a tape (src/pack.hpp) the glue reads back (src/verdant-wasm.js) ----
#include <cstring>
#include <memory>

#include "pack.hpp"
#include "params.hpp"

namespace {
std::unique_ptr<verdant::Tape> gTape;
}  // namespace

// What the host hears while a plant grows (imports; src/verdant-wasm.js gives them):
// each pass as it starts (name, the build's fraction done), and each cluster pool baked (its
// key as two halves, its bytes: vd_adopt_pool takes them back, in this module or another).
#if defined(__wasm__)
#define VERDANT_IMPORT(name) extern "C" __attribute__((import_module("env"), import_name(#name)))
VERDANT_IMPORT(vd_on_pass) void vd_on_pass(const char* name, uint32_t len, double fraction);
VERDANT_IMPORT(vd_on_cluster_pool) void vd_on_cluster_pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
#else
static void vd_on_pass(const char*, uint32_t, double) {}
static void vd_on_cluster_pool(uint32_t, uint32_t, const uint8_t*, uint32_t) {}
#endif

namespace {
struct Hooks {
  void pass(const char* name, double f) const { vd_on_pass(name, static_cast<uint32_t>(std::strlen(name)), f); }
  void pool(uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) const {
    std::vector<uint8_t> bytes;
    verdant::writeClusterPool(pool, bytes);
    vd_on_cluster_pool(static_cast<uint32_t>(key), static_cast<uint32_t>(key >> 32), bytes.data(), static_cast<uint32_t>(bytes.size()));
  }
};
}  // namespace

// 0: grown (the tape is ready); otherwise the parameters' DecodeError.
VERDANT_EXPORT(vd_generate) int vd_generate(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams pp;
  const verdant::DecodeError e = verdant::decodeParams(params, n, pp);
  if (e != verdant::DecodeError::ok) return static_cast<int>(e);
  gTape = std::make_unique<verdant::Tape>();
  const Hooks h;
  auto onPass = [&h](const char* name, double f) { h.pass(name, f); };
  auto onPool = [&h](uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) { h.pool(key, pool); };
  verdant::GrowHooks hooks;
  hooks.onPass = onPass;
  hooks.onClusterPool = onPool;
  {
    verdant::Plant plant(pp, &hooks);
    plant.g->grow();
    verdant::packPlant(*gTape, *plant.g);
  }
  return 0;
}
// A pool a module baked (vd_on_cluster_pool's key and bytes), kept here: 1 taken, 0 not
// (bytes of another layout). One already kept stays as it is.
VERDANT_EXPORT(vd_adopt_pool) int vd_adopt_pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len) {
  const uint64_t key = (uint64_t(keyHi) << 32) | keyLo;
  if (verdant::findClusterPool(key)) return 1;
  std::vector<verdant::ClusterTemplate> pool;
  if (!verdant::readClusterPool(bytes, len, pool)) return 0;
  verdant::keepClusterPool(key, std::move(pool));
  return 1;
}
// the pools kept let go (a test's fresh start)
VERDANT_EXPORT(vd_clear_pools) void vd_clear_pools() { verdant::clearClusterPools(); }
VERDANT_EXPORT(vd_tape_ops) const double* vd_tape_ops(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->ops.size()) : 0;
  return gTape ? gTape->ops.data() : nullptr;
}
VERDANT_EXPORT(vd_tape_chars) const char* vd_tape_chars(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->chars.size()) : 0;
  return gTape ? gTape->chars.data() : nullptr;
}
VERDANT_EXPORT(vd_tape_bufs) uint32_t vd_tape_bufs() { return gTape ? static_cast<uint32_t>(gTape->bufs.size()) : 0; }
// buffer i: its bytes, its type (Tape::BufType) and element count
VERDANT_EXPORT(vd_tape_buf) const uint8_t* vd_tape_buf(uint32_t i, uint32_t* type, uint32_t* count) {
  const verdant::Tape::Buf& b = gTape->bufs[i];
  *type = static_cast<uint32_t>(b.type);
  *count = b.count;
  return b.bytes.data();
}
// the tape let go (after the glue has copied it out)
VERDANT_EXPORT(vd_tape_free) void vd_tape_free() { gTape.reset(); }
