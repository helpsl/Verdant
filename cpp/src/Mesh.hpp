// Keyed colours and the mesh buffer.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"
#include "VerdantConstants.hpp"

namespace verdant {

using Timeline = std::array<double, 4>;
inline constexpr Timeline ALWAYS = {-1, -1, YEARS_NEVER, YEARS_NEVER};

// room for more values: a stream grows by a quarter rather than doubling, so a large one is
// never briefly held at three times its size, nor kept with as much again unused
template <class T>
void Room(std::vector<T>& out, size_t more) {
  if (out.size() + more > out.capacity()) out.reserve(out.size() + more + out.size() / 4);
}
// appends values to a stream stored at its own precision (float for vertex and instance data)
template <class Real>
void Append(std::vector<Real>& out, std::initializer_list<double> values) {
  Room(out, values.size());
  for (const double value : values) out.push_back(static_cast<Real>(value));
}
// appends a range of values to a stream
template <class T, class Range>
void Extend(std::vector<T>& out, const Range& values) {
  Room(out, size_t(std::end(values) - std::begin(values)));
  out.insert(out.end(), std::begin(values), std::end(values));
}

// A colour that may carry several keys (spring, summer, autumn; unripe, ripe) as 3k
// numbers. A plain colour (3) counts the same in every key.
struct Color {
  static constexpr int MAX_KEYS = 6;
  std::array<double, 3 * MAX_KEYS> values{};
  uint8_t count = 3;

  Color() = default;
  Color(double r, double g, double b) {
    values[0] = r;
    values[1] = g;
    values[2] = b;
  }
  Color(const Vec3& c) : Color(c[0], c[1], c[2]) {} // NOLINT: a plain colour is a Vec3
  int size() const { return count; }
  int keys() const { return count / 3; }
  double operator[](int i) const { return values[i]; }
  double& operator[](int i) { return values[i]; }
  Vec3 first() const { return {values[0], values[1], values[2]}; }
  void push(double value) {
    if (count >= values.size()) Trap();
    values[count++] = value;
  }
  static Color sized(int valueCount) {
    if (valueCount > 3 * MAX_KEYS || valueCount < 3) Trap();
    Color color;
    color.count = static_cast<uint8_t>(valueCount);
    return color;
  }
};

// f element-wise over the longer colour; the shorter (a plain colour) repeats.
template <typename F>
inline Color CombineKeyed(F combine, const Color& a, const Color& b) {
  const int valueCount = a.count > b.count ? a.count : b.count;
  Color result = Color::sized(valueCount);
  for (int i = 0; i < valueCount; i++) result[i] = combine(a[a.count == valueCount ? i : i % 3], b[b.count == valueCount ? i : i % 3]);
  return result;
}

namespace color3 {
inline Color Add(const Color& a, const Color& b) {
  if (a.count == 3 && b.count == 3) return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
  return CombineKeyed([](double x, double y) { return x + y; }, a, b);
}
inline Color Scale(const Color& a, double factor) {
  if (a.count == 3) return {a[0] * factor, a[1] * factor, a[2] * factor};
  Color result = Color::sized(a.count);
  for (int i = 0; i < a.count; i++) result[i] = a[i] * factor;
  return result;
}
inline Color AddScaled(const Color& a, const Color& b, double factor) {
  if (a.count == 3 && b.count == 3) return {a[0] + b[0] * factor, a[1] + b[1] * factor, a[2] + b[2] * factor};
  return CombineKeyed([factor](double x, double y) { return x + y * factor; }, a, b);
}
inline Color Lerp(const Color& a, const Color& b, double t) {
  if (a.count == 3 && b.count == 3) return {Mix(a[0], b[0], t), Mix(a[1], b[1], t), Mix(a[2], b[2], t)};
  return CombineKeyed([t](double x, double y) { return Mix(x, y, t); }, a, b);
}
} // namespace color3

// Indexed geometry with every engine attribute kept aligned.
struct MeshBuffer {
  std::vector<float> positions, normals, uv, colors, wind, order, occlusion;
  std::vector<uint32_t> indices;
  uint32_t count = 0;

