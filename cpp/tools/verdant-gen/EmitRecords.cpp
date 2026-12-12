// A definition's records as C structs and accessors, TypeScript types, and JavaScript
// readers that give a block's records as objects (Layout.hpp: how a record lies in a block).
#include <map>
#include <set>
#include <stdexcept>

#include "Emit.hpp"
#include "Layout.hpp"

namespace verdant::gen {

namespace {

using Kind = TypeRef::Kind;

std::string Banner(const Definition& definition, const std::string& comment) {
  std::string out = comment + " Generated from " + definition.sourceName + " by verdant-gen. Do not modify: edit the definition\n" + comment + " and rebuild.\n";
  if (!definition.fileDoc.empty()) {
    out += comment + "\n";
    for (const std::string& line : definition.fileDoc) out += line.empty() ? comment + "\n" : comment + " " + line + "\n";
  }
  return out;
}

// /** line */, or /** line\n * line */ at an indent
std::string JsDoc(const Doc& doc, const std::string& indent) {
  if (doc.empty()) return "";
  std::string out = indent + "/** " + doc[0];
  for (size_t i = 1; i < doc.size(); i++) out += "\n" + indent + " *" + (doc[i].empty() ? "" : " " + doc[i]);
  return out + " */\n";
}

std::string Capitalised(std::string name) {
  if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
  return name;
}

const TypeRef& Element(const TypeRef& type) { return *type.element; }

// ---- C

struct CEmitter {
  const Definition& definition;
  const Layouts& layouts;
  std::string prefix;
  std::set<std::string> names; // every name the header declares, to catch two alike

  std::string declare(const std::string& name, int line) {
    if (!names.insert(name).second) throw DefinitionError(definition.sourceName + ":" + std::to_string(line) + ": the C name " + name + " is declared twice");
    return name;
  }

  std::string scalar(const std::string& name) const {
    static const std::map<std::string, std::string> TYPES{{"u8", "uint8_t"}, {"i8", "int8_t"}, {"bool", "uint8_t"}, {"u16", "uint16_t"}, {"i16", "int16_t"}, {"u32", "uint32_t"}, {"i32", "int32_t"}, {"u64", "uint64_t"}, {"f32", "float"}, {"f64", "double"}};
    return TYPES.at(name);
  }
  std::string enumStorage(const Enum& declared) const {
    if (declared.numeric()) {
      static const std::map<std::string, std::string> TYPES{{"u8", "uint8_t"}, {"u16", "uint16_t"}, {"u32", "uint32_t"}, {"i32", "int32_t"}};
      return TYPES.at(declared.storage);
    }
    return layouts.enumSize(declared) == 1 ? "uint8_t" : "uint16_t";
  }
  // the type a value of T is declared as in place, and the array suffix after its name
  std::pair<std::string, std::string> inPlace(const TypeRef& type) const {
    switch (type.kind) {
    case Kind::Json:
    case Kind::Bytes:
      throw std::logic_error("a function's type in a record");
    case Kind::Scalar:
      return {scalar(type.name), ""};
    case Kind::Hash:
      return {"uint64_t", ""};
    case Kind::String:
      return {prefix + "String", ""};
    case Kind::Index:
      return {prefix + "Index", ""};
    case Kind::List:
      return {prefix + "List", ""};
    case Kind::Enum:
      return {enumStorage(*definition.findEnum(type.name)), ""};
    case Kind::Record:
    case Kind::Union:
      return {prefix + type.name, ""};
    case Kind::Fixed: {
      const auto [element, suffix] = inPlace(Element(type));
      return {element, "[" + std::to_string(type.length) + "]" + suffix};
    }
    case Kind::Optional:
      return Layouts::OptionalInPlace(Element(type)) ? inPlace(Element(type)) : std::pair<std::string, std::string>{"uint32_t", ""};
    case Kind::Literal:
      break;
    }
    return {"", ""};
  }
  // what a pointer to a T elsewhere in the block points at (a fixed array: its first value)
  std::string pointee(const TypeRef& type) const {
    if (type.kind == Kind::Fixed) return pointee(Element(type));
    return inPlace(type).first;
  }
  // a note on what a field's number means
  std::string note(const TypeRef& type) const {
    switch (type.kind) {
    case Kind::Enum:
      return "a " + prefix + type.name;
    case Kind::Hash:
      return "hash64";
    case Kind::Scalar:
      return type.name == "bool" ? "0 or 1" : "";
    case Kind::List:
      return "of " + describe(Element(type));
    case Kind::Optional:
      if (Layouts::OptionalInPlace(Element(type))) return note(Element(type)) + (note(Element(type)).empty() ? "" : "; ") + "offset 0: absent";
      return "offset of " + describe(Element(type)) + "; 0: absent";
    default:
      return "";
    }
  }
  std::string describe(const TypeRef& type) const {
    switch (type.kind) {
    case Kind::Fixed:
      return std::to_string(type.length) + " × " + describe(Element(type));
    case Kind::Optional:
      return "offsets (0: absent) of " + describe(Element(type));
    case Kind::List:
      return "lists of " + describe(Element(type));
    case Kind::Enum:
      return prefix + type.name;
    case Kind::Hash:
      return "hash64";
    default:
      return inPlace(type).first;
    }
  }

