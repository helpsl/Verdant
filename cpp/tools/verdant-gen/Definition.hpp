// A definition file (*.vdef) as read: the declarations Verdant's C, C++, TypeScript and JSON
// outputs are generated from (docs/definitions.md describes the language).
//
//   Definition ReadDefinition(text, sourceName)   throws DefinitionError with the line
//
// What an output needs that the file leaves implicit (a parameter's scope, its packed order)
// is worked out here, once, so the emitters agree.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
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

// A type alias for a built-in: type Rgb = rgb, type TemplateId = hash64.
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
  OrderList, // the @orders field: OrderParams[]
  Array,     // T[N]: N numbers (f64) or up to N of a struct, outside the orders; in a
             // list's element f64[N] or f64[N][M]
  List       // Struct[] (not @orders): a list of the struct's values, each value whole
};

struct Field {
  Doc doc;
  int line = 0;
  std::string name;
  std::string typeName; // as written: f64, rgb, BranchingHabit, Environment, Shape[], f64[3]
  FieldBase base = FieldBase::Number;
  bool nullable = false;              // T?: null is a value (auto)
  bool optional = false;              // name?: may be absent (a page's view)
  std::optional<std::string> initial; // as written; "null" for null
  std::optional<std::pair<std::string, std::string>> range;
  // @chroma(redLow, redHigh, blueLow, blueHigh): a colour whose green is its largest channel
  // has its red and blue within these shares of the green
  std::optional<std::array<std::string, 4>> chroma;
  std::string coreName; // the core's member (@core), else the name
  bool wholePlant = false;
  // @upTo(N): a host option's number that may also be given as a list of up to N of them
  // (element 0 the field's member, elements 1 .. N-1 null where not given)
  int upTo = 0;
  // an Array's: its lengths (f64[N][M]: {N, M}; dims[0] is arrayLength), and whether it
  // holds numbers (else elementType, a struct)
  std::vector<int> dims;
  int arrayLength = 0;
  bool numberArray = false;
  std::string elementType;
  // an Array of structs' default list (= [{member: value, ...}, ...], shorter than the array):
  // each element's members that differ from the struct's defaults, as a default is written
  std::vector<std::vector<std::pair<std::string, std::string>>> listDefault;
};

struct Struct {
  Doc doc;
  std::string name;
  std::vector<Attribute> attributes;
  std::vector<Field> fields;
  [[nodiscard]] bool has(const std::string& attribute) const;
  bool listElement = false; // a List field's element: numbers only, each required
  // its numbers in order (an f64[N][M] row by row)
  [[nodiscard]] int numberCount() const;
};

// A type as a record's field holds it (docs/definitions.md: records).
struct TypeRef {
  enum class Kind : uint8_t {
    Scalar,   // u8 u16 u32 u64 i8 i16 i32 f32 f64 bool
    Hash,     // hash64: a u64 that TypeScript reads as 16 hex digits
    String,   // UTF-8
    Index,    // a mesh's triangle indices, 16 or 32 bits each
    Enum,     // a named enum (a numeric one is stored as its storage)
    Record,   // inline
    Union,    // one of its records, tagged
    Literal,  // "text": not stored; TypeScript's literal type
    Fixed,    // T[N], inline
    List,     // T[]: an offset and a count
    Optional, // T?: absent where its offset is 0
    Json,     // a function's argument or result: UTF-8 JSON text
    Bytes     // a function's or event's argument: bytes the callee reads
  };
  Kind kind = Kind::Scalar;
  std::string name;                       // Scalar: its type; Enum, Record, Union: the declaration; Literal: the text
  std::string alias;                      // the alias it was written as, if any (TypeScript names it)
  uint32_t length = 0;                    // Fixed
  std::shared_ptr<const TypeRef> element; // Fixed, List, Optional
};

struct RecordField {
  Doc doc;
  int line = 0;
  std::string name;
  bool optional = false; // name?: absent rather than null
  TypeRef type;          // an optional field's is Optional
  std::string cName;     // its name in C (@c), else the name
};

// A struct laid out in a block: what the library returns.
struct Record {
  Doc doc;
  std::string name;
  std::vector<Attribute> attributes;
  std::vector<RecordField> fields;
  [[nodiscard]] bool root() const; // @root: a call's output, with a reader of its own
};

// One of several records, by a tag: union Name { A B C }.
struct Union {
  Doc doc;
  std::string name;
  std::vector<std::string> variants;
};

