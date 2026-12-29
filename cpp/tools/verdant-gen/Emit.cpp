#include "Emit.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

namespace verdant::gen {

namespace {

std::string Banner(const Definition& definition) {
  std::string out = "// Generated from " + definition.sourceName + " by verdant-gen. Do not modify: edit the definition\n// and rebuild.\n";
  if (!definition.fileDoc.empty()) {
    out += "//\n";
    for (const std::string& line : definition.fileDoc) out += line.empty() ? "//\n" : "// " + line + "\n";
  }
  return out;
}

std::string Joined(const Doc& doc) {
  std::string out;
  for (const std::string& line : doc) {
    if (line.empty()) continue;
    out += (out.empty() ? "" : " ") + line;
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

std::string LineComments(const Doc& doc, const std::string& indent) {
  std::string out;
  for (const std::string& line : doc) out += indent + (line.empty() ? "//" : "// " + line) + "\n";
  return out;
}

// a number as JavaScript and JSON write it: 1e9 -> 1000000000
std::string JsNumber(const std::string& text) {
  const double value = std::strtod(text.c_str(), nullptr);
  char buffer[40];
  if (value == std::floor(value) && std::fabs(value) < 1e21) {
    std::snprintf(buffer, sizeof buffer, "%.0f", value);
    return buffer;
  }
  for (int digits = 1; digits <= 17; digits++) {
    std::snprintf(buffer, sizeof buffer, "%.*g", digits, value);
    if (std::strtod(buffer, nullptr) == value) return buffer;
  }
  return buffer;
}

// a C++ double literal of the same value: 44 -> 44.0
std::string CppDouble(const std::string& text) {
  return text.find_first_of(".eE") == std::string::npos ? text + ".0" : text;
}

std::string CppStorage(const std::string& storage) {
  static const std::map<std::string, std::string> TYPES{{"u8", "uint8_t"}, {"u16", "uint16_t"}, {"u32", "uint32_t"}, {"i32", "int32_t"}, {"", "uint8_t"}};
  return TYPES.at(storage);
}

bool UsesBase(const Definition& definition, FieldBase base) {
  for (const Struct& declared : definition.structs) {
    for (const Field& field : declared.fields) {
      if (field.base == base) return true;
    }
  }
  return false;
}

// A colour field's type: its own alias (type Albedo = rgb), else the plain triple.
std::string ColourAlias(const Definition& definition, const Field& field) {
  for (const Alias& alias : definition.aliases) {
    if (alias.builtin == "rgb" && alias.name == field.typeName) return alias.name;
  }
  return "";
}

// A number written as JSON: %.17g, then as JsNumber gives it.
std::string ChannelText(double channel) {
  char buffer[40];
  std::snprintf(buffer, sizeof buffer, "%.17g", channel);
  return JsNumber(buffer);
}

// [1,2.5,3] as JSON writes it
std::string NumberList(const std::vector<double>& numbers) {
  std::string out;
  for (const double number : numbers) out += std::string(out.empty() ? "" : ",") + ChannelText(number);
  return "[" + out + "]";
}

std::string ElementName(const Field& field) { return field.typeName.substr(0, field.typeName.size() - 2); }

// OrderParams -> OrderPatch: the @orders element's patch type
std::string OrderPatchName(const std::string& element) {
  return element.ends_with("Params") ? element.substr(0, element.size() - 6) + "Patch" : element + "Patch";
}

// a @page struct's key in a patch: View -> view
std::string PageKey(const Struct& declared) {
  std::string key = declared.name;
  key[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(key[0])));
  return key;
}

// A struct's defaults as JSON (given: an element's members in its array's default list).
std::string DefaultObject(const Definition& definition, const Struct& declared, const std::vector<std::pair<std::string, std::string>>* given = nullptr);

// An array of structs' default list as JSON: each element whole.
std::string DefaultList(const Definition& definition, const Field& field) {
  std::string out;
  for (const auto& element : field.listDefault) out += std::string(out.empty() ? "" : ",") + DefaultObject(definition, *definition.findStruct(field.elementType), &element);
  return "[" + out + "]";
}

std::string DefaultObject(const Definition& definition, const Struct& declared, const std::vector<std::pair<std::string, std::string>>* given) {
  const auto object = [&](const Struct& inner) { return DefaultObject(definition, inner); };
  std::string out;
  for (const Field& field : declared.fields) {
    std::optional<std::string> initial = field.initial;
    if (given) {
      for (const auto& [name, text] : *given) {
        if (name == field.name) initial = text;
      }
    }
    std::string value;
    if (field.base == FieldBase::Struct) {
      const Struct* inner = definition.findStruct(field.typeName);
      if (inner->has("page")) continue;
      value = object(*inner);
    } else if (field.base == FieldBase::OrderList) {
      value = "[" + object(*definition.findStruct(ElementName(field))) + "]";
    } else if (field.base == FieldBase::Array && !field.numberArray) {
      value = DefaultList(definition, field);
    } else if (!initial) {
      continue;
    } else if (*initial == "null") {
      value = "null";
    } else if (field.base == FieldBase::Number) {
      value = JsNumber(*initial);
    } else if (field.base == FieldBase::Array) {
      value = NumberList(ArrayNumbers(*initial));
    } else if (field.base == FieldBase::Colour) {
      const std::array<double, 3> triple = ColourTriple(*initial);
      value = "[" + ChannelText(triple[0]) + "," + ChannelText(triple[1]) + "," + ChannelText(triple[2]) + "]";
    } else if (field.base == FieldBase::Boolean) {
      value = *initial;
    } else {
      value = JsonString(*initial);
    }
    out += std::string(out.empty() ? "" : ",") + JsonString(field.name) + ":" + value;
  }
  return "{" + out + "}";
}

} // namespace

std::string EmitC(const Definition& definition) {
  std::string out = Banner(definition) + "#pragma once\n";
  const std::string& prefix = definition.prefix;
  for (const Decl& decl : definition.order) {
    if (decl.kind == DeclKind::Enum) {
      const Enum& declared = definition.enums[decl.index];
      if (!declared.numeric()) continue;
      out += "\n" + JsDoc(declared.doc, "") + "typedef enum " + prefix + declared.name + " {\n";
      for (size_t i = 0; i < declared.members.size(); i++) {
        const EnumMember& member = declared.members[i];
        out += JsDoc(member.doc, "  ") + "  " + prefix + declared.name + member.name + " = " + std::to_string(*member.value) + (i + 1 < declared.members.size() ? ",\n" : "\n");
      }
      out += "} " + prefix + declared.name + ";\n";
    } else if (decl.kind == DeclKind::Constant) {
      const Constant& constant = definition.constants[decl.index];
      std::string value = JsNumber(constant.value);
      if (constant.type == "f64") value = "(" + CppDouble(value) + ")";
      out += "\n" + JsDoc(constant.doc, "") + "#define " + UpperSnakeName(prefix) + "_" + constant.name + " " + value + "\n";
    }
  }
  return out;
}

std::string EmitCpp(const Definition& definition) {
  std::string body;
  std::string names;
  bool hasNames = false;
  for (const Decl& decl : definition.order) {
    if (decl.kind == DeclKind::Enum) {
      const Enum& declared = definition.enums[decl.index];
      body += "\n" + LineComments(declared.doc, "") + "enum class " + declared.name + " : " + CppStorage(declared.storage) + " {\n";
      for (size_t i = 0; i < declared.members.size(); i++) {
        const EnumMember& member = declared.members[i];
        body += LineComments(member.doc, "  ") + "  " + member.name + (member.value ? " = " + std::to_string(*member.value) : "") + (i + 1 < declared.members.size() ? ",\n" : "\n");
      }
      body += "};\n";
      if (!declared.numeric()) {
        hasNames = true;
        const std::string table = UpperSnakeName(declared.name) + "_NAMES";
        body += "inline constexpr const char* " + table + "[] = {";
        for (size_t i = 0; i < declared.members.size(); i++) body += (i ? ", \"" : "\"") + SnakeName(declared.members[i].name) + "\"";
        body += "};\n";
        names += "template <>\nconstexpr std::span<const char* const> EnumNames<" + declared.name + ">() {\n  return " + table + ";\n}\n";
      }
    } else if (decl.kind == DeclKind::Constant) {
      const Constant& constant = definition.constants[decl.index];
      body += "\n" + LineComments(constant.doc, "") + "inline constexpr " + (constant.type == "f64" ? "double " : "int ") + constant.name + " = " + constant.value + ";\n";
    }
  }
  std::string out = Banner(definition) + "#pragma once\n\n#include <cstdint>\n";
  if (hasNames) out += "#include <span>\n";
  out += "\nnamespace " + definition.cppNamespace + " {\n" + body;
  if (hasNames) {
    out += "\n// A named enum's values in order, as the core's tables write them ('SpineCluster' is\n// spine_cluster); empty for any other type.\n";
    out += "template <class T>\nconstexpr std::span<const char* const> EnumNames() {\n  return {};\n}\n" + names;
  }
  return out + "\n} // namespace " + definition.cppNamespace + "\n";
}

std::string EmitParamList(const Definition& definition) {
  std::string out = Banner(definition);
  out += "//\n// The parameters, one a row, in the packed form's order:\n//   VERDANT_PARAM(field, kind, type, default, \"path\", scope)\n";
  static const char* const SCOPES[] = {"Plant", "Order", "WholePlant", "Option"};
  for (const Param& param : definition.params()) {
    const Field& field = *param.field;
    std::string kind, type, initial;
    const std::string& value = param.initial.empty() ? *field.initial : param.initial;
    switch (field.base) {
    case FieldBase::Number:
      kind = field.nullable ? "NullableNumber" : "Number";
      type = "double";
      initial = value == "null" ? "NULL_NUMBER" : CppDouble(value);
      break;
    case FieldBase::Boolean:
      kind = "Boolean";
      type = "bool";
      initial = value;
      break;
    case FieldBase::TriState:
      kind = "NullableBoolean";
      type = "int8_t";
      initial = value == "Yes" ? "1" : value == "No" ? "0"
                                                     : "-1";
      break;
    case FieldBase::Colour:
      kind = "String";
      type = "Str";
      initial = value == "null" ? "Str{}" : "Str(\"" + ColourHex(ColourTriple(value)) + "\")";
      break;
    case FieldBase::Enum:
      kind = "Enum";
      type = field.typeName;
      initial = field.typeName + "::" + value;
      break;
    case FieldBase::Array:
      kind = field.nullable ? "NullableNumber" : "Number";
      type = "double";
      initial = value == "null" ? "NULL_NUMBER" : CppDouble(ChannelText(ArrayNumbers(value).at(static_cast<size_t>(param.element))));
      break;
    case FieldBase::Struct:
    case FieldBase::OrderList:
      continue;
    }
    out += "VERDANT_PARAM(" + param.coreName + ", " + kind + ", " + type + ", " + initial + ", \"" + param.path + "\", " + SCOPES[static_cast<int>(param.scope)] + ")\n";
  }
  return out;
}

std::string EmitTs(const Definition& definition) {
  const std::string& prefix = definition.prefix;
  const Struct* root = definition.paramsRoot();
  std::string out = Banner(definition);
  std::string constants, unions;
  bool triStateWritten = false;

  const auto typeOf = [&](const Field& field) -> std::string {
    std::string type;
    switch (field.base) {
    case FieldBase::Number:
      type = "number";
      break;
    case FieldBase::Boolean:
      type = "boolean";
      break;
    case FieldBase::TriState:
      type = prefix + "TriState";
      break;
    case FieldBase::Colour: {
      const std::string alias = ColourAlias(definition, field);
      type = alias.empty() ? "[number, number, number]" : prefix + alias;
      break;
    }
    case FieldBase::Enum:
    case FieldBase::Struct:
      type = prefix + field.typeName;
      break;
    case FieldBase::OrderList: {
      const std::string element = ElementName(field);
      return "[" + prefix + element + ", ...(" + prefix + OrderPatchName(element) + " | null)[]]";
    }
    case FieldBase::Array:
      if (!field.numberArray) return prefix + field.elementType + "[]";
      type = "[";
      for (int i = 0; i < field.arrayLength; i++) type += std::string(i ? ", " : "") + "number";
      type += "]";
      break;
    }
    return field.nullable ? type + " | null" : type;
  };
  const auto fieldDoc = [&](const Field& field) {
    Doc doc = field.doc;
    std::string suffix;
    if (field.wholePlant) suffix += " Read for the whole plant: set on orders[0] only.";
    if (field.base == FieldBase::Array && !field.numberArray)
      suffix += " At most " + std::to_string(field.arrayLength) + "; each element's members not given take their defaults (the default list's element there, else the struct's), and a list given whole replaces the list: the elements past it take the struct's defaults." + (field.initial ? "" : " Default [].");
    if (field.range) suffix += " Range " + field.range->first + " .. " + field.range->second + (field.base == FieldBase::Colour || field.base == FieldBase::Array ? " each." : ".");
    suffix += ChromaText(field);
    if (field.initial) {
      const std::string& value = *field.initial;
      std::string shown = value;
      if (value == "null" || field.base == FieldBase::Number || field.base == FieldBase::Boolean) shown = value;
      if ((field.base == FieldBase::Enum || field.base == FieldBase::TriState) && value != "null") shown = "\"" + value + "\"";
      suffix += " Default " + shown + ".";
    }
    if (doc.empty())
      doc.push_back(suffix.empty() ? "" : suffix.substr(1));
    else
      doc.back() += suffix;
    return doc;
  };

  for (const Decl& decl : definition.order) {
    switch (decl.kind) {
    case DeclKind::Enum: {
      const Enum& declared = definition.enums[decl.index];
      if (declared.numeric()) {
        constants += JsDoc(declared.doc, "  ") + "  readonly " + declared.name + ": {\n";
        for (const EnumMember& member : declared.members) constants += JsDoc(member.doc, "    ") + "    readonly " + member.name + ": " + std::to_string(*member.value) + ";\n";
        constants += "  };\n";
        unions += "\n" + JsDoc(declared.doc, "") + "export type " + declared.name + " = Constants['" + declared.name + "'][keyof Constants['" + declared.name + "']];\n";
      } else {
        out += "\n" + JsDoc(declared.doc, "") + "export type " + prefix + declared.name + " =";
        for (size_t i = 0; i < declared.members.size(); i++) out += std::string(i ? " |" : "") + " '" + declared.members[i].name + "'";
        out += ";\n";
      }
      break;
    }
    case DeclKind::Constant: {
      const Constant& constant = definition.constants[decl.index];
      constants += JsDoc(constant.doc, "  ") + "  readonly " + constant.name + ": " + JsNumber(constant.value) + ";\n";
      break;
    }
    case DeclKind::Alias: {
      const Alias& alias = definition.aliases[decl.index];
      out += "\n" + JsDoc(alias.doc, "") + "export type " + prefix + alias.name + " = [number, number, number];\n";
      break;
    }
    case DeclKind::Struct: {
      const Struct& declared = definition.structs[decl.index];
      if (!triStateWritten && UsesBase(definition, FieldBase::TriState)) {
        out += "\nexport type " + prefix + "TriState = 'Auto' | 'No' | 'Yes';\n";
        triStateWritten = true;
      }
      out += "\n" + JsDoc(declared.doc, "") + "export interface " + prefix + declared.name + " {\n";
      for (const Field& field : declared.fields) {
        const bool documented = field.base != FieldBase::Struct || !field.doc.empty();
        if (documented) out += JsDoc(fieldDoc(field), "  ");
        out += "  " + field.name + (field.optional ? "?: " : ": ") + typeOf(field) + ";\n";
      }
      out += "}\n";
      if (&declared == root) {
        const Struct* orders = definition.orderStruct();
        out += "\ntype DeepPartial<T> = { [K in keyof T]?: T[K] extends [number, number, number] ? T[K] : T[K] extends object | null ? DeepPartial<T[K]> : T[K] };\n";
        if (orders) {
          out += "\n/** The values of one order that differ from the order below. */\nexport type " + prefix + OrderPatchName(orders->name) + " = DeepPartial<" + prefix + orders->name + ">;\n";
        }
        out += "\n/** Parameters as sent to the worker or kept as an example: only the values that differ\n * from the defaults; orders merge index by index (orders[0] onto the defaults' order 0). */\n";
        out += "export type " + prefix + "ParamsPatch = DeepPartial<Omit<" + prefix + declared.name + ", 'orders'>>";
        out += orders ? " & {\n  orders?: (" + prefix + OrderPatchName(orders->name) + " | null)[];\n};\n" : ";\n";
      }
      break;
    }
    case DeclKind::Record:
    case DeclKind::Event:
    case DeclKind::Function:
    case DeclKind::Union:
      break;
    case DeclKind::Ts:
      out += "\n" + definition.tsBlocks[decl.index].text;
      break;
    }
  }
  if (!constants.empty()) {
    out += "\nexport interface Constants {\n" + constants + "}\n" + unions;
    out += "\ndeclare global {\n  var " + prefix + "Constants: Constants;\n}\n";
  }
  return out;
}

std::string EmitJson(const Definition& definition) {
  std::vector<std::string> members;
  for (const Decl& decl : definition.order) {
    if (decl.kind == DeclKind::Enum && definition.enums[decl.index].numeric()) {
      const Enum& declared = definition.enums[decl.index];
      std::string text = JsonString(declared.name) + ": { ";
      for (size_t i = 0; i < declared.members.size(); i++) text += (i ? ", " : "") + JsonString(declared.members[i].name) + ": " + std::to_string(*declared.members[i].value);
      members.push_back(text + " }");
    } else if (decl.kind == DeclKind::Constant) {
      const Constant& constant = definition.constants[decl.index];
      members.push_back(JsonString(constant.name) + ": " + JsNumber(constant.value));
    }
  }
  std::string out = "{";
  for (size_t i = 0; i < members.size(); i++) out += (i ? ",\n  " : "\n  ") + members[i];
  return out + "\n}\n";
}

// ---- JSON Schema --------------------------------------------------------------------------

namespace {

// A schema as JSON text built up member by member, written with two-space indents.
class SchemaText {
public:
  static std::string Object(const std::vector<std::pair<std::string, std::string>>& members, int depth) {
    if (members.empty()) return "{}";
    const std::string inner(static_cast<size_t>(depth + 1) * 2, ' ');
    std::string out = "{\n";
    for (size_t i = 0; i < members.size(); i++) out += inner + JsonString(members[i].first) + ": " + members[i].second + (i + 1 < members.size() ? ",\n" : "\n");
    return out + std::string(static_cast<size_t>(depth) * 2, ' ') + "}";
  }
  static std::string Array(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); i++) out += (i ? ", " : "") + items[i];
    return out + "]";
  }
};

using Members = std::vector<std::pair<std::string, std::string>>;

class SchemaWriter {
public:
  explicit SchemaWriter(const Definition& definition) : definition(definition) {}