  // sway rises from the anchor's by swayPerMetre a metre from it, with its phase,
  // so the parts of one structure (a flower stalk and its flower) sway as one, joined
  struct Anchor {
    Vec3 position;
    Vec3 wind;
    double swayPerMetre;
  };
  std::optional<Anchor> anchor;

  // a keyed colour's further keys, one array per key; empty: none yet
  std::vector<std::vector<float>> colorKeys;
  bool hasColorKeys = false;
  // per-vertex timeline (4 a vertex): grows t0..t1, goes t2..t3; newTimeline is the one new
  // vertices take
  std::vector<float> timelines;
  bool hasTimelines = false;
  std::optional<Timeline> newTimeline;
  // per-vertex growth origin (3 a vertex); newOrigin is the one new vertices take
  std::vector<float> origins;
  bool hasOrigins = false;
  std::optional<Vec3> newOrigin;

  // per-vertex tube point it moves with in the wind (PlantOutput.tubes; NO_ATTACH none);
  // newAttach is the one new vertices take
  std::vector<uint32_t> attachPoints;
  bool hasAttach = false;
  std::optional<uint32_t> newAttach;

  // each vertex's further move under the full crop (BendMesh; 3 a vertex)
  std::vector<float> cropOffsets;
  bool hasCropOffsets = false;

  // runs of vertices by what they ride on: from vertex v on, carrier car
  struct CarrierRun {
    uint32_t firstVertex;
    int32_t car;
  };
  std::vector<CarrierRun> carRuns;
  bool hasCarRuns = false;

  uint32_t addVertex(const Vec3& position, const Vec3& normal, double u, double v, const Color& color, Vec3 vertexWind, double vertexOrder, double vertexOcclusion) {
    if (anchor) {
      const Anchor& swayAnchor = *anchor;
      vertexWind = {swayAnchor.wind[0] + swayAnchor.swayPerMetre * js::Hypot(position[0] - swayAnchor.position[0], position[1] - swayAnchor.position[1], position[2] - swayAnchor.position[2]), vertexWind[1], swayAnchor.wind[2]};
    }
    positions.insert(positions.end(), {float(position[0]), float(position[1]), float(position[2])});
    normals.insert(normals.end(), {float(normal[0]), float(normal[1]), float(normal[2])});
    uv.insert(uv.end(), {float(u), float(v)});
    colors.insert(colors.end(), {float(Clamp(color[0], 0, 1)), float(Clamp(color[1], 0, 1)), float(Clamp(color[2], 0, 1))});
    if (color.count > 3 || hasColorKeys) pushKeys(color);
    if (newTimeline || hasTimelines) {
      if (!hasTimelines) {
        hasTimelines = true;
        for (uint32_t i = 0; i < count; i++) timelines.insert(timelines.end(), {-1, -1, YEARS_NEVER, YEARS_NEVER});
      }
      const Timeline& timeline = newTimeline ? *newTimeline : ALWAYS;
      timelines.insert(timelines.end(), {float(timeline[0]), float(timeline[1]), float(timeline[2]), float(timeline[3])});
    }
    if (newOrigin || hasOrigins) {
      if (!hasOrigins) {
        hasOrigins = true;
        origins.assign(positions.begin(), positions.end() - 3);
      }
      const Vec3& origin = newOrigin ? *newOrigin : position;
      origins.insert(origins.end(), {float(origin[0]), float(origin[1]), float(origin[2])});
    }
    if (newAttach || hasAttach) {
      if (!hasAttach) {
        hasAttach = true;
        attachPoints.assign(count, UINT32_MAX);
      }
      attachPoints.push_back(newAttach ? *newAttach : UINT32_MAX);
    }
    wind.insert(wind.end(), {float(vertexWind[0]), float(vertexWind[1]), float(vertexWind[2])});
    order.push_back(float(vertexOrder));
    this->occlusion.push_back(float(vertexOcclusion));
    return count++;
  }

