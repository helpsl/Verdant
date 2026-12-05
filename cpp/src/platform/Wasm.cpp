// The WebAssembly module's platform: its runtime (just enough for libc++'s containers,
// with no imports but the host's two hooks) and those hooks. Built into the wasm module
// only (cpp/CMakeLists.txt); a native build uses the platform's runtime (src/platform/Native.cpp).
//
// The module is built for wasm32-wasi with wasi-libc and libc++, but links none of
// the parts that talk to a host (stdio, files, clocks). malloc is wasi-libc's
// dlmalloc, which grows memory with memory.grow. A failed allocation or a libc++
// assertion traps: the core has no recovery from either, and a trap reaches the
// JavaScript caller as a RuntimeError.
#include <cstdlib>
#include <new>

#include "../Host.hpp"

void* operator new(std::size_t n) {
  if (void* p = std::malloc(n ? n : 1)) return p;
  __builtin_trap();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

// libc++ reports a failed hardening check or a length_error here (we build with
// -fno-exceptions). Its own version prints to stderr, which would import WASI.
#include <__verbose_abort>
_LIBCPP_BEGIN_NAMESPACE_STD
[[noreturn]] void __libcpp_verbose_abort(const char*, ...) { __builtin_trap(); }
_LIBCPP_END_NAMESPACE_STD

// Static constructors: the host calls _initialize once after instantiating (the WASI
// reactor convention), before any other export. The module never exits, so static
// destructors are never registered (__cxa_atexit does nothing).
extern "C" void __wasm_call_ctors(void);
extern "C" __attribute__((export_name("_initialize"))) void _initialize(void) {
  static bool done = false;
  if (done) return;
  done = true;
  __wasm_call_ctors();
}
extern "C" int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }

// abort() (verdant::trap) and friends: trap instead of wasi-libc's versions, which
// import proc_exit.
extern "C" void abort(void) { __builtin_trap(); }

// The host's hooks: imports the glue gives (src/VerdantWasm.js).
extern "C" __attribute__((import_module("env"), import_name("VerdantOnPass"))) void VerdantOnPass(const char* name, uint32_t len, double fraction);
extern "C" __attribute__((import_module("env"), import_name("VerdantOnClusterPool"))) void VerdantOnClusterPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);

namespace verdant::host {
void OnPass(const char* name, uint32_t len, double fraction) { VerdantOnPass(name, len, fraction); }
void OnClusterPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len) { VerdantOnClusterPool(keyLo, keyHi, bytes, len); }
} // namespace verdant::host