  std::string comment(const Doc& doc, const std::string& indent) const {
    std::string out;
    if (doc.empty()) return out;
    out += indent + "/* " + doc[0];
    for (size_t i = 1; i < doc.size(); i++) out += "\n" + indent + " *" + (doc[i].empty() ? "" : " " + doc[i]);
    return out + " */\n";
  }

  std::string emit() {
    std::string out = Banner(definition, "//") + "#pragma once\n\n#include <stddef.h>\n#include <stdint.h>\n";
    const std::string upper = UpperSnakeName(prefix);
    out += "\n#ifndef " + upper + "_BLOCK_TYPES\n#define " + upper + "_BLOCK_TYPES\n";
    out += "/* A block's start: its size in bytes and its root record's offset. Every offset counts\n * from the block's start, and 0 is never data: an offset of 0 is absent. */\n";
    out += "typedef struct " + prefix + "Block {\n  uint32_t byteCount;\n  uint32_t root;\n} " + prefix + "Block;\n";
    out += "/* count elements from offset */\ntypedef struct " + prefix + "List {\n  uint32_t offset;\n  uint32_t count;\n} " + prefix + "List;\n";
    out += "/* length bytes of UTF-8 from offset, not zero-terminated */\ntypedef struct " + prefix + "String {\n  uint32_t offset;\n  uint32_t length;\n} " + prefix + "String;\n";
    out += "/* count triangle indices from offset, width bytes each (2 or 4) */\ntypedef struct " + prefix + "Index {\n  uint32_t offset;\n  uint32_t count;\n  uint32_t width;\n} " + prefix + "Index;\n";
    out += "static inline const void* " + prefix + "BlockData(const void* block, uint32_t offset) { return offset ? (const uint8_t*)block + offset : NULL; }\n";
    out += "#if defined(__cplusplus)\n#define " + upper + "_LAYOUT(condition) static_assert(condition, #condition)\n";
    out += "#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L\n#define " + upper + "_LAYOUT(condition) _Static_assert(condition, #condition)\n";
    out += "#else\n#define " + upper + "_LAYOUT(condition)\n#endif\n#endif\n";
    for (const char* name : {"Block", "List", "String", "Index", "BlockData"}) names.insert(prefix + name);
    out += "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n";

    std::string accessors;
    for (const Decl& decl : definition.order) {
      if (decl.kind == DeclKind::Enum) {
        const Enum& declared = definition.enums[decl.index];
        out += "\n" + comment(declared.doc, "") + "typedef enum " + declare(prefix + declared.name, 0) + " {\n";
        for (size_t i = 0; i < declared.members.size(); i++) {
          const EnumMember& member = declared.members[i];
          const int64_t value = member.value ? *member.value : static_cast<int64_t>(i);
          out += comment(member.doc, "  ") + "  " + declare(prefix + declared.name + Capitalised(member.name), 0) + " = " + std::to_string(value) + (i + 1 < declared.members.size() ? ",\n" : "\n");
        }
        out += "} " + prefix + declared.name + ";\n";
      } else if (decl.kind == DeclKind::Union) {
        const Union& declared = definition.unions[decl.index];
        out += "\n" + comment(declared.doc, "") + "typedef struct " + declare(prefix + declared.name, 0) + " {\n";
        out += "  uint32_t kind; /* a " + prefix + declared.name + "Kind */\n  uint32_t offset;\n} " + prefix + declared.name + ";\n";
        out += "typedef enum " + declare(prefix + declared.name + "Kind", 0) + " {\n";
        for (size_t i = 0; i < declared.variants.size(); i++) out += "  " + declare(prefix + declared.name + "Kind" + declared.variants[i], 0) + " = " + std::to_string(i) + (i + 1 < declared.variants.size() ? ",\n" : "\n");
        out += "} " + prefix + declared.name + "Kind;\n";
        out += upper + "_LAYOUT(sizeof(" + prefix + declared.name + ") == 8);\n";
        for (size_t i = 0; i < declared.variants.size(); i++) {
          const std::string& variant = declared.variants[i];
          accessors += "/* the " + variant + " it holds, or null */\nstatic inline const " + prefix + variant + "* " + declare(prefix + declared.name + "As" + variant, 0) + "(const void* block, const " + prefix + declared.name + "* value) {\n";
          accessors += "  return value->kind == " + std::to_string(i) + " ? (const " + prefix + variant + "*)" + prefix + "BlockData(block, value->offset) : NULL;\n}\n";
        }
      }
    }
    // the records, each after those it holds inline
    for (const Record& record : definition.records) out += "typedef struct " + prefix + record.name + " " + prefix + record.name + ";\n";
    std::set<std::string> written;
    const auto writeRecord = [&](const Record& record, const auto& self) -> void {
      if (!written.insert(record.name).second) return;
      const auto inlineHeld = [&](const TypeRef& type, const auto& held) -> void {
        if (type.kind == Kind::Record) self(*definition.findRecord(type.name), self);
        if (type.kind == Kind::Fixed) held(Element(type), held);
      };
      for (const RecordField& field : record.fields) inlineHeld(field.type, inlineHeld);
      {
        const RecordLayout& layout = layouts.of(record.name);
        const std::string type = prefix + record.name;
        out += "\n" + comment(record.doc, "") + "struct " + declare(type, 0) + " {\n";
        uint32_t padding = 0;
        for (const FieldLayout& placed : layout.fields) {
          const RecordField& field = *placed.field;
          if (placed.paddingBefore) out += "  uint8_t padding" + std::to_string(padding++) + "[" + std::to_string(placed.paddingBefore) + "];\n";
          if (field.type.kind == Kind::Literal) {
            out += "  /* " + field.cName + ": \"" + field.type.name + "\" */\n";
            continue;
          }
          const auto [declared, suffix] = inPlace(field.type);
          const std::string meaning = note(field.type);
          out += comment(field.doc, "  ") + "  " + declared + " " + field.cName + suffix + ";" + (meaning.empty() ? "" : " /* " + meaning + " */") + "\n";
        }
        if (layout.tailPadding) out += "  uint8_t padding" + std::to_string(padding) + "[" + std::to_string(layout.tailPadding) + "];\n";
        out += "};\n";
        out += upper + "_LAYOUT(sizeof(" + type + ") == " + std::to_string(layout.slot.size) + ");\n";
        for (const FieldLayout& placed : layout.fields) {
          const RecordField& field = *placed.field;
          if (field.type.kind == Kind::Literal) continue;
          out += upper + "_LAYOUT(offsetof(" + type + ", " + field.cName + ") == " + std::to_string(placed.offset) + ");\n";
          accessors += accessor(record, field);
        }
        if (record.root()) {
          accessors += "/* a block's root, as its call returns it */\nstatic inline const " + type + "* " + declare(type + "Of", 0) + "(const void* block) {\n";
          accessors += "  return (const " + type + "*)" + prefix + "BlockData(block, ((const " + prefix + "Block*)block)->root);\n}\n";
        }
      }
    };
    for (const Record& record : definition.records) writeRecord(record, writeRecord);
    out += "\n" + accessors;
    out += "\n#ifdef __cplusplus\n}\n#endif\n";
    return out;
  }

