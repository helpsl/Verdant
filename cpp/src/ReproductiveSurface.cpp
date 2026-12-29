#include "ReproductiveSurface.hpp"

#include "Base.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace verdant {
namespace {
// texels round a fruit; along it as many as keep them square on a round fruit, a power of 2
constexpr uint32_t SKIN_WIDTH = 1024, SKIN_HEIGHT_MIN = 128, SKIN_HEIGHT_MAX = 1024;
// texels across a petal and along it
constexpr uint32_t PETAL_WIDTH = 256, PETAL_HEIGHT = 256;
// a petal's width over its length, for round spots
constexpr double PETAL_ASPECT = 0.8;
// the share of a fruit's girth its stripes cover
constexpr double STRIPE_SHARE = 0.45;
// an oil gland's pit: its radius and depth over the glands' spacing
constexpr double GLAND_RADIUS = 0.42, GLAND_DEPTH = 0.14;
// a netting ridge's half-width and height over its cells' size
constexpr double NET_HALF_WIDTH = 0.085, NET_HEIGHT = 0.07;
// russet's and netting's roughness (matte cork)
constexpr double MATTE_ROUGHNESS = 0.85;
// a petal's margin passes 1 + this × petalEdgeTranslucency01 the light its middle does
constexpr double EDGE_PASSES = 1.5;
// stripes: how far a band wanders (of its spacing) over patches the fruit's radius over this
// across; the count from which they turn to fine streaks, and fully
constexpr double STRIPE_WANDER = 0.4, STRIPE_WANDER_SCALE = 2.5, FINE_STRIPES_FROM = 12, FINE_STRIPES_FULL = 36;
// russet: patches the fruit's radius over this across, favoured by this much at the stalk end,
// falling to nothing by this far along
constexpr double RUSSET_SCALE = 3.2, RUSSET_STALK_BIAS = 0.45, RUSSET_STALK_END = 0.4;
// a lenticel's rise (× the spacing); the netting's crossing ridges: the share of cells
// crossed, their net's cells over the net's, and their strength
constexpr double LENTICEL_RISE = 0.02, NET_CROSS_SHARE = 0.35, NET_CROSS_CELLS = 2.2, NET_CROSS_STRENGTH = 0.7;
// a petal's veins: their waver (of their spacing), where they fade (of their reach), their
// soft edge (of the spacing); the spots' span along from the base and across; their size
// (× the root of the area each has); the eye's rounding off toward the margins and its edge's
// softness (of its reach); the margin's start across (from the middle) and along
constexpr double VEIN_WAVER = 0.05, VEIN_FADE_FROM = 0.55, VEIN_EDGE_FROM = 0.06, VEIN_EDGE_TO = 0.16, SPOT_FROM = 0.06, SPOT_ACROSS_FROM = 0.18, SPOT_ACROSS_SPAN = 0.64;
constexpr double SPOT_RADIUS = 0.3, EYE_ROUNDING = 0.35, EYE_SOFTNESS = 0.15, MARGIN_FROM = 0.55, MARGIN_TIP_FROM = 0.8;

uint32_t Mix32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}
uint32_t LatticeHash(int64_t i, int64_t j, int64_t k, uint32_t salt) {
  return Mix32(static_cast<uint32_t>(i) * 0x9e3779b1U ^ Mix32(static_cast<uint32_t>(j) * 0x85ebca77U ^ Mix32(static_cast<uint32_t>(k) + salt * 0xc2b2ae3dU)));
}
double Unit(int64_t i, int64_t j, int64_t k, uint32_t salt) { return LatticeHash(i, j, k, salt) / 4294967296.0; }

// value noise over space, 0 .. 1, a lattice cell a unit across
double Noise(const Vec3& p, uint32_t salt) {
  const double ix = js::Floor(p[0]), iy = js::Floor(p[1]), iz = js::Floor(p[2]);
  double tx = p[0] - ix, ty = p[1] - iy, tz = p[2] - iz;
  tx = tx * tx * (3 - 2 * tx);
  ty = ty * ty * (3 - 2 * ty);
  tz = tz * tz * (3 - 2 * tz);
  const auto x = static_cast<int64_t>(ix), y = static_cast<int64_t>(iy), z = static_cast<int64_t>(iz);
  auto at = [&](int64_t i, int64_t j, int64_t k) { return Unit(x + i, y + j, z + k, salt); };
  return Mix(Mix(Mix(at(0, 0, 0), at(1, 0, 0), tx), Mix(at(0, 1, 0), at(1, 1, 0), tx), ty), Mix(Mix(at(0, 0, 1), at(1, 0, 1), tx), Mix(at(0, 1, 1), at(1, 1, 1), tx), ty), tz);
}
double Fbm(const Vec3& p, uint32_t salt) {
  return 0.5 * Noise(p, salt) + 0.3 * Noise(vector3::Scale(p, 2.07), salt + 1) + 0.2 * Noise(vector3::Scale(p, 4.3), salt + 2);
}

