// The voxel fields growth reads. Cells are float32, and the plant's bits depend on it: each
// store rounds the double sum to float, and reads widen back to double.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"

namespace verdant {

namespace detail {
inline int Cell(double coordinate, int resolution) { return static_cast<int>(Clamp(js::Floor(coordinate), 0, resolution - 1)); }
} // namespace detail

// Stem occupancy, for space competition: amounts spread over a cell and its 26
// neighbours, and a gradient away from crowding.
class LightField3D {
public:
  LightField3D(double extent, int res = 24) : res(res), ext(extent), grid(static_cast<size_t>(res) * res * res, 0.0f) {}

  std::array<int, 3> coords(const Vec3& point) const {
    const int resolution = res;
    return {detail::Cell((point[0] / (2 * ext) + 0.5) * resolution, resolution), detail::Cell((point[1] / (2 * ext) + 0.08) * resolution, resolution),
            detail::Cell((point[2] / (2 * ext) + 0.5) * resolution, resolution)};
  }
  void add(const Vec3& point, double amt) {
    const auto [x, y, z] = coords(point);
    const int resolution = res;
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        for (int dz = -1; dz <= 1; dz++) {
          const int cellX = x + dx, cellY = y + dy, cellZ = z + dz;
          if (cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution) {
            const double weight = (dx == 0 && dy == 0 && dz == 0) ? 1.0 : 0.25;
            float& cell = grid[(static_cast<size_t>(cellZ) * resolution + cellY) * resolution + cellX];
            cell = static_cast<float>(static_cast<double>(cell) + amt * weight);
          }
        }
  }
  Vec3 avoidGrad(const Vec3& point) const {
    const auto [x, y, z] = coords(point);
    const int resolution = res;
    auto valueAt = [&](int cellX, int cellY, int cellZ) -> double {
      const int clampedX = static_cast<int>(Clamp(cellX, 0, resolution - 1)), clampedY = static_cast<int>(Clamp(cellY, 0, resolution - 1)),
                clampedZ = static_cast<int>(Clamp(cellZ, 0, resolution - 1));
      return grid[(static_cast<size_t>(clampedZ) * resolution + clampedY) * resolution + clampedX];
    };
    return {valueAt(x - 1, y, z) - valueAt(x + 1, y, z), valueAt(x, y - 1, z) - valueAt(x, y + 1, z), valueAt(x, y, z - 1) - valueAt(x, y, z + 1)};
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

  Vec3 fc(const Vec3& point) const {
    const int resolution = res;
    return {(point[0] / (2 * ext) + 0.5) * resolution, (point[1] / (2 * ext) + 0.08) * resolution, (point[2] / (2 * ext) + 0.5) * resolution};
  }
  // area (m^2) at p, spread over its cell and the six next to it
  void add(const Vec3& point, double area) {
    const int resolution = res;
    const Vec3 gridPosition = fc(point);
    const double density = area * inv;
    const int x = detail::Cell(gridPosition[0], resolution), y = detail::Cell(gridPosition[1], resolution), z = detail::Cell(gridPosition[2], resolution);
    auto put = [&](int cellX, int cellY, int cellZ, double weight) {
      if (cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution) {
        float& cell = lad[(static_cast<size_t>(cellZ) * resolution + cellY) * resolution + cellX];
        cell = static_cast<float>(static_cast<double>(cell) + density * weight);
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
  double depth(const Vec3& point, const Vec3& dir) const {
    const int resolution = res;
    const Vec3 gridPosition = fc(point);
    double sum = 0;
    for (int k = 1; k < 4 * resolution; k++) {
      const double cellX = js::Floor(gridPosition[0] + dir[0] * k), cellY = js::Floor(gridPosition[1] + dir[1] * k), cellZ = js::Floor(gridPosition[2] + dir[2] * k);
      if (!(cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution)) break;
      sum += lad[(static_cast<size_t>(cellZ) * resolution + static_cast<size_t>(cellY)) * resolution + static_cast<size_t>(cellX)];
    }
    return js::Max(0, sum * vox);
  }

  int res;
  double ext, vox, inv;
  std::vector<float> lad;
};

} // namespace verdant
