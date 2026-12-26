#pragma once

#include <cstdint>
#include <vector>

#include "Params.hpp"

namespace verdant {

// What a bark's tile is made from: its pattern and the shape controls it reads (wood.bark*:
// barkFurrowTwistDeg .. barkIrregularity01, the old bark's too). The defaults are the
// patterns' own look.
struct BarkShape {
  BarkPattern pattern = BarkPattern::Smooth;
  double twistDeg = 0, interlace = 0, ridgeBreak = 0.5, furrowToRidge = 0.3, ridgeFlat = 0, plateAspect = 0, crackDepth = 1;
  double lenticelLength = 1, lenticelSpacing = 0, peelCurl = 0, peelShare = 0, irregularity = 0.5;
  double crackSpacing = 0;
  bool operator<(const BarkShape& other) const;
  bool operator==(const BarkShape& other) const;
};
// pattern's shape from the plant's wood.bark* controls, those it doesn't read at their defaults
BarkShape BarkShapeOf(const Params& params, BarkPattern pattern);

// A bark's maps (PlantOutput's BarkTexture), one tile BARK_TILE_ACROSS pattern sizes round a
// stem and BARK_TILE_ALONG along it, repeating both ways; RGBA8, rows from v = 0 (the tile's
// base). normal: RGB glTF's normal map (R round the stem, G down it, B out of the bark), A 1.
// detail: R the occlusion, G the second colour's share, B the first colour's brightness over
// 2, A the height (1 the outer bark, 0 a furrow's floor). Both at full relief (glTF's normal
// scale and occlusion strength take wood.barkRelief01). Empty (width 0) for a Smooth pattern.
// The last few shapes' maps are kept, so a plant built again keeps its bark's.
inline constexpr double BARK_TILE_ACROSS = 4, BARK_TILE_ALONG = 8;
struct BarkTexture {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> normal, detail;
};
const BarkTexture& BarkMaps(const BarkShape& shape);
// the pattern's own look (every control at its default)
const BarkTexture& BarkMaps(BarkPattern pattern);

} // namespace verdant
