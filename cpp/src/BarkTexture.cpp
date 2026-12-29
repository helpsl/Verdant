#include "BarkTexture.hpp"

#include "Base.hpp"
#include "JsMath.hpp"
#include "ParamEnums.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

namespace verdant {
namespace {
// texels per pattern size
constexpr uint32_t TEXELS_PER_SIZE = 128;
// The patterns' cells per pattern size, round the stem and along it (BarkMeasures' units: the
// maps round each to a whole number over their tile). Furrowed: a ridge with its furrow and its
// run between partings; the cross-cracks' own net (along × (0.5 + ridgeBreak)); the fine
// fissures on the ridges' tops; lenses along a tile, 1 + LENS_ROWS × interlace.
constexpr double RIDGE_ACROSS = 1.15, RIDGE_ALONG = 0.1, CRACK_ACROSS = 2.4, CRACK_ALONG = 0.75, FISSURE_ACROSS = 6, FISSURE_ALONG = 0.3, LENS_ROWS = 2.2;
// Plated's plates and Scaly's flakes (along at their own aspect), ExfoliatingPatches' patches,
// Fibrous' strips and their strands, PeelingPapery's sheets, every bark's weathering
constexpr double PLATE_ACROSS = 0.85, PLATE_ALONG = 0.34, PLATE_ASPECT = 2, FLAKE_ACROSS = 1.35, FLAKE_ALONG = 0.8, FLAKE_ASPECT = 1.7;
constexpr double PATCH_ACROSS = 0.9, PATCH_ALONG = 0.55, STRIP_ACROSS = 2.4, STRIP_ALONG = 0.06, STRAND_ACROSS = 9, SHEET_ACROSS = 0.3, SHEET_ALONG = 1.2;
constexpr double WEATHER_ACROSS = 0.4, WEATHER_ALONG = 0.17;
// lenticels: a row's own spacing (PeelingPapery's, Lenticellate's), the two generations' cells
// across (over the lenticel's length) and the share of them holding one
constexpr double PAPERY_LENTICEL_SPACING = 0.17, LENTICEL_SPACING = 0.3, LENTICEL_CELLS = 0.5, SMALL_LENTICEL_CELLS = 1.3, LENTICEL_FROM = 0.5, SMALL_LENTICEL_FROM = 0.6;
// the share shed when peelShare01 is 0: PeelingPapery's sheets, ExfoliatingPatches' patches;
// how far a curled sheet's edge reaches, of a sheet, at full curl
constexpr double OWN_SHEET_SHARE = 0.5, OWN_PATCH_SHARE = 0.7, CURL_REACH = 0.35;
// LeafBases: the spirals' lean round the stem per pattern size along it
constexpr double LEAF_BASE_LEAN = 0.7;
// shares of the furrow's depth: Furrowed's cross-cracks (× ridgeBreak / 0.5, squared) and their
// half-width (cells of the crack net, × ridgeBreak / 0.5), its fissures; the spread of a
// ridge's, a plate's and a flake's height; a flake's rise to its lower edge; Plated's layers
constexpr double CRACK_DEPTH = 0.22, CRACK_HALF_WIDTH = 0.1, FISSURE_DEPTH = 0.2, RIDGE_HEIGHT_SPREAD = 0.25, PLATE_HEIGHT_SPREAD = 0.25, FLAKE_HEIGHT_SPREAD = 0.3;
constexpr double FLAKE_LIFT = 0.9, PLATE_LAYERS = 3;
// each pattern's spread of its units' brightness
constexpr double RIDGE_TONE = 0.3, PLATE_TONE = 0.3, FLAKE_TONE = 0.45, SHEET_TONE = 0.12, BAND_TONE = 0.36, PATCH_TONE = 0.2, STRAND_TONE = 0.35, RING_TONE = 0.2, LEAF_BASE_TONE = 0.3;
// RingScarred: a scar line's soft edge, from its middle
constexpr double RING_SCAR_FROM = 0.03, RING_SCAR_TO = 0.09;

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
// is read, and a lean (x's shift per unit of z, the twist's tangent) shears the lattice by a
// whole number of cells over the tile, a lattice point a whole tile along read as the one that
// many cells back round, so the sheared lattice repeats along the tile too.
struct Tile {
  // added to every salt: the bark's seed (0: the pattern's own layout)
  uint32_t offset = 0;
  struct Lattice {
    int64_t across, along, shift;
    double x, z;
    // the lattice point (ix, iz)'s cell in the tile: round, along
    std::array<int64_t, 2> cell(double ix, double iz) const {
      const double tilesAlong = js::Floor(iz / static_cast<double>(along));
      return {Wrap(ix - tilesAlong * static_cast<double>(shift), across), Wrap(iz, along)};
    }
  };
  static Lattice latticeAt(double x, double z, double fx, double fz, double warp, double lean = 0) {
    const auto across = static_cast<int64_t>(js::Max(1, js::Round(fx * BARK_TILE_ACROSS))), along = static_cast<int64_t>(js::Max(1, js::Round(fz * BARK_TILE_ALONG)));
    const double shift = js::Round(lean * static_cast<double>(across) * BARK_TILE_ALONG / BARK_TILE_ACROSS);
    return {across, along, static_cast<int64_t>(shift), x * static_cast<double>(across) / BARK_TILE_ACROSS + warp + z * shift / BARK_TILE_ALONG, z * static_cast<double>(along) / BARK_TILE_ALONG + warp};
  }
  // value noise, 0 .. 1
  double noise(double x, double z, double fx, double fz, uint32_t salt, double warp = 0, double lean = 0) const { return noiseAt(x, z, fx, fz, salt + offset, warp, lean); }
  static double noiseAt(double x, double z, double fx, double fz, uint32_t salt, double warp = 0, double lean = 0) {
    const Lattice at = latticeAt(x, z, fx, fz, warp, lean);
    const double ix = js::Floor(at.x), iz = js::Floor(at.z);
    double tx = at.x - ix, tz = at.z - iz;
    tx = tx * tx * (3 - 2 * tx);
    tz = tz * tz * (3 - 2 * tz);
    const auto [x00, z0] = at.cell(ix, iz);
    const auto [x01, z1] = at.cell(ix, iz + 1);
    const int64_t x10 = at.cell(ix + 1, iz)[0], x11 = at.cell(ix + 1, iz + 1)[0];
    return Mix(Mix(Unit(x00, z0, salt), Unit(x10, z0, salt), tx), Mix(Unit(x01, z1, salt), Unit(x11, z1, salt), tx), tz);
  }
  double fbm(double x, double z, double fx, double fz, uint32_t salt) const { return fbmAt(x, z, fx, fz, salt + offset); }
  double unit(int64_t i, int64_t j, uint32_t salt) const { return Unit(i, j, salt + offset); }
  static double fbmAt(double x, double z, double fx, double fz, uint32_t salt) {
    return 0.5 * noiseAt(x, z, fx, fz, salt) + 0.3 * noiseAt(x, z, fx * 2.07, fz * 2.07, salt + 1) + 0.2 * noiseAt(x, z, fx * 4.3, fz * 4.3, salt + 2);
  }
  // cells: the distance to the nearest cell's point, how far inside its border, its hash,
  // and from here to that point (lattice cells); jitter: how far a cell's point strays from
  // its centre, at most 0.6 of a cell; ring: cells more round the four searched (1: where
  // inside matters deep within a cell, not only near its border)
  struct Cell {
    double nearest, inside, id, toX, toZ;
  };
  Cell cells(double x, double z, double fx, double fz, uint32_t salt, double warp = 0, double lean = 0, double jitter = 0.6, int ring = 0) const {
    return cellsAt(x, z, fx, fz, salt + offset, warp, lean, jitter, ring);
  }
  static Cell cellsAt(double x, double z, double fx, double fz, uint32_t salt, double warp = 0, double lean = 0, double jitter = 0.6, int ring = 0) {
    const Lattice at = latticeAt(x, z, fx, fz, warp, lean);
    // (the four cells round the nearest corner: their points keep off their cells' edges, so the nearest two are among them)
    const double ix = js::Floor(at.x - 0.5), iz = js::Floor(at.z - 0.5), fxl = at.x - ix, fzl = at.z - iz;
    double first = 9, second = 9;
    Cell out{};
    for (int j = -ring; j <= 1 + ring; j++)
      for (int i = -ring; i <= 1 + ring; i++) {
        const auto [cx, cz] = at.cell(ix + i, iz + j);
        const double ox = Unit(cx, cz, salt), oz = Unit(cx, cz, salt + 101);
        const double rx = i + (0.5 - 0.5 * jitter) + jitter * ox - fxl, rz = j + (0.5 - 0.5 * jitter) + jitter * oz - fzl, d = rx * rx + rz * rz;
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
  // lenses: one round each cell's point, halfWidth across and halfLength along (lattice
  // cells), narrowing to points at its ends; how far inside the deepest-reaching one (> 0
  // within a lens), and that lens's hash
  struct Lens {
    double inside, id;
  };
  Lens lenses(double x, double z, double fx, double fz, uint32_t salt, double warp, double lean, double jitter, double halfWidth, double halfLength) const {
    return lensesAt(x, z, fx, fz, salt + offset, warp, lean, jitter, halfWidth, halfLength);
  }
  static Lens lensesAt(double x, double z, double fx, double fz, uint32_t salt, double warp, double lean, double jitter, double halfWidth, double halfLength) {
    const Lattice at = latticeAt(x, z, fx, fz, warp, lean);
    const double ix = js::Floor(at.x), iz = js::Floor(at.z), fxl = at.x - ix, fzl = at.z - iz;
    Lens out{-9, 0};
    for (int j = -2; j <= 2; j++)
      for (int i = -1; i <= 1; i++) {
        const auto [cx, cz] = at.cell(ix + i, iz + j);
        const double ox = Unit(cx, cz, salt), oz = Unit(cx, cz, salt + 101);
        const double rx = i + 0.5 + jitter * (ox - 0.5) - fxl, rz = (j + 0.5 + jitter * (oz - 0.5) - fzl) / halfLength;
        const double inside = halfWidth * (1 - rz * rz) - js::Abs(rx);
        if (inside > out.inside) out = {inside, ox};
      }
    return out;
  }
};

struct BarkSample {
  double height = 1, second = 0, tone = 1;
};

// What a pattern draws at a place: its height, its second colour's share, its brightness and
// how much of the bark's grain and weathering it takes
struct PatternSample {
  double h = 1, m = 0, tone = 1, rough = 1;
};

// A bark's shape controls as the patterns read them
struct BarkTerms {
  BarkShape shape;
  // the twist's tangent; the furrows' width over their default's (the power: a furrow's share
  // of the bark as furrowToRidge asks, measured on the tile); the pattern's own warps and
  // cells' jitter (irregularity to 0.5); an extra warp of the pattern's scale (past 0.5)
  double lean, widen, calm, wild;
  // the noise, its salts moved by the seed
  Tile tile;
  explicit BarkTerms(const BarkShape& bark)
      : shape(bark), lean(js::Tan(DegreesToRadians(bark.twistDeg))), widen(js::Pow(furrowShare(bark.furrowToRidge) / furrowShare(BarkShape{}.furrowToRidge), 1.25)),
        calm(js::Min(1, bark.irregularity / 0.5)), wild(js::Max(0, bark.irregularity - 0.5) * 2), tile{bark.seed > 0 ? Mix32(bark.seed) : 0} {}
  double jitter() const { return 0.6 * calm; }
  static double furrowShare(double furrowToRidge) { return furrowToRidge / (1 + furrowToRidge); }
};

// a Furrowed lens's half-length (lattice cells along) and half-width (cells across)
double LensHalfLength(const BarkShape& shape) { return Mix(0.8, 0.42, SmoothStep(0, 0.5, shape.interlace)); }
double LensHalfWidth(const BarkShape& shape) {
  // (a lens's area is 8/3 its half-sizes' product; the 2.4: a lens's furrow colour is narrower than the lens, measured on the tile)
  return js::Min(0.45, 2.4 * BarkTerms::furrowShare(shape.furrowToRidge) / (8.0 / 3 * js::Min(0.5, LensHalfLength(shape))));
}

PatternSample FurrowedAt(double x, double z, const BarkTerms& terms) {
  // long ridges that part and join over V-shaped furrows, their tops cracked across
  const BarkShape& shape = terms.shape;
  const Tile& tile = terms.tile;
  const double lean = terms.lean, jitter = terms.jitter(), breaks = shape.ridgeBreak / 0.5;
  const Tile::Cell c = tile.cells(x, z, RIDGE_ACROSS, RIDGE_ALONG, 1, 0.35 * terms.calm * tile.noise(x, z, 0.8, 0.45, 2, 0, lean), lean, jitter);
  // cross-cracks at a set spacing along the ridges, each ridge's (or each stretch of a net's)
  // own rows, wavering; else the pattern's own net of cracks
  auto spacedCracks = [&](double offset, int64_t key) {
    const double rows = js::Max(1, js::Round(BARK_TILE_ALONG / shape.crackSpacing));
    const double u = z * rows / BARK_TILE_ALONG + offset + (0.15 + 0.2 * terms.wild) * (tile.noise(x, z, 2.4, 1.2, 36, 0, lean) - 0.5);
    Tile::Cell out{};
    // (inside in the default net's cells, 2.4 to a pattern size, as the crack's width reads it)
    out.inside = (0.5 - js::Abs(Fract(u) - 0.5)) * BARK_TILE_ALONG / rows * CRACK_ACROSS;
    out.id = tile.unit(Wrap(js::Floor(u), static_cast<int64_t>(rows)), key, 37);
    return out;
  };
  const Tile::Cell k = shape.crackSpacing > 0 ? spacedCracks(c.id * 13, static_cast<int64_t>(js::Floor(c.id * 997))) : tile.cells(x, z, CRACK_ACROSS, CRACK_ALONG * (0.5 + shape.ridgeBreak), 3, c.id * 9, lean, jitter);
  const double strand = tile.noise(x, z, 10, 0.45, 4, 0, lean);
  // (fine fissures along the ridges' tops)
  const double fissureLine = 1 - SmoothStep(0, 0.16, js::Abs(tile.noise(x, z, FISSURE_ACROSS, FISSURE_ALONG, 5, 2, lean) - 0.5) * 2);
  auto ridged = [&](double ridge, double id, const Tile::Cell& cracks) {
    const double crack = (1 - SmoothStep(0, CRACK_HALF_WIDTH * breaks, cracks.inside)) * ridge, fissure = fissureLine * ridge;
    const double profile = Mix(js::Sqrt(ridge), SmoothStep(0, 0.3, ridge), shape.ridgeFlat);
    PatternSample out;
    out.h = profile * (0.75 + RIDGE_HEIGHT_SPREAD * id) - CRACK_DEPTH * breaks * breaks * crack - FISSURE_DEPTH * (1 - 0.6 * shape.ridgeFlat) * fissure - 0.1 * strand * ridge;
    out.m = 1 - SmoothStep(0, 0.55, ridge) + 0.35 * breaks * crack + 0.3 * fissure;
    out.tone = 0.92 + RIDGE_TONE * id + 0.2 * (strand - 0.5);
    if (terms.wild > 0) {
      // very irregular bark: each block between the cracks standing at its own height, its own shade
      out.h += terms.wild * 0.3 * (cracks.id - 0.5) * ridge;
      out.tone += terms.wild * 0.2 * (cracks.id - 0.5) * ridge;
    }
    return out;
  };
  PatternSample out = ridged(SmoothStep(0, 0.32 * terms.widen, c.inside), c.id, k);
  if (shape.interlace > 0) {
    // ridges in a net round lens-shaped furrows pointed at their ends: long lenses overlap end
    // to end as furrows, and part into a net the more the ridges interlace
    const double halfLength = LensHalfLength(shape), halfWidth = LensHalfWidth(shape);
    const Tile::Lens lens = tile.lenses(x, z, RIDGE_ACROSS, (1 + LENS_ROWS * shape.interlace) / BARK_TILE_ALONG, 31, 0.35 * terms.calm * tile.noise(x, z, 0.8, 0.45, 32, 0, lean), lean, jitter, halfWidth, halfLength);
    // (the ridges' tops lie between the lenses: their heights and cracks vary smoothly there, not by cell)
    const double rise = tile.noise(x, z, 1.2, 0.5, 33, 0, lean);
    Tile::Cell netCracks = shape.crackSpacing > 0 ? k : tile.cells(x, z, CRACK_ACROSS, CRACK_ALONG * (0.5 + shape.ridgeBreak), 3, 0, lean, jitter);
    // (spaced cracks: a ridge-wide stretch of the net's ridges, between splits along them, with rows of its own)
    if (shape.crackSpacing > 0) netCracks.inside = js::Min(netCracks.inside, CRACK_ACROSS / RIDGE_ACROSS * c.inside);
    out = ridged(1 - SmoothStep(-0.02, 0.7 * halfWidth, lens.inside), rise, netCracks);
  }
  return out;
}

PatternSample PlatedAt(double x, double z, const BarkTerms& terms) {
  // plates longer than wide between fissures, each flaking in layers
  const BarkShape& shape = terms.shape;
  const Tile& tile = terms.tile;
  const double aspect = shape.plateAspect > 0 ? shape.plateAspect : PLATE_ASPECT;
  const Tile::Cell c = tile.cells(x, z, PLATE_ACROSS, PLATE_ALONG * (PLATE_ASPECT / aspect), 6, 0.3 * terms.calm * tile.noise(x, z, 1.2, 1.2, 7, 0, terms.lean), terms.lean, terms.jitter());
  const double layer = tile.noise(x, z, 2.2, 0.9, 8, c.id * 13, terms.lean) * PLATE_LAYERS;
  const double steps = (js::Floor(layer) + SmoothStep(0.42, 0.58, Fract(layer))) / PLATE_LAYERS;
  const double wall = SmoothStep(0, 0.13 * terms.widen * (1 - 0.5 * shape.ridgeFlat), c.inside), top = 0.5 + PLATE_HEIGHT_SPREAD * c.id + 0.25 * (1 - shape.ridgeFlat) * steps;
  PatternSample out;
  out.h = wall * top + (1 - shape.crackDepth) * (1 - wall) * top;
  out.m = 1 - SmoothStep(0.02 * terms.widen, 0.16 * terms.widen, c.inside);
  out.tone = 0.85 + PLATE_TONE * c.id + 0.25 * steps;
  return out;
}

PatternSample ScalyAt(double x, double z, const BarkTerms& terms) {
  // small flakes, each lifting at its lower edge
  const BarkShape& shape = terms.shape;
  const double aspect = shape.plateAspect > 0 ? shape.plateAspect : FLAKE_ASPECT;
  const Tile::Cell c = terms.tile.cells(x, z, FLAKE_ACROSS, FLAKE_ALONG * (FLAKE_ASPECT / aspect), 9, 0, terms.lean, terms.jitter());
  const double wall = SmoothStep(0, 0.1 * terms.widen, c.inside), lift = Clamp(0.55 + FLAKE_HEIGHT_SPREAD * c.id + FLAKE_LIFT * c.toZ, 0.15, 1);
  PatternSample out;
  out.h = wall * lift + (1 - shape.crackDepth) * (1 - wall) * lift;
  out.m = (1 - SmoothStep(0, 0.1 * terms.widen, c.inside)) * 0.85;
  out.tone = 0.82 + FLAKE_TONE * c.id;
  return out;
}

PatternSample LenticelledAt(double x, double z, const BarkTerms& terms) {
  // lenticels, short lines across the stem, of two sizes
  const BarkShape& shape = terms.shape;
  const Tile& tile = terms.tile;
  const bool papery = shape.pattern == BarkPattern::PeelingPapery;
  const double ownSpacing = papery ? PAPERY_LENTICEL_SPACING : LENTICEL_SPACING, rows = ownSpacing / (shape.lenticelSpacing > 0 ? shape.lenticelSpacing : ownSpacing);
  // a lenticel's distance from its cell's point: its length round the stem as asked, and its
  // thickness its own, whatever the whole numbers of cells (fx, fz: the cells a pattern size
  // holds at the default length and spacing)
  auto reach = [&](const Tile::Cell& cell, double fx, double fz) {
    const double cells = js::Max(1, js::Round(fx / shape.lenticelLength * BARK_TILE_ACROSS)), ownCells = js::Max(1, js::Round(fx * BARK_TILE_ACROSS));
    const double stretch = shape.lenticelLength * cells / ownCells;
    const double thin = js::Max(1, js::Round(fz * BARK_TILE_ALONG)) / js::Max(1, js::Round(fz * rows * BARK_TILE_ALONG));
    return js::Sqrt(cell.toX / stretch * (cell.toX / stretch) + cell.toZ * thin * (cell.toZ * thin));
  };
  const double along = papery ? 6 : 3.4, along2 = papery ? 14 : 8;
  const Tile::Cell c = tile.cells(x, z, LENTICEL_CELLS / shape.lenticelLength, along * rows, 10, 0, 0, terms.jitter());
  const Tile::Cell c2 = tile.cells(x, z, SMALL_LENTICEL_CELLS / shape.lenticelLength, along2 * rows, 11, 5, 0, terms.jitter());
  const double dash = js::Max((1 - SmoothStep(0.08, 0.26, reach(c, LENTICEL_CELLS, along))) * (c.id >= LENTICEL_FROM ? 1 : 0),
                              (1 - SmoothStep(0.1, 0.3, reach(c2, SMALL_LENTICEL_CELLS, along2))) * (c2.id >= SMALL_LENTICEL_FROM ? 0.7 : 0));
  PatternSample out;
  out.rough = 0.25;
  if (papery) {
    // sheets one over another, dark along their curling edges; scars wider than tall
    const double sheet = tile.noise(x, z, SHEET_ACROSS, SHEET_ALONG, 12, 5) * 2, from = 1 - (shape.peelShare > 0 ? shape.peelShare : OWN_SHEET_SHARE), f = Fract(sheet), over = f >= from ? 1 : 0;
    const double edge = 1 - SmoothStep(0, 0.025, js::Abs(f - from));
    const double scar = SmoothStep(0.8, 0.86, tile.noise(x, z, 0.3, 1.6, 13, 3));
    out.m = js::Max(dash * 0.85, js::Max(scar, edge * 0.4));
    out.h = 1 - 0.3 * dash - 0.6 * scar - 0.4 * edge - 0.1 * over;
    out.tone = 0.93 + SHEET_TONE * over;
    if (shape.peelCurl > 0) {
      // a lifted sheet's edge rolled back in places, paler where it turns, the inner bark in
      // its shadow below
      const double lifting = shape.peelCurl * SmoothStep(0.38, 0.52, tile.noise(x, z, 1.1, 0.8, 34, 7));
      const double reachUp = CURL_REACH * shape.peelCurl, rise = f - from;
      const double roll = over * SmoothStep(0, 0.2 * reachUp, rise) * (1 - SmoothStep(0.5 * reachUp, reachUp, rise)), shade = (1 - over) * (1 - SmoothStep(0, 0.9 * reachUp, from - f));
      // (the whole bark lowered by the curl's reach, so a roll stands above it)
      out.h += 0.3 * lifting * roll - 0.5 * lifting * shade - 0.3 * shape.peelCurl;
      out.m = js::Max(out.m, lifting * shade);
      out.tone += 0.3 * lifting * roll;
    }
  } else {
    out.m = dash;
    out.h = 0.7 + 0.3 * dash;
    out.tone = 0.82 + BAND_TONE * tile.noise(x, z, 0.3, 4, 14); // (bands round the stem)
  }
  return out;
}

PatternSample ExfoliatingAt(double x, double z, const BarkTerms& terms) {
  // two ages of fresh bark under the old
  const BarkShape& shape = terms.shape;
  const Tile& tile = terms.tile;
  // (patches stretched along the stem: a eucalypt's ribbons; their own aspect about 0.9 / 0.55)
  const double along = shape.plateAspect > 0 ? PATCH_ACROSS / PATCH_ALONG / shape.plateAspect : 1;
  const double n = 0.6 * tile.noise(x, z, PATCH_ACROSS, PATCH_ALONG * along, 15) + 0.4 * tile.noise(x, z, 2.1, 1.3 * along, 16, 4);
  // (the patches' edges moved so about the share asked is shed: 0.7 at the pattern's own, measured on the tile)
  const double ownShare = OWN_PATCH_SHARE, shed = 0.62 * ((shape.peelShare > 0 ? shape.peelShare : ownShare) - ownShare);
  const double fresh = SmoothStep(0.52 - shed, 0.535 - shed, n), recent = SmoothStep(0.40 - shed, 0.415 - shed, n);
  PatternSample out;
  out.m = js::Max(fresh, recent * 0.4);
  out.h = 1 - 0.4 * recent - 0.4 * fresh;
  out.tone = 0.9 + PATCH_TONE * tile.noise(x, z, 1.5, 0.6, 17, 8);
  out.rough = 0.3;
  if (shape.peelCurl > 0) {
    // the old bark's edge lifting off a shed patch, its shadow on the fresh bark
    const double edge = 0.40 - shed, lip = SmoothStep(edge - 0.05, edge - 0.01, n) * (1 - SmoothStep(edge - 0.004, edge, n));
    const double shade = SmoothStep(edge, edge + 0.004, n) * (1 - SmoothStep(edge + 0.01, edge + 0.04, n));
    out.h -= shape.peelCurl * (0.25 * (1 - lip) * (1 - recent) + 0.3 * shade);
    out.m = js::Max(out.m, shape.peelCurl * 0.7 * shade);
  }
  return out;
}

PatternSample FibrousAt(double x, double z, const BarkTerms& terms) {
  // strips along the stem, of fine strands, braiding the more they interlace
  const BarkShape& shape = terms.shape;
  const Tile& tile = terms.tile;
  const double braid = 1 + 2 * shape.interlace;
  const double strip = tile.noise(x, z, STRIP_ACROSS, STRIP_ALONG, 18, 0.8 * terms.calm * braid * tile.noise(x, z, 0.9, 0.35 * braid, 19, 0, terms.lean), terms.lean);
  const double fine = tile.noise(x, z, STRAND_ACROSS, 0.16, 20, 0, terms.lean), ridge = js::Abs(strip - 0.5) * 2;
  PatternSample out;
  out.h = 0.25 + 0.5 * SmoothStep(0, 0.5 * terms.widen, ridge) + 0.25 * fine;
  out.m = 1 - SmoothStep(0, 0.3 * terms.widen, ridge);
  out.tone = 0.8 + STRAND_TONE * fine;
  out.rough = 0.5;
  return out;
}

PatternSample RingScarredAt(double x, double z, const Tile& tile) {
  // a line round the stem every pattern size
  const double f = Fract(z + 0.05 * tile.noise(x, z, 1.5, 0, 21)), d = js::Min(f, 1 - f);
  const double line = 1 - SmoothStep(RING_SCAR_FROM, RING_SCAR_TO, d);
  PatternSample out;
  out.h = 1 - line;
  out.m = line * 0.9;
  out.tone = 0.9 + RING_TONE * f;
  out.rough = 0.5;
  return out;
}

PatternSample LeafBasesAt(double x, double z, const Tile& tile) {
  // two crossing spirals of them, about one round the stem per pattern size
  const double turn = js::Round(LEAF_BASE_LEAN * BARK_TILE_ALONG) / BARK_TILE_ALONG;
  const double fu = Fract(x + z * turn), fw = Fract(x - z * turn);
  const double inside = js::Min(1 - js::Abs(2 * fu - 1), 1 - js::Abs(2 * fw - 1));
  PatternSample out;
  out.h = SmoothStep(0, 0.4, inside) * Mix(1, 0.45, Clamp(0.5 + 0.5 * (fu - fw), 0, 1));
  out.m = 1 - SmoothStep(0, 0.22, inside);
  const double up = js::Floor(x + z * turn), down = js::Floor(x - z * turn);
  out.tone = 0.85 + LEAF_BASE_TONE * tile.unit(Wrap(up + down, static_cast<int64_t>(2 * BARK_TILE_ACROSS)), Wrap(up - down, static_cast<int64_t>(js::Round(2 * turn * BARK_TILE_ALONG))), 22);
  return out;
}

PatternSample PatternAt(double x, double z, const BarkTerms& terms) {
  switch (terms.shape.pattern) {
  case BarkPattern::Furrowed:
    return FurrowedAt(x, z, terms);
  case BarkPattern::Plated:
    return PlatedAt(x, z, terms);
  case BarkPattern::Scaly:
    return ScalyAt(x, z, terms);
  case BarkPattern::PeelingPapery:
  case BarkPattern::Lenticellate:
    return LenticelledAt(x, z, terms);
  case BarkPattern::ExfoliatingPatches:
    return ExfoliatingAt(x, z, terms);
  case BarkPattern::Fibrous:
    return FibrousAt(x, z, terms);
  case BarkPattern::RingScarred:
    return RingScarredAt(x, z, terms.tile);
  case BarkPattern::LeafBases:
    return LeafBasesAt(x, z, terms.tile);
  case BarkPattern::Smooth:
    break;
  }
  return {};
}

// The bark at (x, z): as the viewer draws it on the stem, laid out flat
BarkSample BarkAt(double x, double z, const BarkTerms& terms) {
  double px = x, pz = z;
  const Tile& tile = terms.tile;
  const BarkPattern pattern = terms.shape.pattern;
  if (terms.wild > 0 && pattern != BarkPattern::RingScarred && pattern != BarkPattern::LeafBases) {
    // (an irregular bark: its pattern stretched and squeezed, by half either way at most)
    px += terms.wild * 0.45 * (tile.noise(x, z, 0.5, 0.25, 41) - 0.5) * 2;
    pz += terms.wild * 0.9 * (tile.noise(x, z, 0.5, 0.25, 42) - 0.5) * 2;
  }
  const PatternSample at = PatternAt(px, pz, terms);
  double h = at.h, m = at.m, tone = at.tone;
  const double rough = at.rough;
  // every bark: its grain, and slow patches of weathering
  const double grain = tile.fbm(x, z, 7, 2.2, 23), weather = tile.noise(x, z, WEATHER_ACROSS, WEATHER_ALONG, 26, 17);
  const double pits = tile.noise(x, z, 19, 7, 27, 31);
  tone *= (1 - 0.2 * rough + 0.3 * rough * grain + 0.1 * rough * pits) * (0.86 + 0.28 * weather) * Mix(1, 0.82 + 0.3 * h, rough);
  h = Clamp(h - rough * (0.26 * grain + 0.1 * pits), 0, 1);
  return {h, Clamp(m, 0, 1), tone};
}

uint8_t Byte(double value) { return static_cast<uint8_t>(js::Round(Clamp(value, 0, 1) * 255)); }

BarkTexture Make(const BarkShape& shape) {
  BarkTexture out;
  if (shape.pattern == BarkPattern::Smooth) return out;
  const BarkTerms terms(shape);
  const uint32_t width = static_cast<uint32_t>(BARK_TILE_ACROSS) * TEXELS_PER_SIZE, height = static_cast<uint32_t>(BARK_TILE_ALONG) * TEXELS_PER_SIZE;
  std::vector<BarkSample> samples(static_cast<size_t>(width) * height);
  for (uint32_t row = 0; row < height; row++)
    for (uint32_t column = 0; column < width; column++)
      samples[static_cast<size_t>(row) * width + column] = BarkAt((column + 0.5) / TEXELS_PER_SIZE, (row + 0.5) / TEXELS_PER_SIZE, terms);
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

// the shapes whose maps are kept (a few: one bark's and its old bark's, as the controls move)
constexpr size_t BARK_MAPS_KEPT = 6;
} // namespace

bool BarkShape::operator<(const BarkShape& other) const {
  auto fields = [](const BarkShape& bark) {
    return std::tie(bark.pattern, bark.twistDeg, bark.interlace, bark.ridgeBreak, bark.furrowToRidge, bark.ridgeFlat, bark.plateAspect, bark.crackDepth, bark.lenticelLength,
                    bark.lenticelSpacing, bark.peelCurl, bark.peelShare, bark.irregularity, bark.crackSpacing, bark.seed);
  };
  return fields(*this) < fields(other);
}
bool BarkShape::operator==(const BarkShape& other) const { return !(*this < other) && !(other < *this); }

uint32_t BarkSeed(const Params& params) { return static_cast<uint32_t>(Clamp(js::Round(js::OrElse(params.barkSeed, 0)), 0, 4294967295.0)); }

BarkShape BarkControlsOf(const Params& params, bool old) {
  // (the old bark's own where set)
  auto control = [old](double own, double bark) { return old && !IsNull(own) ? own : bark; };
  BarkShape out;
  out.twistDeg = Clamp(control(params.oldBarkTwist, params.barkTwist), -45, 45);
  out.furrowToRidge = Clamp(control(params.oldBarkFurrowWidth, params.barkFurrowWidth), 0.05, 3);
  out.interlace = Clamp(control(params.oldBarkInterlace, params.barkInterlace), 0, 1);
  out.ridgeBreak = Clamp(control(params.oldBarkRidgeBreak, params.barkRidgeBreak), 0, 1);
  const double crackSpacing = control(params.oldBarkCrackSpacing, params.barkCrackSpacing);
  out.crackSpacing = crackSpacing > 0 ? Clamp(crackSpacing, 0.2, 8) : 0;
  out.ridgeFlat = Clamp(control(params.oldBarkRidgeFlat, params.barkRidgeFlat), 0, 1);
  const double plateAspect = control(params.oldBarkPlateAspect, params.barkPlateAspect);
  out.plateAspect = plateAspect > 0 ? Clamp(plateAspect, 0.2, 6) : 0;
  out.crackDepth = Clamp(control(params.oldBarkCrackDepth, params.barkCrackDepth), 0, 1);
  out.lenticelLength = Clamp(control(params.oldBarkLenticelLength, params.barkLenticelLength), 0.1, 4);
  const double lenticelSpacing = control(params.oldBarkLenticelSpacing, params.barkLenticelSpacing);
  out.lenticelSpacing = lenticelSpacing > 0 ? Clamp(lenticelSpacing, 0.05, 4) : 0;
  out.peelCurl = Clamp(control(params.oldBarkPeelCurl, params.barkPeelCurl), 0, 1);
  const double peelShare = control(params.oldBarkPeelShare, params.barkPeelShare);
  out.peelShare = peelShare > 0 ? Clamp(peelShare, 0.02, 0.98) : 0;
  out.irregularity = Clamp(control(params.oldBarkIrregularity, params.barkIrregularity), 0, 1);
  out.seed = BarkSeed(params);
  return out;
}

BarkShape BarkShapeOf(const Params& params, BarkPattern pattern, bool old) {
  const BarkShape controls = BarkControlsOf(params, old);
  BarkShape out;
  out.pattern = pattern;
  out.seed = controls.seed;
  const bool furrowed = pattern == BarkPattern::Furrowed, plated = pattern == BarkPattern::Plated, scaly = pattern == BarkPattern::Scaly, fibrous = pattern == BarkPattern::Fibrous;
  const bool papery = pattern == BarkPattern::PeelingPapery, lenticelled = papery || pattern == BarkPattern::Lenticellate, peeling = papery || pattern == BarkPattern::ExfoliatingPatches;
  if (furrowed || plated || scaly || fibrous) {
    out.twistDeg = controls.twistDeg;
    out.furrowToRidge = controls.furrowToRidge;
  }
  if (furrowed || fibrous) out.interlace = controls.interlace;
  if (furrowed) {
    out.ridgeBreak = controls.ridgeBreak;
    out.crackSpacing = controls.crackSpacing;
  }
  if (furrowed || plated) out.ridgeFlat = controls.ridgeFlat;
  if (plated || scaly || pattern == BarkPattern::ExfoliatingPatches) out.plateAspect = controls.plateAspect;
  if (plated || scaly) out.crackDepth = controls.crackDepth;
  if (lenticelled) {
    out.lenticelLength = controls.lenticelLength;
    out.lenticelSpacing = controls.lenticelSpacing;
  }
  if (peeling) {
    out.peelCurl = controls.peelCurl;
    out.peelShare = controls.peelShare;
  }
  if (pattern != BarkPattern::RingScarred && pattern != BarkPattern::LeafBases) out.irregularity = controls.irregularity;
  return out;
}

BarkMeasures BarkMeasuresOf(const BarkShape& shape) {
  BarkMeasures out;
  if (shape.pattern == BarkPattern::Smooth) return out;
  out.weatheringWidth = 1 / WEATHER_ACROSS;
  out.weatheringLength = 1 / WEATHER_ALONG;
  switch (shape.pattern) {
  case BarkPattern::Furrowed: {
    const double breaks = shape.ridgeBreak / 0.5;
    out.unitWidth = 1 / RIDGE_ACROSS;
    out.unitLength = 1 / RIDGE_ALONG;
    out.blockWidth = shape.crackSpacing > 0 ? out.unitWidth : 1 / CRACK_ACROSS;
    out.blockLength = shape.crackSpacing > 0 ? shape.crackSpacing : 1 / (CRACK_ALONG * (0.5 + shape.ridgeBreak));
    out.crossCrackDepth = CRACK_DEPTH * breaks * breaks;
    out.crossCrackHalfWidth = CRACK_HALF_WIDTH * breaks / CRACK_ACROSS;
    out.fissureSpacing = 1 / FISSURE_ACROSS;
    out.fissureLength = 1 / FISSURE_ALONG;
    out.fissureDepth = FISSURE_DEPTH * (1 - 0.6 * shape.ridgeFlat);
    if (shape.interlace > 0) {
      out.lensWidth = 2 * LensHalfWidth(shape) / RIDGE_ACROSS;
      out.lensLength = 2 * LensHalfLength(shape) * BARK_TILE_ALONG / (1 + LENS_ROWS * shape.interlace);
    }
    out.heightSpread = RIDGE_HEIGHT_SPREAD;
    out.toneSpread = RIDGE_TONE;
    break;
  }
  case BarkPattern::Plated: {
    const double aspect = shape.plateAspect > 0 ? shape.plateAspect : PLATE_ASPECT;
    out.unitWidth = 1 / PLATE_ACROSS;
    out.unitLength = 1 / (PLATE_ALONG * (PLATE_ASPECT / aspect));
    out.layerCount = PLATE_LAYERS;
    out.heightSpread = PLATE_HEIGHT_SPREAD;
    out.toneSpread = PLATE_TONE;
    break;
  }
  case BarkPattern::Scaly: {
    const double aspect = shape.plateAspect > 0 ? shape.plateAspect : FLAKE_ASPECT;
    out.unitWidth = 1 / FLAKE_ACROSS;
    out.unitLength = 1 / (FLAKE_ALONG * (FLAKE_ASPECT / aspect));
    out.flakeLift = FLAKE_LIFT;
    out.heightSpread = FLAKE_HEIGHT_SPREAD;
    out.toneSpread = FLAKE_TONE;
    break;
  }
  case BarkPattern::PeelingPapery:
  case BarkPattern::Lenticellate: {
    const bool papery = shape.pattern == BarkPattern::PeelingPapery;
    const double ownSpacing = papery ? PAPERY_LENTICEL_SPACING : LENTICEL_SPACING;
    out.unitWidth = papery ? 1 / SHEET_ACROSS : shape.lenticelLength;
    out.unitLength = papery ? 1 / SHEET_ALONG : (shape.lenticelSpacing > 0 ? shape.lenticelSpacing : ownSpacing);
    out.lenticelShare = 1 - LENTICEL_FROM;
    out.smallLenticel = LENTICEL_CELLS / SMALL_LENTICEL_CELLS;
    out.smallLenticelShare = 1 - SMALL_LENTICEL_FROM;
    out.toneSpread = papery ? SHEET_TONE : BAND_TONE;
    if (papery) {
      out.shedShare = shape.peelShare > 0 ? shape.peelShare : OWN_SHEET_SHARE;
      out.curlReach = CURL_REACH * shape.peelCurl;
    }
    break;
  }
  case BarkPattern::ExfoliatingPatches: {
    const double along = shape.plateAspect > 0 ? PATCH_ACROSS / PATCH_ALONG / shape.plateAspect : 1;
    out.unitWidth = 1 / PATCH_ACROSS;
    out.unitLength = 1 / (PATCH_ALONG * along);
    out.shedShare = shape.peelShare > 0 ? shape.peelShare : OWN_PATCH_SHARE;
    out.toneSpread = PATCH_TONE;
    break;
  }
  case BarkPattern::Fibrous:
    out.unitWidth = 1 / STRIP_ACROSS;
    out.unitLength = 1 / STRIP_ALONG;
    out.strandWidth = 1 / STRAND_ACROSS;
    out.toneSpread = STRAND_TONE;
    break;
  case BarkPattern::RingScarred:
    out.unitLength = 1;
    out.ringScarWidth = RING_SCAR_FROM + RING_SCAR_TO;
    out.toneSpread = RING_TONE;
    break;
  case BarkPattern::LeafBases:
    out.unitWidth = 1;
    out.unitLength = 1 / LEAF_BASE_LEAN;
    out.parastichyLean = LEAF_BASE_LEAN;
    out.toneSpread = LEAF_BASE_TONE;
    break;
  case BarkPattern::Smooth:
    break;
  }
  return out;
}

const BarkTexture& BarkMaps(const BarkShape& shape) {
  struct Kept {
    BarkTexture maps;
    uint64_t used = 0;
  };
  static std::map<BarkShape, Kept> kept;
  static uint64_t uses = 0;
  auto found = kept.find(shape);
  if (found == kept.end()) {
    if (kept.size() >= BARK_MAPS_KEPT) {
      auto oldest = kept.begin();
      for (auto at = kept.begin(); at != kept.end(); ++at)
        if (at->second.used < oldest->second.used) oldest = at;
      kept.erase(oldest);
    }
    found = kept.emplace(shape, Kept{Make(shape), 0}).first;
  }
  found->second.used = ++uses;
  return found->second.maps;
}

const BarkTexture& BarkMaps(BarkPattern pattern) {
  BarkShape shape;
  shape.pattern = pattern;
  return BarkMaps(shape);
}

} // namespace verdant