// how far inside a cell (half the second nearest point's distance less the nearest's), the
// nearest's distance and its hash, in cells
struct Cells {
  double nearest = 9, inside = 9, id = 0;
};

// a bump's cross-section at d (its distance over its radius): 1 at its centre, 0 past its edge
double Bump(double d) {
  if (d >= 1) return 0;
  const double s = 1 - d * d;
  return s * s;
}

// The fruit's outline as the pericarp is built (GrowerReproduction's emitPericarp, without
// ribs, lean or bends): its radius at a share of its length, its length and girth
struct FruitShape {
  double radius = 0.002, length = 0.004, kept = 1, peakExponent = 1, endExponent = 1, peak = 0.5, taper = 0, flat = 0;
  explicit FruitShape(const Params& config) {
    radius = js::Max(0.002, config.fruitScale);
    length = js::Max(0.004, radius * 2 * config.fruitElongation);
    kept = 1 - Clamp(config.fruitTruncation, 0, 0.6);
    peak = Clamp(std::isnan(config.fruitPeak) ? 0.5 : config.fruitPeak, 0.18, 0.82);
    peakExponent = js::Log(0.5) / js::Log(peak);
    endExponent = !IsNull(config.fruitBluntness) ? Mix(1, 0.3, Clamp(config.fruitBluntness, 0, 1)) : (config.fruitElongation < 1.3 ? 0.6 : 1);
    taper = js::OrElse(config.fruitTaper, 0);
    flat = Clamp(js::OrElse(config.fruitFlatness, 0), 0, 0.8);
  }
  double radiusAt(double v) const {
    const double u = v * kept;
    double profile = js::Pow(js::Sin(js::Pow(u, peakExponent) * js::PI), endExponent);
    if (taper > 0.01 && u > peak) {
      const double pastPeak = (u - peak) / js::Max(0.05, 1 - peak);
      profile = Mix(profile, js::Pow(js::Max(0, 1 - pastPeak), 1.45), taper * js::Pow(pastPeak, 0.65));
    }
    return js::Max(1e-4, radius * profile);
  }
  Vec3 pointAt(double around, double v) const {
    const double r = radiusAt(v), theta = around * 2 * js::PI;
    return {r * js::Cos(theta), r * js::Sin(theta) * (1 - flat), v * kept * length};
  }
};