  std::string write() {
    const Struct* root = definition.paramsRoot();
    if (!root) throw DefinitionError(definition.sourceName + ": a schema needs a @params struct");
    for (const Alias& alias : definition.aliases) {
      if (alias.builtin != "rgb") continue;
      defs.emplace_back(alias.name, SchemaText::Object({{"description", JsonString(Joined(alias.doc))},
                                                        {"type", "\"array\""},
                                                        {"items", "{ \"type\": \"number\", \"minimum\": 0, \"maximum\": 1 }"},
                                                        {"minItems", "3"},
                                                        {"maxItems", "3"}},
                                                       2));
    }
    for (const Enum& declared : definition.enums) {
      if (declared.numeric()) continue;
      std::vector<std::string> values;
      for (const EnumMember& member : declared.members) values.push_back(JsonString(member.name));
      Members members;
      if (!declared.doc.empty()) members.emplace_back("description", JsonString(Joined(declared.doc)));
      members.emplace_back("enum", SchemaText::Array(values));
      defs.emplace_back(declared.name, SchemaText::Object(members, 2));
    }
    if (UsesBase(definition, FieldBase::TriState)) defs.emplace_back("TriState", R"({ "enum": ["Auto", "No", "Yes"] })");
    for (const Struct& declared : definition.structs) {
      if (declared.has("options")) continue;
      defs.emplace_back(declared.name, structSchema(declared, false, false));
      defs.emplace_back(declared.name + "Patch", structSchema(declared, true, false));
      if (hasWholePlant(declared)) defs.emplace_back(declared.name + "LateralPatch", structSchema(declared, true, true));
    }
    defs.emplace_back("ParamsPatch", paramsPatch(*root));
    defs.emplace_back("PresetFile", SchemaText::Object({{"description", JsonString("A preset's file (presets/*.json): notes on the values, and the patch.")},
                                                        {"type", "\"object\""},
                                                        {"properties", "{\n        \"notes\": { \"type\": \"array\", \"items\": { \"type\": \"string\" } },\n        \"params\": { \"$ref\": \"#/$defs/ParamsPatch\" }\n      }"},
                                                        {"required", "[\"params\"]"},
                                                        {"additionalProperties", "false"}},
                                                       2));
    Members top{{"$schema", JsonString("https://json-schema.org/draft/2020-12/schema")},
                {"$comment", JsonString("Generated from " + definition.sourceName + " by verdant-gen. Do not modify: edit the definition and rebuild.")},
                {"title", JsonString(definition.prefix + " " + root->name + " patch")},
                {"description", JsonString(Joined(definition.fileDoc))},
                {"$ref", JsonString("#/$defs/ParamsPatch")},
                {"$defs", SchemaText::Object(defs, 1)}};
    return SchemaText::Object(top, 0) + "\n";
  }

private:
  const Definition& definition;
  Members defs;

