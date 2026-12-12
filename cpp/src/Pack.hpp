// The plant as the API's PlantOutput and Templates, on a Tape for the glue
// (spider-net's verdant-host/VerdantWasm.js).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "../include/VerdantConstants.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Params.hpp"

namespace verdant {

class Grower;
class Tape;

// The tape holds { templates, plant }: every template the plant uses, once each, in the
// order they first appear (no ids: an instance set's template is its index), and the
// plant without its key. The glue adds the ids, the key and the receiver's filtering.
void PackPlant(Tape& tape, Grower& g);

// The API's organ sets: a BladeOrganSet or FrondOrganSet of these organs (of os), one
// organ's row (ORGAN_STRIDE / FROND_STRIDE floats), a mesh as a MeshStream.
void BladeRow(const Organ& o, float* row);
void FrondRow(const Organ& o, float* row);
void PackBlade(Tape& tape, const OrganSet& organSet, const std::vector<const Organ*>& organs);
void PackFrond(Tape& tape, const OrganSet& organSet, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout);
void WriteMesh(Tape& tape, const MeshBuffer& m);
// The materials (PlantOutput.materials) of these parameters
void WriteMaterials(Tape& tape, const Params& config);
// PlantOutput.site: the plant's vigor on its site and in its rooting medium, and what sets it
void WriteSite(Tape& tape, const Params& config);

// A recorded organ set as bytes: the RecordedOrganSet's form (Form.cpp).
void WriteOrganSet(const OrganSet& organSet, std::vector<uint8_t>& out);
// os.light points into light.
struct LoadedForm {
  OrganSet organSet;
  std::optional<LightKeys> light;
};
[[nodiscard]] bool ReadOrganSet(std::span<const uint8_t> bytes, LoadedForm& f);

} // namespace verdant
