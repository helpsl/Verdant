#pragma once

#include <cstdint>
#include <vector>

#include "Params.hpp"

namespace verdant {

// A bark pattern's maps (PlantOutput's BarkTexture), one tile BARK_TILE_ACROSS pattern
// sizes round a stem and BARK_TILE_ALONG along it, repeating both ways; RGBA8, rows from
// v = 0 (the tile's base). normal: RGB glTF's normal map (R round the stem, G down it, B
// out of the bark), A 1. detail: R the occlusion, G the second colour's share, B the first
// colour's brightness over 2, A the height (1 the outer bark, 0 a furrow's floor). Both at
// full relief (glTF's normal scale and occlusion strength take wood.barkRelief01). Empty
// (width 0) for a Smooth pattern; kept, once made, for the library's life.
inline constexpr double BARK_TILE_ACROSS = 4, BARK_TILE_ALONG = 8;
struct BarkTexture {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> normal, detail;
};
const BarkTexture& BarkMaps(BarkPattern pattern);

} // namespace verdant
