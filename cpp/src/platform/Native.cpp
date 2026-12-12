// A native build's host: the callbacks the embedding program registers with VerdantSetEvents.
#include <cstdint>

#include "../Host.hpp"
#include "Verdant.h"

namespace {
VerdantProgressCallback gProgress = nullptr;       // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set by the C interface's VerdantSetEvents
VerdantClusterPoolCallback gClusterPool = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set by the C interface's VerdantSetEvents
void* gUser = nullptr;                             // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the host's context, set by VerdantSetEvents
} // namespace

extern "C" void VerdantSetEvents(VerdantProgressCallback onProgress, VerdantClusterPoolCallback onClusterPool, void* user) {
  gProgress = onProgress;
  gClusterPool = onClusterPool;
  gUser = user;
}

namespace verdant::host {
void OnProgress(const char* pass, uint32_t passLength, double fraction) {
  if (gProgress) gProgress(gUser, pass, passLength, fraction);
}
void OnClusterPool(uint64_t key, const uint8_t* pool, uint32_t poolLength) {
  if (gClusterPool) gClusterPool(gUser, key, pool, poolLength);
}
} // namespace verdant::host
