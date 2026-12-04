// The plant as the API's PlantOutput and Templates (src/verdant-output.js packPlant), on a
// Tape for the JavaScript glue (src/verdant-wasm.js).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "../include/verdant_constants.h"
#include "mesh.hpp"
#include "organset.hpp"
#include "params.gen.hpp"

namespace verdant {

class Grower; // grow.hpp
class Tape;   // tape.hpp

// The tape holds { templates, plant }: every template the plant uses, once each, in the
// order they first appear (no ids: an instance set's template is its index), and the
// plant without its key. The glue adds the ids, the key and the receiver's filtering.
void packPlant(Tape& T, Grower& g);

// The API's organ sets: a BladeOrganSet or FrondOrganSet of these organs (of os), one
// organ's row (ORGAN_STRIDE / FROND_STRIDE floats), a mesh as a MeshStream.
inline constexpr int ORGAN_STRIDE = VD_ORGAN_STRIDE, FROND_STRIDE = VD_FROND_STRIDE,
                     CROWN_PLACE_STRIDE = VD_CROWN_PLACE_STRIDE;
void bladeRow(const Organ& o, float* row);
void frondRow(const Organ& o, float* row);
void packBlade(Tape& T, const OrganSet& os, const std::vector<const Organ*>& organs);
void packFrond(Tape& T, const OrganSet& os, const std::vector<const Organ*>& organs, const std::vector<std::array<int, 6>>& layout);
void writeMesh(Tape& T, const MeshBuf& m);
// The materials (PlantOutput.materials) of these parameters
void writeMaterials(Tape& T, const Params& cfg);

// ---- a recorded organ set as bytes (src/form.cpp): the RecordedOrganSet's form ----
void writeOrganSet(const OrganSet& os, std::vector<uint8_t>& out);
// A form read back, with the light keys it holds (os.light points into it)
struct LoadedForm {
  OrganSet os;
  std::optional<LightKeys> light;
};
[[nodiscard]] bool readOrganSet(std::span<const uint8_t> bytes, LoadedForm& out);

} // namespace verdant
