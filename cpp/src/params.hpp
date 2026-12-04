// A plant's parameters as the core takes them: the flat Params (params.gen.hpp) and its
// per-order overrides, decoded from the packed form (cpp/js/params-pack.js), and
// orderSettings(), the values order k grows with (src/verdant-core.js, orderSettings).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "params.gen.hpp"

namespace verdant {

// One perOrder entry: the keys it sets.
struct ParamOverride {
  struct Set {
    int field;
    double v;
    Str s;
  };
  bool present = false; // false: a null entry
  std::vector<Set> sets;
};

struct PlantParams {
  Params cfg;
  std::vector<ParamOverride> perOrder;
};

enum class DecodeError : uint8_t { ok,
                                   short_,
                                   hash,
                                   count,
                                   value,
                                   field };

// Decodes the packed form into out. Returns what went wrong, if anything.
[[nodiscard]] DecodeError decodeParams(std::span<const double> buf, PlantParams& out);

// The values order k grows with, before the generator derives the ones left null: the
// flat parameters, perOrder[0..k] on top (each entry holds for its order and the orders
// above), and for a lateral (k > 0) the LATERAL rules where perOrder doesn't set them.
Params orderSettings(const PlantParams& pp, int k);

// The field index of a name (for tests and tools), or -1.
int paramIndex(const char* name);

} // namespace verdant
