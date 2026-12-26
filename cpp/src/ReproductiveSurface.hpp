// The surfaces of fruit skin and petals: whether a plant patterns them, their maps
// (PlantMaterials.fruitSkin, PlantMaterials.petals) and the maps' glTF forms.
//   FruitSkinPatterned(config), PetalsPatterned(config) -> bool
//   FruitSkinMaps(config) -> const FruitSkinTexture&
//   PetalMaps(config) -> const PetalTexture&
//   PetalColors(config) -> PetalShades
//   FruitSkinGltf(config, maps), PetalGltf(config, maps) -> images
#pragma once

#include <cstdint>
#include <vector>

#include "Base.hpp"
#include "Params.hpp"

namespace verdant {

// Where a reproductive mesh's u starts on each patterned surface, as the grower marks them;
// Pack splits the surfaces into parts of their own by it and takes the offset off.
constexpr double FRUIT_SKIN_U = 2, PETAL_U = 4, COROLLA_TUBE_U = 6;

bool FruitSkinPatterned(const Params& config);
bool PetalsPatterned(const Params& config);
// A fused corolla's lobes round its tube (flower.petalCount, 3 .. 60).
double PetalLobes(const Params& config);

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

// A petal's colour at its base and its tip (v 0, 1), as the grower colours the petals.
struct PetalShades {
  Vec3 base, tip;
};
PetalShades PetalColors(const Params& config);

// The skin's glTF maps: albedo, the ripe skin's base colour (RGB sRGB-encoded, as glTF's; A
// 1), its blush baked toward the light; surface, R the clear coat's share, G the roughness
// over roughnessFactor (B 0, A 1), empty with no pattern. width × height:
// FruitSkinTexture's, or a blush's own where there is no pattern.
struct FruitSkinImages {
  uint32_t width = 0, height = 0;
  std::vector<uint8_t> albedo, surface;
  double roughnessFactor = 0;
};
FruitSkinImages FruitSkinGltf(const Params& config, const FruitSkinTexture& maps);

// The petals' glTF map, PetalTexture's size: RGB the petal's base colour (sRGB-encoded) on
// PetalColors' along v, A the light passed over transmissionScale times
// reproductiveTransmittance's.
struct PetalImage {
  std::vector<uint8_t> pixels;
  double transmissionScale = 1;
};
PetalImage PetalGltf(const Params& config, const PetalTexture& maps);

} // namespace verdant
