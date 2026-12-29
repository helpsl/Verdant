// The voxel fields growth reads. Cells are float32, and the plant's bits depend on it: each
// store rounds the double sum to float, and reads widen back to double.
#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"
#include "Params.hpp"

namespace verdant {

namespace detail {
inline int Cell(double coordinate, int resolution) { return static_cast<int>(Clamp(js::Floor(coordinate), 0, resolution - 1)); }
} // namespace detail

// Stem occupancy, for space competition: amounts spread over a cell and its 26
// neighbours, and a gradient away from crowding.
class LightField3D {
public:
  LightField3D(double extent, int resolution = 24) : cellsPerSide(resolution), fieldExtent(extent), grid(static_cast<size_t>(resolution) * resolution * resolution, 0.0f) {}

  std::array<int, 3> cellIndices(const Vec3& point) const {
    const int resolution = cellsPerSide;
    return {detail::Cell((point[0] / (2 * fieldExtent) + 0.5) * resolution, resolution), detail::Cell((point[1] / (2 * fieldExtent) + 0.08) * resolution, resolution),
            detail::Cell((point[2] / (2 * fieldExtent) + 0.5) * resolution, resolution)};
  }
  void add(const Vec3& point, double amount) {
    const auto [x, y, z] = cellIndices(point);
    const int resolution = cellsPerSide;
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        for (int dz = -1; dz <= 1; dz++) {
          const int cellX = x + dx, cellY = y + dy, cellZ = z + dz;
          if (cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution) {
            const double weight = (dx == 0 && dy == 0 && dz == 0) ? 1.0 : 0.25;
            float& cell = grid[(static_cast<size_t>(cellZ) * resolution + cellY) * resolution + cellX];
            cell = static_cast<float>(static_cast<double>(cell) + amount * weight);
          }
        }
  }
  Vec3 avoidanceGradient(const Vec3& point) const {
    const auto [x, y, z] = cellIndices(point);
    const int resolution = cellsPerSide;
    auto valueAt = [&](int cellX, int cellY, int cellZ) -> double {
      const int clampedX = static_cast<int>(Clamp(cellX, 0, resolution - 1)), clampedY = static_cast<int>(Clamp(cellY, 0, resolution - 1)),
                clampedZ = static_cast<int>(Clamp(cellZ, 0, resolution - 1));
      return grid[(static_cast<size_t>(clampedZ) * resolution + clampedY) * resolution + clampedX];
    };
    return {valueAt(x - 1, y, z) - valueAt(x + 1, y, z), valueAt(x, y - 1, z) - valueAt(x, y + 1, z), valueAt(x, y, z - 1) - valueAt(x, y, z + 1)};
  }

  int cellsPerSide;
  double fieldExtent;
  std::vector<float> grid;
};

// Leaf area density (m^2 of leaf per m^3) on a grid over the plant, and the light a point
// gets through it: Beer-Lambert, exp(-k x leaf area crossed along the ray). Same box as
// LightField3D, finer cells.
class FoliageLight {
public:
  FoliageLight(double extent, int resolution)
      : cellsPerSide(resolution), fieldExtent(extent), cellSize((2 * extent) / resolution), inverseCellVolume(1 / (cellSize * cellSize * cellSize)),
        leafAreaDensity(static_cast<size_t>(resolution) * resolution * resolution, 0.0f) {}

