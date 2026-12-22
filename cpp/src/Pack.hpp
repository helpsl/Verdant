// The plant as api/PlantOutput.vdef's records, written to a block.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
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