// Rows of cells spacing apart along the skin, each ring of them a whole number round it (so
// they meet where u wraps), a point jittered in each: cells about spacing across all over it.
// y is the length along the skin from the stalk end (m).
struct SkinGrid {
  std::vector<double> arcs, radii; // at SAMPLES + 1 even steps of v
  static constexpr int SAMPLES = 512;
  explicit SkinGrid(const FruitShape& shape) {
    double arc = 0;
    for (int k = 0; k <= SAMPLES; k++) {
      const double radius = shape.radiusAt(static_cast<double>(k) / SAMPLES);
      if (k > 0) arc += js::Hypot(radius - radii.back(), shape.kept * shape.length / SAMPLES);
      arcs.push_back(arc);
      radii.push_back(radius);
    }
  }
  double length() const { return arcs.back(); }
  double arcAt(double v) const {
    const double place = Clamp(v, 0, 1) * SAMPLES, below = js::Min(SAMPLES - 1, js::Floor(place));
    const auto k = static_cast<size_t>(below);
    return Mix(arcs[k], arcs[k + 1], place - below);
  }
  double radiusAtArc(double y) const {
    const auto upper = static_cast<size_t>(std::lower_bound(arcs.begin(), arcs.end(), Clamp(y, 0, length())) - arcs.begin());
    if (upper == 0) return radii[0];
    const double span = arcs[upper] - arcs[upper - 1];
    return Mix(radii[upper - 1], radii[upper], span > 0 ? (y - arcs[upper - 1]) / span : 0);
  }
  Cells cells(double around, double y, double girth, double spacing, uint32_t salt) const {
    double first = 81, second = 81;
    Cells out;
    const double row = js::Floor(y / spacing), lastRow = js::Floor(length() / spacing);
    for (double r = row - 1; r <= row + 1; r++) {
      if (r < 0 || r > lastRow) continue;
      const double ringCount = js::Max(1, js::Round(2 * js::PI * radiusAtArc((r + 0.5) * spacing) / spacing)), column = js::Floor(around * ringCount);
      for (double c = column - 1; c <= column + 1; c++) {
        const double wrapped = c - js::Floor(c / ringCount) * ringCount;
        const uint32_t hash = LatticeHash(static_cast<int64_t>(r), static_cast<int64_t>(wrapped), 0, salt);
        const double pointAround = (c + 0.15 + 0.7 * ((hash & 1023U) / 1023.0)) / ringCount, pointY = (r + 0.15 + 0.7 * (((hash >> 10) & 1023U) / 1023.0)) * spacing;
        const double dx = (around - pointAround) * girth, dy = y - pointY, d = dx * dx + dy * dy;
        if (d < first) {
          second = first;
          first = d;
          out.id = Mix32(hash) / 4294967296.0;
        } else if (d < second)
          second = d;
      }
    }
    out.nearest = js::Sqrt(first) / spacing;
    out.inside = 0.5 * (js::Sqrt(second) - js::Sqrt(first)) / spacing;
    return out;
  }
};

uint8_t Byte(double x) { return static_cast<uint8_t>(js::Round(Clamp(x, 0, 1) * 255)); }

uint32_t FruitSkinSeed(const Params& config) { return Hash32(js::Round(Clamp(config.fruitStripeCount, 0, 60)), config.fruitScale * 1e4, 0x5c1); }
uint32_t PetalSeed(const Params& config) { return Hash32(js::Round(Clamp(config.petalVeins, 0, 30)), js::Round(Clamp(config.petalSpots, 0, 80)), 0x9e7a1); }

