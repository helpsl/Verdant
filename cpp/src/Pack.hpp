// The plant as api/PlantOutput.vdef's records, written to a block.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"
#include "VerdantConstants.hpp"
#include "VerdantOutput.h"

namespace verdant {

class BlockWriter;
class Grower;

// An instance row as PackPlant writes it, but for what its set's ranges scale: those kept
// as they are (the playback history is kept so: about half its rows' size)
struct CompactRow {
  float position[3], color, sway, phase, normalUp;
  std::array<uint8_t, 24> record; // the instance record, its bytes 0..5, 17, 18, 20 and 21 not yet written
};
struct LeafTone;
// row (an instance row) as a CompactRow, its pigment by tone (none: 0)
CompactRow CompactInstanceRow(const float* row, const LeafTone* tone);

// The instances gone by the plant's age, as they are kept until packed: each row's record with
// its position in 16 bits over a box about the plant, its times in 16 bits, its life as the
// output's codes, and the colours and normal up-bias where they change (they seldom do)
struct GoneRows {
  struct Row {
    std::array<uint8_t, 24> record; // the instance record, its bytes 0..5 the position over the box
    float sway, phase;
  };
  std::vector<Row> rows;
  std::vector<uint16_t> timeline, life;                      // 4 and 2 a row
  std::vector<std::pair<uint32_t, float>> colors, normalUps; // (first row, value)
  std::array<float, 3> boxMin{}, boxSpan{};
  double age = 0; // the plant's (the life codes')
  size_t size() const { return rows.size(); }
  // row (an instance row) living over lifespan, at the end; its pigment by tone (none: 0)
  void add(const float* row, const float* times, const std::array<float, 2>& lifespan, const LeafTone* tone);
  std::array<float, 3> position(size_t j) const;
  float color(size_t j) const;
  float normalUp(size_t j) const;
  float time(size_t j, size_t k) const;
  void release();
};

struct PackOptions {
  uint64_t key = 0;                         // PlantOutput.key
  bool playback = true;                     // false leaves out what is gone by the plant's age (VerdantGenerate)
  std::span<const uint64_t> knownTemplates; // templates the caller holds, left out
};
// The plant and every template its sets use but those known, once each, in the order they were made.
VerdantPlantResult PackPlant(BlockWriter& block, Grower& g, const PackOptions& options);

// The API's organ sets: a BladeOrganSet or FrondOrganSet of these organs (of os), one
// organ's row (ORGAN_STRIDE / FROND_STRIDE floats), a mesh as a MeshStream.
void BladeRow(const Organ& o, float* row);
void FrondRow(const Organ& o, float* row);
VerdantBladeOrganSet PackBlade(BlockWriter& block, const OrganSet& organSet, const std::vector<const Organ*>& organs);
VerdantFrondOrganSet PackFrond(BlockWriter& block, const OrganSet& organSet, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout);
VerdantMeshStream WriteMesh(BlockWriter& block, const MeshBuffer& m);
// The materials (PlantOutput.materials) of these parameters
VerdantPlantMaterials WriteMaterials(BlockWriter& block, const Params& config);
// PlantOutput.site: the plant's vigor on its site and in its rooting medium, and what sets it
VerdantSiteVigor WriteSite(BlockWriter& block, const Params& config);

// A recorded organ set as bytes: the RecordedOrganSet's form (Form.cpp).
void WriteOrganSet(const OrganSet& organSet, std::vector<uint8_t>& out);
// os.light points into light.
struct LoadedForm {
  OrganSet organSet;
  std::optional<LightKeys> light;
};
[[nodiscard]] bool ReadOrganSet(std::span<const uint8_t> bytes, LoadedForm& f);

} // namespace verdant
