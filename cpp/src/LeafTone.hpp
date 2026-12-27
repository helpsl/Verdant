#pragma once

#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"

namespace verdant {

// A leaf's own tone (material.leafPigmentSpread01, leafAlbedoSpread01, leafShadePigment01):
// how much more or less chlorophyll it has than the plant's mean, and its brightness.
// pigment, -1 .. 1, times PigmentMax: the exponent of colour × (colour / its greatest
// channel)^exponent, so more pigment takes more of the red and blue a leaf already absorbs
// than of its green.
struct LeafTone {
  // the exponent at leafPigmentSpread01 1 (about the spread measured within one crown)
  static constexpr double PIGMENT_EXPONENT = 0.25;
  double spread = 0, albedoSpread = 0, shade = 0;
  explicit LeafTone(const Params& config)
      : spread(Clamp(config.leafPigmentSpread, 0, 1)), albedoSpread(Clamp(config.leafAlbedoSpread, 0, 0.5)), shade(Clamp(config.leafShadePigment, 0, 1)) {}
  double pigmentMax() const { return spread * PIGMENT_EXPONENT; }
  // an instance row's (its base, its length axis and its light, instanceLight 0.22 .. 1): -1 .. 1
  double pigment(const float* row) const {
    if (spread <= 0) return 0;
    const double chance = rowChance(row, 23) * 2 - 1, shaded = 1 - 2 * Clamp((row[18] - 0.22) / 0.78, 0, 1);
    return Clamp(Mix(chance, shaded, shade), -1, 1);
  }
  // the albedo's scale of a leaf at base along axis
  double brightness(const Vec3& base, const Vec3& axis) const {
    if (albedoSpread <= 0) return 1;
    const float row[12] = {float(base[0]), float(base[1]), float(base[2]), 0, 0, 0, 0, 0, 0, float(axis[0]), float(axis[1]), float(axis[2])};
    return 1 + albedoSpread * (rowChance(row, 29) - 0.5);
  }

private:
  // 0 .. 1 from a row's base and length axis (leaves paired at one node differ by their axes)
  static double rowChance(const float* row, uint32_t salt) { return Hash32(row[0], row[1], row[2], row[9], row[10], row[11], salt) / 4294967296.0; }
};

// a twig cluster's leaves' and its own share of the spread each (together the whole of it)
constexpr double CLUSTER_PIGMENT_SHARE = 0.7071067811865476;

// colour × (colour / its greatest channel)^exponent, each of its keys
inline Color Pigmented(const Color& color, double exponent) {
  if (exponent == 0) return color;
  Color out = color;
  for (int key = 0; key + 2 < color.count; key += 3) {
    const double most = js::Max(color[key], js::Max(color[key + 1], color[key + 2]));
    if (!(most > 1e-4)) continue;
    for (int k = 0; k < 3; k++) out[key + k] = color[key + k] * js::Pow(js::Max(color[key + k] / most, 1e-3), exponent);
  }
  return out;
}

} // namespace verdant
