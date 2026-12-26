// The surfaces of fruit skin and petals: whether a plant patterns them, their maps
// (PlantMaterials.fruitSkin, PlantMaterials.petals) and the maps' glTF forms.
//   FruitSkinPatterned(config), PetalsPatterned(config) -> bool
//   FruitSkinMaps(config) -> const FruitSkinTexture&
//   PetalMaps(config) -> const PetalTexture&
//   PetalColors(config) -> PetalShades
//   FruitSkinGltf(config, maps), PetalGltf(config, maps) -> images
//   FruitSkinLayoutOf(config) -> FruitSkinLayout, PetalLayoutOf(config) -> PetalLayout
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

// An ordinary petal's half-width over its length, with more than six petals and with six or
// fewer (before its cup and a corolla tube widen it)
inline constexpr double PETAL_HALF_WIDTH_MANY = 0.30, PETAL_HALF_WIDTH = 0.42;

// The skin's pattern as its maps lay it out (PlantOutput's FruitSkin): the parameters as they
// read them, the outline's arc and girth (m) at OUTLINE_STEPS + 1 even steps of v, and the
// maps' own measures (shares, and ratios of a spacing).
struct FruitSkinLayout {
  static constexpr int OUTLINE_STEPS = 32;
  double stripes = 0, russet = 0, lenticelSpacing = 0, lenticelRadius = 0, glandSpacing = 0, netSpacing = 0;
  double meridian = 0;
  std::vector<double> arcs, girths;
  double stripeShare = 0, fineFrom = 0, fineFull = 0, stripeWander = 0, russetStalkEnd = 0, russetStalkBias = 0, lenticelSpread = 0, lenticelRise = 0;
  double glandRadius = 0, glandDepth = 0, glandSpread = 0, netHalfWidth = 0, netHeight = 0, netCrossShare = 0, netCrossSize = 0, netCrossStrength = 0, corkRoughness = 0;
  uint32_t seed = 0;
};
FruitSkinLayout FruitSkinLayoutOf(const Params& config);

// The petals' pattern as their map lays it out (PlantOutput's PetalPattern), in shares of a
// petal's width and length, and an ordinary petal's width over its length.
struct PetalLayout {
  double veins = 0, veinReach = 0, veinFadeFrom = 0, veinHalfWidth = 0, veinWaver = 0, eye = 0, eyeRounding = 0, eyeSoftness = 0;
  double spots = 0, spotReach = 0, spotFrom = 0, spotAcrossFrom = 0, spotAcrossTo = 0, spotRadius = 0, marginFrom = 0, marginTipFrom = 0, widthRatio = 0;
  uint32_t seed = 0;
};
PetalLayout PetalLayoutOf(const Params& config);

} // namespace verdant
