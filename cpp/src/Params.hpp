// The parameters the core reads: Params, one member per row of ParamList.inc, and the
// table of those rows (PARAM_FIELDS), which the packed form, the forms' bytes and the JSON
// reader (ParamsJson.cpp) go by. ParamList.inc and the enums (ParamEnums.hpp) are generated
// from api/PlantParams.vdef. null is NaN (NULL_NUMBER, IsNull) for a number, -1 for a
// nullable boolean, a null Str for a string.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

#include "ParamEnums.hpp"

namespace verdant {

inline constexpr double NULL_NUMBER = std::numeric_limits<double>::quiet_NaN();
inline bool IsNull(double v) { return std::isnan(v); }

// A short string parameter (the colours: the albedos given as linear [r, g, b], kept as sRGB '#rrggbb'): up to 31 bytes, null when absent.
struct Str {
  char s[32] = {};
  uint8_t n = 0;
  bool null = true;
  Str() = default;
  explicit Str(std::string_view v) : n(static_cast<uint8_t>(v.size() < 31 ? v.size() : 31)), null(false) { std::memcpy(s, v.data(), n); }
  [[nodiscard]] std::string_view view() const { return {s, n}; }
  bool operator==(std::string_view v) const { return !null && view() == v; }
};

enum class ParamKind : uint8_t { Number,
                                 NullableNumber,
                                 Boolean,
                                 NullableBoolean,
                                 String,
                                 Enum };
// Where a parameter is set (ParamList.inc): a plant-wide value; one that orders[k] sets for
// order k and above; one read for the whole plant that orders[0] holds; a host's option.
enum class ParamScope : uint8_t { Plant,
                                  Order,
                                  WholePlant,
                                  Option };

// The rows of ParamList.inc become, in turn, Params' members, the fields' numbers and
// their table: one list, so the three cannot disagree.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
struct Params {
#define VERDANT_PARAM(field, kind, type, initial, name, scope) type field = initial;
#include "ParamList.inc"
#undef VERDANT_PARAM
  bool leafyWhenYoung = false; // derived for each order as the plant grows; not a parameter
};

// A field's number in the packed form.
enum class ParamId : uint16_t {
#define VERDANT_PARAM(field, kind, type, initial, name, scope) field,
#include "ParamList.inc"
#undef VERDANT_PARAM
  Count
};
inline constexpr int PARAMS_FIELD_COUNT = static_cast<int>(ParamId::Count);

struct ParamField {
  const char* name; // Params' member
  const char* path; // the documented name; inside orders[k] unless the scope is Plant or Option
  ParamKind kind;
  ParamScope scope;
  uint8_t enumCount;
  const char* const* enumNames;
};
inline constexpr ParamField PARAM_FIELDS[PARAMS_FIELD_COUNT] = {
#define VERDANT_PARAM(field, kind, type, initial, name, scope) \
  {#field, name, ParamKind::kind, ParamScope::scope, static_cast<uint8_t>(EnumNames<type>().size()), EnumNames<type>().data()},
#include "ParamList.inc"
#undef VERDANT_PARAM
};

// Changes whenever the packed form's layout does: parameters packed for another build are refused.
constexpr uint32_t ParamsFieldHash() {
  uint32_t hash = 2166136261u;
  const auto feed = [&hash](std::string_view text) {
    for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
    hash = (hash ^ 0xffu) * 16777619u;
  };
  for (const ParamField& field : PARAM_FIELDS) {
    feed(field.name);
    feed(field.path);
    const char tags[3] = {static_cast<char>('a' + static_cast<int>(field.kind)), static_cast<char>('a' + static_cast<int>(field.scope)), static_cast<char>('a' + field.enumCount)};
    feed({tags, 3});
    for (int k = 0; k < field.enumCount; k++) feed(field.enumNames[k]);
  }
  return hash;
}
inline constexpr uint32_t PARAMS_FIELD_HASH = ParamsFieldHash();

namespace param {
inline bool Assign(double& field, ParamKind kind, double value, const Str* /*text*/) {
  field = value;
  return kind == ParamKind::NullableNumber || !std::isnan(value);
}
inline bool Assign(bool& field, ParamKind /*kind*/, double value, const Str* /*text*/) {
  if (value != 0 && value != 1) return false;
  field = value == 1;
  return true;
}
inline bool Assign(int8_t& field, ParamKind /*kind*/, double value, const Str* /*text*/) {
  if (value != -1 && value != 0 && value != 1) return false;
  field = static_cast<int8_t>(value);
  return true;
}
inline bool Assign(Str& field, ParamKind /*kind*/, double /*value*/, const Str* text) {
  field = text ? *text : Str{};
  return true;
}
template <class Enum>
  requires std::is_enum_v<Enum>
bool Assign(Enum& field, ParamKind /*kind*/, double value, const Str* /*text*/) {
  if (!(value >= 0 && value < static_cast<double>(EnumNames<Enum>().size())) || value != std::floor(value)) return false;
  field = static_cast<Enum>(static_cast<int>(value));
  return true;
}

inline double Packed(double field, const Str** /*text*/) { return field; }
inline double Packed(bool field, const Str** /*text*/) { return field ? 1 : 0; }
inline double Packed(int8_t field, const Str** /*text*/) { return field; }
inline double Packed(const Str& field, const Str** text) {
  if (field.null) return NULL_NUMBER;
  *text = &field;
  return 0;
}
template <class Enum>
  requires std::is_enum_v<Enum>
double Packed(Enum field, const Str** /*text*/) {
  return static_cast<int>(field);
}
} // namespace param

// Sets field i from its packed value (a string's already looked up). False if the value
// doesn't fit the field.
inline bool SetParam(Params& params, int i, double value, const Str* text) {
  switch (static_cast<ParamId>(i)) {
#define VERDANT_PARAM(field, kind, type, initial, name, scope) \
  case ParamId::field:                                         \
    return param::Assign(params.field, ParamKind::kind, value, text);
#include "ParamList.inc"
#undef VERDANT_PARAM
  case ParamId::Count:
    break;
  }
  return false;
}

// Field i as its packed value; a string field gives its Str in *text (null: NaN).
inline double GetParam(const Params& params, int i, const Str** text) {
  *text = nullptr;
  switch (static_cast<ParamId>(i)) {
#define VERDANT_PARAM(field, kind, type, initial, name, scope) \
  case ParamId::field:                                         \
    return param::Packed(params.field, text);
#include "ParamList.inc"
#undef VERDANT_PARAM
  case ParamId::Count:
    break;
  }
  return NULL_NUMBER;
}
// NOLINTEND(cppcoreguidelines-macro-usage)

} // namespace verdant