FruitSkinTexture MakeFruitSkin(const Params& config) {
  FruitSkinTexture out;
  const double stripes = js::Round(Clamp(config.fruitStripeCount, 0, 60)), russet = Clamp(config.fruitRusset, 0, 1);
  const double lenticelSpacing = Clamp(config.fruitLenticelSpacing, 0, 0.02), glandSpacing = Clamp(config.fruitOilGlandSpacing, 0, 0.005),
               netSpacing = Clamp(config.fruitNettingSpacing, 0, 0.03);
  if (!(stripes >= 1 || russet > 0 || lenticelSpacing > 0 || glandSpacing > 0 || netSpacing > 0)) return out;
  const FruitShape shape(config);
  const SkinGrid grid(shape);
  // the skin's length from stalk to tip, over its girth, for square texels
  const double meridian = grid.length();
  uint32_t height = SKIN_HEIGHT_MIN;
  while (height < SKIN_HEIGHT_MAX && height * 1.41 < SKIN_WIDTH * meridian / (2 * js::PI * shape.radius)) height *= 2;
  const uint32_t width = SKIN_WIDTH;
  const size_t count = static_cast<size_t>(width) * height;
  std::vector<double> stripe(count, 0), russetNoise(count, 0), lenticel(count, 0), netting(count, 0), relief(count, 0);
  const double lenticelRadius = Clamp(config.fruitLenticelRadius, 0.03, 0.45);
  const uint32_t seed = FruitSkinSeed(config);
  for (uint32_t row = 0; row < height; row++) {
    const double v = (row + 0.5) / height, y = grid.arcAt(v), girth = 2 * js::PI * shape.radiusAt(v);
    for (uint32_t column = 0; column < width; column++) {
      const double around = (column + 0.5) / width;
      const Vec3 p = shape.pointAt(around, v);
      const size_t at = static_cast<size_t>(row) * width + column;
      if (stripes >= 1) {
        // bands round the fruit that wander and fray along it; many fine ones (an apple's
        // streaks) each of its own width and broken along its length
        const double wander = Fbm(vector3::Scale(p, STRIPE_WANDER_SCALE / shape.radius), seed) - 0.5, fray = Noise(vector3::Scale(p, 14 / shape.radius), seed + 7) - 0.5;
        const double phase = stripes * around + STRIPE_WANDER * wander;
        const double band = js::Floor(phase), within = phase - band;
        const auto bands = static_cast<int64_t>(stripes), which = ((static_cast<int64_t>(band) % bands) + bands) % bands;
        const double fine = SmoothStep(FINE_STRIPES_FROM, FINE_STRIPES_FULL, stripes), share = Mix(STRIPE_SHARE, 0.2 + 0.6 * Unit(which, 0, 0, seed + 9), fine);
        const double unbroken = Noise({static_cast<double>(which) * 7.3, v * 5, 0}, seed + 10) - 0.5 + 0.5 * (Unit(which, 1, 0, seed + 9) - 0.5);
        const double edge = js::Cos((within - 0.5) * 2 * js::PI) + 0.55 * fray - js::Cos(share * js::PI) - fine * 3 * js::Max(0.0, -unbroken);
        stripe[at] = SmoothStep(-0.12, 0.12, edge);
      }
      // (patches from the stalk end out)
      if (russet > 0) russetNoise[at] = Fbm(vector3::Scale(p, RUSSET_SCALE / shape.radius), seed + 11) + RUSSET_STALK_BIAS * (1 - SmoothStep(0, RUSSET_STALK_END, v));
      if (lenticelSpacing > 0) {
        const Cells cells = grid.cells(around, y, girth, lenticelSpacing, seed + 21);
        const double radius = lenticelRadius * (0.65 + 0.7 * cells.id);
        lenticel[at] = 1 - SmoothStep(radius * 0.7, radius * 1.15, cells.nearest);
        relief[at] += LENTICEL_RISE * lenticelSpacing * Bump(cells.nearest / radius);
      }
      if (glandSpacing > 0) {
        const Cells cells = grid.cells(around, y, girth, glandSpacing, seed + 31);
        relief[at] -= GLAND_DEPTH * glandSpacing * (0.7 + 0.6 * cells.id) * Bump(cells.nearest / GLAND_RADIUS);
      }
      if (netSpacing > 0) {
        // the net's ridges, and fainter ones crossing some of its cells
        const Cells coarse = grid.cells(around, y, girth, netSpacing, seed + 41), fine = grid.cells(around, y, girth, netSpacing / NET_CROSS_CELLS, seed + 43);
        const double ridge = 1 - SmoothStep(NET_HALF_WIDTH * 0.6, NET_HALF_WIDTH * 1.4, coarse.inside);
        const double crossing = coarse.id < NET_CROSS_SHARE ? NET_CROSS_STRENGTH * (1 - SmoothStep(NET_HALF_WIDTH * 0.4, NET_HALF_WIDTH * 1.1, fine.inside)) : 0;
        netting[at] = js::Max(ridge, crossing);
        relief[at] += NET_HEIGHT * netSpacing * js::Max(Bump(coarse.inside / (NET_HALF_WIDTH * 1.6)), crossing * Bump(fine.inside / (NET_HALF_WIDTH * 1.2)));
      }
    }
  }
  // the russet's threshold: the noise's quantile that covers russet01 of the skin's area
  double russetThreshold = 2;
  if (russet >= 1)
    russetThreshold = -1;
  else if (russet > 0) {
    std::vector<std::array<double, 2>> weighted(count);
    double area = 0;
    for (uint32_t row = 0; row < height; row++) {
      const double ring = shape.radiusAt((row + 0.5) / height);
      for (uint32_t column = 0; column < width; column++) {
        const size_t at = static_cast<size_t>(row) * width + column;
        weighted[at] = {russetNoise[at], ring};
        area += ring;
      }
    }
    std::sort(weighted.begin(), weighted.end(), [](const std::array<double, 2>& a, const std::array<double, 2>& b) { return a[0] > b[0]; });
    double covered = 0;
    for (const auto& [value, ring] : weighted) {
      covered += ring;
      if (covered >= russet * area) {
        russetThreshold = value;
        break;
      }
    }
  }
  out.width = width;
  out.height = height;
  out.pattern.resize(count * 4);
  const bool hasRelief = glandSpacing > 0 || netSpacing > 0;
  if (hasRelief) out.normal.resize(count * 4);
  const double alongTexel = meridian / height;
  for (uint32_t row = 0; row < height; row++) {
    const double v = (row + 0.5) / height, acrossTexel = 2 * js::PI * shape.radiusAt(v) / width;
    const uint32_t below = row > 0 ? row - 1 : row, above = row + 1 < height ? row + 1 : row;
    for (uint32_t column = 0; column < width; column++) {
      const size_t at = static_cast<size_t>(row) * width + column;
      uint8_t* texel = &out.pattern[at * 4];
      texel[0] = Byte(stripe[at]);
      texel[1] = Byte(russet > 0 ? SmoothStep(russetThreshold - 0.03, russetThreshold + 0.03, russetNoise[at]) : 0);
      texel[2] = Byte(lenticel[at]);
      texel[3] = Byte(netting[at]);
      if (!hasRelief) continue;
      const uint32_t left = (column + width - 1) % width, right = (column + 1) % width;
      const double slopeU = (relief[row * width + right] - relief[row * width + left]) / (2 * acrossTexel);
      const double slopeV = (relief[above * width + column] - relief[below * width + column]) / ((above - below) * alongTexel);
      const double length = js::Sqrt(1 + slopeU * slopeU + slopeV * slopeV);
      // the normal (-slopeU, -slopeV, 1): R along +u, G along -v, B out of the skin
      uint8_t* normal = &out.normal[at * 4];
      normal[0] = Byte(0.5 - 0.5 * slopeU / length);
      normal[1] = Byte(0.5 + 0.5 * slopeV / length);
      normal[2] = Byte(0.5 + 0.5 / length);
      normal[3] = 255;
    }
  }
  return out;
}

