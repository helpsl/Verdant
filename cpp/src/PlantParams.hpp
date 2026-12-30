// A plant's parameters as the core takes them: Params and its per-order overrides, read
// from JSON (ParamsJson.cpp) or decoded from the packed form.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "Params.hpp"
#include "VerdantConstants.hpp"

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
  ParamLists lists; // the lists of shapes (ParamEnums.hpp: PARAM_LISTS), for the whole plant
};

[[nodiscard]] DecodeError DecodeParams(std::span<const double> buf, PlantParams& out);
// What DecodeParams reads: [PARAMS_FIELD_HASH, field count, each field's value, order count,
// each order (-1 for none, or a count and that many (field, value) pairs), each of
// PARAM_LISTS (its length, then each element's stride numbers), string count, each string
// (its length, then its characters)]. A string's value is its number among the
// strings; null is NaN, or -1 for a nullable boolean; an enum is its value's number.
void PackParams(const PlantParams& plantParams, std::vector<double>& packed);
// Reads a PlantParams patch (api/PlantParams.d.ts) written as JSON onto the defaults. False,
// with why in error, for a parameter it does not know or a value that is not one of its.
[[nodiscard]] bool ReadParamsJson(std::string_view json, PlantParams& out, std::vector<char>& error);
// A JSON number as the nearest double. False if it is not a number, or beyond a double's range.
[[nodiscard]] bool ParseDecimal(std::string_view text, double& value);

// The values order k grows with, into settings, before the generator derives the ones left
// null: the plant's parameters, perOrder[0..k] on top (each entry holds for its order and the
// orders above), and for a lateral (k > 0) the LATERAL rules where perOrder doesn't set them.
// (Parameters are kept out of the stack, which is small in WebAssembly: a Params is some 10 kB.)
void OrderSettings(const PlantParams& plantParams, int k, Params& settings);
// out as the defaults, without a PlantParams on the stack.
void ResetParams(PlantParams& out);

// For tests and tools; -1 for an unknown name.
int ParamIndex(const char* name);

} // namespace verdant
