#include "BarkTexture.hpp"

#include "Base.hpp"
#include "JsMath.hpp"

#include <array>
#include <map>

namespace verdant {
namespace {
// texels per pattern size
constexpr uint32_t TEXELS_PER_SIZE = 128;
// the deepest furrow at full relief, in pattern sizes
constexpr double BARK_DEPTH = 0.35;

uint32_t Mix32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}
double Unit(int64_t i, int64_t j, uint32_t salt) {
  const uint32_t h = Mix32(static_cast<uint32_t>(i) * 0x9e3779b1U ^ Mix32(static_cast<uint32_t>(j) + salt * 0x85ebca77U));
  return h / 4294967296.0;
}
int64_t Wrap(double i, int64_t period) {
  const int64_t k = static_cast<int64_t>(i) % period;
  return k < 0 ? k + period : k;
}
double Fract(double x) { return x - js::Floor(x); }

// The tile's own noise: x round the stem (0 .. BARK_TILE_ACROSS), z along it (0 ..
// BARK_TILE_ALONG), in pattern sizes. Each term's frequency is rounded to a whole number of
// lattice cells across the tile so the tile repeats; a warp (in lattice cells) moves where it
// is read.
struct Tile {
  struct Lattice {
    int64_t across, along;
    double x, z;
  };
  static Lattice At(double x, double z, double fx, double fz, double warp) {
    const auto across = static_cast<int64_t>(js::Max(1, js::Round(fx * BARK_TILE_ACROSS))), along = static_cast<int64_t>(js::Max(1, js::Round(fz * BARK_TILE_ALONG)));
    return {across, along, x * static_cast<double>(across) / BARK_TILE_ACROSS + warp, z * static_cast<double>(along) / BARK_TILE_ALONG + warp};
  }
  // value noise, 0 .. 1
  static double Noise(double x, double z, double fx, double fz, uint32_t salt, double warp = 0) {
    const Lattice at = At(x, z, fx, fz, warp);
    const double ix = js::Floor(at.x), iz = js::Floor(at.z);
    double tx = at.x - ix, tz = at.z - iz;
    tx = tx * tx * (3 - 2 * tx);
    tz = tz * tz * (3 - 2 * tz);
    const int64_t x0 = Wrap(ix, at.across), x1 = Wrap(ix + 1, at.across), z0 = Wrap(iz, at.along), z1 = Wrap(iz + 1, at.along);
    return Mix(Mix(Unit(x0, z0, salt), Unit(x1, z0, salt), tx), Mix(Unit(x0, z1, salt), Unit(x1, z1, salt), tx), tz);
  }
  static double Fbm(double x, double z, double fx, double fz, uint32_t salt) {
    return 0.5 * Noise(x, z, fx, fz, salt) + 0.3 * Noise(x, z, fx * 2.07, fz * 2.07, salt + 1) + 0.2 * Noise(x, z, fx * 4.3, fz * 4.3, salt + 2);
  }
  // cells: the distance to the nearest cell's point, how far inside its border, its hash,
  // and from here to that point (lattice cells)
  struct Cell {
    double nearest, inside, id, toX, toZ;
  };
  static Cell Cells(double x, double z, double fx, double fz, uint32_t salt, double warp = 0) {
    const Lattice at = At(x, z, fx, fz, warp);
    // (the four cells round the nearest corner: their points keep off their cells' edges, so the nearest two are among them)
    const double ix = js::Floor(at.x - 0.5), iz = js::Floor(at.z - 0.5), fxl = at.x - ix, fzl = at.z - iz;
    double first = 9, second = 9;
    Cell out{};
    for (int j = 0; j <= 1; j++)
      for (int i = 0; i <= 1; i++) {
        const int64_t cx = Wrap(ix + i, at.across), cz = Wrap(iz + j, at.along);
        const double ox = Unit(cx, cz, salt), oz = Unit(cx, cz, salt + 101);
        const double rx = i + 0.2 + 0.6 * ox - fxl, rz = j + 0.2 + 0.6 * oz - fzl, d = rx * rx + rz * rz;
        if (d < first) {
          second = first;
          first = d;
          out.id = ox;
          out.toX = rx;
          out.toZ = rz;
        } else if (d < second)
          second = d;
      }
    out.nearest = js::Sqrt(first);
    out.inside = js::Sqrt(second) - out.nearest;
    return out;
  }
};

struct BarkSample {
  double height = 1, second = 0, tone = 1;
};

// The pattern at (x, z): as the viewer drew it on the stem, laid out flat
BarkSample BarkAt(double x, double z, BarkPattern pattern) {
  double h = 1, m = 0, tone = 1, rough = 1;
  switch (pattern) {
  case BarkPattern::Furrowed: {
    // long ridges that part and join over V-shaped furrows, their tops cracked across
    const Tile::Cell c = Tile::Cells(x, z, 1.15, 0.1, 1, 0.35 * Tile::Noise(x, z, 0.8, 0.45, 2));
    const double ridge = SmoothStep(0, 0.32, c.inside);
    const Tile::Cell k = Tile::Cells(x, z, 2.4, 0.75, 3, c.id * 9);
    const double crack = (1 - SmoothStep(0, 0.1, k.inside)) * ridge, strand = Tile::Noise(x, z, 10, 0.45, 4);
    // (fine fissures along the ridges' tops)
    const double fissure = (1 - SmoothStep(0, 0.16, js::Abs(Tile::Noise(x, z, 6, 0.3, 5, 2) - 0.5) * 2)) * ridge;
    h = js::Sqrt(ridge) * (0.75 + 0.25 * c.id) - 0.22 * crack - 0.2 * fissure - 0.1 * strand * ridge;
    m = 1 - SmoothStep(0, 0.55, ridge) + 0.35 * crack + 0.3 * fissure;
    tone = 0.92 + 0.3 * c.id + 0.2 * (strand - 0.5);
    break;
  }
  case BarkPattern::Plated: {
    // plates longer than wide between fissures, each flaking in layers
    const Tile::Cell c = Tile::Cells(x, z, 0.85, 0.34, 6, 0.3 * Tile::Noise(x, z, 1.2, 1.2, 7));
    const double layer = Tile::Noise(x, z, 2.2, 0.9, 8, c.id * 13) * 3;
    const double steps = (js::Floor(layer) + SmoothStep(0.42, 0.58, Fract(layer))) / 3;
    h = SmoothStep(0, 0.13, c.inside) * (0.5 + 0.25 * c.id + 0.25 * steps);
    m = 1 - SmoothStep(0.02, 0.16, c.inside);
    tone = 0.85 + 0.3 * c.id + 0.25 * steps;
    break;
  }
  case BarkPattern::Scaly: {
    // small flakes, each lifting at its lower edge
    const Tile::Cell c = Tile::Cells(x, z, 1.35, 0.8, 9);
    h = SmoothStep(0, 0.1, c.inside) * Clamp(0.55 + 0.3 * c.id + 0.9 * c.toZ, 0.15, 1);
    m = (1 - SmoothStep(0, 0.1, c.inside)) * 0.85;
    tone = 0.82 + 0.45 * c.id;
    break;
  }
  case BarkPattern::PeelingPapery:
  case BarkPattern::Lenticellate: {
    // lenticels, short lines across the stem, of two sizes
    const bool papery = pattern == BarkPattern::PeelingPapery;
    const Tile::Cell c = Tile::Cells(x, z, 0.5, papery ? 6 : 3.4, 10), c2 = Tile::Cells(x, z, 1.3, papery ? 14 : 8, 11, 5);
    const double dash = js::Max((1 - SmoothStep(0.08, 0.26, c.nearest)) * (c.id >= 0.5 ? 1 : 0), (1 - SmoothStep(0.1, 0.3, c2.nearest)) * (c2.id >= 0.6 ? 0.7 : 0));
    rough = 0.25;
    if (papery) {
      // sheets one over another, dark along their curling edges; scars wider than tall
      const double sheet = Tile::Noise(x, z, 0.3, 1.2, 12, 5) * 2, over = Fract(sheet) >= 0.5 ? 1 : 0;
      const double edge = 1 - SmoothStep(0, 0.025, js::Abs(Fract(sheet) - 0.5));
      const double scar = SmoothStep(0.8, 0.86, Tile::Noise(x, z, 0.3, 1.6, 13, 3));
      m = js::Max(dash * 0.85, js::Max(scar, edge * 0.4));
      h = 1 - 0.3 * dash - 0.6 * scar - 0.4 * edge - 0.1 * over;
      tone = 0.93 + 0.12 * over;
    } else {
      m = dash;
      h = 0.7 + 0.3 * dash;
      tone = 0.82 + 0.36 * Tile::Noise(x, z, 0.3, 4, 14); // (bands round the stem)
    }
    break;
  }
  case BarkPattern::ExfoliatingPatches: {
    // two ages of fresh bark under the old
    const double n = 0.6 * Tile::Noise(x, z, 0.9, 0.55, 15) + 0.4 * Tile::Noise(x, z, 2.1, 1.3, 16, 4);
    const double fresh = SmoothStep(0.52, 0.535, n), recent = SmoothStep(0.40, 0.415, n);
    m = js::Max(fresh, recent * 0.4);
    h = 1 - 0.4 * recent - 0.4 * fresh;
    tone = 0.9 + 0.2 * Tile::Noise(x, z, 1.5, 0.6, 17, 8);
    rough = 0.3;
    break;
  }
  case BarkPattern::Fibrous: {
    // strips along the stem, of fine strands
    const double strip = Tile::Noise(x, z, 2.4, 0.06, 18, 0.8 * Tile::Noise(x, z, 0.9, 0.35, 19));
    const double fine = Tile::Noise(x, z, 9, 0.16, 20), ridge = js::Abs(strip - 0.5) * 2;
    h = 0.25 + 0.5 * SmoothStep(0, 0.5, ridge) + 0.25 * fine;
    m = 1 - SmoothStep(0, 0.3, ridge);
    tone = 0.8 + 0.35 * fine;
    rough = 0.5;
    break;
  }
  case BarkPattern::RingScarred: {
    // a line round the stem every pattern size
    const double f = Fract(z + 0.05 * Tile::Noise(x, z, 1.5, 0, 21)), d = js::Min(f, 1 - f);
    const double line = 1 - SmoothStep(0.03, 0.09, d);
    h = 1 - line;
    m = line * 0.9;
    tone = 0.9 + 0.2 * f;
    rough = 0.5;
    break;
  }
  case BarkPattern::LeafBases: {
    // two crossing spirals of them, about one round the stem per pattern size
    const double turn = js::Round(0.7 * BARK_TILE_ALONG) / BARK_TILE_ALONG;
    const double fu = Fract(x + z * turn), fw = Fract(x - z * turn);
    const double inside = js::Min(1 - js::Abs(2 * fu - 1), 1 - js::Abs(2 * fw - 1));
    h = SmoothStep(0, 0.4, inside) * Mix(1, 0.45, Clamp(0.5 + 0.5 * (fu - fw), 0, 1));
    m = 1 - SmoothStep(0, 0.22, inside);
    const double up = js::Floor(x + z * turn), down = js::Floor(x - z * turn);
    tone = 0.85 + 0.3 * Unit(Wrap(up + down, static_cast<int64_t>(2 * BARK_TILE_ACROSS)), Wrap(up - down, static_cast<int64_t>(js::Round(2 * turn * BARK_TILE_ALONG))), 22);
    break;
  }
  case BarkPattern::Smooth:
    break;
  }
  // every bark: its grain, and slow patches of weathering
  const double grain = Tile::Fbm(x, z, 7, 2.2, 23), weather = Tile::Noise(x, z, 0.4, 0.17, 26, 17);
  const double pits = Tile::Noise(x, z, 19, 7, 27, 31);
  tone *= (1 - 0.2 * rough + 0.3 * rough * grain + 0.1 * rough * pits) * (0.86 + 0.28 * weather) * Mix(1, 0.82 + 0.3 * h, rough);
  h = Clamp(h - rough * (0.26 * grain + 0.1 * pits), 0, 1);
  return {h, Clamp(m, 0, 1), tone};
}

uint8_t Byte(double value) { return static_cast<uint8_t>(js::Round(Clamp(value, 0, 1) * 255)); }

BarkTexture Make(BarkPattern pattern) {
  BarkTexture out;
  if (pattern == BarkPattern::Smooth) return out;
  const uint32_t width = static_cast<uint32_t>(BARK_TILE_ACROSS) * TEXELS_PER_SIZE, height = static_cast<uint32_t>(BARK_TILE_ALONG) * TEXELS_PER_SIZE;
  std::vector<BarkSample> samples(static_cast<size_t>(width) * height);
  for (uint32_t row = 0; row < height; row++)
    for (uint32_t column = 0; column < width; column++)
      samples[static_cast<size_t>(row) * width + column] = BarkAt((column + 0.5) / TEXELS_PER_SIZE, (row + 0.5) / TEXELS_PER_SIZE, pattern);
  out.width = width;
  out.height = height;
  out.normal.resize(samples.size() * 4);
  out.detail.resize(samples.size() * 4);
  // a height step's slope at full relief: the furrow's depth over a texel (both in pattern sizes)
  const double depth = BARK_DEPTH * TEXELS_PER_SIZE;
  for (uint32_t row = 0; row < height; row++) {
    const uint32_t below = (row + height - 1) % height, above = (row + 1) % height;
    for (uint32_t column = 0; column < width; column++) {
      const uint32_t left = (column + width - 1) % width, right = (column + 1) % width;
      const BarkSample& at = samples[static_cast<size_t>(row) * width + column];
      const double slopeU = (samples[static_cast<size_t>(row) * width + right].height - samples[static_cast<size_t>(row) * width + left].height) * depth / 2;
      const double slopeV = (samples[static_cast<size_t>(above) * width + column].height - samples[static_cast<size_t>(below) * width + column].height) * depth / 2;
      const double length = js::Sqrt(1 + slopeU * slopeU + slopeV * slopeV);
      // the normal (-slopeU, -slopeV, 1): R along +u, G along -v, B out of the bark
      uint8_t* normal = &out.normal[(static_cast<size_t>(row) * width + column) * 4];
      normal[0] = Byte(0.5 - 0.5 * slopeU / length);
      normal[1] = Byte(0.5 + 0.5 * slopeV / length);
      normal[2] = Byte(0.5 + 0.5 / length);
      normal[3] = 255;
      uint8_t* detail = &out.detail[(static_cast<size_t>(row) * width + column) * 4];
      detail[0] = Byte(1 - 0.6 * (1 - at.height));
      detail[1] = Byte(at.second);
      detail[2] = Byte(at.tone / 2);
      detail[3] = Byte(at.height);
    }
  }
  return out;
}
} // namespace

const BarkTexture& BarkMaps(BarkPattern pattern) {
  // (each pattern's made once: a plant built again keeps its bark's maps)
  static std::map<int, BarkTexture> made;
  auto found = made.find(static_cast<int>(pattern));
  if (found != made.end()) return found->second;
  return made.emplace(static_cast<int>(pattern), Make(pattern)).first->second;
}

} // namespace verdant
