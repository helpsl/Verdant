#include "LeafCards.hpp"

#include "Base.hpp"
#include "JsMath.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace verdant {
namespace {
// texels along a card's longer side, and the empty border round its outline
constexpr uint32_t MASK_TEXELS = 128, MASK_BORDER = 2;
// samples along each side of a texel
constexpr int MASK_SAMPLES = 4;

struct Card {
  Vec3 across{}, along{}, facing{}; // across × along = facing: its triangles counter-clockwise seen from it
  double offset = 0;                // its plane's distance along facing
  double acrossMin = 0, alongMin = 0;
  uint32_t width = 0, height = 0, firstRow = 0;
  double texel = 0;
  std::vector<double> acrossOf, alongOf; // each vertex's place on the card
};

Vec3 PointOf(std::span<const float> values, uint32_t vertex) { return {values[vertex * 3], values[vertex * 3 + 1], values[vertex * 3 + 2]}; }
} // namespace

CardLevel LeafCards(const CardSource& fullLevel, int cardCount) {
  CardLevel out;
  const std::span<const uint32_t> index = fullLevel.index;
  const uint32_t vertexCount = fullLevel.vertexCount;
  if (index.size() < 3 || vertexCount == 0) return out;
  std::vector<bool> used(vertexCount, false);
  for (const uint32_t vertex : index) used[vertex] = true;

  std::vector<Card> cards;
  if (cardCount == 1) {
    // the plane: the mean of the triangles' normals (each by its area), through their mean place
    Vec3 facing{0, 0, 0};
    for (size_t t = 0; t + 2 < index.size(); t += 3) {
      const Vec3 a = PointOf(fullLevel.position, index[t]), b = PointOf(fullLevel.position, index[t + 1]), c = PointOf(fullLevel.position, index[t + 2]);
      facing = vector3::Add(facing, vector3::Cross(vector3::Sub(b, a), vector3::Sub(c, a)));
    }
    facing = vector3::Norm(facing);
    double offset = 0, area = 0;
    for (size_t t = 0; t + 2 < index.size(); t += 3) {
      const Vec3 a = PointOf(fullLevel.position, index[t]), b = PointOf(fullLevel.position, index[t + 1]), c = PointOf(fullLevel.position, index[t + 2]);
      const double weight = vector3::Len(vector3::Cross(vector3::Sub(b, a), vector3::Sub(c, a)));
      offset += weight * (vector3::Dot(a, facing) + vector3::Dot(b, facing) + vector3::Dot(c, facing)) / 3;
      area += weight;
    }
    // (v along the leaf's +Z, or its +X where it faces along Z)
    Vec3 along = vector3::Sub({0, 0, 1}, vector3::Scale(facing, facing[2]));
    if (vector3::Len(along) < 1e-6) along = vector3::Sub({1, 0, 0}, vector3::Scale(facing, facing[0]));
    along = vector3::Norm(along);
    Card card;
    card.facing = facing;
    card.along = along;
    card.across = vector3::Cross(along, facing);
    card.offset = area > 0 ? offset / area : 0;
    cards.push_back(std::move(card));
  } else {
    Vec3 boxMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boxMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    for (uint32_t vertex = 0; vertex < vertexCount; vertex++)
      if (used[vertex])
        for (size_t k = 0; k < 3; k++) {
          boxMin[k] = js::Min(boxMin[k], fullLevel.position[vertex * 3 + k]);
          boxMax[k] = js::Max(boxMax[k], fullLevel.position[vertex * 3 + k]);
        }
    const Vec3 middle{(boxMin[0] + boxMax[0]) / 2, (boxMin[1] + boxMax[1]) / 2, (boxMin[2] + boxMax[2]) / 2};
    const Vec3 axes[3][2] = {{{1, 0, 0}, {0, 0, 1}}, {{0, 1, 0}, {0, 0, 1}}, {{0, 0, 1}, {0, 1, 0}}}; // facing, along
    for (const auto& axis : axes) {
      Card card;
      card.facing = axis[0];
      card.along = axis[1];
      card.across = vector3::Cross(axis[1], axis[0]);
      card.offset = vector3::Dot(middle, axis[0]);
      cards.push_back(std::move(card));
    }
  }

  // each card's tile: the outline's extent on it, MASK_TEXELS along the longer side
  uint32_t maskWidth = 0, maskHeight = 0;
  for (Card& card : cards) {
    card.acrossOf.assign(vertexCount, 0);
    card.alongOf.assign(vertexCount, 0);
    double acrossMin = js::POSITIVE_INFINITY, acrossMax = -js::POSITIVE_INFINITY, alongMin = js::POSITIVE_INFINITY, alongMax = -js::POSITIVE_INFINITY;
    for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
      const Vec3 point = PointOf(fullLevel.position, vertex);
      card.acrossOf[vertex] = vector3::Dot(point, card.across);
      card.alongOf[vertex] = vector3::Dot(point, card.along);
      if (!used[vertex]) continue;
      acrossMin = js::Min(acrossMin, card.acrossOf[vertex]);
      acrossMax = js::Max(acrossMax, card.acrossOf[vertex]);
      alongMin = js::Min(alongMin, card.alongOf[vertex]);
      alongMax = js::Max(alongMax, card.alongOf[vertex]);
    }
    const double reach = js::Max(1e-9, js::Max(acrossMax - acrossMin, alongMax - alongMin));
    card.texel = reach / (MASK_TEXELS - 2 * MASK_BORDER);
    const auto texelsOver = [&](double length) { return static_cast<uint32_t>(Clamp(js::Ceil(length / card.texel - 1e-6), 1, MASK_TEXELS - 2 * MASK_BORDER)) + 2 * MASK_BORDER; };
    card.width = texelsOver(acrossMax - acrossMin);
    card.height = texelsOver(alongMax - alongMin);
    card.acrossMin = acrossMin - MASK_BORDER * card.texel;
    card.alongMin = alongMin - MASK_BORDER * card.texel;
    card.firstRow = maskHeight;
    maskWidth = std::max(maskWidth, card.width);
    maskHeight += card.height;
  }

  // the mask: each texel's samples any triangle covers
  std::vector<uint16_t> covered(static_cast<size_t>(maskWidth) * maskHeight, 0);
  for (const Card& card : cards) {
    for (size_t t = 0; t + 2 < index.size(); t += 3) {
      double x[3], y[3];
      for (int k = 0; k < 3; k++) {
        x[k] = (card.acrossOf[index[t + k]] - card.acrossMin) / card.texel;
        y[k] = (card.alongOf[index[t + k]] - card.alongMin) / card.texel;
      }
      const double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
      if (!(js::Abs(area) > 1e-12)) continue;
      const double sense = area > 0 ? 1 : -1;
      const auto edge = [&](int a, int b, double px, double py) { return sense * ((x[b] - x[a]) * (py - y[a]) - (y[b] - y[a]) * (px - x[a])); };
      const int columnFrom = static_cast<int>(Clamp(js::Floor(js::Min(x[0], js::Min(x[1], x[2]))), 0, card.width - 1));
      const int columnTo = static_cast<int>(Clamp(js::Floor(js::Max(x[0], js::Max(x[1], x[2]))), 0, card.width - 1));
      const int rowFrom = static_cast<int>(Clamp(js::Floor(js::Min(y[0], js::Min(y[1], y[2]))), 0, card.height - 1));
      const int rowTo = static_cast<int>(Clamp(js::Floor(js::Max(y[0], js::Max(y[1], y[2]))), 0, card.height - 1));
      for (int row = rowFrom; row <= rowTo; row++)
        for (int column = columnFrom; column <= columnTo; column++) {
          uint16_t& bits = covered[(static_cast<size_t>(card.firstRow) + row) * maskWidth + column];
          for (int sample = 0; sample < MASK_SAMPLES * MASK_SAMPLES; sample++) {
            const int sampleColumn = sample % MASK_SAMPLES, sampleRow = sample / MASK_SAMPLES;
            const double px = column + (sampleColumn + 0.5) / MASK_SAMPLES, py = row + (sampleRow + 0.5) / MASK_SAMPLES;
            if (edge(1, 2, px, py) >= 0 && edge(2, 0, px, py) >= 0 && edge(0, 1, px, py) >= 0) bits |= static_cast<uint16_t>(1u << sample);
          }
        }
    }
  }
  out.maskWidth = maskWidth;
  out.maskHeight = maskHeight;
  out.mask.resize(covered.size() * 4);
  for (size_t texel = 0; texel < covered.size(); texel++) {
    std::fill_n(out.mask.begin() + static_cast<std::ptrdiff_t>(texel * 4), 3, uint8_t{255});
    out.mask[texel * 4 + 3] = static_cast<uint8_t>(js::Round(std::popcount(covered[texel]) * 255.0 / (MASK_SAMPLES * MASK_SAMPLES)));
  }

  // the timeline: the median of the vertices', each of its 4 times
  std::array<float, 4> timeline{};
  if (!fullLevel.timeline.empty()) {
    std::vector<float> times;
    for (size_t k = 0; k < 4; k++) {
      times.clear();
      for (uint32_t vertex = 0; vertex < vertexCount; vertex++)
        if (used[vertex]) times.push_back(fullLevel.timeline[vertex * 4 + k]);
      std::nth_element(times.begin(), times.begin() + static_cast<std::ptrdiff_t>(times.size() / 2), times.end());
      timeline[k] = times[times.size() / 2];
    }
  }
  // each corner's streams: the vertices' near it on the card, by 1 / (d² + (reach / 20)²)²
  std::vector<double> weights(vertexCount);
  const auto meanOf = [&](std::span<const float> values, size_t width, std::vector<float>& into) {
    if (values.empty()) return;
    for (size_t k = 0; k < width; k++) {
      double sum = 0, weightSum = 0;
      for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
        if (!used[vertex]) continue;
        sum += weights[vertex] * values[vertex * width + k];
        weightSum += weights[vertex];
      }
      into.push_back(static_cast<float>(weightSum > 0 ? sum / weightSum : 0));
    }
  };
  for (const Card& card : cards) {
    const uint32_t first = out.vertexCount;
    const double soften = card.texel * (MASK_TEXELS - 2 * MASK_BORDER) / 20, acrossMax = card.acrossMin + card.width * card.texel, alongMax = card.alongMin + card.height * card.texel;
    const double corners[4][2] = {{card.acrossMin, card.alongMin}, {acrossMax, card.alongMin}, {acrossMax, alongMax}, {card.acrossMin, alongMax}};
    const double uvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int corner = 0; corner < 4; corner++) {
      const double across = corners[corner][0], along = corners[corner][1];
      uint32_t nearest = 0;
      double nearestDistance = js::POSITIVE_INFINITY;
      for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
        const double distance = (card.acrossOf[vertex] - across) * (card.acrossOf[vertex] - across) + (card.alongOf[vertex] - along) * (card.alongOf[vertex] - along);
        const double spread = distance + soften * soften;
        weights[vertex] = 1 / (spread * spread);
        if (used[vertex] && distance < nearestDistance) {
          nearestDistance = distance;
          nearest = vertex;
        }
      }
      const Vec3 position = vector3::Add(vector3::Add(vector3::Scale(card.across, across), vector3::Scale(card.along, along)), vector3::Scale(card.facing, card.offset));
      for (const double value : position) out.position.push_back(static_cast<float>(value));
      std::vector<float> normal;
      meanOf(fullLevel.normal, 3, normal);
      const Vec3 meanNormal{normal[0], normal[1], normal[2]};
      const Vec3 written = vector3::Len(meanNormal) > 1e-6 ? vector3::Norm(meanNormal) : card.facing;
      for (const double value : written) out.normal.push_back(static_cast<float>(value));
      out.uv.push_back(static_cast<float>(uvs[corner][0] * card.width / maskWidth));
      out.uv.push_back(static_cast<float>((card.firstRow + uvs[corner][1] * card.height) / maskHeight));
      meanOf(fullLevel.color, 3, out.color);
      meanOf(fullLevel.color2, 3, out.color2);
      meanOf(fullLevel.color3, 3, out.color3);
      meanOf(fullLevel.origin, 3, out.origin);
      meanOf(fullLevel.loadOffset, 3, out.loadOffset);
      // (sway and flutter as the vertices' near it, the phase the nearest's)
      meanOf(fullLevel.wind, 3, out.wind);
      out.wind.back() = fullLevel.wind[nearest * 3 + 2];
      meanOf(fullLevel.order, 1, out.order);
      meanOf(fullLevel.occlusion, 1, out.occlusion);
      if (!fullLevel.timeline.empty()) out.timeline.insert(out.timeline.end(), timeline.begin(), timeline.end());
      if (!fullLevel.attach.empty()) out.attach.push_back(fullLevel.attach[nearest]);
      out.vertexCount++;
    }
    for (const uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) out.index.push_back(first + corner);
  }
  return out;
}

} // namespace verdant