PetalTexture MakePetals(const Params& config) {
  PetalTexture out;
  const double veins = js::Round(Clamp(config.petalVeins, 0, 30)), veinReach = Clamp(config.petalVeinReach, 0.05, 1);
  const double eye = Clamp(config.petalEyeReach, 0, 0.9), spots = js::Round(Clamp(config.petalSpots, 0, 80)), spotReach = Clamp(config.petalSpotReach, 0.05, 1);
  const uint32_t seed = PetalSeed(config);
  // the spots: scattered over the petal's middle from its base to spotReach, smaller outward
  struct Spot {
    double u, v, radius;
  };
  std::vector<Spot> spotPlaces;
  const double spotArea = js::Max(0.01, (spotReach - SPOT_FROM) * SPOT_ACROSS_SPAN);
  for (double k = 0; k < spots; k++) {
    const double v = SPOT_FROM + (spotReach - SPOT_FROM) * (Hash32(seed, k, 1) / 4294967296.0), u = SPOT_ACROSS_FROM + SPOT_ACROSS_SPAN * (Hash32(seed, k, 2) / 4294967296.0);
    spotPlaces.push_back({u, v, SPOT_RADIUS * js::Sqrt(spotArea / spots) * (0.6 + 0.6 * (Hash32(seed, k, 3) / 4294967296.0)) * (1.15 - 0.4 * v / spotReach)});
  }
  out.width = PETAL_WIDTH;
  out.height = PETAL_HEIGHT;
  out.pixels.resize(static_cast<size_t>(PETAL_WIDTH) * PETAL_HEIGHT * 4);
  for (uint32_t row = 0; row < PETAL_HEIGHT; row++) {
    const double v = (row + 0.5) / PETAL_HEIGHT;
    for (uint32_t column = 0; column < PETAL_WIDTH; column++) {
      const double u = (column + 0.5) / PETAL_WIDTH, across = js::Abs(2 * u - 1);
      double vein = 0;
      if (veins >= 1 && v < veinReach) {
        // each vein at its place across, wavering a little, fading toward its end
        const double place = u * veins - 0.5, nearest = Clamp(js::Round(place), 0, veins - 1);
        const double offset = place - nearest - VEIN_WAVER * js::Sin(v * 7 + nearest * 2.1);
        const double strength = (1 - SmoothStep(veinReach * VEIN_FADE_FROM, veinReach, v)) * (0.65 + 0.35 * (1 - v / veinReach));
        vein = strength * (1 - SmoothStep(VEIN_EDGE_FROM, VEIN_EDGE_TO, js::Abs(offset)));
      }
      double spot = 0;
      for (const Spot& s : spotPlaces) spot = js::Max(spot, 1 - SmoothStep(s.radius * 0.75, s.radius * 1.1, js::Hypot((u - s.u) * PETAL_ASPECT, v - s.v)));
      // the eye: reaching furthest along the middle, rounded off toward the margins
      const double eyeEdge = eye * (1 - EYE_ROUNDING * across * across), soft = js::Max(0.02, EYE_SOFTNESS * eye);
      const double eyeShare = eye > 0 ? 1 - SmoothStep(eyeEdge - soft, eyeEdge + soft, v) : 0;
      const double margin = js::Max(SmoothStep(MARGIN_FROM, 1, across), SmoothStep(MARGIN_TIP_FROM, 1, v));
      uint8_t* texel = &out.pixels[(static_cast<size_t>(row) * PETAL_WIDTH + column) * 4];
      texel[0] = Byte(vein);
      texel[1] = Byte(spot);
      texel[2] = Byte(eyeShare);
      texel[3] = Byte(margin);
    }
  }
  return out;
}
// a linear albedo as glTF's base colour reads it
uint8_t SrgbByte(double albedo) {
  const double x = Clamp(albedo, 0, 1);
  return static_cast<uint8_t>(js::Round(255 * (x <= 0.0031308 ? 12.92 * x : 1.055 * js::Pow(x, 1 / 2.4) - 0.055)));
}
} // namespace

