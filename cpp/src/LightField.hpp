// The voxel fields growth reads. Cells are float32, and the plant's bits depend on it: each
// store rounds the double sum to float, and reads widen back to double.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <utility>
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
        include(cellX, cellY, cellZ);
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
  // starting a cell out so a shoot isn't shaded by its own leaves; no further than reach (m).
  // The ray's steps outside the box of the cells holding leaves add nothing, so they are skipped:
  // a step's cell, and the box and the grid, are convex along the ray, so the sum is the same.
  double depth(const Vec3& point, const Vec3& direction, double reach = js::POSITIVE_INFINITY) const {
    const int resolution = cellsPerSide;
    const Vec3 gridPosition = fc(point);
    const double reachCells = reach / cellSize;
    const auto inGrid = [&](int k) {
      const double cellX = js::Floor(gridPosition[0] + direction[0] * k), cellY = js::Floor(gridPosition[1] + direction[1] * k), cellZ = js::Floor(gridPosition[2] + direction[2] * k);
      return cellX >= 0 && cellX < resolution && cellY >= 0 && cellY < resolution && cellZ >= 0 && cellZ < resolution;
    };
    if (!(reachCells > 1) || boxLow[0] > boxHigh[0] || !inGrid(1)) return 0;
    const int steps = static_cast<int>(js::Min(4 * resolution, js::Ceil(reachCells)));
    // the steps (a step either side to spare) whose point is in the box
    double enter = 1, leave = steps - 1;
    for (int axis = 0; axis < 3; axis++) {
      const double from = gridPosition[static_cast<size_t>(axis)], toward = direction[static_cast<size_t>(axis)];
      const double low = boxLow[static_cast<size_t>(axis)], high = boxHigh[static_cast<size_t>(axis)] + 1;
      if (toward == 0) {
        if (!(from >= low - 1 && from < high + 1)) return 0;
        continue;
      }
      const double first = (low - from) / toward, last = (high - from) / toward;
      enter = js::Max(enter, js::Floor(js::Min(first, last)) - 1);
      leave = js::Min(leave, js::Ceil(js::Max(first, last)) + 1);
    }
    // (a point's cell is in the box when the point is: the box's cells start at 0, so the cell is its integer part)
    const double lowX = boxLow[0], lowY = boxLow[1], lowZ = boxLow[2], highX = boxHigh[0] + 1, highY = boxHigh[1] + 1, highZ = boxHigh[2] + 1;
    double sum = 0;
    for (int k = static_cast<int>(js::Min(js::Max(1, enter), steps)); k <= leave && k < steps; k++) {
      const double x = gridPosition[0] + direction[0] * k, y = gridPosition[1] + direction[1] * k, z = gridPosition[2] + direction[2] * k;
      if (!(x >= lowX && x < highX && y >= lowY && y < highY && z >= lowZ && z < highZ)) continue;
      sum += leafAreaDensity[(static_cast<size_t>(z) * resolution + static_cast<size_t>(y)) * resolution + static_cast<size_t>(x)];
    }
    return js::Max(0, sum * cellSize);
  }
  // after leafAreaDensity is written directly: the box of the cells holding leaves
  void fit() {
    const int resolution = cellsPerSide;
    boxLow = {resolution, resolution, resolution};
    boxHigh = {-1, -1, -1};
    for (int z = 0; z < resolution; z++)
      for (int y = 0; y < resolution; y++)
        for (int x = 0; x < resolution; x++)
          if (leafAreaDensity[(static_cast<size_t>(z) * resolution + y) * resolution + x] != 0) include(x, y, z);
  }

  int cellsPerSide;
  double fieldExtent, cellSize, inverseCellVolume;
  std::vector<float> leafAreaDensity;
  std::array<int, 3> boxLow{cellsPerSide, cellsPerSide, cellsPerSide}, boxHigh{-1, -1, -1}; // the cells that may hold leaves; none yet

private:
  void include(int x, int y, int z) {
    boxLow = {std::min(boxLow[0], x), std::min(boxLow[1], y), std::min(boxLow[2], z)};
    boxHigh = {std::max(boxHigh[0], x), std::max(boxHigh[1], y), std::max(boxHigh[2], z)};
  }
};