  // what a field leads to elsewhere in the block, read through it
  std::string accessor(const Record& record, const RecordField& field) {
    const std::string type = prefix + record.name;
    const TypeRef* held = &field.type;
    if (held->kind == Kind::Optional && Layouts::OptionalInPlace(Element(*held))) held = &Element(*held);
    const std::string name = prefix + record.name + "Get" + Capitalised(field.cName);
    const std::string head = "(const void* block, const " + type + "* record";
    switch (held->kind) {
    case Kind::List: {
      const TypeRef& element = Element(*held);
      const std::string each = element.kind == Kind::Fixed ? "; each " + std::to_string(element.length) + " values" : "";
      return "/* " + record.name + "." + field.name + ": *count elements" + each + " (null where absent) */\nstatic inline const " + pointee(element) + "* " + declare(name, field.line) + head + ", uint32_t* count) {\n  *count = record->" + field.cName + ".count;\n  return (const " + pointee(element) + "*)" + prefix +
             "BlockData(block, record->" + field.cName + ".offset);\n}\n";
    }
    case Kind::String:
      return "/* " + record.name + "." + field.name + ": *length bytes of UTF-8 */\nstatic inline const char* " + declare(name, field.line) + head + ", uint32_t* length) {\n  *length = record->" + field.cName + ".length;\n  return (const char*)" + prefix + "BlockData(block, record->" + field.cName + ".offset);\n}\n";
    case Kind::Index:
      return "/* " + record.name + "." + field.name + ": *count indices of *width bytes */\nstatic inline const void* " + declare(name, field.line) + head + ", uint32_t* count, uint32_t* width) {\n  *count = record->" + field.cName + ".count;\n  *width = record->" + field.cName + ".width;\n  return " + prefix + "BlockData(block, record->" + field.cName + ".offset);\n}\n";
    case Kind::Optional: {
      const TypeRef& element = Element(*held);
      return "/* " + record.name + "." + field.name + ", or null */\nstatic inline const " + pointee(element) + "* " + declare(name, field.line) + head + ") {\n  return (const " + pointee(element) + "*)" + prefix + "BlockData(block, record->" + field.cName + ");\n}\n";
    }
    default:
      return "";
    }
  }
};

// ---- TypeScript

struct TsEmitter {
  const Definition& definition;