  static std::string Ref(const std::string& name) { return "{ \"$ref\": " + JsonString("#/$defs/" + name) + " }"; }

  bool hasWholePlant(const Struct& declared) const {
    for (const Field& field : declared.fields) {
      if (field.wholePlant) return true;
      if (field.base == FieldBase::Struct && hasWholePlant(*definition.findStruct(field.typeName))) return true;
    }
    return false;
  }

  std::string structRefName(const std::string& name, bool patch, bool lateral) const {
    if (!patch) return name;
    return name + (lateral && hasWholePlant(*definition.findStruct(name)) ? "LateralPatch" : "Patch");
  }

  // a field's value, as a member's schema, at an indent depth
  std::string fieldSchema(const Field& field, bool patch, bool lateral, int depth) const {
    Members members;
    std::string type;
    std::string refName;
    switch (field.base) {
    case FieldBase::Number:
      type = "number";
      break;
    case FieldBase::Boolean:
      type = "boolean";
      break;
    case FieldBase::TriState:
      refName = "TriState";
      break;
    case FieldBase::Colour:
      refName = ColourAlias(definition, field);
      if (refName.empty()) {
        type = "array";
        members.emplace_back("items", "{ \"type\": \"number\", \"minimum\": 0, \"maximum\": 1 }");
      }
      break;
    case FieldBase::Enum:
      refName = field.typeName;
      break;
    case FieldBase::Struct:
      refName = structRefName(field.typeName, patch, lateral);
      break;
    case FieldBase::OrderList: {
      const std::string element = ElementName(field);
      const std::string first = patch ? "{ \"anyOf\": [" + Ref(structRefName(element, true, false)) + ", { \"type\": \"null\" }] }" : Ref(element);
      members.emplace_back("type", "\"array\"");
      members.emplace_back("prefixItems", "[" + first + "]");
      members.emplace_back("items", "{ \"anyOf\": [" + Ref(structRefName(element, true, true)) + ", { \"type\": \"null\" }] }");
      if (!patch) members.emplace_back("minItems", "1");
      break;
    }
    case FieldBase::Array:
      if (field.numberArray) {
        type = "array";
        members.emplace_back("items", field.range ? "{ \"type\": \"number\", \"minimum\": " + JsNumber(field.range->first) + ", \"maximum\": " + JsNumber(field.range->second) + " }" : "{ \"type\": \"number\" }");
        members.emplace_back("minItems", std::to_string(field.arrayLength));
      } else {
        members.emplace_back("type", "\"array\"");
        members.emplace_back("items", "{ \"anyOf\": [" + Ref(structRefName(field.elementType, patch, false)) + ", { \"type\": \"null\" }] }");
      }
      members.emplace_back("maxItems", std::to_string(field.arrayLength));
      break;
    }
    if (!type.empty()) {
      members.emplace_back("type", field.nullable ? "[\"" + type + "\", \"null\"]" : "\"" + type + "\"");
    } else if (!refName.empty()) {
      if (field.nullable)
        members.emplace_back("anyOf", "[" + Ref(refName) + ", { \"type\": \"null\" }]");
      else
        members.emplace_back("$ref", JsonString("#/$defs/" + refName));
    }
    if (field.base == FieldBase::Array) {
    } else if (field.range && field.base == FieldBase::Colour) {
      members.emplace_back("items", "{ \"minimum\": " + JsNumber(field.range->first) + ", \"maximum\": " + JsNumber(field.range->second) + " }");
    } else if (field.range) {
      members.emplace_back("minimum", JsNumber(field.range->first));
      members.emplace_back("maximum", JsNumber(field.range->second));
    }
    if (field.initial) {
      const std::string& value = *field.initial;
      std::string shown = value;
      if (value != "null" && field.base == FieldBase::Number) shown = JsNumber(value);
      if (value != "null" && field.base == FieldBase::Array) shown = field.numberArray ? NumberList(ArrayNumbers(value)) : DefaultList(definition, field);
      if (value != "null" && (field.base == FieldBase::Enum || field.base == FieldBase::TriState)) shown = JsonString(value);
      members.emplace_back("default", shown);
    }
    if (field.base == FieldBase::Array && !field.numberArray && !field.initial) members.emplace_back("default", "[]");
    std::string description = Joined(field.doc);
    if (field.wholePlant) description += " Read for the whole plant: set on orders[0] only.";
    description += ChromaText(field);
    if (!description.empty()) members.insert(members.begin(), {"description", JsonString(description)});
    return SchemaText::Object(members, depth);
  }

