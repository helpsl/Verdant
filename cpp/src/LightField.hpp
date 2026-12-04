// Section 2 of the core: the voxel fields growth reads (src/verdant-core.js,
// LightField3D and FoliageLight). Cells are float32, as the JavaScript's Float32Arrays:
// each store rounds the double sum to float, and reads widen back to double.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"

namespace verdant {

namespace detail {
// clamp(Math.floor(x), 0, r - 1) as an index
inline int cell(double x, int r) { return static_cast<int>(clamp(js::floor(x), 0, r - 1)); }
} // namespace detail

// Stem occupancy, for space competition: amounts spread over a cell and its 26
// neighbours, and a gradient away from crowding.
class LightField3D {
public:
  LightField3D(double extent, int res = 24) : res(res), ext(extent), grid(static_cast<size_t>(res) * res * res, 0.0f) {}

  std::array<int, 3> coords(const Vec3& p) const {
    const int r = res;
    return {detail::cell((p[0] / (2 * ext) + 0.5) * r, r), detail::cell((p[1] / (2 * ext) + 0.08) * r, r),
            detail::cell((p[2] / (2 * ext) + 0.5) * r, r)};
  }
  void add(const Vec3& p, double amt) {
    const auto [x, y, z] = coords(p);
    const int r = res;
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        for (int dz = -1; dz <= 1; dz++) {
          const int ix = x + dx, iy = y + dy, iz = z + dz;
          if (ix >= 0 && ix < r && iy >= 0 && iy < r && iz >= 0 && iz < r) {
            const double w = (dx == 0 && dy == 0 && dz == 0) ? 1.0 : 0.25;
            float& g = grid[(static_cast<size_t>(iz) * r + iy) * r + ix];
            g = static_cast<float>(static_cast<double>(g) + amt * w);
          }
        }
  }
  Vec3 avoidGrad(const Vec3& p) const {
    const auto [x, y, z] = coords(p);
    const int r = res;
    auto at = [&](int ix, int iy, int iz) -> double {
      const int cx = static_cast<int>(clamp(ix, 0, r - 1)), cy = static_cast<int>(clamp(iy, 0, r - 1)),
                cz = static_cast<int>(clamp(iz, 0, r - 1));
      return grid[(static_cast<size_t>(cz) * r + cy) * r + cx];
    };
    return {at(x - 1, y, z) - at(x + 1, y, z), at(x, y - 1, z) - at(x, y + 1, z), at(x, y, z - 1) - at(x, y, z + 1)};
  }

  int res;
  double ext;
  std::vector<float> grid;
};

// Leaf area density (m^2 of leaf per m^3) on a grid over the plant, and the light a point
// gets through it: Beer-Lambert, exp(-k x leaf area crossed along the ray). Same box as
// LightField3D, finer cells.
class FoliageLight {
public:
  FoliageLight(double extent, int res)
      : res(res), ext(extent), vox((2 * extent) / res), inv(1 / (vox * vox * vox)),
        lad(static_cast<size_t>(res) * res * res, 0.0f) {}

  Vec3 fc(const Vec3& p) const {
    const int r = res;
    return {(p[0] / (2 * ext) + 0.5) * r, (p[1] / (2 * ext) + 0.08) * r, (p[2] / (2 * ext) + 0.5) * r};
  }
  // area (m^2) at p, spread over its cell and the six next to it
  void add(const Vec3& p, double area) {
    const int r = res;
    const Vec3 f = fc(p);
    const double d = area * inv;
    const int x = detail::cell(f[0], r), y = detail::cell(f[1], r), z = detail::cell(f[2], r);
    auto put = [&](int ix, int iy, int iz, double w) {
      if (ix >= 0 && ix < r && iy >= 0 && iy < r && iz >= 0 && iz < r) {
        float& c = lad[(static_cast<size_t>(iz) * r + iy) * r + ix];
        c = static_cast<float>(static_cast<double>(c) + d * w);
      }
    };
    put(x, y, z, 0.4);
    put(x - 1, y, z, 0.1);
    put(x + 1, y, z, 0.1);
    put(x, y - 1, z, 0.1);
    put(x, y + 1, z, 0.1);
    put(x, y, z - 1, 0.1);
    put(x, y, z + 1, 0.1);
  }
  // leaf area crossed from p toward dir, per m^2 (a leaf area index along the ray),
  // starting a cell out so a shoot isn't shaded by its own leaves
  double depth(const Vec3& p, const Vec3& dir) const {
    const int r = res;
    const Vec3 f = fc(p);
    double sum = 0;
    for (int k = 1; k < 4 * r; k++) {
      const double fx = js::floor(f[0] + dir[0] * k), fy = js::floor(f[1] + dir[1] * k), fz = js::floor(f[2] + dir[2] * k);
      if (!(fx >= 0 && fx < r && fy >= 0 && fy < r && fz >= 0 && fz < r)) break;
      sum += lad[(static_cast<size_t>(fz) * r + static_cast<size_t>(fy)) * r + static_cast<size_t>(fx)];
    }
    return js::max(0, sum * vox);
  }

  int res;
  double ext, vox, inv;
  std::vector<float> lad;
};

} // namespace verdant
