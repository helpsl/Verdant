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
// a twig cluster's cards for each axis: its leaves in up to this many groups by when they
// fall, groups whose median times are nearer than FALL_APART (of a year) made one
constexpr size_t FALL_GROUPS = 4;
constexpr double FALL_APART = 0.02;

struct Card {
  Vec3 across{}, along{}, facing{}; // across × along = facing: its triangles counter-clockwise seen from it
  double offset = 0;                // its plane's distance along facing
  double acrossMin = 0, alongMin = 0;
  uint32_t width = 0, height = 0, firstRow = 0;
  double texel = 0;
  std::vector<double> acrossOf, alongOf, depthOf; // each vertex's place on the card, and its height off it
  std::vector<uint32_t> triangles;                // the first index of each triangle it shows
  std::vector<bool> used;                         // the vertices those use
  std::array<float, 4> timeline{};
};

Vec3 PointOf(std::span<const float> values, uint32_t vertex) { return {values[vertex * 3], values[vertex * 3 + 1], values[vertex * 3 + 2]}; }
uint8_t Unorm8(double signedValue) { return static_cast<uint8_t>(js::Round(Clamp(0.5 + 0.5 * signedValue, 0, 1) * 255)); }
} // namespace

CardLevel LeafCards(const CardSource& fullLevel, int planeCount, size_t triangleBudget) {
  CardLevel out;
  const std::span<const uint32_t> index = fullLevel.index;
  const uint32_t vertexCount = fullLevel.vertexCount;
  const auto planeTotal = static_cast<size_t>(planeCount);
  if (index.size() < 3 || vertexCount == 0 || 2 * planeTotal > triangleBudget) return out;
  std::vector<bool> used(vertexCount, false);
  for (const uint32_t vertex : index) used[vertex] = true;

  // the triangles in groups by when their leaf is gone (a cluster's; its timeline's last
  // time), each group a quarter of them: autumn takes a cluster's cards a group at a time
  std::vector<std::vector<uint32_t>> groups(1);
  for (size_t t = 0; t + 2 < index.size(); t += 3) groups[0].push_back(static_cast<uint32_t>(t));
  const bool hasTimeline = !fullLevel.timeline.empty();
  if (planeCount > 1 && hasTimeline) {
    std::vector<uint32_t> byFall = groups[0];
    const auto fallOf = [&](uint32_t t) { return fullLevel.timeline[index[t] * 4 + 3]; };
    std::sort(byFall.begin(), byFall.end(), [&](uint32_t a, uint32_t b) { return fallOf(a) != fallOf(b) ? fallOf(a) < fallOf(b) : a < b; });
    std::vector<std::vector<uint32_t>> split;
    for (size_t k = 0, from = 0; k < FALL_GROUPS; k++) {
      size_t to = k + 1 == FALL_GROUPS ? byFall.size() : byFall.size() * (k + 1) / FALL_GROUPS;
      // (a leaf's triangles, and those gone at the same time, kept in one group)
      while (to > from && to < byFall.size() && fallOf(byFall[to]) == fallOf(byFall[to - 1])) to++;
      if (to > from) split.emplace_back(byFall.begin() + static_cast<std::ptrdiff_t>(from), byFall.begin() + static_cast<std::ptrdiff_t>(to));
      from = to;
    }
    // (fewer groups where their leaves fall together, or where the budget holds fewer: the
    // two nearest in time made one)
    const auto medianFall = [&](const std::vector<uint32_t>& group) { return fallOf(group[group.size() / 2]); };
    while (split.size() > 1) {
      size_t nearest = 0;
      for (size_t k = 1; k + 1 < split.size(); k++)
        if (medianFall(split[k + 1]) - medianFall(split[k]) < medianFall(split[nearest + 1]) - medianFall(split[nearest])) nearest = k;
      if (medianFall(split[nearest + 1]) - medianFall(split[nearest]) >= FALL_APART && split.size() * 2 * planeTotal <= triangleBudget) break;
      split[nearest].insert(split[nearest].end(), split[nearest + 1].begin(), split[nearest + 1].end());
      split.erase(split.begin() + static_cast<std::ptrdiff_t>(nearest) + 1);
    }
    for (auto& group : split) std::sort(group.begin(), group.end(), [](uint32_t a, uint32_t b) { return a < b; });
    groups = std::move(split);
  }

  // the planes: a leaf's the mean of its triangles' normals (each by its area) through their
  // mean place; a cluster's square on to each axis through its box's middle
  std::vector<std::array<Vec3, 2>> planes; // facing, along
  std::vector<double> offsets;
  if (planeCount == 1) {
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
    planes.push_back({facing, vector3::Norm(along)});
    offsets.push_back(area > 0 ? offset / area : 0);
  } else {
    Vec3 boxMin{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, boxMax{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
    for (uint32_t vertex = 0; vertex < vertexCount; vertex++)
      if (used[vertex])
        for (size_t k = 0; k < 3; k++) {
          boxMin[k] = js::Min(boxMin[k], fullLevel.position[vertex * 3 + k]);
          boxMax[k] = js::Max(boxMax[k], fullLevel.position[vertex * 3 + k]);
        }
    const Vec3 middle{(boxMin[0] + boxMax[0]) / 2, (boxMin[1] + boxMax[1]) / 2, (boxMin[2] + boxMax[2]) / 2};
    planes = {{Vec3{1, 0, 0}, Vec3{0, 0, 1}}, {Vec3{0, 1, 0}, Vec3{0, 0, 1}}, {Vec3{0, 0, 1}, Vec3{0, 1, 0}}};
    for (const auto& plane : planes) offsets.push_back(vector3::Dot(middle, plane[0]));
  }

  // a card for each plane and group, its tile the outline's extent on it, MASK_TEXELS along
  // the longer side
  std::vector<Card> cards;
  uint32_t maskWidth = 0, maskHeight = 0;
  std::vector<float> times;
  for (const auto& group : groups)
    for (size_t p = 0; p < planes.size(); p++) {
      Card card;
      card.facing = planes[p][0];
      card.along = planes[p][1];
      card.across = vector3::Cross(card.along, card.facing);
      card.offset = offsets[p];
      card.triangles = group;
      card.used.assign(vertexCount, false);
      for (const uint32_t t : group)
        for (int k = 0; k < 3; k++) card.used[index[t + k]] = true;
      card.acrossOf.assign(vertexCount, 0);
      card.alongOf.assign(vertexCount, 0);
      card.depthOf.assign(vertexCount, 0);
      double acrossMin = js::POSITIVE_INFINITY, acrossMax = -js::POSITIVE_INFINITY, alongMin = js::POSITIVE_INFINITY, alongMax = -js::POSITIVE_INFINITY;
      for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
        const Vec3 point = PointOf(fullLevel.position, vertex);
        card.acrossOf[vertex] = vector3::Dot(point, card.across);
        card.alongOf[vertex] = vector3::Dot(point, card.along);
        card.depthOf[vertex] = vector3::Dot(point, card.facing);
        if (!card.used[vertex]) continue;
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
      // its timeline: the median of its leaves', each of the 4 times
      if (hasTimeline)
        for (size_t k = 0; k < 4; k++) {
          times.clear();
          for (const uint32_t t : group) times.push_back(fullLevel.timeline[index[t] * 4 + k]);
          std::nth_element(times.begin(), times.begin() + static_cast<std::ptrdiff_t>(times.size() / 2), times.end());
          card.timeline[k] = times[times.size() / 2];
        }
      cards.push_back(std::move(card));
    }

  // the mask: each texel's samples any of its card's triangles covers, and the normal of the
  // one nearest the card's face at them (in the card's frame; a face turned away, turned back)
  const size_t texelCount = static_cast<size_t>(maskWidth) * maskHeight;
  std::vector<uint16_t> covered(texelCount, 0);
  std::vector<double> nearest(texelCount, -js::POSITIVE_INFINITY);
  std::vector<std::array<double, 3>> normals(texelCount, std::array<double, 3>{0, 0, 1});
  for (const Card& card : cards) {
    for (const uint32_t t : card.triangles) {
      double x[3], y[3], depth[3];
      Vec3 normal[3];
      for (int k = 0; k < 3; k++) {
        const uint32_t vertex = index[t + k];
        x[k] = (card.acrossOf[vertex] - card.acrossMin) / card.texel;
        y[k] = (card.alongOf[vertex] - card.alongMin) / card.texel;
        depth[k] = card.depthOf[vertex];
        const Vec3 n = PointOf(fullLevel.normal, vertex);
        normal[k] = {vector3::Dot(n, card.across), vector3::Dot(n, card.along), vector3::Dot(n, card.facing)};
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
          const size_t texel = (static_cast<size_t>(card.firstRow) + row) * maskWidth + column;
          for (int sample = 0; sample < MASK_SAMPLES * MASK_SAMPLES; sample++) {
            const int sampleColumn = sample % MASK_SAMPLES, sampleRow = sample / MASK_SAMPLES;
            const double px = column + (sampleColumn + 0.5) / MASK_SAMPLES, py = row + (sampleRow + 0.5) / MASK_SAMPLES;
            const double w0 = edge(1, 2, px, py), w1 = edge(2, 0, px, py), w2 = edge(0, 1, px, py);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            covered[texel] |= static_cast<uint16_t>(1u << sample);
            const double sum = w0 + w1 + w2, at = (w0 * depth[0] + w1 * depth[1] + w2 * depth[2]) / sum;
            if (at <= nearest[texel]) continue;
            nearest[texel] = at;
            Vec3 n{0, 0, 0};
            for (size_t k = 0; k < 3; k++) n[k] = (w0 * normal[0][k] + w1 * normal[1][k] + w2 * normal[2][k]) / sum;
            n = vector3::Norm(n[2] < 0 ? vector3::Scale(n, -1) : n);
            normals[texel] = {n[0], n[1], n[2]};
          }
        }
    }
  }
  out.cardCount = static_cast<uint32_t>(cards.size());
  out.maskWidth = maskWidth;
  out.maskHeight = maskHeight;
  out.mask.resize(texelCount * 4);
  for (size_t texel = 0; texel < texelCount; texel++) {
    // (glTF's normal map: R along +u, G along -v, B out of the card)
    out.mask[texel * 4] = Unorm8(normals[texel][0]);
    out.mask[texel * 4 + 1] = Unorm8(-normals[texel][1]);
    out.mask[texel * 4 + 2] = Unorm8(normals[texel][2]);
    out.mask[texel * 4 + 3] = static_cast<uint8_t>(js::Round(std::popcount(covered[texel]) * 255.0 / (MASK_SAMPLES * MASK_SAMPLES)));
  }

  // each corner's streams: those of its card's vertices near it, by 1 / (d² + (reach / 20)²)²
  std::vector<double> weights(vertexCount);
  for (const Card& card : cards) {
    const auto meanOf = [&](std::span<const float> values, size_t width, std::vector<float>& into) {
      if (values.empty()) return;
      for (size_t k = 0; k < width; k++) {
        double sum = 0, weightSum = 0;
        for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
          if (!card.used[vertex]) continue;
          sum += weights[vertex] * values[vertex * width + k];
          weightSum += weights[vertex];
        }
        into.push_back(static_cast<float>(weightSum > 0 ? sum / weightSum : 0));
      }
    };
    const uint32_t first = out.vertexCount;
    const double soften = card.texel * (MASK_TEXELS - 2 * MASK_BORDER) / 20, acrossMax = card.acrossMin + card.width * card.texel, alongMax = card.alongMin + card.height * card.texel;
    const double corners[4][2] = {{card.acrossMin, card.alongMin}, {acrossMax, card.alongMin}, {acrossMax, alongMax}, {card.acrossMin, alongMax}};
    const double uvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int corner = 0; corner < 4; corner++) {
      const double across = corners[corner][0], along = corners[corner][1];
      uint32_t closest = 0;
      double closestDistance = js::POSITIVE_INFINITY;
      for (uint32_t vertex = 0; vertex < vertexCount; vertex++) {
        const double distance = (card.acrossOf[vertex] - across) * (card.acrossOf[vertex] - across) + (card.alongOf[vertex] - along) * (card.alongOf[vertex] - along);
        const double spread = distance + soften * soften;
        weights[vertex] = 1 / (spread * spread);
        if (card.used[vertex] && distance < closestDistance) {
          closestDistance = distance;
          closest = vertex;
        }
      }
      const Vec3 position = vector3::Add(vector3::Add(vector3::Scale(card.across, across), vector3::Scale(card.along, along)), vector3::Scale(card.facing, card.offset));
      for (const double value : position) out.position.push_back(static_cast<float>(value));
      // (the card's own normal: the mask's normal map gives the leaves')
      for (const double value : card.facing) out.normal.push_back(static_cast<float>(value));
      out.uv.push_back(static_cast<float>(uvs[corner][0] * card.width / maskWidth));
      out.uv.push_back(static_cast<float>((card.firstRow + uvs[corner][1] * card.height) / maskHeight));
      meanOf(fullLevel.color, 3, out.color);
      meanOf(fullLevel.color2, 3, out.color2);
      meanOf(fullLevel.color3, 3, out.color3);
      meanOf(fullLevel.origin, 3, out.origin);
      meanOf(fullLevel.loadOffset, 3, out.loadOffset);
      // (sway and flutter as the vertices' near it, the phase the closest's)
      meanOf(fullLevel.wind, 3, out.wind);
      out.wind.back() = fullLevel.wind[closest * 3 + 2];
      meanOf(fullLevel.order, 1, out.order);
      meanOf(fullLevel.occlusion, 1, out.occlusion);
      if (hasTimeline) out.timeline.insert(out.timeline.end(), card.timeline.begin(), card.timeline.end());
      if (!fullLevel.attach.empty()) out.attach.push_back(fullLevel.attach[closest]);
      out.vertexCount++;
    }
    for (const uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) out.index.push_back(first + corner);
  }
  return out;
}

} // namespace verdant