// The plant's lights (environment.lights) as the light field reads them: each light's path
// sampled over its time, a sample a direction (Distant, unit) or a position (Point) and its
// share of the light, the light's strength times its share of the time (and on the Sun path the
// air's dimming). The lone default light, one Distant Fixed light of strength 1, is kept as sun
// with no samples, read as it always was.
struct LightSample {
  Vec3 at;       // a direction to the light (point 0, unit) or its position (point 1, m)
  double weight; // its share of the light: at 1 m for a point
  double point;  // 1 a point, 0 distant
};
struct Lighting {
  Vec3 sun{0, 1, 0};                // with no samples, the one distant light; with them, where the light is when they cancel
  double sunElevationDeg = 45;      // with no samples, the one light's elevation as given
  std::vector<LightSample> samples; // empty: the one light, sun
};
inline constexpr int LIGHTS = 8, LIGHT_KEYFRAMES = 8; // environment.lights' length, and a light's keyframes'
inline constexpr double LAMP_NEAREST_M = 0.05;        // nearer, a point is lit as here: the lamp's own size
inline constexpr int SUN_DAYS = 6, SUN_HOURS = 24;    // the Sun path's samples: days through the growing season, steps through each
inline constexpr int SUN_DIRECTIONS = 6;              // the directions the Sun path's samples are folded into, a ray each
inline constexpr int KEYFRAME_STEPS = 8;              // the Keyframes path's samples between two keyframes
inline constexpr double SOLAR_TILT_DEG = 23.44;       // the Earth's axial tilt: the sun's declination at the solstice

// A distant light's direction from its azimuth and elevation (deg), unit.
inline Vec3 LightDirection(double azimuthDeg, double elevationDeg) {
  const double azimuth = DegreesToRadians(azimuthDeg), elevation = DegreesToRadians(elevationDeg);
  return vector3::Norm({js::Cos(elevation) * js::Cos(azimuth), js::Sin(elevation), js::Cos(elevation) * js::Sin(azimuth)});
}

// The direct sun's light through the air at an elevation (rad), as a share of the overhead sun's:
// Meinel's 0.7^(AM^0.678) with Kasten and Young's (1989) air mass.
inline double SunThroughAir(double elevation) {
  const double degrees = elevation * 180 / js::PI;
  const double airMass = 1 / (js::Sin(elevation) + 0.50572 * js::Pow(degrees + 6.07995, -1.6364));
  return js::Pow(0.7, js::Pow(airMass, 0.678)) / 0.7;
}

// Distant samples folded into at most count directions: the two whose merge least spreads the
// light (Ward's: by their weights, the square of the distance between their directions) merged
// till count are left, each the weighted mean of its samples' directions with their summed
// weight. The light through the leaves is then read along count rays, not one a sample.
inline std::vector<LightSample> FoldedSun(std::span<const LightSample> samples, int count) {
  std::vector<LightSample> folded(samples.begin(), samples.end());
  while (static_cast<int>(folded.size()) > count) {
    size_t into = 0, from = 1;
    double least = js::POSITIVE_INFINITY;
    for (size_t first = 0; first < folded.size(); first++)
      for (size_t second = first + 1; second < folded.size(); second++) {
        const Vec3 apart = vector3::Sub(folded[first].at, folded[second].at);
        const double spread = folded[first].weight * folded[second].weight / (folded[first].weight + folded[second].weight) * vector3::Dot(apart, apart);
        if (spread < least) {
          least = spread;
          into = first;
          from = second;
        }
      }
    const double weight = folded[into].weight + folded[from].weight;
    folded[into].at = vector3::Scale(vector3::AddScaled(vector3::Scale(folded[into].at, folded[into].weight), folded[from].at, folded[from].weight), 1 / weight);
    folded[into].weight = weight;
    folded.erase(folded.begin() + static_cast<std::ptrdiff_t>(from));
  }
  for (LightSample& sample : folded) sample.at = vector3::Norm(sample.at);
  return folded;
}