  std::string structSchema(const Struct& declared, bool patch, bool lateral) const {
    Members properties;
    std::vector<std::string> required;
    for (const Field& field : declared.fields) {
      if (lateral && field.wholePlant) continue;
      properties.emplace_back(field.name, fieldSchema(field, patch, lateral, 4));
      if (!patch && !field.optional) required.push_back(JsonString(field.name));
    }
    Members members;
    if (!declared.doc.empty()) members.emplace_back("description", JsonString(Joined(declared.doc) + (patch ? " (a patch: any of the values)" : "")));
    members.emplace_back("type", "\"object\"");
    members.emplace_back("properties", SchemaText::Object(properties, 3));
    if (!required.empty()) members.emplace_back("required", SchemaText::Array(required));
    members.emplace_back("additionalProperties", "false");
    return SchemaText::Object(members, 2);
  }

  static std::string RegexEscaped(const std::string& path) {
    std::string out;
    for (const char c : path) {
      if (c == '.' || c == '[' || c == ']') out += '\\';
      out += c;
    }
    return out;
  }

  // the root's patch: nested members, every dotted path to a value or a group, and orders[k]
  std::string paramsPatch(const Struct& root) const {
    Members properties;
    Members patterns;
    for (const Field& field : root.fields) properties.emplace_back(field.name, fieldSchema(field, true, false, 4));
    for (const Struct& declared : definition.structs) {
      if (declared.has("options")) {
        for (const Field& field : declared.fields) properties.emplace_back(field.name, fieldSchema(field, true, false, 4));
      } else if (declared.has("page")) {
        properties.emplace_back(PageKey(declared), Ref(declared.name + "Patch"));
        for (const Field& field : declared.fields) properties.emplace_back(PageKey(declared) + "." + field.name, fieldSchema(field, true, false, 4));
      }
    }
    // dotted paths: each group and each value below the root's own members
    const std::function<void(const Struct&, const std::string&, bool, bool)> walk = [&](const Struct& declared, const std::string& prefix, bool inOrders, bool lateral) {
      for (const Field& field : declared.fields) {
        if (field.base == FieldBase::OrderList) continue;
        if (lateral && field.wholePlant) continue;
        const std::string path = prefix + field.name;
        if (inOrders) {
          // a value, or a group, read for the whole plant is set on orders[0]; a lateral's
          // groups that hold one are matched apart, without it
          const bool wholePlant = hasWholePlantOrIsOne(field);
          if (!lateral)
            patterns.emplace_back("^orders\\[" + std::string(wholePlant ? "0" : "[0-9]+") + "\\]\\." + RegexEscaped(path) + "$", fieldSchema(field, true, false, 4));
          else if (field.base == FieldBase::Struct && wholePlant)
            patterns.emplace_back("^orders\\[[1-9][0-9]*\\]\\." + RegexEscaped(path) + "$", fieldSchema(field, true, true, 4));
        } else if (!prefix.empty()) {
          properties.emplace_back(path, fieldSchema(field, true, false, 4));
        }
        if (field.base == FieldBase::Struct) walk(*definition.findStruct(field.typeName), path + ".", inOrders, lateral);
        if (field.base == FieldBase::Array) elements(field, "^" + RegexEscaped(path), patterns);
      }
    };
    walk(root, "", false, false);
    if (const Struct* orders = definition.orderStruct()) {
      patterns.emplace_back("^orders\\[0\\]$", "{ \"anyOf\": [" + Ref(structRefName(orders->name, true, false)) + ", { \"type\": \"null\" }] }");
      patterns.emplace_back("^orders\\[[1-9][0-9]*\\]$", "{ \"anyOf\": [" + Ref(structRefName(orders->name, true, true)) + ", { \"type\": \"null\" }] }");
      walk(*orders, "", true, false);
      if (hasWholePlant(*orders)) walk(*orders, "", true, true);
    }
    Members members{{"description", JsonString("Parameters as sent to the worker or kept as an example: only the values that differ from the defaults, as nested objects, dotted paths (\"orders[1].leaf.sizeM\") or a mix.")},
                    {"type", "\"object\""},
                    {"properties", SchemaText::Object(properties, 3)},
                    {"patternProperties", SchemaText::Object(patterns, 3)},
                    {"additionalProperties", "false"}};
    return SchemaText::Object(members, 2);
  }

