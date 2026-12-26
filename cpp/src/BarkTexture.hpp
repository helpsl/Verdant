#pragma once

#include <cstdint>
#include <vector>

#include "Params.hpp"

namespace verdant {

// What a bark's tile is made from: its pattern, the shape controls it reads (wood.bark*:
// barkFurrowTwistDeg .. barkIrregularity01; the old bark's wood.oldBark* where set) and its
// seed (wood.barkSeed). The defaults are the patterns' own look.
struct BarkShape {
  BarkPattern pattern = BarkPattern::Smooth;
  double twistDeg = 0, interlace = 0, ridgeBreak = 0.5, furrowToRidge = 0.3, ridgeFlat = 0, plateAspect = 0, crackDepth = 1;
  double lenticelLength = 1, lenticelSpacing = 0, peelCurl = 0, peelShare = 0, irregularity = 0.5;
  double crackSpacing = 0;
  uint32_t seed = 0;
  bool operator<(const BarkShape& other) const;
  bool operator==(const BarkShape& other) const;
};
// the bark's (or with old, the old bark's) shape controls as the bake reads them: clamped to
// their ranges, a "0: the pattern's own" one raised to its least, whatever the pattern
// (PlantOutput's BarkShape)
BarkShape BarkControlsOf(const Params& params, bool old);
// pattern's shape from those controls, those it doesn't read at their defaults
BarkShape BarkShapeOf(const Params& params, BarkPattern pattern, bool old = false);
// wood.barkSeed as a whole number
uint32_t BarkSeed(const Params& params);

// the deepest furrow at full relief, in pattern sizes
inline constexpr double BARK_DEPTH = 0.35;

// A pattern's own measures with its shape (PlantOutput's BarkMeasures): sizes in pattern
// sizes, depths and heights shares of the furrow's depth; 0 where it has no such thing.
struct BarkMeasures {
  double unitWidth = 0, unitLength = 0, blockWidth = 0, blockLength = 0, crossCrackDepth = 0, crossCrackHalfWidth = 0;
  double fissureSpacing = 0, fissureLength = 0, fissureDepth = 0, lensWidth = 0, lensLength = 0, layerCount = 0, flakeLift = 0, strandWidth = 0;
  double heightSpread = 0, toneSpread = 0, lenticelShare = 0, smallLenticel = 0, smallLenticelShare = 0, shedShare = 0, curlReach = 0;
  double ringScarWidth = 0, parastichyLean = 0, weatheringWidth = 0, weatheringLength = 0;
};
BarkMeasures BarkMeasuresOf(const BarkShape& shape);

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
