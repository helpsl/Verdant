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