// The lights the parameters give.
inline Lighting LightingOf(const Params& config) {
  constexpr int LIGHT_ROWS = static_cast<int>(ParamId::light1Kind) - static_cast<int>(ParamId::light0Kind);
  constexpr int KEY_ROWS = static_cast<int>(ParamId::light0Key1At) - static_cast<int>(ParamId::light0Key0At);
  static_assert(static_cast<int>(ParamId::light0Strength) == static_cast<int>(ParamId::light0Kind) + 2 && static_cast<int>(ParamId::light0Position0) == static_cast<int>(ParamId::light0Kind) + 5 &&
                static_cast<int>(ParamId::light0Key0At) == static_cast<int>(ParamId::light0Kind) + 8 && KEY_ROWS == 6 && LIGHT_ROWS == 8 + LIGHT_KEYFRAMES * KEY_ROWS &&
                static_cast<int>(ParamId::light7Kind) == static_cast<int>(ParamId::light0Kind) + (LIGHTS - 1) * LIGHT_ROWS);
  const auto value = [&](int row) {
    const Str* text = nullptr;
    return GetParam(config, row, &text);
  };
  Lighting lighting;
  int given = 0;
  double loneStrength = 0;
  for (int light = 0; light < LIGHTS; light++) {
    const int base = static_cast<int>(ParamId::light0Kind) + light * LIGHT_ROWS;
    const auto kind = static_cast<LightKind>(static_cast<int>(value(base)));
    if (kind == LightKind::None) continue;
    const auto path = static_cast<LightPath>(static_cast<int>(value(base + 1)));
    const double strength = js::Max(0, value(base + 2));
    const bool point = kind == LightKind::Point && path != LightPath::Sun;
    given++;
    if (path == LightPath::Fixed && !point) {
      lighting.sun = LightDirection(value(base + 3), value(base + 4));
      lighting.sunElevationDeg = value(base + 4);
      loneStrength = strength;
      lighting.samples.push_back({lighting.sun, strength, 0});
    } else if (path == LightPath::Fixed) {
      const Vec3 position{value(base + 5), value(base + 6), value(base + 7)};
      if (!IsNull(position[0]) && !IsNull(position[1]) && !IsNull(position[2])) lighting.samples.push_back({position, strength, 1});
    } else if (path == LightPath::Sun) {
      // over the growing season (spring to autumn equinox) on the site's hemisphere, the hours the sun is up
      const double latitude = DegreesToRadians(Clamp(config.latitudeDeg, -90, 90)), hemisphere = config.latitudeDeg < 0 ? -1 : 1;
      const double slope = DegreesToRadians(Clamp(config.groundSlope, 0, 60)), downhill = DegreesToRadians(config.groundAspect);
      std::vector<LightSample> day;
      double up = 0;
      for (int d = 0; d < SUN_DAYS; d++) {
        const double season = 0.5 * (d + 0.5) / SUN_DAYS, declination = hemisphere * DegreesToRadians(SOLAR_TILT_DEG) * js::Sin(2 * js::PI * season);
        for (int h = 0; h < SUN_HOURS; h++) {
          const double hourAngle = js::PI * (2 * (h + 0.5) / SUN_HOURS - 1);
          // north +X, up +Y, east +Z
          const Vec3 toSun{js::Cos(latitude) * js::Sin(declination) - js::Sin(latitude) * js::Cos(declination) * js::Cos(hourAngle),
                           js::Sin(latitude) * js::Sin(declination) + js::Cos(latitude) * js::Cos(declination) * js::Cos(hourAngle), -js::Cos(declination) * js::Sin(hourAngle)};
          const double elevation = js::Asin(Clamp(toSun[1], -1, 1));
          if (elevation <= 0) continue;
          up++;
          // the ground's horizon toward the sun: rising uphill, opposite the downhill bearing
          const double bearing = js::Atan2(toSun[2], toSun[0]), horizon = js::Atan(js::Tan(slope) * js::Max(0, -js::Cos(bearing - downhill)));
          if (elevation > horizon) day.push_back({vector3::Norm(toSun), SunThroughAir(elevation), 0});
        }
      }
      for (const LightSample& sample : FoldedSun(day, SUN_DIRECTIONS)) lighting.samples.push_back({sample.at, strength * sample.weight / up, 0});
    } else {
      // the keyframes in the order of their times, a loop
      struct Key {
        double at;
        Vec3 at3;
      };
      std::vector<Key> keys;
      for (int k = 0; k < LIGHT_KEYFRAMES; k++) {
        const int row = base + 8 + k * KEY_ROWS;
        const double at = value(row);
        if (IsNull(at)) continue;
        if (point) {
          const Vec3 position{value(row + 3), value(row + 4), value(row + 5)};
          if (IsNull(position[0]) || IsNull(position[1]) || IsNull(position[2])) continue;
          keys.push_back({Clamp(at, 0, 1), position});
        } else {
          keys.push_back({Clamp(at, 0, 1), LightDirection(value(row + 1), value(row + 2))});
        }
      }
      for (size_t k = 1; k < keys.size(); k++) { // (in place, keeping the order of equal times)
        for (size_t m = k; m > 0 && keys[m].at < keys[m - 1].at; m--) std::swap(keys[m], keys[m - 1]);
      }
      if (keys.size() == 1) lighting.samples.push_back({keys[0].at3, strength, point ? 1.0 : 0.0});
      for (size_t k = 0; keys.size() > 1 && k < keys.size(); k++) {
        const Key &from = keys[k], &to = keys[(k + 1) % keys.size()];
        const double span = k + 1 < keys.size() ? to.at - from.at : to.at + 1 - from.at;
        if (!(span > 0)) continue;
        for (int step = 0; step < KEYFRAME_STEPS; step++) {
          const double t = (step + 0.5) / KEYFRAME_STEPS;
          const Vec3 at = point ? vector3::Lerp(from.at3, to.at3, t) : vector3::Norm(vector3::Lerp(from.at3, to.at3, t));
          lighting.samples.push_back({at, strength * span / KEYFRAME_STEPS, point ? 1.0 : 0.0});
        }
      }
    }
  }
  if (given == 1 && loneStrength == 1 && lighting.samples.size() == 1 && lighting.samples[0].point == 0)
    lighting.samples.clear();
  else if (lighting.samples.empty())
    lighting.samples.push_back({{0, 1, 0}, 0, 0}); // (no light)
  return lighting;
}

