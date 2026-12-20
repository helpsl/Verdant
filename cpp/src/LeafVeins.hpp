#pragma once

#include <cstdint>
#include <vector>

#include "Params.hpp"

namespace verdant {

// The leaves' vein texture (material.leafVenation; PlantOutput's Material.normalTexture):
// RGBA8, rows from v = 0; RGB the normal map, A the share of the light through the lamina
// passed. Empty (width 0) when leafVenation is None.
struct LeafVeinTexture {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> pixels;
  // A's mean over a blade (each row weighted by the blade's width there)
  double meanPassed = 1;
};
LeafVeinTexture LeafVeins(const Params& config);

} // namespace verdant
