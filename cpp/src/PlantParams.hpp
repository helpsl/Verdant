// A plant's parameters as the core takes them: the flat Params and its per-order
// overrides, decoded from the packed form (cpp/build/generated/js/ParamsPack.js).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "../include/VerdantConstants.hpp"
#include "Params.hpp"

namespace verdant {

// One perOrder entry.
struct ParamOverride {
  struct Set {
    int field{};
    double numberValue{};
    Str stringValue;
  };
  bool present = false; // false: a null entry
  std::vector<Set> sets;
};

struct PlantParams {
  Params cfg;
  std::vector<ParamOverride> perOrder;
};

[[nodiscard]] DecodeError DecodeParams(std::span<const double> buf, PlantParams& out);

// The values order k grows with, before the generator derives the ones left null: the
// flat parameters, perOrder[0..k] on top (each entry holds for its order and the orders
// above), and for a lateral (k > 0) the LATERAL rules where perOrder doesn't set them.
Params OrderSettings(const PlantParams& plantParams, int k);

// For tests and tools; -1 for an unknown name.
int ParamIndex(const char* name);

} // namespace verdant
