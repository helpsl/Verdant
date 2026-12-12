// The parameters the core reads: Params, one member per row of ParamList.inc, and the
// table of those rows (PARAM_FIELDS), which the packed form, the forms' bytes and the JSON
// reader (ParamsJson.cpp) go by. null is NaN (NULL_NUMBER, IsNull) for a number, -1 for a
// nullable boolean, a null Str for a string.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

namespace verdant {

inline constexpr double NULL_NUMBER = std::numeric_limits<double>::quiet_NaN();
inline bool IsNull(double v) { return std::isnan(v); }

// A short string parameter (the colours, as sRGB '#rrggbb'): up to 31 bytes, null when absent.
struct Str {
  char s[32] = {};
  uint8_t n = 0;
  bool null = true;
  Str() = default;
  explicit Str(std::string_view v) : n(static_cast<uint8_t>(v.size() < 31 ? v.size() : 31)), null(false) { std::memcpy(s, v.data(), n); }
  [[nodiscard]] std::string_view view() const { return {s, n}; }
  bool operator==(std::string_view v) const { return !null && view() == v; }
};

// An enum parameter's values in order, as the output names them (a host writes them in
// PascalCase: 'SpineCluster' is spine_cluster); empty for any other type.
template <class T>
constexpr std::span<const char* const> ParamEnumNames() {
  return {};
}

enum class SupportMode : uint8_t { None,
                                   Stake,
                                   Trellis,
                                   Mesh,
                                   Pergola,
                                   Pillar,
                                   Wall,
                                   Pod };
inline constexpr const char* SUPPORT_MODE_NAMES[] = {"none", "stake", "trellis", "mesh", "pergola", "pillar", "wall", "pod"};
template <>
constexpr std::span<const char* const> ParamEnumNames<SupportMode>() {
  return SUPPORT_MODE_NAMES;
}

enum class MeristemLayout : uint8_t { BranchingAxes,
                                      BasalRosette,
                                      ApicalRosette,
                                      CaespitoseTussock };
inline constexpr const char* MERISTEM_LAYOUT_NAMES[] = {"branching_axes", "basal_rosette", "apical_rosette", "caespitose_tussock"};
template <>
constexpr std::span<const char* const> ParamEnumNames<MeristemLayout>() {
  return MERISTEM_LAYOUT_NAMES;
}

enum class Habit : uint8_t { Monopodial,
                             Sympodial,
                             Dichotomous };
inline constexpr const char* HABIT_NAMES[] = {"monopodial", "sympodial", "dichotomous"};
template <>
constexpr std::span<const char* const> ParamEnumNames<Habit>() {
  return HABIT_NAMES;
}

enum class Phyllo : uint8_t { Spiral,
                              Distichous,
                              Decussate,
                              Whorled };
inline constexpr const char* PHYLLO_NAMES[] = {"spiral", "distichous", "decussate", "whorled"};
template <>
constexpr std::span<const char* const> ParamEnumNames<Phyllo>() {
  return PHYLLO_NAMES;
}

enum class CrossSectionMode : uint8_t { Circular,
                                        Ribbed,
                                        CladodeFlat };
inline constexpr const char* CROSS_SECTION_MODE_NAMES[] = {"circular", "ribbed", "cladode_flat"};
template <>
constexpr std::span<const char* const> ParamEnumNames<CrossSectionMode>() {
  return CROSS_SECTION_MODE_NAMES;
}

enum class ClimbingMode : uint8_t { None,
                                    Twining,
                                    AdventitiousCling,
                                    Tied };
inline constexpr const char* CLIMBING_MODE_NAMES[] = {"none", "twining", "adventitious_cling", "tied"};
template <>
constexpr std::span<const char* const> ParamEnumNames<ClimbingMode>() {
  return CLIMBING_MODE_NAMES;
}

enum class LeafComplexity : uint8_t { Simple,
                                      Pinnate,
                                      Palmate,
                                      Needle,
                                      SpineCluster };
inline constexpr const char* LEAF_COMPLEXITY_NAMES[] = {"simple", "pinnate", "palmate", "needle", "spine_cluster"};
template <>
constexpr std::span<const char* const> ParamEnumNames<LeafComplexity>() {
  return LEAF_COMPLEXITY_NAMES;
}

enum class Lobing : uint8_t { Pinnate,
                              Palmate };
inline constexpr const char* LOBING_NAMES[] = {"pinnate", "palmate"};
template <>
constexpr std::span<const char* const> ParamEnumNames<Lobing>() {
  return LOBING_NAMES;
}

enum class InflorescenceType : uint8_t { None,
                                         Solitary,
                                         Raceme,
                                         TieredWhorl,
                                         Panicle,
                                         Umbel,
                                         Capitulum,
                                         Strobilus,
                                         Spike };
inline constexpr const char* INFLORESCENCE_TYPE_NAMES[] = {"none", "solitary", "raceme", "tiered_whorl", "panicle", "umbel", "capitulum", "strobilus", "spike"};
template <>
constexpr std::span<const char* const> ParamEnumNames<InflorescenceType>() {
  return INFLORESCENCE_TYPE_NAMES;
}

enum class SpikeFloret : uint8_t { Scale,
                                   Spikelet,
                                   Flower };
inline constexpr const char* SPIKE_FLORET_NAMES[] = {"scale", "spikelet", "flower"};
template <>
constexpr std::span<const char* const> ParamEnumNames<SpikeFloret>() {
  return SPIKE_FLORET_NAMES;
}

enum class StaminateLayout : uint8_t { None,
                                       Catkin };
inline constexpr const char* STAMINATE_LAYOUT_NAMES[] = {"none", "catkin"};
template <>
constexpr std::span<const char* const> ParamEnumNames<StaminateLayout>() {
  return STAMINATE_LAYOUT_NAMES;
}

enum class StaminatePosition : uint8_t { Terminal,
                                         Axillary };
inline constexpr const char* STAMINATE_POSITION_NAMES[] = {"terminal", "axillary"};
template <>
constexpr std::span<const char* const> ParamEnumNames<StaminatePosition>() {
  return STAMINATE_POSITION_NAMES;
}

enum class BarkPattern : uint8_t { Smooth,
                                   Furrowed,
                                   Plated,
                                   Scaly,
                                   PeelingPapery,
                                   ExfoliatingPatches,
                                   Fibrous,
                                   Lenticellate,
                                   RingScarred,
                                   LeafBases };
inline constexpr const char* BARK_PATTERN_NAMES[] = {"smooth", "furrowed", "plated", "scaly", "peeling_papery", "exfoliating_patches", "fibrous", "lenticellate", "ring_scarred", "leaf_bases"};
template <>
constexpr std::span<const char* const> ParamEnumNames<BarkPattern>() {
  return BARK_PATTERN_NAMES;
}

enum class InflPos : uint8_t { Terminal,
                               Axillary,
                               Cauliflorous };
inline constexpr const char* INFL_POS_NAMES[] = {"terminal", "axillary", "cauliflorous"};
template <>
constexpr std::span<const char* const> ParamEnumNames<InflPos>() {
  return INFL_POS_NAMES;
}

enum class TerminalOrgan : uint8_t { None,
                                     BractBud,
                                     VegetativeCrown };
inline constexpr const char* TERMINAL_ORGAN_NAMES[] = {"none", "bract_bud", "vegetative_crown"};
template <>
constexpr std::span<const char* const> ParamEnumNames<TerminalOrgan>() {
  return TERMINAL_ORGAN_NAMES;
}

enum class FloralSymmetry : uint8_t { Actinomorphic,
                                      Zygomorphic };
inline constexpr const char* FLORAL_SYMMETRY_NAMES[] = {"actinomorphic", "zygomorphic"};
template <>
constexpr std::span<const char* const> ParamEnumNames<FloralSymmetry>() {
  return FLORAL_SYMMETRY_NAMES;
}

enum class FruitAggregation : uint8_t { Simple,
                                        PackedDrupelets };
inline constexpr const char* FRUIT_AGGREGATION_NAMES[] = {"simple", "packed_drupelets"};
template <>
constexpr std::span<const char* const> ParamEnumNames<FruitAggregation>() {
  return FRUIT_AGGREGATION_NAMES;
}

enum class Subterranean : uint8_t { None,
                                    Taproot,
                                    StolonTubers };
inline constexpr const char* SUBTERRANEAN_NAMES[] = {"none", "taproot", "stolon_tubers"};
template <>
constexpr std::span<const char* const> ParamEnumNames<Subterranean>() {
  return SUBTERRANEAN_NAMES;
}

enum class RootMedium : uint8_t { Soil,
                                  WaterCulture,
                                  Mist,
                                  None };
inline constexpr const char* ROOT_MEDIUM_NAMES[] = {"soil", "water_culture", "mist", "none"};
template <>
constexpr std::span<const char* const> ParamEnumNames<RootMedium>() {
  return ROOT_MEDIUM_NAMES;
}

enum class DistichousPlane : uint8_t { Random,
                                       Horizontal };
inline constexpr const char* DISTICHOUS_PLANE_NAMES[] = {"random", "horizontal"};
template <>
constexpr std::span<const char* const> ParamEnumNames<DistichousPlane>() {
  return DISTICHOUS_PLANE_NAMES;
}

enum class PipeModel : uint8_t { Tips,
                                 LeafArea };
inline constexpr const char* PIPE_MODEL_NAMES[] = {"tips", "leaf_area"};
template <>
constexpr std::span<const char* const> ParamEnumNames<PipeModel>() {
  return PIPE_MODEL_NAMES;
}

enum class ParamKind : uint8_t { Number,
                                 NullableNumber,
                                 Boolean,
                                 NullableBoolean,
                                 String,
                                 Enum };
// Where a parameter is set (ParamList.inc).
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
  {#field, name, ParamKind::kind, ParamScope::scope, static_cast<uint8_t>(ParamEnumNames<type>().size()), ParamEnumNames<type>().data()},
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
  if (!(value >= 0 && value < static_cast<double>(ParamEnumNames<Enum>().size())) || value != std::floor(value)) return false;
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
