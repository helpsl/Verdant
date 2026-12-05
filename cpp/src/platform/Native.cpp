// A native build's host: the callbacks the embedding program registers with VerdantSetHooks.
#include "../../include/Verdant.h"
#include "../Host.hpp"
#include <cstdint>

namespace {
VerdantPassCallback gPass = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set by the C interface's VerdantSetHooks
VerdantPoolCallback gPool = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set by the C interface's VerdantSetHooks
void* gUser = nullptr;               // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the host's context, set by VerdantSetHooks
} // namespace

extern "C" void VerdantSetHooks(VerdantPassCallback onPass, VerdantPoolCallback onPool, void* user) {
  gPass = onPass;
  gPool = onPool;
  gUser = user;
}

namespace verdant::host {
void OnPass(const char* name, uint32_t nameLength, double fraction) {
  if (gPass) gPass(gUser, name, nameLength, fraction);
}
void OnClusterPool(uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount) {
  if (gPool) gPool(gUser, keyLow, keyHigh, bytes, byteCount);
}
} // namespace verdant::host
