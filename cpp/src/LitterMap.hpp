// The litter as a map on the floor (HostOptions.litterMapTexelM; PlantOutput's LitterMap):
// each fallen leaf's or fruit's footprint added to a layer of texels, its coverage at whole
// years back to the earliest fall, its colour, occlusion and the season it fell.
//
//   LitterFootprintOf(positions, normals, colors, occlusion, index, upAxis, solid)
//                                     a template's footprint as it lies, upAxis up
//   LitterMapFrame::of(center, axisU, axisV, up, reachM, texelM)
//                                     the square that holds every instance within reachM
//   LitterLayerMap(frame, lifeMax, firstYears).add(row, footprint, scale, occlusion, fell, season)
//                                     an instance (row: STRIDE floats, its place and axes)
//   .finish()                         the texels as the output codes them
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "Base.hpp"

namespace verdant {

// A template's footprint seen from above as it lies: its area in up to FOOTPRINT_CELLS cells
// (each its area's middle in the template's frame, and that area in template units²), its
// colour and occlusion (by area), and the farthest a vertex lies from its origin in the floor.
struct LitterFootprint {
  struct Cell {
    Vec3 at{};
    double area = 0;
  };
  static constexpr int FOOTPRINT_SIDE = 4; // cells a side of its box
  std::vector<Cell> cells;
  double area = 0, reach = 0, occlusion = 1;
  Vec3 albedo{};
};
// upAxis: the template axis that faces up as it lies (a leaf's Y, a fruit's X); solid: a closed
// shape, of which only the side facing up counts (a blade's both sides are one)
LitterFootprint LitterFootprintOf(std::span<const float> positions, std::span<const float> normals, std::span<const float> colors, std::span<const float> occlusion, std::span<const uint32_t> index,
                                  int upAxis, bool solid);

struct LitterMapFrame {
  static constexpr uint32_t MAX_SIZE = 512;
  Vec3 center{}, axisU{}, axisV{}, up{};
  double texelM = 0, halfM = 0;
  uint32_t size = 0;
  static LitterMapFrame of(const Vec3& center, const Vec3& axisU, const Vec3& axisV, const Vec3& up, double reachM, double texelM);
};

class LitterLayerMap {
public:
  static constexpr int MAX_KEYS = 8;
  LitterLayerMap(const LitterMapFrame& frame, double lifeMax, double firstYears);
  // an instance: row's place (0..2) and template axes (3..11), scaled; its colour scale and
  // occlusion; when it fell (years since the plant began) and the season of its fall
  void add(const float* row, const LitterFootprint& footprint, double colorScale, double occlusion, double fell, double season);
  void finish();
  std::vector<double> keyYears;
  double firstYears;
  std::vector<uint16_t> coverage;
  std::vector<uint8_t> color, fallSeason;
  double albedoMax = 0;

private:
  LitterMapFrame frame;
  // per texel: the share each key leaves bare (key-major), and by area: the area, colour,
  // occlusion and the fall's season round the year
  std::vector<double> bare, area, albedoSum, occlusionSum, seasonCos, seasonSin;
};

} // namespace verdant
