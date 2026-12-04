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
#include <memory>

#include "pack.hpp"
#include "params.hpp"

namespace {
std::unique_ptr<verdant::Tape> gTape;
}  // namespace

// 0: grown (the tape is ready); otherwise the parameters' DecodeError.
VERDANT_EXPORT(vd_generate) int vd_generate(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams pp;
  const verdant::DecodeError e = verdant::decodeParams(params, n, pp);
  if (e != verdant::DecodeError::ok) return static_cast<int>(e);
  gTape = std::make_unique<verdant::Tape>();
  {
    verdant::Plant plant(pp, nullptr);
    plant.g->grow();
    verdant::packPlant(*gTape, *plant.g);
  }
  return 0;
}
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