  // an array's elements, element k at pattern\[k\], and every dotted path below them
  void elements(const Field& field, const std::string& pattern, Members& patterns) const {
    const std::string element = pattern + "\\[[0-" + std::to_string(field.arrayLength - 1) + "]\\]";
    if (field.numberArray) {
      patterns.emplace_back(element + "$", field.range ? "{ \"type\": \"number\", \"minimum\": " + JsNumber(field.range->first) + ", \"maximum\": " + JsNumber(field.range->second) + " }" : "{ \"type\": \"number\" }");
      return;
    }
    patterns.emplace_back(element + "$", "{ \"anyOf\": [" + Ref(structRefName(field.elementType, true, false)) + ", { \"type\": \"null\" }] }");
    const std::function<void(const Struct&, const std::string&)> walk = [&](const Struct& declared, const std::string& prefix) {
      for (const Field& member : declared.fields) {
        const std::string path = prefix + "\\." + RegexEscaped(member.name);
        patterns.emplace_back(path + "$", fieldSchema(member, true, false, 4));
        if (member.base == FieldBase::Struct) walk(*definition.findStruct(member.typeName), path);
        if (member.base == FieldBase::Array) elements(member, path, patterns);
      }
    };
    walk(*definition.findStruct(field.elementType), element);
  }

