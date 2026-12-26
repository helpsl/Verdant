#include "LeafVeins.hpp"

#include "Base.hpp"
#include "JsMath.hpp"

#include <array>

namespace verdant {
namespace {
// texels across a blade (u) and along it (v)
constexpr uint32_t VEIN_WIDTH = 256, VEIN_HEIGHT = 512;
// a groove's depth over its half-width at leafVeinRelief01 1 (its wall's steepest slope
// about 1.54 times this: some 40 deg)
constexpr double GROOVE_DEPTH = 0.55;
// half-widths (× the lamina's length): the midrib at the base (it tapers to 0.3 of it at the
// tip), a secondary as it leaves the midrib (half that at the margin), a parallel vein, a vein
// of the net
constexpr double MIDRIB_WIDTH = 0.01, SECONDARY_WIDTH = 0.0045, PARALLEL_WIDTH = 0.0024, NET_WIDTH = 0.0011;
// the light each holds back, of leafVeinShade01
constexpr double MIDRIB_SHADE = 1, SECONDARY_SHADE = 0.75, NET_SHADE = 0.45;
// where a blade's secondaries leave the midrib: from this far along the lamina for this much of it
constexpr double SECONDARY_START = 0.04, SECONDARY_SPAN = 0.86;
// where a dichotomous blade's forks fall: from this far along the lamina over this much of it
constexpr double DICHOTOMY_START = 0.04, DICHOTOMY_SPAN = 0.8;
// a sorus: its rise over its radius (a low dome), and the light it holds back
constexpr double SORUS_RISE = 0.45, SORUS_SHADE = 0.85;

// a vein's cross-section at d (its distance over its half-width): 1 on its line, 0 past its edge
double Bump(double d) {
  if (d >= 1) return 0;
  const double s = 1 - d * d;
  return s * s;
}
double Jitter(uint32_t hash) { return hash / 4294967296.0 - 0.5; }

struct VeinSample {
  double relief = 0; // the groove's depth (× the lamina's length)
  double shade = 0;  // the share of the light held back, of leafVeinShade01
  double sorus = 0;  // a sorus's rise (× the lamina's length)
  double sorusShade = 0;
  void add(double distance, double halfWidth, double shadeWeight, double weight = 1) {
    const double bump = Bump(distance / halfWidth) * weight;
    relief = js::Max(relief, GROOVE_DEPTH * halfWidth * bump);
    shade = js::Max(shade, shadeWeight * js::Min(1, bump * 1.6));
  }
  // a sorus `distance` from its centre line or point, `radius` wide: a dome
  void addSorus(double distance, double radius) {
    if (distance >= radius) return;
    const double dome = js::Sqrt(1 - (distance / radius) * (distance / radius));
    sorus = js::Max(sorus, SORUS_RISE * radius * dome);
    sorusShade = js::Max(sorusShade, SORUS_SHADE * js::Min(1, dome * 3));
  }
};

// The blade's half-width at v (× its length), the outline's sine envelope as a blade's
// (OrganMesh's widthAt), kept from 0 so the ends keep their veins
double Envelope(double v, double peakPow) { return js::Max(0.08, js::Sin(js::Pow(v, peakPow) * js::PI)); }

// The net between the secondaries: the edges of cells of about `cell` across (a Voronoi
// diagram's, its distance to the nearest edge from the two nearest sites)
double NetDistance(double x, double v, double cell, uint32_t seed) {
  const double gx = x / cell, gv = v / cell, cx = js::Floor(gx), cv = js::Floor(gv);
  double first = 1e9, second = 1e9;
  for (int i = -1; i <= 1; i++)
    for (int j = -1; j <= 1; j++) {
      const double sx = cx + i, sv = cv + j;
      const double px = sx + 0.5 + 0.8 * Jitter(Hash32(sx, sv, seed)), pv = sv + 0.5 + 0.8 * Jitter(Hash32(sv, sx, seed, 7));
      const double d = js::Hypot(gx - px, gv - pv);
      if (d < first) {
        second = first;
        first = d;
      } else if (d < second)
        second = d;
    }
  return (second - first) * 0.5 * cell;
}
} // namespace

LeafVeinTexture LeafVeins(const Params& config) {
  LeafVeinTexture out;
  if (config.leafVenation == LeafVenation::None) return out;
  // (the last made, by what it depends on: a plant built again keeps its leaves' veins)
  static std::array<double, 12> lastKey{};
  static LeafVeinTexture last;
  const std::array<double, 12> key{static_cast<double>(config.leafVenation), config.laminaAspect, config.laminaPeak, config.leafVeinPairs, config.leafVeinAngleDeg, config.leafVeinRelief,
                                   config.leafVeinShade, config.leafVeinNet, static_cast<double>(config.leafSori), config.leafSoriSize, config.leafSoriFrom, config.leafSoriTo};
  if (last.width > 0 && key == lastKey) return last;
  const bool pinnate = config.leafVenation == LeafVenation::Pinnate, dichotomous = config.leafVenation == LeafVenation::Dichotomous;
  const double aspect = Clamp(config.laminaAspect, 0.01, 1.6), halfAspect = aspect / 2;
  const double peakPow = js::Log(0.5) / js::Log(Clamp(config.laminaPeak, 0.15, 0.85));
  const int pairs = static_cast<int>(js::Round(Clamp(config.leafVeinPairs, 1, 100)));
  const double cotangent = 1 / js::Tan(DegreesToRadians(Clamp(config.leafVeinAngleDeg, 10, 89)));
  const double relief = Clamp(config.leafVeinRelief, 0, 1), shadeShare = Clamp(config.leafVeinShade, 0, 1), net = Clamp(config.leafVeinNet, 0, 1);
  const double spacing = SECONDARY_SPAN / pairs;
  // sori on the secondaries (leafSori): a dot's centre or a line's ends, across (0 midrib .. 1 margin)
  const bool hasSori = pinnate && config.leafSori != LeafSori::None;
  const double sorusRadius = Clamp(config.leafSoriSize, 0.001, 0.1), soriFrom = Clamp(config.leafSoriFrom, 0, 1), soriTo = js::Max(soriFrom, Clamp(config.leafSoriTo, 0, 1));
  // (a net cell a third of the secondaries' spacing, of the parallel veins' a cross-veinlet's)
  const double netCell = js::Max(0.006, pinnate ? spacing / 3 : 0.012);
  const uint32_t seed = Hash32(pairs, config.leafVeinAngleDeg, config.leafVenation == LeafVenation::Pinnate ? 1 : 2);
  // Dichotomous: two veins from the base, each forking in two at forkCount places along the
  // lamina, so 2^forkCount a side by the end (pairs, rounded up to a power of two)
  const int forkCount = dichotomous ? static_cast<int>(js::Ceil(js::Log(pairs) / js::Log(2) - 1e-9)) : 0;
  auto forkAt = [&](int level) { return level > forkCount ? 1.0 : DICHOTOMY_START + DICHOTOMY_SPAN * level / (forkCount + 1); };
  // a vein's place across (-1 .. 1) at a level: 2^(level+1) of them, evenly
  auto veinPlace = [](int level, double index) { return -1 + (2 * index + 1) / js::Pow(2, level + 1); };

  // a secondary's along-place where it leaves the midrib, on side s (0 left, 1 right)
  auto secondaryStart = [&](int side, int k) { return SECONDARY_START + (k + 0.5 + 0.25 * side + 0.3 * Jitter(Hash32(side, k, seed))) * spacing; };
  // the groove's depth and the light held back at (x, v): x across (-1 .. 1), v along
  auto sample = [&](double x, double v) {
    VeinSample result;
    const double envelope = Envelope(v, peakPow), across = js::Abs(x) * halfAspect * envelope, margin = halfAspect * envelope;
    if (!dichotomous) result.add(across, MIDRIB_WIDTH * (1 - 0.7 * v) * (pinnate ? 1 : 0.6), MIDRIB_SHADE);
    if (dichotomous) {
      // the level of forks passed at v, each vein of it turning out from its parent's place over
      // the first half of its stretch
      int level = 0;
      while (level < forkCount && v >= forkAt(level + 1)) level++;
      const double from = level == 0 ? 0 : forkAt(level), to = forkAt(level + 1);
      const double turn = SmoothStep(0, 1, Clamp((v - from) / js::Max(1e-6, 0.5 * (to - from)), 0, 1));
      const double count = js::Pow(2, level + 1);
      for (double index = 0; index < count; index++) {
        const double parent = level == 0 ? 0 : veinPlace(level - 1, js::Floor(index / 2));
        const double place = Mix(parent, veinPlace(level, index), turn);
        result.add(js::Abs(x - place) * margin, PARALLEL_WIDTH, SECONDARY_SHADE);
      }
    } else if (pinnate) {
      const int side = x < 0 ? 0 : 1;
      // V(X) = start + X cot(angle) (1 + 0.6 (X / halfAspect)²): bending toward the tip by the margin
      const double rise = across * cotangent * (1 + 0.6 * (across / halfAspect) * (across / halfAspect));
      const double slope = cotangent * (1 + 1.8 * (across / halfAspect) * (across / halfAspect));
      const double nearest = js::Floor((v - rise - SECONDARY_START) / spacing);
      for (int k = static_cast<int>(nearest) - 1; k <= static_cast<int>(nearest) + 1; k++) {
        if (k < 0 || k >= pairs) continue;
        const double distance = js::Abs(v - secondaryStart(side, k) - rise) / js::Sqrt(1 + slope * slope);
        // (fading out short of the margin, where it loops into the next)
        result.add(distance, SECONDARY_WIDTH * (1 - 0.5 * across / margin), SECONDARY_SHADE, 1 - SmoothStep(0.8, 0.98, across / margin));
        if (!hasSori) continue;
        // a dot: about its point on the secondary; a line: along it, its ends rounded
        const double dotAcross = soriFrom * margin, endAcross = config.leafSori == LeafSori::Dots ? dotAcross : soriTo * margin;
        const double nearAcross = Clamp(across, dotAcross, endAcross);
        const double nearRise = nearAcross * cotangent * (1 + 0.6 * (nearAcross / halfAspect) * (nearAcross / halfAspect));
        result.addSorus(js::Hypot(across - nearAcross, v - secondaryStart(side, k) - nearRise), sorusRadius);
      }
    } else {
      // pairs veins a side at even places across, meeting at the tip as the blade narrows
      const double place = js::Abs(x) * (pairs + 1), nearest = js::Round(place);
      if (nearest >= 1 && nearest <= pairs) result.add(js::Abs(place - nearest) / (pairs + 1) * margin, PARALLEL_WIDTH, SECONDARY_SHADE);
    }
    if (net > 0 && !dichotomous) {
      if (pinnate)
        result.add(NetDistance(x * halfAspect * envelope, v, netCell, seed), NET_WIDTH, NET_SHADE, net);
      else {
        // cross-veinlets: rungs between two neighbouring parallel veins, each strip's own, at
        // uneven steps, about half of them drawn
        const double strip = js::Floor(js::Abs(x) * (pairs + 1)) + (x < 0 ? 1000 : 0), step = js::Floor(v / netCell);
        for (double k = step - 1; k <= step + 1; k++) {
          const uint32_t hash = Hash32(strip, k, seed);
          if (hash % 2) continue;
          result.add(js::Abs(v - (k + 0.5 + 0.8 * Jitter(Hash32(k, strip, seed, 3))) * netCell), NET_WIDTH, NET_SHADE, net);
        }
      }
    }
    return result;
  };

  std::vector<double> depth(static_cast<size_t>(VEIN_WIDTH) * VEIN_HEIGHT), shade(depth.size());
  // the underside's (sori): its depth, the sori standing out of it, and their cover
  std::vector<double> undersideDepth, cover;
  if (hasSori) {
    undersideDepth.resize(depth.size());
    cover.resize(depth.size());
  }
  for (uint32_t row = 0; row < VEIN_HEIGHT; row++)
    for (uint32_t column = 0; column < VEIN_WIDTH; column++) {
      const VeinSample at = sample((column + 0.5) / VEIN_WIDTH * 2 - 1, (row + 0.5) / VEIN_HEIGHT);
      const size_t i = row * VEIN_WIDTH + column;
      depth[i] = at.relief * relief;
      shade[i] = at.shade * shadeShare;
      if (!hasSori) continue;
      // (a sorus stands out of the underside, over the veins there; seen from beneath, the
      // upper face's depth stands out)
      undersideDepth[i] = at.sorus > 0 ? at.sorus : depth[i];
      cover[i] = at.sorusShade / SORUS_SHADE;
      shade[i] = js::Max(shade[i], at.sorusShade);
    }
  out.width = VEIN_WIDTH;
  out.height = VEIN_HEIGHT;
  double passed = 0, area = 0;
  // a face's texels: its normal (RGB, or RG and the sori's cover in B), the light passed (A)
  auto encode = [&](const std::vector<double>& faceDepth, const std::vector<double>* faceCover, std::vector<uint8_t>& pixels) {
    pixels.resize(faceDepth.size() * 4);
    for (uint32_t row = 0; row < VEIN_HEIGHT; row++) {
      const double v = (row + 0.5) / VEIN_HEIGHT, envelope = Envelope(v, peakPow);
      // a texel's size across and along (× the lamina's length)
      const double texelAcross = aspect * envelope / VEIN_WIDTH, texelAlong = 1.0 / VEIN_HEIGHT;
      const uint32_t below = row > 0 ? row - 1 : row, above = row + 1 < VEIN_HEIGHT ? row + 1 : row;
      for (uint32_t column = 0; column < VEIN_WIDTH; column++) {
        const uint32_t left = column > 0 ? column - 1 : column, right = column + 1 < VEIN_WIDTH ? column + 1 : column;
        // the surface's height is -depth: its slope along +u and +v
        const double slopeU = -(faceDepth[row * VEIN_WIDTH + right] - faceDepth[row * VEIN_WIDTH + left]) / ((right - left) * texelAcross);
        const double slopeV = -(faceDepth[above * VEIN_WIDTH + column] - faceDepth[below * VEIN_WIDTH + column]) / ((above - below) * texelAlong);
        const double length = js::Sqrt(1 + slopeU * slopeU + slopeV * slopeV);
        // the normal (-slopeU, -slopeV, 1): R along +u, G along -v, B out of the face
        const double alongU = -slopeU / length, alongMinusV = slopeV / length, outward = 1 / length;
        const double pass = 1 - shade[row * VEIN_WIDTH + column];
        uint8_t* texel = &pixels[(static_cast<size_t>(row) * VEIN_WIDTH + column) * 4];
        texel[0] = static_cast<uint8_t>(js::Round(Clamp(0.5 + 0.5 * alongU, 0, 1) * 255));
        texel[1] = static_cast<uint8_t>(js::Round(Clamp(0.5 + 0.5 * alongMinusV, 0, 1) * 255));
        texel[2] = static_cast<uint8_t>(js::Round(Clamp(faceCover ? (*faceCover)[row * VEIN_WIDTH + column] : 0.5 + 0.5 * outward, 0, 1) * 255));
        texel[3] = static_cast<uint8_t>(js::Round(Clamp(pass, 0, 1) * 255));
        if (faceCover) continue;
        passed += texel[3] / 255.0 * envelope;
        area += envelope;
      }
    }
  };
  encode(depth, nullptr, out.pixels);
  if (hasSori) encode(undersideDepth, &cover, out.undersidePixels);
  out.meanPassed = area > 0 ? passed / area : 1;
  lastKey = key;
  last = out;
  return out;
}

} // namespace verdant
