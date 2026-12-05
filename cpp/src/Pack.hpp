// The plant as the API's PlantOutput and Templates (src/VerdantOutput.js packPlant), on a
// Tape for the JavaScript glue (src/VerdantWasm.js).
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

class Grower; // Grower.hpp
class Tape;   // Tape.hpp

// The tape holds { templates, plant }: every template the plant uses, once each, in the
// order they first appear (no ids: an instance set's template is its index), and the
// plant without its key. The glue adds the ids, the key and the receiver's filtering.
void PackPlant(Tape& tape, Grower& g);

// The API's organ sets: a BladeOrganSet or FrondOrganSet of these organs (of os), one
// organ's row (ORGAN_STRIDE / FROND_STRIDE floats), a mesh as a MeshStream.
void BladeRow(const Organ& o, float* row);
void FrondRow(const Organ& o, float* row);
void PackBlade(Tape& tape, const OrganSet& os, const std::vector<const Organ*>& organs);
void PackFrond(Tape& tape, const OrganSet& os, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout);
void WriteMesh(Tape& tape, const MeshBuf& m);
// The materials (PlantOutput.materials) of these parameters
void WriteMaterials(Tape& tape, const Params& cfg);

// ---- a recorded organ set as bytes (src/Form.cpp): the RecordedOrganSet's form ----
void WriteOrganSet(const OrganSet& os, std::vector<uint8_t>& out);
// A form read back, with the light keys it holds (os.light points into it)
struct LoadedForm {
  OrganSet os;
  std::optional<LightKeys> light;
};
[[nodiscard]] bool ReadOrganSet(std::span<const uint8_t> bytes, LoadedForm& out);

} // namespace verdant
