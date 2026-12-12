// A definition file (*.vdef) as read: the declarations Verdant's C, C++, TypeScript and JSON
// outputs are generated from (docs/definitions.md describes the language).
//
//   Definition ReadDefinition(text, sourceName)   throws DefinitionError with the line
//
// What an output needs that the file leaves implicit (a parameter's scope, its packed order)
// is worked out here, once, so the emitters agree.
#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace verdant::gen {

struct DefinitionError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// A comment's lines, as written above a declaration (without the "// ").
using Doc = std::vector<std::string>;

// An attribute: @name or @name(arg, arg).
struct Attribute {
  std::string name;
  std::vector<std::string> args;
};

struct EnumMember {
  Doc doc;
  std::string name;
  std::optional<int64_t> value; // explicit values: a numeric enum, shared as numbers
};

struct Enum {
  Doc doc;
  std::string name;
  std::string storage; // u8, u16, u32, i32: a numeric enum's C++ type; empty for a named one
  std::vector<EnumMember> members;
  [[nodiscard]] bool numeric() const { return !storage.empty(); }
};

struct Constant {
  Doc doc;
  std::string name;  // UPPER_SNAKE
  std::string type;  // i32 or f64
  std::string value; // as written
};

// A type alias for a built-in: type Rgb = rgb.
struct Alias {
  Doc doc;
  std::string name;
  std::string builtin;
};

enum class FieldBase : uint8_t {
  Number,   // f64
  Boolean,  // bool
  TriState, // tristate: Auto, No or Yes
  Colour,   // rgb
  Enum,
  Struct,
  OrderList // the @orders field: OrderParams[]
};

struct Field {
  Doc doc;
  int line = 0;
  std::string name;
  std::string typeName; // as written: f64, rgb, BranchingHabit, Environment
  FieldBase base = FieldBase::Number;
  bool nullable = false;              // T?: null is a value (auto)
  bool optional = false;              // name?: may be absent (a page's view)
  std::optional<std::string> initial; // as written; "null" for null
  std::optional<std::pair<std::string, std::string>> range;
  std::string coreName; // the core's member (@core), else the name
  bool wholePlant = false;
};

struct Struct {
  Doc doc;
  std::string name;
  std::vector<Attribute> attributes;
  std::vector<Field> fields;
  [[nodiscard]] bool has(const std::string& attribute) const;
};

// Verbatim TypeScript (ts { ... }), emitted where it stands.
struct TsBlock {
  std::string text;
};

enum class DeclKind : uint8_t { Enum,
                                Constant,
                                Alias,
                                Struct,
                                Ts };
struct Decl {
  DeclKind kind;
  size_t index; // into the matching list
};

// Where a parameter is set: the core's ParamScope.
enum class Scope : uint8_t { Plant,
                             Order,
                             WholePlant,
                             Option };

// A parameter as the core packs it: a leaf of the @params struct (or of @options), in the
// packed order.
struct Param {
  const Field* field;
  std::string path; // dotted; inside orders[k] for Order and WholePlant
  Scope scope;
};

struct Definition {
  std::string sourceName; // as the banners name it: api/PlantParams.vdef
  Doc fileDoc;
  std::string cppNamespace;
  std::string prefix; // the C and TypeScript names' prefix: Verdant
  std::vector<Enum> enums;
  std::vector<Constant> constants;
  std::vector<Alias> aliases;
  std::vector<Struct> structs;
  std::vector<TsBlock> tsBlocks;
  std::vector<Decl> order; // the declarations as written

  [[nodiscard]] const Enum* findEnum(const std::string& name) const;
  [[nodiscard]] const Struct* findStruct(const std::string& name) const;
  [[nodiscard]] const Struct* paramsRoot() const;  // the @params struct, if any
  [[nodiscard]] const Struct* orderStruct() const; // its @orders field's element
  // the @params struct's leaves, then @options', in the packed order
  [[nodiscard]] std::vector<Param> params() const;
};

Definition ReadDefinition(const std::string& text, const std::string& sourceName);

// 'SpineCluster' -> 'spine_cluster'
std::string SnakeName(const std::string& pascal);
// 'BranchingHabit' -> 'BRANCHING_HABIT'
std::string UpperSnakeName(const std::string& pascal);
// sRGB "#rrggbb" as linear values, each to 4 significant digits as the docs write them
std::string LinearRgbText(const std::string& hex);

} // namespace verdant::gen
