// The litter as a map on the floor (LitterMap.hpp): footprints splatted into texels.
#include "LitterMap.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "JsMath.hpp"

namespace verdant {

LitterFootprint LitterFootprintOf(std::span<const float> positions, std::span<const float> normals, std::span<const float> colors, std::span<const float> occlusion, std::span<const uint32_t> index,
                                  int upAxis, bool solid) {
  LitterFootprint footprint;
  const auto up = size_t(upAxis), across = (up + 1) % 3, along = (up + 2) % 3;
  const size_t vertexCount = positions.size() / 3;
  if (vertexCount == 0 || index.size() < 3) return footprint;
  double acrossLeast = js::POSITIVE_INFINITY, acrossMost = -js::POSITIVE_INFINITY, alongLeast = js::POSITIVE_INFINITY, alongMost = -js::POSITIVE_INFINITY;
  for (size_t vertex = 0; vertex < vertexCount; vertex++) {
    const double x = positions[vertex * 3 + across], z = positions[vertex * 3 + along];
    acrossLeast = js::Min(acrossLeast, x);
    acrossMost = js::Max(acrossMost, x);
    alongLeast = js::Min(alongLeast, z);
    alongMost = js::Max(alongMost, z);
    footprint.reach = js::Max(footprint.reach, js::Hypot(x, z));
  }
  constexpr int SIDE = LitterFootprint::FOOTPRINT_SIDE;
  const double acrossSpan = js::Max(1e-9, acrossMost - acrossLeast), alongSpan = js::Max(1e-9, alongMost - alongLeast);
  std::array<double, size_t(SIDE * SIDE)> cellArea{};
  std::array<Vec3, size_t(SIDE * SIDE)> cellMoment{};
  Vec3 colorSum{};
  double occlusionSum = 0;
  const bool hasColor = colors.size() >= vertexCount * 3, hasOcclusion = occlusion.size() >= vertexCount, hasNormals = normals.size() >= vertexCount * 3;
  for (size_t k = 0; k + 2 < index.size(); k += 3) {
    const uint32_t a = index[k], b = index[k + 1], c = index[k + 2];
    if (a >= vertexCount || b >= vertexCount || c >= vertexCount) continue;
    auto at = [&](uint32_t vertex) { return Vec3{positions[vertex * 3], positions[vertex * 3 + 1], positions[vertex * 3 + 2]}; };
    const Vec3 pa = at(a), pb = at(b), pc = at(c);
    const Vec3 normal = vector3::Cross(vector3::Sub(pb, pa), vector3::Sub(pc, pa));
    // (seen from above: its area across the up axis; a solid's only where it faces up)
    const double area = js::Abs(normal[up]) / 2;
    if (solid) {
      const double facing = hasNormals ? normals[a * 3 + up] + normals[b * 3 + up] + normals[c * 3 + up] : normal[up];
      if (!(facing > 0)) continue;
    }
    if (!(area > 0)) continue;
    const Vec3 middle = vector3::Scale(vector3::Add(vector3::Add(pa, pb), pc), 1.0 / 3);
    const int column = std::clamp(int(js::Floor((middle[across] - acrossLeast) / acrossSpan * SIDE)), 0, SIDE - 1);
    const int row = std::clamp(int(js::Floor((middle[along] - alongLeast) / alongSpan * SIDE)), 0, SIDE - 1);
    const auto cell = size_t(row * SIDE + column);
    cellArea[cell] += area;
    cellMoment[cell] = vector3::AddScaled(cellMoment[cell], middle, area);
    footprint.area += area;
    for (size_t channel = 0; channel < 3; channel++)
      colorSum[channel] += area * (hasColor ? (colors[a * 3 + channel] + colors[b * 3 + channel] + colors[c * 3 + channel]) / 3 : 1);
    occlusionSum += area * (hasOcclusion ? (occlusion[a] + occlusion[b] + occlusion[c]) / 3 : 1);
  }
  for (size_t cell = 0; cell < cellArea.size(); cell++)
    if (cellArea[cell] > 0) footprint.cells.push_back({vector3::Scale(cellMoment[cell], 1 / cellArea[cell]), cellArea[cell]});
  if (footprint.area > 0) {
    footprint.albedo = vector3::Scale(colorSum, 1 / footprint.area);
    footprint.occlusion = occlusionSum / footprint.area;
  }
  return footprint;
}

LitterMapFrame LitterMapFrame::of(const Vec3& center, const Vec3& axisU, const Vec3& axisV, const Vec3& up, double reachM, double texelM) {
  LitterMapFrame frame{center, axisU, axisV, up, texelM, 0, 0};
  const double reach = js::Max(reachM, texelM);
  double half = js::Ceil(reach / texelM);
  if (half * 2 > MAX_SIZE) {
    half = double(MAX_SIZE) / 2;
    frame.texelM = reach / half;
  }
  frame.size = uint32_t(half * 2);
  frame.halfM = half * frame.texelM;
  return frame;
}

LitterLayerMap::LitterLayerMap(const LitterMapFrame& frame, double lifeMax, double firstYears) : firstYears(firstYears), frame(frame) {
  const int keyCount = int(Clamp(js::Ceil(lifeMax - firstYears) + 1, 1, MAX_KEYS));
  for (int k = 0; k < keyCount; k++) keyYears.push_back(lifeMax - (keyCount - 1 - k));
  const size_t texels = size_t(frame.size) * frame.size;
  bare.assign(texels * keyYears.size(), 1);
  area.assign(texels, 0);
  albedoSum.assign(texels * 3, 0);
  occlusionSum.assign(texels, 0);
  seasonCos.assign(texels, 0);
  seasonSin.assign(texels, 0);
}

void LitterLayerMap::add(const float* row, const LitterFootprint& footprint, double colorScale, double occlusion, double fell, double season) {
  const double scaleSquared = double(row[9]) * row[9] + double(row[10]) * row[10] + double(row[11]) * row[11];
  const double texelArea = frame.texelM * frame.texelM;
  // its area in each texel it reaches
  std::array<std::pair<size_t, double>, size_t(LitterFootprint::FOOTPRINT_SIDE * LitterFootprint::FOOTPRINT_SIDE)> inTexels{};
  size_t reached = 0;
  for (const LitterFootprint::Cell& cell : footprint.cells) {
    Vec3 place{};
    for (size_t k = 0; k < 3; k++) place[k] = row[k] + row[3 + k] * cell.at[0] + row[6 + k] * cell.at[1] + row[9 + k] * cell.at[2] - frame.center[k];
    const int column = std::clamp(int(js::Floor((vector3::Dot(place, frame.axisU) + frame.halfM) / frame.texelM)), 0, int(frame.size) - 1);
    const int line = std::clamp(int(js::Floor((vector3::Dot(place, frame.axisV) + frame.halfM) / frame.texelM)), 0, int(frame.size) - 1);
    const size_t texel = size_t(line) * frame.size + size_t(column);
    size_t entry = 0;
    while (entry < reached && inTexels[entry].first != texel) entry++;
    if (entry == reached) inTexels[reached++] = {texel, 0};
    inTexels[entry].second += cell.area * scaleSquared;
  }
  const double turn = season * 2 * js::PI, turnCos = js::Cos(turn), turnSin = js::Sin(turn);
  const size_t texels = size_t(frame.size) * frame.size, lastKey = keyYears.size() - 1;
  for (size_t entry = 0; entry < reached; entry++) {
    const auto [texel, covered] = inTexels[entry];
    const double share = js::Min(1, covered / texelArea);
    for (size_t k = 0; k <= lastKey; k++)
      if (fell <= keyYears[k] || k == lastKey) bare[k * texels + texel] *= 1 - share;
    area[texel] += covered;
    for (size_t channel = 0; channel < 3; channel++) albedoSum[texel * 3 + channel] += covered * footprint.albedo[channel] * colorScale;
    occlusionSum[texel] += covered * footprint.occlusion * occlusion;
    seasonCos[texel] += covered * turnCos;
    seasonSin[texel] += covered * turnSin;
  }
}

void LitterLayerMap::finish() {
  const size_t texels = size_t(frame.size) * frame.size;
  coverage.resize(bare.size());
  for (size_t k = 0; k < bare.size(); k++) coverage[k] = uint16_t(js::Round(Clamp(1 - bare[k], 0, 1) * 65535));
  for (size_t texel = 0; texel < texels; texel++)
    if (area[texel] > 0)
      for (size_t channel = 0; channel < 3; channel++) albedoMax = js::Max(albedoMax, albedoSum[texel * 3 + channel] / area[texel]);
  albedoMax = js::Max(albedoMax, 1e-6);
  color.assign(texels * 4, 0);
  fallSeason.assign(texels, 0);
  for (size_t texel = 0; texel < texels; texel++) {
    if (!(area[texel] > 0)) continue;
    for (size_t channel = 0; channel < 3; channel++) color[texel * 4 + channel] = uint8_t(js::Round(js::Sqrt(Clamp(albedoSum[texel * 3 + channel] / area[texel] / albedoMax, 0, 1)) * 255));
    color[texel * 4 + 3] = uint8_t(js::Round(Clamp(occlusionSum[texel] / area[texel], 0, 1) * 255));
    const double turns = js::Atan2(seasonSin[texel], seasonCos[texel]) / (2 * js::PI);
    fallSeason[texel] = uint8_t(int(js::Round((turns - js::Floor(turns)) * 256)) % 256);
  }
  bare = {};
  area = {};
  albedoSum = {};
  occlusionSum = {};
  seasonCos = {};
  seasonSin = {};
}

} // namespace verdant
