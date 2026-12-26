#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace verdant {

// A leaves part's coarse level as cards (HostOptions.leafCards; PlantOutput's LeafCards):
// flat quads, each with a tile of a mask that holds the outline of the part's full level
// seen square on to it (A) and its normals there (RGB, a normal map in the card's frame).
//   LeafCards(fullLevel, planeCount, triangleBudget) -> CardLevel
// planeCount 1: one card on the plane that best fits the level (a leaf); 3: one square on to
// each axis through the box's middle (a twig cluster), each in up to four by when its leaves
// fall (with a per-vertex timeline, where those times differ). At most triangleBudget
// triangles; none (an empty level) where even one card for each plane is more.

// a level's streams, as a template's (per vertex: position, normal, wind 3, colours 3,
// timeline 4, order, ao 1; empty where absent)
struct CardSource {
  uint32_t vertexCount = 0;
  std::span<const float> position, normal, color, color2, color3, timeline, origin, loadOffset, wind, order, occlusion;
  std::span<const uint32_t> index, attach;
};
// the cards' vertices (4 a card), their streams as the source's (each present where the
// source's is), and the mask (RGBA8, rows from v = 0)
struct CardLevel {
  uint32_t vertexCount = 0, cardCount = 0;
  std::vector<float> position, normal, uv, color, color2, color3, timeline, origin, loadOffset, wind, order, occlusion;
  std::vector<uint32_t> index, attach;
  uint32_t maskWidth = 0, maskHeight = 0;
  std::vector<uint8_t> mask;
};
CardLevel LeafCards(const CardSource& fullLevel, int planeCount, size_t triangleBudget);

} // namespace verdant
