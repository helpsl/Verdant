// The plant as the API's PlantOutput and Templates (src/verdant-output.js packPlant), on a
// Tape for the JavaScript glue (src/verdant-wasm.js).
#pragma once

#include "grow.hpp"
#include "tape.hpp"

namespace verdant {

// The tape holds { templates, plant }: every template the plant uses, once each, in the
// order they first appear (no ids: an instance set's template is its index), and the
// plant without its key. The glue adds the ids, the key and the receiver's filtering.
void packPlant(Tape& T, Grower& g);

}  // namespace verdant