// Where the light at a point comes from, unit: the lights' samples summed, each toward its light
// by its light there (a point's by the inverse square), and the lone light's (or up) where they
// cancel.
inline Vec3 LightToward(const Vec3& point, const Vec3& sun, std::span<const LightSample> samples) {
  if (samples.empty()) return sun;
  Vec3 sum{0, 0, 0};
  for (const LightSample& sample : samples) {
    if (sample.point == 0) {
      sum = vector3::AddScaled(sum, sample.at, sample.weight);
      continue;
    }
    const Vec3 toLamp = vector3::Sub(sample.at, point);
    const double distance = vector3::Len(toLamp);
    if (!(distance > 1e-9)) continue;
    sum = vector3::AddScaled(sum, toLamp, sample.weight / (js::Max(distance, LAMP_NEAREST_M) * js::Max(distance, LAMP_NEAREST_M) * distance));
  }
  return vector3::Len(sum) > 1e-12 ? vector3::Norm(sum) : sun;
}

// The direct light at a point through the foliage, 0..1: the lone light's dimmed by the leaves
// between (Beer-Lambert); or the samples', each dimmed so (a point's no further than it is, and
// by the inverse square), summed, and past what the plant needs, all it needs.
inline double LightThrough(const FoliageLight& foliage, const Vec3& point, const Vec3& sun, std::span<const LightSample> samples, double extinction) {
  if (samples.empty()) return js::Exp(-extinction * foliage.depth(point, sun));
  double light = 0;
  for (const LightSample& sample : samples) {
    if (sample.point == 0) {
      if (sample.weight > 0) light += sample.weight * js::Exp(-extinction * foliage.depth(point, sample.at));
      continue;
    }
    const Vec3 toLamp = vector3::Sub(sample.at, point);
    const double distance = vector3::Len(toLamp), near = js::Max(distance, LAMP_NEAREST_M);
    const double crossed = distance > 1e-9 ? foliage.depth(point, vector3::Scale(toLamp, 1 / distance), distance) : 0;
    light += sample.weight / (near * near) * js::Exp(-extinction * crossed);
  }
  return js::Min(1, light);
}

} // namespace verdant