  // A group inside orders that holds a whole-plant value gets its own patterns for order 0
  // and the laterals; one that doesn't is matched by a single pattern for every order.
  bool hasWholePlantOrIsOne(const Field& field) const {
    if (field.wholePlant) return true;
    return field.base == FieldBase::Struct && hasWholePlant(*definition.findStruct(field.typeName));
  }
};

} // namespace

std::string EmitSchema(const Definition& definition) { return SchemaWriter(definition).write(); }

std::string DefaultsJson(const Definition& definition) {
  const Struct* root = definition.paramsRoot();
  if (!root) throw DefinitionError(definition.sourceName + ": no @params struct, so no defaults");
  return DefaultObject(definition, *root);
}

std::string EmitDefaults(const Definition& definition) {
  const std::string json = DefaultsJson(definition);
  std::string out = Banner(definition);
  out += "//\n// Every parameter's default as JSON (the @params struct, view left out): VerdantDefaults'.\n";
  out += "// In pieces: a compiler limits a string literal's length, not a sum of them.\n#pragma once\n\n";
  out += "namespace " + definition.cppNamespace + " {\n\ninline constexpr char PARAM_DEFAULTS_JSON[] =\n";
  for (size_t at = 0; at < json.size(); at += 2000) out += "    R\"json(" + json.substr(at, 2000) + ")json\"\n";
  out += "    \"\";\n";
  // the colours' ranges, each channel, by the parameter's path (ParamList.inc's)
  out += "\n// Each ranged colour's range, every channel within it: by its path (ParamList.inc's).\n";
  out += "// A green (green its largest channel) with @chroma keeps red and blue within those shares of it.\n";
  out += "struct ParamColourRange {\n  const char* path;\n  double low;\n  double high;\n  bool chroma;\n  double redLow;\n  double redHigh;\n  double blueLow;\n  double blueHigh;\n};\n";
  out += "inline constexpr ParamColourRange PARAM_COLOUR_RANGES[] = {\n";
  for (const Param& param : definition.params()) {
    const Field& field = *param.field;
    if (field.base != FieldBase::Colour || !field.range) continue;
    out += "    {\"" + param.path + "\", " + field.range->first + ", " + field.range->second;
    out += field.chroma ? ", true, " + (*field.chroma)[0] + ", " + (*field.chroma)[1] + ", " + (*field.chroma)[2] + ", " + (*field.chroma)[3] + "},\n" : ", false, 0, 0, 0, 0},\n";
  }
  out += "    {nullptr, 0, 1, false, 0, 0, 0, 0},\n};\n";
  out += "\n} // namespace " + definition.cppNamespace + "\n";
  return out;
}