  std::string type(const TypeRef& ref) const {
    switch (ref.kind) {
    case Kind::Json:
    case Kind::Bytes:
      throw std::logic_error("a function's type in a record");
    case Kind::Scalar:
      return ref.name == "bool" ? "boolean" : ref.name == "u64" ? "bigint"
                                                                : "number";
    case Kind::Hash:
      return ref.alias.empty() ? "string" : ref.alias;
    case Kind::String:
      return "string";
    case Kind::Index:
      return "Uint16Array | Uint32Array";
    case Kind::Enum:
    case Kind::Record:
    case Kind::Union:
      return ref.name;
    case Kind::Literal:
      return "'" + ref.name + "'";
    case Kind::Fixed: {
      std::string out = "[";
      for (uint32_t i = 0; i < ref.length; i++) out += (i ? ", " : "") + type(Element(ref));
      return out + "]";
    }
    case Kind::List: {
      const TypeRef& element = Element(ref);
      if (element.kind == Kind::Scalar) {
        static const std::map<std::string, std::string> ARRAYS{{"u8", "Uint8Array"}, {"i8", "Int8Array"}, {"u16", "Uint16Array"}, {"i16", "Int16Array"}, {"u32", "Uint32Array"}, {"i32", "Int32Array"}, {"f32", "Float32Array"}, {"f64", "number[]"}, {"bool", "boolean[]"}, {"u64", "BigUint64Array"}};
        return ARRAYS.at(element.name);
      }
      const std::string inner = type(element);
      return (inner.find(' ') != std::string::npos ? "(" + inner + ")" : inner) + "[]";
    }
    case Kind::Optional:
      return type(Element(ref)) + " | null";
    }
    return "unknown";
  }

