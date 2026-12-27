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
  // With material.leafSori: the underside's (PlantOutput's Material.underside): RG its normal
  // as pixels', B the sori's cover (0..1), A as pixels'. Else empty.
  std::vector<uint8_t> undersidePixels;
  // A's mean over a blade (each row weighted by the blade's width there)
  double meanPassed = 1;
};
LeafVeinTexture LeafVeins(const Params& config);

// The veins as the texture lays them out (PlantOutput's LeafVenation and LeafUnderside's
// sori, which are None but on Pinnate venation): the parameters as it reads them, its own
// measures (× the lamina's length; shades of leafVeinShade01), and the light the lamina passes
// on the whole, from a coarse sampling of the veins, not the texture (1 with no venation).
struct LeafVenationLayout {
  double aspect = 0, peak = 0, pairs = 0, angleDeg = 0, relief = 0, shade = 0, net = 0, areoleSize = 0;
  double grooveDepth = 0, midribWidth = 0, midribTip = 0, parallelMidrib = 0, secondaryWidth = 0, secondaryMargin = 0, parallelWidth = 0, netWidth = 0;
  double midribShade = 0, secondaryShade = 0, netShade = 0, secondaryStart = 0, secondarySpan = 0, secondaryStagger = 0, secondaryJitter = 0, secondaryArch = 0;
  double secondaryFadeFrom = 0, secondaryFadeTo = 0, forkStart = 0, forkSpan = 0, crossVeinletShare = 0;
  LeafSori sori = LeafSori::None;
  double soriSize = 0, soriFrom = 0, soriTo = 0, soriRise = 0, soriShade = 0;
  double meanPassed = 1;
  uint32_t seed = 0;
};
LeafVenationLayout LeafVenationOf(const Params& config);

} // namespace verdant