bool FruitSkinPatterned(const Params& config) {
  return config.fruitBlush > 0 || js::Round(config.fruitStripeCount) >= 1 || config.fruitLenticelSpacing > 0 || config.fruitOilGlandSpacing > 0 || config.fruitRusset > 0 ||
         config.fruitNettingSpacing > 0;
}
double PetalLobes(const Params& config) { return Clamp(js::Round(js::OrElse(config.petalCount, 5)), 3, 60); }
bool PetalsPatterned(const Params& config) {
  return js::Round(config.petalVeins) >= 1 || config.petalEyeReach > 0 || js::Round(config.petalSpots) >= 1 || config.petalEdgeTranslucency > 0;
}

// (the last made, by what it depends on: a plant built again keeps its maps)
const FruitSkinTexture& FruitSkinMaps(const Params& config) {
  static std::array<double, 13> lastKey{};
  static FruitSkinTexture last;
  static bool made = false;
  const double bluntness = IsNull(config.fruitBluntness) ? -1 : config.fruitBluntness, peak = std::isnan(config.fruitPeak) ? 0.5 : config.fruitPeak;
  const std::array<double, 13> key{config.fruitScale, config.fruitElongation, config.fruitTruncation, peak,
                                   bluntness, js::OrElse(config.fruitTaper, 0), js::OrElse(config.fruitFlatness, 0), config.fruitStripeCount,
                                   config.fruitRusset, config.fruitLenticelSpacing, config.fruitLenticelRadius, config.fruitOilGlandSpacing,
                                   config.fruitNettingSpacing};
  if (made && key == lastKey) return last;
  last = MakeFruitSkin(config);
  lastKey = key;
  made = true;
  return last;
}
const PetalTexture& PetalMaps(const Params& config) {
  static std::array<double, 6> lastKey{};
  static PetalTexture last;
  static bool made = false;
  const std::array<double, 6> key{config.petalVeins, config.petalVeinReach, config.petalEyeReach, config.petalSpots, config.petalSpotReach, PetalsPatterned(config) ? 1.0 : 0.0};
  if (made && key == lastKey) return last;
  last = PetalsPatterned(config) ? MakePetals(config) : PetalTexture{};
  lastKey = key;
  made = true;
  return last;
}

PetalShades PetalColors(const Params& config) {
  const Vec3 petal = HexRgb(config.petalColor.view());
  if (!config.petalTipColor.null && config.petalTipColor.n > 0) return {petal, HexRgb(config.petalTipColor.view())};
  return {vector3::Scale(petal, 0.82), vector3::Lerp(petal, {1, 1, 1}, 0.22)};
}

