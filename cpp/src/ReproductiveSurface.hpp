// The surfaces of fruit skin and petals: whether a plant patterns them (its templates' u then
// offset by FRUIT_SKIN_U, PETAL_U or COROLLA_TUBE_U: VerdantConstants), and their maps
// (PlantMaterials.fruitSkin, PlantMaterials.petals).
//   FruitSkinPatterned(config), PetalsPatterned(config) -> bool
//   FruitSkinMaps(config) -> const FruitSkinTexture&
//   PetalMaps(config) -> const PetalTexture&
#pragma once

#include <cstdint>
#include <vector>

#include "Params.hpp"
#include "VerdantConstants.hpp"

namespace verdant {

bool FruitSkinPatterned(const Params& config);
bool PetalsPatterned(const Params& config);

// The fruit skin's maps over its uv (u round it, repeating; v from the stalk end to the tip),
// RGBA8, rows from v = 0. pattern: R the stripes' share, G the russet's, B the lenticels', A
// the netting's. normal: glTF's normal map (R along +u, G along -v, B out of the skin), A 1;
// empty without relief (oil glands, netting). Width 0: no map (a blush alone).
struct FruitSkinTexture {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> pattern, normal;
};
const FruitSkinTexture& FruitSkinMaps(const Params& config);

// A petal's map over its uv (u across, 0.5 its middle; v from its base to its tip), RGBA8,
// rows from v = 0: R the veins' share, G the spots', B the eye's, A the margin's (0 the middle,
// 1 the edge). Width 0 when the petals are plain.
struct PetalTexture {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> pixels;
};
const PetalTexture& PetalMaps(const Params& config);

} // namespace verdant