// ---- checking a preset ---------------------------------------------------------------------

namespace {

class PresetChecker {
public:
  PresetChecker(const Definition& definition, std::vector<std::string>& errors) : definition(definition), errors(errors) {}

  void check(const JsonValue& preset) {
    if (preset.type != JsonValue::Type::Object) return fail("", "not an object");
    bool hasParams = false;
    for (const auto& [name, value] : preset.members) {
      if (name == "notes") {
        if (value.type != JsonValue::Type::Array) fail("notes", "not an array");
        for (const JsonValue& note : value.items) {
          if (note.type != JsonValue::Type::String) fail("notes", "a note is a string");
        }
      } else if (name == "params") {
        hasParams = true;
        if (value.type != JsonValue::Type::Object) return fail("params", "not an object");
        for (const auto& [key, member] : value.members) top(key, member);
      } else {
        fail(name, "not a preset's member (notes, params)");
      }
    }
    if (!hasParams) fail("", "no params");
  }

private:
  const Definition& definition;
  std::vector<std::string>& errors;

  void fail(const std::string& path, const std::string& why) { errors.push_back((path.empty() ? "" : path + ": ") + why); }

  // the patch's own members: the root's fields, the options, a @page struct
  void top(const std::string& key, const JsonValue& value) {
    const size_t dot = key.find_first_of(".[");
    const std::string head = key.substr(0, dot);
    const std::string rest = dot == std::string::npos ? "" : key.substr(dot);
    for (const Struct& declared : definition.structs) {
      if (declared.has("page") && head == PageKey(declared)) return within(declared, -1, key, rest, value);
      if (declared.has("options") && rest.empty()) {
        for (const Field& field : declared.fields) {
          if (field.name == key) return leaf(field, -1, key, value);
        }
      }
    }
    within(*definition.paramsRoot(), -1, key, key, value);
  }

  // value at path (what is left of the key) inside a struct
  void within(const Struct& declared, int order, const std::string& key, std::string path, const JsonValue& value) {
    if (path.starts_with(".")) path.erase(0, 1);
    if (path.empty()) {
      if (value.type != JsonValue::Type::Object) return fail(key, "not an object");
      for (const auto& [name, member] : value.members) within(declared, order, key + "." + name, name, member);
      return;
    }
    const size_t end = path.find_first_of(".[");
    const std::string name = path.substr(0, end);
    const std::string rest = end == std::string::npos ? "" : path.substr(end);
    for (const Field& field : declared.fields) {
      if (field.name != name) continue;
      if (field.base == FieldBase::OrderList) return orders(field, key, rest, value);
      if (field.base == FieldBase::Struct) return within(*definition.findStruct(field.typeName), order, key, rest, value);
      if (field.base == FieldBase::Array) return array(field, order, key, rest, value);
      if (!rest.empty()) return fail(key, name + " is a value, not a group");
      return leaf(field, order, key, value);
    }
    fail(key, "unknown parameter");
  }