  std::string emit() const {
    std::string out = Banner(definition, "//");
    for (const Decl& decl : definition.order) {
      switch (decl.kind) {
      case DeclKind::Alias: {
        const Alias& alias = definition.aliases[decl.index];
        out += "\n" + JsDoc(alias.doc, "") + "export type " + alias.name + " = " + (alias.builtin == "hash64" ? "string" : "[number, number, number]") + ";\n";
        break;
      }
      case DeclKind::Enum: {
        const Enum& declared = definition.enums[decl.index];
        out += "\n" + JsDoc(declared.doc, "") + "export type " + declared.name + " =";
        if (declared.numeric()) {
          for (size_t i = 0; i < declared.members.size(); i++) out += std::string(i ? " |" : "") + " " + std::to_string(*declared.members[i].value);
        } else {
          for (size_t i = 0; i < declared.members.size(); i++) out += std::string(i ? " |" : "") + " '" + declared.members[i].name + "'";
        }
        out += ";\n";
        break;
      }
      case DeclKind::Union: {
        const Union& declared = definition.unions[decl.index];
        out += "\n" + JsDoc(declared.doc, "") + "export type " + declared.name + " =";
        for (size_t i = 0; i < declared.variants.size(); i++) out += std::string(i ? " |" : "") + " " + declared.variants[i];
        out += ";\n";
        break;
      }
      case DeclKind::Record: {
        const Record& record = definition.records[decl.index];
        out += "\n" + JsDoc(record.doc, "") + "export interface " + record.name + " {\n";
        for (const RecordField& field : record.fields) {
          out += JsDoc(field.doc, "  ") + "  " + field.name + (field.optional ? "?: " + type(Element(field.type)) : ": " + type(field.type)) + ";\n";
        }
        out += "}\n";
        break;
      }
      case DeclKind::Ts:
        out += "\n" + definition.tsBlocks[decl.index].text;
        break;
      default:
        break;
      }
    }
    for (const Record& record : definition.records) {
      if (!record.root()) continue;
      out += "\n/** A block's " + record.name + " (its root), read into objects. Its arrays are views of the\n * block's bytes: the block must start at a multiple of 8 bytes, and stays alive while any\n * is kept. Throws if the block is shorter than its header says. */\n";
      out += "export function read" + record.name + "(block: ArrayBuffer | ArrayBufferView): " + record.name + ";\n";
    }
    return out;
  }
};

// ---- JavaScript readers

struct JsEmitter {
  const Definition& definition;
  const Layouts& layouts;

  // an expression of the value of T at address `at` (in DataView v)
  std::string read(const TypeRef& ref, const std::string& at) const {
    switch (ref.kind) {
    case Kind::Json:
    case Kind::Bytes:
      throw std::logic_error("a function's type in a record");
    case Kind::Scalar: {
      static const std::map<std::string, std::string> GETS{{"u8", "getUint8"}, {"i8", "getInt8"}, {"u16", "getUint16"}, {"i16", "getInt16"}, {"u32", "getUint32"}, {"i32", "getInt32"}, {"f32", "getFloat32"}, {"f64", "getFloat64"}, {"u64", "getBigUint64"}};
      if (ref.name == "bool") return "v.getUint8(" + at + ") !== 0";
      const std::string get = GETS.at(ref.name);
      return "v." + get + "(" + at + (get == "getUint8" || get == "getInt8" ? ")" : ", true)");
    }
    case Kind::Hash:
      return "hash(v, " + at + ")";
    case Kind::String:
      return "string(v, " + at + ")";
    case Kind::Index:
      return "index(v, " + at + ")";
    case Kind::Enum: {
      const Enum& declared = *definition.findEnum(ref.name);
      const uint32_t size = layouts.enumSize(declared);
      const std::string code = size == 1 ? "v.getUint8(" + at + ")" : size == 2 ? "v.getUint16(" + at + ", true)"
                                                                                : (declared.storage == "i32" ? "v.getInt32(" : "v.getUint32(") + at + ", true)";
      return declared.numeric() ? code : ref.name + "Names[" + code + "]";
    }
    case Kind::Record:
      return "read" + ref.name + "At(v, " + at + ")";
    case Kind::Union:
      return "union(v, " + at + ", " + ref.name + "Readers)";
    case Kind::Literal:
      return "'" + ref.name + "'";
    case Kind::Fixed:
      return "fixed(v, " + at + ", " + std::to_string(ref.length) + ", " + std::to_string(layouts.slot(Element(ref)).size) + ", " + reader(Element(ref)) + ")";
    case Kind::List: {
      const TypeRef& element = Element(ref);
      if (element.kind == Kind::Scalar && element.name != "bool") {
        static const std::map<std::string, std::string> ARRAYS{{"u8", "Uint8Array"}, {"i8", "Int8Array"}, {"u16", "Uint16Array"}, {"i16", "Int16Array"}, {"u32", "Uint32Array"}, {"i32", "Int32Array"}, {"f32", "Float32Array"}, {"f64", "Float64Array"}, {"u64", "BigUint64Array"}};
        const std::string array = "typed(v, " + at + ", " + ARRAYS.at(element.name) + ")";
        return element.name == "f64" ? "Array.from(" + array + ")" : array;
      }
      return "list(v, " + at + ", " + std::to_string(layouts.slot(element).size) + ", " + reader(element) + ")";
    }
    case Kind::Optional: {
      const TypeRef& element = Element(ref);
      if (Layouts::OptionalInPlace(element)) return "(v.getUint32(" + at + ", true) ? " + read(element, at) + " : null)";
      return "offset(v, " + at + ", " + reader(element) + ")";
    }
    }
    return "undefined";
  }
  // a function (v, a) => the value of T at a
  std::string reader(const TypeRef& ref) const {
    if (ref.kind == Kind::Record) return "read" + ref.name + "At";
    return "(v, a) => " + read(ref, "a");
  }