FruitSkinImages FruitSkinGltf(const Params& config, const FruitSkinTexture& maps) {
  FruitSkinImages out;
  out.width = maps.width > 0 ? maps.width : SKIN_WIDTH;
  out.height = maps.width > 0 ? maps.height : SKIN_HEIGHT_MIN;
  const size_t count = static_cast<size_t>(out.width) * out.height;
  const Vec3 skin = HexRgb(config.fruitMatureColor.view()), russet = HexRgb(config.fruitRussetColor.view()), lenticel = HexRgb(config.fruitLenticelColor.view()),
             netting = HexRgb(config.fruitNettingColor.view()), blushColor = HexRgb(config.fruitBlushColor.view());
  const double contrast = Clamp(config.fruitStripeContrast, 0, 1), roughness = Clamp(js::OrElse(config.reproRoughness, 0.5), 0, 1);
  const double blush = Clamp(config.fruitBlush, 0, 1), streaks = Clamp(config.fruitBlushStreaks, 0, 1);
  // the blush as a viewer draws it on a ripe fruit in the open (FruitSkin), toward the light
  // seen from a fruit that hangs from its stalk: up toward the stalk end by the light's
  // elevation, and round it toward u = 0
  const Lighting lighting = LightingOf(config);
  const double elevation = lighting.samples.empty() ? DegreesToRadians(Clamp(js::OrElse(lighting.sunElevationDeg, 45), 0, 90))
                                                    : Clamp(js::Asin(Clamp(LightToward({0, 0, 0}, lighting.sun, lighting.samples)[1], -1, 1)), 0, js::PI / 2);
  const double edge = 1 - 2 * blush;
  out.roughnessFactor = js::Max(roughness, MATTE_ROUGHNESS);
  out.albedo.resize(count * 4);
  if (maps.width > 0) out.surface.resize(count * 4);
  for (size_t at = 0; at < count; at++) {
    const uint8_t* texel = maps.width > 0 ? &maps.pattern[at * 4] : nullptr;
    const double stripe = texel ? texel[0] / 255.0 : 0, russetShare = texel ? texel[1] / 255.0 : 0, lenticelShare = texel ? texel[2] / 255.0 : 0,
                 netShare = texel ? texel[3] / 255.0 : 0;
    double blushShare = 0;
    if (blush > 0) {
      const size_t column = at % out.width, row = at / out.width;
      const double around = (static_cast<double>(column) + 0.5) / out.width * 2 * js::PI, polar = (static_cast<double>(row) + 0.5) / out.height * js::PI;
      const double toward = js::Sin(polar) * js::Cos(around) * js::Cos(elevation) + js::Cos(polar) * js::Sin(elevation);
      blushShare = SmoothStep(edge - 0.3, edge + 0.3, toward) * Mix(1, stripe, streaks);
    }
    for (size_t k = 0; k < 3; k++) {
      const double striped = Mix(skin[k] * (1 - contrast * stripe), blushColor[k], blushShare);
      out.albedo[at * 4 + k] = SrgbByte(Mix(Mix(Mix(striped, russet[k], russetShare), lenticel[k], lenticelShare), netting[k], netShare));
    }
    out.albedo[at * 4 + 3] = 255;
    if (!texel) continue;
    const double matte = js::Max(russetShare, netShare);
    out.surface[at * 4] = Byte(1 - matte);
    out.surface[at * 4 + 1] = Byte(Mix(roughness, MATTE_ROUGHNESS, matte) / out.roughnessFactor);
    out.surface[at * 4 + 2] = 0;
    out.surface[at * 4 + 3] = 255;
  }
  return out;
}

FruitSkinLayout FruitSkinLayoutOf(const Params& config) {
  FruitSkinLayout out;
  out.stripes = js::Round(Clamp(config.fruitStripeCount, 0, 60));
  out.russet = Clamp(config.fruitRusset, 0, 1);
  out.lenticelSpacing = Clamp(config.fruitLenticelSpacing, 0, 0.02);
  out.lenticelRadius = Clamp(config.fruitLenticelRadius, 0.03, 0.45);
  out.glandSpacing = Clamp(config.fruitOilGlandSpacing, 0, 0.005);
  out.netSpacing = Clamp(config.fruitNettingSpacing, 0, 0.03);
  const SkinGrid grid{FruitShape(config)};
  out.meridian = grid.length();
  constexpr int SAMPLES_PER_STEP = SkinGrid::SAMPLES / FruitSkinLayout::OUTLINE_STEPS;
  for (int k = 0; k <= SkinGrid::SAMPLES; k += SAMPLES_PER_STEP) {
    out.arcs.push_back(grid.arcs[static_cast<size_t>(k)]);
    out.girths.push_back(2 * js::PI * grid.radii[static_cast<size_t>(k)]);
  }
  out.stripeShare = STRIPE_SHARE;
  out.fineFrom = FINE_STRIPES_FROM;
  out.fineFull = FINE_STRIPES_FULL;
  out.stripeWander = STRIPE_WANDER;
  out.russetStalkEnd = RUSSET_STALK_END;
  out.russetStalkBias = RUSSET_STALK_BIAS;
  out.lenticelSpread = 0.35; // (radii 0.65 .. 1.35 ×)
  out.lenticelRise = LENTICEL_RISE;
  out.glandRadius = GLAND_RADIUS;
  out.glandDepth = GLAND_DEPTH;
  out.glandSpread = 0.3; // (depths 0.7 .. 1.3 ×)
  out.netHalfWidth = NET_HALF_WIDTH;
  out.netHeight = NET_HEIGHT;
  out.netCrossShare = NET_CROSS_SHARE;
  out.netCrossSize = 1 / NET_CROSS_CELLS;
  out.netCrossStrength = NET_CROSS_STRENGTH;
  out.corkRoughness = MATTE_ROUGHNESS;
  out.seed = FruitSkinSeed(config);
  return out;
}

