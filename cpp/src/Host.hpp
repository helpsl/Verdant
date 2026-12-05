// What the core tells its host while a plant grows. Defined per platform: the wasm module's
// imports (src/platform/Wasm.cpp), or the callbacks VerdantSetHooks registers
// (src/platform/Native.cpp).
#pragma once

#include <cstdint>

namespace verdant::host {

// A pass as it starts; fraction is of the whole build.
void OnPass(const char* name, uint32_t nameLength, double fraction);
// A twig-cluster pool baked; VerdantAdoptPool takes the key and bytes back.
void OnClusterPool(uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount);

} // namespace verdant::host