  std::string emit() const {
    std::string out = Banner(definition, "//");
    out += R"(
const text = new TextDecoder();
const hex8 = (n) => n.toString(16).padStart(8, '0');
const hash = (v, a) => hex8(v.getUint32(a + 4, true)) + hex8(v.getUint32(a, true));
const at = (v, a) => v.getUint32(a, true);
const string = (v, a) => text.decode(new Uint8Array(v.buffer, v.byteOffset + at(v, a), v.getUint32(a + 4, true)));
const typed = (v, a, Type) => new Type(v.buffer, v.byteOffset + at(v, a), v.getUint32(a + 4, true));
const index = (v, a) => (v.getUint32(a + 8, true) === 2 ? typed(v, a, Uint16Array) : typed(v, a, Uint32Array));
const offset = (v, a, read) => (at(v, a) ? read(v, at(v, a)) : null);
const union = (v, a, readers) => (v.getUint32(a + 4, true) ? readers[v.getUint32(a, true)](v, v.getUint32(a + 4, true)) : null);
function fixed(v, a, count, size, read) {
  const out = new Array(count);
  for (let i = 0; i < count; i++) out[i] = read(v, a + i * size);
  return out;
}
function list(v, a, size, read) {
  return fixed(v, at(v, a), v.getUint32(a + 4, true), size, read);
}
function blockView(block) {
  const v = ArrayBuffer.isView(block) ? new DataView(block.buffer, block.byteOffset, block.byteLength) : new DataView(block);
  if (v.byteLength < 8 || v.getUint32(0, true) > v.byteLength) throw new Error('not a whole block: ' + v.byteLength + ' bytes');
  return v;
}
)";
    for (const Enum& declared : definition.enums) {
      if (declared.numeric()) continue;
      out += "const " + declared.name + "Names = [";
      for (size_t i = 0; i < declared.members.size(); i++) out += std::string(i ? ", '" : "'") + declared.members[i].name + "'";
      out += "];\n";
    }
    for (const Record& record : definition.records) {
      const RecordLayout& layout = layouts.of(record.name);
      out += "\nfunction read" + record.name + "At(v, a) {\n  const o = {};\n";
      bool declaredX = false;
      for (const FieldLayout& placed : layout.fields) {
        const RecordField& field = *placed.field;
        const std::string address = placed.offset ? "a + " + std::to_string(placed.offset) : "a";
        if (field.optional) {
          if (!declaredX) out += "  let x;\n";
          declaredX = true;
          out += "  x = " + read(field.type, address) + ";\n  if (x !== null) o." + field.name + " = x;\n";
        } else {
          out += "  o." + field.name + " = " + read(field.type, address) + ";\n";
        }
      }
      out += "  return o;\n}\n";
    }
    for (const Union& declared : definition.unions) {
      out += "const " + declared.name + "Readers = [";
      for (size_t i = 0; i < declared.variants.size(); i++) out += std::string(i ? ", " : "") + "read" + declared.variants[i] + "At";
      out += "];\n";
    }
    for (const Record& record : definition.records) {
      if (!record.root()) continue;
      out += "\nexport function read" + record.name + "(block) {\n  const v = blockView(block);\n  return read" + record.name + "At(v, at(v, 4));\n}\n";
    }
    return out;
  }
};

} // namespace

std::string EmitRecordsC(const Definition& definition) {
  const Layouts layouts(definition);
  CEmitter emitter{definition, layouts, definition.prefix, {}};
  return emitter.emit();
}

std::string EmitRecordsTs(const Definition& definition) { return TsEmitter{definition}.emit(); }

std::string EmitRecordsJs(const Definition& definition) {
  const Layouts layouts(definition);
  return JsEmitter{definition, layouts}.emit();
}

} // namespace verdant::gen