PetalLayout PetalLayoutOf(const Params& config) {
  PetalLayout out;
  out.veins = js::Round(Clamp(config.petalVeins, 0, 30));
  out.veinReach = Clamp(config.petalVeinReach, 0.05, 1);
  out.veinFadeFrom = VEIN_FADE_FROM;
  out.veinHalfWidth = (VEIN_EDGE_FROM + VEIN_EDGE_TO) / 2;
  out.veinWaver = VEIN_WAVER;
  out.eye = Clamp(config.petalEyeReach, 0, 0.9);
  out.eyeRounding = EYE_ROUNDING;
  out.eyeSoftness = EYE_SOFTNESS;
  out.spots = js::Round(Clamp(config.petalSpots, 0, 80));
  out.spotReach = Clamp(config.petalSpotReach, 0.05, 1);
  out.spotFrom = SPOT_FROM;
  out.spotAcrossFrom = SPOT_ACROSS_FROM;
  out.spotAcrossTo = SPOT_ACROSS_FROM + SPOT_ACROSS_SPAN;
  out.spotRadius = SPOT_RADIUS;
  out.marginFrom = MARGIN_FROM;
  out.marginTipFrom = MARGIN_TIP_FROM;
  // (as the grower shapes an ordinary petal: its cup and a corolla tube's width widen it)
  const double count = PetalLobes(config), cup = js::Min(1, Clamp(js::OrElse(config.corollaCup, 0), 0, 1.5));
  const double tubeWidth = js::OrElse(config.corollaFusion, 0) > 0.12 ? Clamp(config.corollaTubeWidth, 0.2, 2) / Clamp(config.corollaTubeWidth, 0.2, 1) : 1;
  out.widthRatio = 2 * (count > 6 ? PETAL_HALF_WIDTH_MANY : PETAL_HALF_WIDTH) * (1 + 0.5 * cup) * tubeWidth;
  out.seed = PetalSeed(config);
  return out;
}

PetalImage PetalGltf(const Params& config, const PetalTexture& maps) {
  PetalImage out;
  const PetalShades own = PetalColors(config);
  const Vec3 vein = HexRgb(config.petalVeinColor.view()), eye = HexRgb(config.petalEyeColor.view()), spot = HexRgb(config.petalSpotColor.view());
  const double edge = Clamp(config.petalEdgeTranslucency, 0, 1);
  out.transmissionScale = 1 + EDGE_PASSES * edge;
  out.pixels.resize(static_cast<size_t>(maps.width) * maps.height * 4);
  for (uint32_t row = 0; row < maps.height; row++) {
    const Vec3 petal = vector3::Lerp(own.base, own.tip, (row + 0.5) / maps.height);
    for (uint32_t column = 0; column < maps.width; column++) {
      const size_t at = static_cast<size_t>(row) * maps.width + column;
      const uint8_t* texel = &maps.pixels[at * 4];
      const double veinShare = texel[0] / 255.0, spotShare = texel[1] / 255.0, eyeShare = texel[2] / 255.0, margin = texel[3] / 255.0;
      for (size_t k = 0; k < 3; k++) out.pixels[at * 4 + k] = SrgbByte(Mix(Mix(Mix(petal[k], eye[k], eyeShare), vein[k], veinShare), spot[k], spotShare));
      out.pixels[at * 4 + 3] = Byte((1 + EDGE_PASSES * edge * margin) / out.transmissionScale);
    }
  }
  return out;
}

} // namespace verdant
