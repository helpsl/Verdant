// Keyed colours and the mesh buffer.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "../include/VerdantConstants.hpp"
#include "Base.hpp"
#include "JsMath.hpp"

namespace verdant {

using Timeline = std::array<double, 4>;
inline constexpr Timeline ALWAYS = {-1, -1, YEARS_NEVER, YEARS_NEVER};

// A colour that may carry several keys (spring, summer, autumn; unripe, ripe) as 3k
// numbers. A plain colour (3) counts the same in every key.
struct Col {
  static constexpr int MAX_KEYS = 6;
  std::array<double, 3 * MAX_KEYS> values{};
  uint8_t count = 3;

  Col() = default;
  Col(double r, double g, double b) {
    values[0] = r;
    values[1] = g;
    values[2] = b;
  }
  Col(const Vec3& c) : Col(c[0], c[1], c[2]) {} // NOLINT: a plain colour is a Vec3
  int size() const { return count; }
  int keys() const { return count / 3; }
  double operator[](int i) const { return values[i]; }
  double& operator[](int i) { return values[i]; }
  Vec3 first() const { return {values[0], values[1], values[2]}; }
  void push(double value) {
    if (count >= values.size()) Trap();
    values[count++] = value;
  }
  static Col sized(int valueCount) {
    if (valueCount > 3 * MAX_KEYS || valueCount < 3) Trap();
    Col color;
    color.count = static_cast<uint8_t>(valueCount);
    return color;
  }
};

// f element-wise over the longer colour; the shorter (a plain colour) repeats.
template <typename F>
inline Col CombineKeyed(F combine, const Col& a, const Col& b) {
  const int valueCount = a.count > b.count ? a.count : b.count;
  Col result = Col::sized(valueCount);
  for (int i = 0; i < valueCount; i++) result[i] = combine(a[a.count == valueCount ? i : i % 3], b[b.count == valueCount ? i : i % 3]);
  return result;
}

namespace color3 {
inline Col Add(const Col& a, const Col& b) {
  if (a.count == 3 && b.count == 3) return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
  return CombineKeyed([](double x, double y) { return x + y; }, a, b);
}
inline Col Scale(const Col& a, double factor) {
  if (a.count == 3) return {a[0] * factor, a[1] * factor, a[2] * factor};
  Col result = Col::sized(a.count);
  for (int i = 0; i < a.count; i++) result[i] = a[i] * factor;
  return result;
}
inline Col AddS(const Col& a, const Col& b, double factor) {
  if (a.count == 3 && b.count == 3) return {a[0] + b[0] * factor, a[1] + b[1] * factor, a[2] + b[2] * factor};
  return CombineKeyed([factor](double x, double y) { return x + y * factor; }, a, b);
}
inline Col Lerp(const Col& a, const Col& b, double t) {
  if (a.count == 3 && b.count == 3) return {Mix(a[0], b[0], t), Mix(a[1], b[1], t), Mix(a[2], b[2], t)};
  return CombineKeyed([t](double x, double y) { return Mix(x, y, t); }, a, b);
}
} // namespace color3

// Indexed geometry with every engine attribute kept aligned.
struct MeshBuf {
  std::vector<double> pos, norm, uv, col, wind, order, occlusion;
  std::vector<uint32_t> idx;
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
  std::vector<std::vector<double>> colK;
  bool hasColK = false;
  // per-vertex timeline (4 a vertex): grows t0..t1, goes t2..t3; newTimeline is the one new
  // vertices take
  std::vector<double> timelines;
  bool hasTimelines = false;
  std::optional<Timeline> newTimeline;
  // per-vertex growth origin (3 a vertex); newOrigin is the one new vertices take
  std::vector<double> origins;
  bool hasOrigins = false;
  std::optional<Vec3> newOrigin;

  // each vertex's further move under the full crop (BendMesh; 3 a vertex)
  std::vector<double> cropOffsets;
  bool hasCropOffsets = false;

  // runs of vertices by what they ride on: from vertex v on, carrier car
  struct CarRun {
    uint32_t firstVertex;
    int32_t car;
  };
  std::vector<CarRun> carRuns;
  bool hasCarRuns = false;

