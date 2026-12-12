// What the core tells its host while a function runs: api/Verdant.vdef's events. Defined per
// platform: the WebAssembly module's imports (src/platform/Wasm.cpp), or the callbacks
// VerdantSetEvents registers (src/platform/Native.cpp).
#pragma once

#include <cstdint>

namespace verdant::host {

// A pass as it starts; fraction is of the whole build.
void OnProgress(const char* pass, uint32_t passLength, double fraction);
// A twig-cluster pool baked; VerdantAdoptPool takes the key and bytes back.
void OnClusterPool(uint64_t key, const uint8_t* pool, uint32_t poolLength);

} // namespace verdant::host