  Vec3 fc(const Vec3& point) const {
    const int resolution = cellsPerSide;
    return {(point[0] / (2 * fieldExtent) + 0.5) * resolution, (point[1] / (2 * fieldExtent) + 0.08) * resolution, (point[2] / (2 * fieldExtent) + 0.5) * resolution};
  }
  // area (m^2) at p, spread over its cell and the six next to it
  void add(const Vec3& point, double area) {
    const int resolution = cellsPerSide;
    const Vec3 gridPosition = fc(point);
    const double density = area * inverseCellVolume;
    const int x = detail::Cell(gridPosition[0], resolution), y = detail::Cell(gridPosition[1], resolution), z = detail::Cell(gridPosition[2], resolution);
    auto put = [&](int cellX, int cellY, int cellZ, double weight) {
      if (cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution) {
        float& cell = leafAreaDensity[(static_cast<size_t>(cellZ) * resolution + cellY) * resolution + cellX];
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
  // leaf area crossed from p toward direction, per m^2 (a leaf area index along the ray),
  // starting a cell out so a shoot isn't shaded by its own leaves; no further than reach (m)
  double depth(const Vec3& point, const Vec3& direction, double reach = js::POSITIVE_INFINITY) const {
    const int resolution = cellsPerSide;
    const Vec3 gridPosition = fc(point);
    const double reachCells = reach / cellSize;
    double sum = 0;
    for (int k = 1; k < 4 * resolution && k < reachCells; k++) {
      const double cellX = js::Floor(gridPosition[0] + direction[0] * k), cellY = js::Floor(gridPosition[1] + direction[1] * k), cellZ = js::Floor(gridPosition[2] + direction[2] * k);
      if (!(cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution)) break;
      sum += leafAreaDensity[(static_cast<size_t>(cellZ) * resolution + static_cast<size_t>(cellY)) * resolution + static_cast<size_t>(cellX)];
    }
    return js::Max(0, sum * cellSize);
  }

  int cellsPerSide;
  double fieldExtent, cellSize, inverseCellVolume;
  std::vector<float> leafAreaDensity;
};

// A lamp near the plant (environment.lamps): a point of light, its strength its light at 1 m
// as a share of what the plant needs (the distant light's 1).
struct Lamp {
  Vec3 position;
  double strength;
};
inline constexpr double LAMP_NEAREST_M = 0.05; // nearer, a point is lit as here: the lamp's own size

// The lamps a plant's parameters give (those with a position).
inline std::vector<Lamp> LampsOf(const Params& config) {
  const std::array<std::array<double, 4>, 4> given{{{config.lamp0Position0, config.lamp0Position1, config.lamp0Position2, config.lamp0Strength},
                                                    {config.lamp1Position0, config.lamp1Position1, config.lamp1Position2, config.lamp1Strength},
                                                    {config.lamp2Position0, config.lamp2Position1, config.lamp2Position2, config.lamp2Strength},
                                                    {config.lamp3Position0, config.lamp3Position1, config.lamp3Position2, config.lamp3Strength}}};
  std::vector<Lamp> lamps;
  for (const std::array<double, 4>& lamp : given) {
    if (!IsNull(lamp[0]) && !IsNull(lamp[1]) && !IsNull(lamp[2])) lamps.push_back({{lamp[0], lamp[1], lamp[2]}, js::Max(0, lamp[3])});
  }
  return lamps;
}

// The distant light's direction (environment.lightAzimuthDeg, lightElevationDeg), unit.
inline Vec3 DistantLightDirection(const Params& config) {
  const double azimuth = DegreesToRadians(config.lightAz), elevation = DegreesToRadians(config.lightEl);
  return vector3::Norm({js::Cos(elevation) * js::Cos(azimuth), js::Sin(elevation), js::Cos(elevation) * js::Sin(azimuth)});
}

// Where the light at a point comes from, unit: without lamps the distant light's direction;
// with them their sum, each toward it by its light there (inverse square), and the distant
// light's where they cancel.
inline Vec3 LightToward(const Vec3& point, const Vec3& distant, std::span<const Lamp> lamps) {
  if (lamps.empty()) return distant;
  Vec3 sum{0, 0, 0};
  for (const Lamp& lamp : lamps) {
    const Vec3 toLamp = vector3::Sub(lamp.position, point);
    const double distance = vector3::Len(toLamp);
    if (!(distance > 1e-9)) continue;
    sum = vector3::AddScaled(sum, toLamp, lamp.strength / (js::Max(distance, LAMP_NEAREST_M) * js::Max(distance, LAMP_NEAREST_M) * distance));
  }
  return vector3::Len(sum) > 1e-12 ? vector3::Norm(sum) : distant;
}

// The light the lamps give a point through the foliage, 0..1: each lamp's at 1 m over the
// distance squared, dimmed by the leaves between (Beer-Lambert), summed; past what the plant
// needs, all it needs.
inline double LampLightThrough(const FoliageLight& foliage, const Vec3& point, std::span<const Lamp> lamps, double extinction) {
  double light = 0;
  for (const Lamp& lamp : lamps) {
    const Vec3 toLamp = vector3::Sub(lamp.position, point);
    const double distance = vector3::Len(toLamp), near = js::Max(distance, LAMP_NEAREST_M);
    const double crossed = distance > 1e-9 ? foliage.depth(point, vector3::Scale(toLamp, 1 / distance), distance) : 0;
    light += lamp.strength / (near * near) * js::Exp(-extinction * crossed);
  }
  return js::Min(1, light);
}

} // namespace verdant