  uint32_t vert(const Vec3& position, const Vec3& normal, double u, double v, const Col& color, Vec3 vertexWind, double ord, double vertexOcclusion) {
    if (anchor) {
      const Anchor& swayAnchor = *anchor;
      vertexWind = {js::Min(1, swayAnchor.wind[0] + swayAnchor.swayPerMetre * js::Hypot(position[0] - swayAnchor.position[0], position[1] - swayAnchor.position[1], position[2] - swayAnchor.position[2])), vertexWind[1], swayAnchor.wind[2]};
    }
    pos.insert(pos.end(), {position[0], position[1], position[2]});
    norm.insert(norm.end(), {normal[0], normal[1], normal[2]});
    uv.insert(uv.end(), {u, v});
    col.insert(col.end(), {Clamp(color[0], 0, 1), Clamp(color[1], 0, 1), Clamp(color[2], 0, 1)});
    if (color.count > 3 || hasColK) pushKeys(color);
    if (newTimeline || hasTimelines) {
      if (!hasTimelines) {
        hasTimelines = true;
        for (uint32_t i = 0; i < count; i++) timelines.insert(timelines.end(), {-1, -1, YEARS_NEVER, YEARS_NEVER});
      }
      const Timeline& timeline = newTimeline ? *newTimeline : ALWAYS;
      timelines.insert(timelines.end(), {timeline[0], timeline[1], timeline[2], timeline[3]});
    }
    if (newOrigin || hasOrigins) {
      if (!hasOrigins) {
        hasOrigins = true;
        origins.assign(pos.begin(), pos.end() - 3);
      }
      const Vec3& origin = newOrigin ? *newOrigin : position;
      origins.insert(origins.end(), {origin[0], origin[1], origin[2]});
    }
    wind.insert(wind.end(), {vertexWind[0], vertexWind[1], vertexWind[2]});
    order.push_back(ord);
    this->occlusion.push_back(vertexOcclusion);
    return count++;
  }

  // the further keys of a keyed colour (the first is in col); the buffer takes keys at its
  // first keyed colour, and every vertex before has the same colour in each
  void pushKeys(const Col& color) {
    const int keyCount = color.count / 3;
    if (!hasColK) {
      hasColK = true;
      colK.assign(keyCount - 1, std::vector<double>(col.begin(), col.end() - 3));
    }
    // keyed colours of different key counts can't share a mesh
    if (keyCount > 1 && keyCount != static_cast<int>(colK.size()) + 1) Trap();
    for (size_t k = 0; k < colK.size(); k++) {
      const int offset = keyCount > 1 ? 3 * static_cast<int>(k + 1) : 0;
      colK[k].insert(colK[k].end(), {Clamp(color[offset], 0, 1), Clamp(color[offset + 1], 0, 1), Clamp(color[offset + 2], 0, 1)});
    }
  }

  // Zero-area triangles (where a blade, petal, sphere or pericarp row collapses to a
  // point) are dropped: they draw nothing and break tangents and normals downstream.
  void tri(uint32_t first, uint32_t second, uint32_t third) {
    const double* positions = pos.data();
    const size_t firstOffset = first * 3, secondOffset = second * 3, thirdOffset = third * 3;
    const double edge1X = positions[secondOffset] - positions[firstOffset], edge1Y = positions[secondOffset + 1] - positions[firstOffset + 1], edge1Z = positions[secondOffset + 2] - positions[firstOffset + 2];
    const double edge2X = positions[thirdOffset] - positions[firstOffset], edge2Y = positions[thirdOffset + 1] - positions[firstOffset + 1], edge2Z = positions[thirdOffset + 2] - positions[firstOffset + 2];
    const double normalX = edge1Y * edge2Z - edge1Z * edge2Y, normalY = edge1Z * edge2X - edge1X * edge2Z, normalZ = edge1X * edge2Y - edge1Y * edge2X;
    if (normalX * normalX + normalY * normalY + normalZ * normalZ < 1e-28) return;
    idx.insert(idx.end(), {first, second, third});
  }
  // corner3 is opposite corner0
  void quad(uint32_t corner0, uint32_t corner1, uint32_t corner2, uint32_t corner3) {
    tri(corner0, corner1, corner2);
    tri(corner1, corner3, corner2);
  }
};

} // namespace verdant