  // the further keys of a keyed colour (the first is in colors); the buffer takes keys at its
  // first keyed colour, and every vertex before has the same colour in each
  void pushKeys(const Color& color) {
    const int keyCount = color.count / 3;
    if (!hasColorKeys) {
      hasColorKeys = true;
      colorKeys.assign(keyCount - 1, std::vector<float>(colors.begin(), colors.end() - 3));
    }
    // keyed colours of different key counts can't share a mesh
    if (keyCount > 1 && keyCount != static_cast<int>(colorKeys.size()) + 1) Trap();
    for (size_t k = 0; k < colorKeys.size(); k++) {
      const int offset = keyCount > 1 ? 3 * static_cast<int>(k + 1) : 0;
      colorKeys[k].insert(colorKeys[k].end(), {float(Clamp(color[offset], 0, 1)), float(Clamp(color[offset + 1], 0, 1)), float(Clamp(color[offset + 2], 0, 1))});
    }
  }

  // Zero-area triangles (where a blade, petal, sphere or pericarp row collapses to a
  // point) are dropped: they draw nothing and break tangents and normals downstream.
  void tri(uint32_t first, uint32_t second, uint32_t third) {
    const float* vertexPositions = positions.data();
    const size_t firstOffset = first * 3, secondOffset = second * 3, thirdOffset = third * 3;
    const double edge1X = vertexPositions[secondOffset] - vertexPositions[firstOffset], edge1Y = vertexPositions[secondOffset + 1] - vertexPositions[firstOffset + 1], edge1Z = vertexPositions[secondOffset + 2] - vertexPositions[firstOffset + 2];
    const double edge2X = vertexPositions[thirdOffset] - vertexPositions[firstOffset], edge2Y = vertexPositions[thirdOffset + 1] - vertexPositions[firstOffset + 1], edge2Z = vertexPositions[thirdOffset + 2] - vertexPositions[firstOffset + 2];
    const double normalX = edge1Y * edge2Z - edge1Z * edge2Y, normalY = edge1Z * edge2X - edge1X * edge2Z, normalZ = edge1X * edge2Y - edge1Y * edge2X;
    if (normalX * normalX + normalY * normalY + normalZ * normalZ < 1e-28) return;
    // wound counter-clockwise seen from the side its vertex normals face (the output's front
    // face), whichever order the caller gave
    const float* vertexNormals = normals.data();
    const double facing = normalX * (vertexNormals[firstOffset] + vertexNormals[secondOffset] + vertexNormals[thirdOffset]) +
                          normalY * (vertexNormals[firstOffset + 1] + vertexNormals[secondOffset + 1] + vertexNormals[thirdOffset + 1]) +
                          normalZ * (vertexNormals[firstOffset + 2] + vertexNormals[secondOffset + 2] + vertexNormals[thirdOffset + 2]);
    if (facing < 0)
      indices.insert(indices.end(), {first, third, second});
    else
      indices.insert(indices.end(), {first, second, third});
  }
  // another mesh's triangles over vertices copied from it, from firstIndex for indexCount,
  // its vertex sourceFirst copied to targetFirst; each wound again by its copied normals
  // (a mirroring transform reverses a copy's winding)
  void copyTriangles(const std::vector<uint32_t>& sourceIndices, size_t firstIndex, size_t indexCount, uint32_t sourceFirst, uint32_t targetFirst) {
    for (size_t i = firstIndex; i + 3 <= firstIndex + indexCount; i += 3)
      tri(targetFirst + sourceIndices[i] - sourceFirst, targetFirst + sourceIndices[i + 1] - sourceFirst, targetFirst + sourceIndices[i + 2] - sourceFirst);
  }
  // corner3 is opposite corner0
  void quad(uint32_t corner0, uint32_t corner1, uint32_t corner2, uint32_t corner3) {
    tri(corner0, corner1, corner2);
    tri(corner1, corner3, corner2);
  }
};

} // namespace verdant