// A function's or event's argument (docs/definitions.md: functions).
struct Argument {
  std::string name;
  TypeRef type;                       // bool u32 f64 hash64 string json bytes, or a hash64 list
  std::optional<std::string> initial; // = value: may be left out in JavaScript (C takes every argument)
  std::string tsType;                 // @ts(Type): a json argument's TypeScript type
};
// What a host hears while a function runs: a C callback, a module's handler, a worker message.
struct Event {
  Doc doc;
  std::string name;
  std::vector<Argument> arguments;
};
// A function of the library's interface: a C function, a module's function, a worker message.
struct Function {
  Doc doc;
  int line = 0;
  std::string name;
  std::vector<Argument> arguments;
  std::optional<TypeRef> result;   // absent: returns nothing
  std::string tsResult;            // @ts(Type): a json result's TypeScript type
  std::vector<std::string> events; // @events(A, B): what it may send while it runs
  bool local = false;              // @local: not a worker message (a module's own state, as forms)
  bool latest = false;             // @latest: a worker keeps only the newest call waiting
};
// Another definition whose declarations this one's refer to (import "File.vdef"): looked up,
// not emitted.
struct Definition;
struct Import {
  std::string path;     // as written, beside this definition
  std::string cHeader;  // c "Header.h": its C header, which the C output includes
  std::string tsModule; // ts "./Module": its TypeScript (and .mjs) module, which the outputs import
  std::shared_ptr<const Definition> definition;
};

// Verbatim TypeScript (ts { ... }), emitted where it stands.
struct TsBlock {
  std::string text;
};

enum class DeclKind : uint8_t { Enum,
                                Constant,
                                Alias,
                                Struct,
                                Record,
                                Union,
                                Event,
                                Function,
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

// A list of whole values (a List field of the @params struct): packed after the orders.
struct ParamList {
  const Field* field;
  std::string path; // dotted
  const Struct* element;
};

// A parameter as the core packs it: a leaf of the @params struct (or of @options), in the
// packed order.
struct Param {
  const Field* field;
  std::string path; // dotted; inside orders[k] for Order and WholePlant
  Scope scope;
  std::string coreName; // the core's member: the field's, an array's with its element's number
  int element = -1;     // in a numeric array (Field::numberArray), which number
  std::string initial;  // the default, when not the field's: a member of an element in an array's default list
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
  std::vector<Record> records;
  std::vector<Union> unions;
  std::vector<Event> events;
  std::vector<Function> functions;
  std::vector<Import> imports;
  std::vector<TsBlock> tsBlocks;
  std::vector<Decl> order; // the declarations as written

  [[nodiscard]] const Enum* findEnum(const std::string& name) const;
  [[nodiscard]] const Struct* findStruct(const std::string& name) const;
  [[nodiscard]] const Record* findRecord(const std::string& name) const;
  [[nodiscard]] const Union* findUnion(const std::string& name) const;
  [[nodiscard]] const Alias* findAlias(const std::string& name) const;
  [[nodiscard]] const Event* findEvent(const std::string& name) const;
  // the definition declaring this record, enum, union or alias: this one or an import
  [[nodiscard]] const Definition* declaring(const std::string& name) const;
  [[nodiscard]] const Struct* paramsRoot() const;  // the @params struct, if any
  [[nodiscard]] const Struct* orderStruct() const; // its @orders field's element
  // the @params struct's leaves, then @options', in the packed order
  [[nodiscard]] std::vector<Param> params() const;
  // the @params struct's List fields, depth first
  [[nodiscard]] std::vector<ParamList> paramLists() const;
};

// Reads a definition; load(path) gives an imported file's text (path as written).
Definition ReadDefinition(const std::string& text, const std::string& sourceName, const std::function<std::string(const std::string&)>& load = {});

// 'SpineCluster' -> 'spine_cluster'
std::string SnakeName(const std::string& pascal);
// 'BranchingHabit' -> 'BRANCHING_HABIT'
std::string UpperSnakeName(const std::string& pascal);
// A list of numbers as written: [1, -2.5, 3]; empty when it is not one.
std::vector<double> ArrayNumbers(const std::string& text);
// A colour as written: [r, g, b], each 0..1 (linear). Throws on anything else.
std::array<double, 3> ColourTriple(const std::string& text);
// A linear colour as the core keeps it: sRGB "#rrggbb", each channel rounded to a byte.
std::string ColourHex(const std::array<double, 3>& linear);
// Why the colour breaks the field's @chroma, or empty when it keeps it (or the field has none).
std::string ChromaFault(const Field& field, const std::array<double, 3>& linear);
// " When green is its largest channel: red a .. b and blue c .. d of the green." for a doc
std::string ChromaText(const Field& field);

} // namespace verdant::gen
