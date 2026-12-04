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
