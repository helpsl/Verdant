// A native build's host: the callbacks the embedding program registers with VerdantSetHooks.
// Built into the native libraries only (cpp/CMakeLists.txt).
#include "../../include/Verdant.h"
#include "../Host.hpp"
#include <cstdint>

namespace {
VerdantPassCallback gPass = nullptr;
VerdantPoolCallback gPool = nullptr;
void* gUser = nullptr;
} // namespace

extern "C" void VerdantSetHooks(VerdantPassCallback onPass, VerdantPoolCallback onPool, void* user) {
  gPass = onPass;
  gPool = onPool;
  gUser = user;
}

namespace verdant::host {
void OnPass(const char* name, uint32_t len, double fraction) {
  if (gPass) gPass(gUser, name, len, fraction);
}
void OnClusterPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len) {
  if (gPool) gPool(gUser, keyLo, keyHi, bytes, len);
}
} // namespace verdant::host
