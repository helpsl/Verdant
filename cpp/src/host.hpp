// What the core tells its host while a plant grows. Each platform gives these
// (src/platform/wasm.cpp: the module's imports; src/platform/native.cpp: the callbacks
// vd_set_hooks registers).
#pragma once

#include <cstdint>

namespace verdant::host {

// A pass as it starts: its name and the build's fraction done.
void pass(const char* name, uint32_t len, double fraction);
// A twig-cluster pool baked: its key as two halves and its bytes (vd_adopt_pool takes them back).
void pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);

}  // namespace verdant::host
