// What the core tells its host while a plant grows. Each platform gives these
// (src/platform/Wasm.cpp: the module's imports; src/platform/Native.cpp: the callbacks
// VerdantSetHooks registers).
#pragma once

#include <cstdint>

namespace verdant::host {

// A pass as it starts: its name and the build's fraction done.
void OnPass(const char* name, uint32_t len, double fraction);
// A twig-cluster pool baked: its key as two halves and its bytes (VerdantAdoptPool takes them back).
void OnClusterPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);

} // namespace verdant::host