  void orders(const Field& field, const std::string& key, const std::string& rest, const JsonValue& value) {
    const Struct& element = *definition.findStruct(ElementName(field));
    if (rest.empty()) {
      if (value.type != JsonValue::Type::Array) return fail(key, "orders is an array");
      for (size_t k = 0; k < value.items.size(); k++) {
        if (value.items[k].type == JsonValue::Type::Null) continue;
        within(element, static_cast<int>(k), key + "[" + std::to_string(k) + "]", "", value.items[k]);
      }
      return;
    }
    const size_t close = rest.find(']');
    if (!rest.starts_with("[") || close == std::string::npos || close == 1 || rest.find_first_not_of("0123456789", 1) != close) return fail(key, "orders[k] expected");
    const int k = std::atoi(rest.substr(1, close - 1).c_str());
    if (rest.size() == close + 1 && value.type == JsonValue::Type::Null) return;
    within(element, k, key, rest.substr(close + 1), value);
  }

  // a fixed array: whole ([...], or null if nullable), or one element (name[k])
  void array(const Field& field, int order, const std::string& key, const std::string& rest, const JsonValue& value) {
    using Type = JsonValue::Type;
    const auto element = [&](const std::string& elementKey, const JsonValue& item) {
      if (!field.numberArray) {
        if (item.type != Type::Null) within(*definition.findStruct(field.elementType), order, elementKey, "", item);
        return;
      }
      if (item.type != Type::Number) return fail(elementKey, "not a number");
      if (field.range && (item.number < std::strtod(field.range->first.c_str(), nullptr) || item.number > std::strtod(field.range->second.c_str(), nullptr))) {
        fail(elementKey, "outside its range " + field.range->first + " .. " + field.range->second);
      }
    };
    if (rest.empty()) {
      if (value.type == Type::Null && field.nullable) return;
      if (value.type != Type::Array) return fail(key, "not an array");
      if (field.numberArray ? value.items.size() != static_cast<size_t>(field.arrayLength) : value.items.size() > static_cast<size_t>(field.arrayLength)) {
        return fail(key, (field.numberArray ? "not " : "more than ") + std::to_string(field.arrayLength) + (field.numberArray ? " numbers" : " elements"));
      }
      for (size_t k = 0; k < value.items.size(); k++) element(key + "[" + std::to_string(k) + "]", value.items[k]);
      return;
    }
    const size_t close = rest.find(']');
    if (!rest.starts_with("[") || close == std::string::npos || close == 1 || rest.find_first_not_of("0123456789", 1) != close) return fail(key, "[k] expected");
    const int k = std::atoi(rest.substr(1, close - 1).c_str());
    if (k >= field.arrayLength) return fail(key, "beyond its " + std::to_string(field.arrayLength) + " elements");
    if (rest.size() == close + 1) return element(key, value);
    if (field.numberArray) return fail(key, "a number, not a group");
    within(*definition.findStruct(field.elementType), order, key, rest.substr(close + 1), value);
  }

  void leaf(const Field& field, int order, const std::string& key, const JsonValue& value) {
    using Type = JsonValue::Type;
    if (field.wholePlant && order > 0) return fail(key, "read for the whole plant; set it on orders[0]");
    if (value.type == Type::Null) {
      if (!field.nullable) fail(key, "not nullable");
      return;
    }
    switch (field.base) {
    case FieldBase::Number:
      if (value.type != Type::Number) return fail(key, "not a number");
      if (field.range && (value.number < std::strtod(field.range->first.c_str(), nullptr) || value.number > std::strtod(field.range->second.c_str(), nullptr))) {
        fail(key, "outside its range " + field.range->first + " .. " + field.range->second);
      }
      return;
    case FieldBase::Boolean:
      if (value.type != Type::Boolean) fail(key, "not true or false");
      return;
    case FieldBase::TriState:
      if (value.type != Type::String || (value.text != "Auto" && value.text != "No" && value.text != "Yes")) fail(key, R"(not "Auto", "No" or "Yes")");
      return;
    case FieldBase::Enum:
      for (const EnumMember& member : definition.findEnum(field.typeName)->members) {
        if (value.type == Type::String && value.text == member.name) return;
      }
      return fail(key, "not one of " + field.typeName + "'s values");
    case FieldBase::Colour: {
      if (value.type == Type::String) return fail(key, "a colour is linear [r, g, b], not sRGB text");
      bool linear = value.type == Type::Array && value.items.size() == 3;
      if (linear)
        for (const JsonValue& channel : value.items) linear = linear && channel.type == Type::Number && channel.number >= 0 && channel.number <= 1;
      if (!linear) return fail(key, "not a colour: linear [r, g, b], each 0..1");
      if (field.range) {
        const double low = std::strtod(field.range->first.c_str(), nullptr), high = std::strtod(field.range->second.c_str(), nullptr);
        for (const JsonValue& channel : value.items) {
          if (channel.number < low || channel.number > high) return fail(key, "outside its measured range " + field.range->first + " .. " + field.range->second + " (each channel)");
        }
      }
      if (const std::string fault = ChromaFault(field, {value.items[0].number, value.items[1].number, value.items[2].number}); !fault.empty()) return fail(key, fault);
      return;
    }
    case FieldBase::Struct:
    case FieldBase::OrderList:
    case FieldBase::Array:
      return;
    }
  }
};

} // namespace

void CheckPreset(const Definition& definition, const JsonValue& preset, std::vector<std::string>& errors) {
  if (!definition.paramsRoot()) throw DefinitionError(definition.sourceName + ": checking presets needs a @params struct");
  PresetChecker(definition, errors).check(preset);
}

} // namespace verdant::gen
