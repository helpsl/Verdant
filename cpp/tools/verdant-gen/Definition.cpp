// Reads a definition file into a Definition, and the names and values the emitters share.
#include "Definition.hpp"
#include "Json.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>
#include <utility>

namespace verdant::gen {

namespace {

bool IsIdentifierStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool IsIdentifierChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// The text cut into lines, with each line's comment and the blank lines kept for the docs.
class Reader {
public:
  Reader(const std::string& text, const std::string& sourceName, std::function<std::string(const std::string&)> load) : sourceName(sourceName), load(std::move(load)) {
    std::string line;
    std::istringstream stream(text);
    while (std::getline(stream, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      lines.push_back(line);
    }
  }

  Definition read() {
    Definition definition;
    definition.sourceName = sourceName;
    // the file's own comment: the first block, ended by a blank line
    if (!lines.empty() && Trimmed(lines[0]).starts_with("//")) {
      size_t i = 0;
      Doc doc;
      while (i < lines.size() && Trimmed(lines[i]).starts_with("//")) doc.push_back(CommentText(lines[i++]));
      if (i < lines.size() && Trimmed(lines[i]).empty()) {
        definition.fileDoc = doc;
        lineIndex = i;
      }
    }
    for (;;) {
      Doc doc = takeDoc();
      if (lineIndex >= lines.size()) break;
      const std::string word = peekWord();
      if (word == "namespace") {
        expectWord("namespace");
        definition.cppNamespace = identifier();
        endLine();
      } else if (word == "prefix") {
        expectWord("prefix");
        definition.prefix = identifier();
        endLine();
      } else if (word == "enum") {
        definition.order.push_back({DeclKind::Enum, definition.enums.size()});
        definition.enums.push_back(readEnum(doc));
      } else if (word == "const") {
        definition.order.push_back({DeclKind::Constant, definition.constants.size()});
        definition.constants.push_back(readConstant(doc));
      } else if (word == "type") {
        definition.order.push_back({DeclKind::Alias, definition.aliases.size()});
        definition.aliases.push_back(readAlias(doc));
      } else if (word == "struct") {
        definition.order.push_back({DeclKind::Struct, definition.structs.size()});
        definition.structs.push_back(readStruct(doc));
      } else if (word == "record") {
        definition.order.push_back({DeclKind::Record, definition.records.size()});
        definition.records.push_back(readRecord(doc));
      } else if (word == "union") {
        definition.order.push_back({DeclKind::Union, definition.unions.size()});
        definition.unions.push_back(readUnion(doc));
      } else if (word == "import") {
        definition.imports.push_back(readImport());
      } else if (word == "event") {
        definition.order.push_back({DeclKind::Event, definition.events.size()});
        definition.events.push_back(readEvent(doc));
      } else if (word == "function") {
        definition.order.push_back({DeclKind::Function, definition.functions.size()});
        definition.functions.push_back(readFunction(doc));
      } else if (word == "ts") {
        definition.order.push_back({DeclKind::Ts, definition.tsBlocks.size()});
        definition.tsBlocks.push_back(readTs());
      } else {
        fail("a declaration expected (namespace, prefix, import, enum, const, type, struct, record, union, event, function or ts)");
      }
    }
    resolve(definition);
    return definition;
  }

private:
  std::string sourceName;
  std::function<std::string(const std::string&)> load;
  std::vector<std::string> lines;
  // a record field's type as written: its base and suffixes ([] -1, ? -2, [N] N)
  struct WrittenType {
    std::string base;
    bool literal = false;
    std::vector<int64_t> suffixes;
  };
  std::vector<std::vector<WrittenType>> writtenTypes;  // per record, per field
  std::vector<std::vector<WrittenType>> eventTypes;    // per event, per argument
  std::vector<std::vector<WrittenType>> functionTypes; // per function, per argument
  std::vector<std::optional<WrittenType>> resultTypes; // per function
  size_t lineIndex = 0;
  size_t column = 0;

  static std::string Trimmed(const std::string& text) {
    size_t start = 0, end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start]))) start++;
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) end--;
    return text.substr(start, end - start);
  }
  static std::string CommentText(const std::string& line) {
    std::string text = Trimmed(line).substr(2);
    if (!text.empty() && text[0] == ' ') text.erase(0, 1);
    return text;
  }

  [[noreturn]] void fail(const std::string& why) const {
    throw DefinitionError(sourceName + ":" + std::to_string(lineIndex + 1) + ": " + why);
  }
  [[noreturn]] void failAt(int line, const std::string& why) const {
    throw DefinitionError(sourceName + ":" + std::to_string(line) + ": " + why);
  }

  // The comment lines right above the next declaration; blank lines end a comment unattached.
  Doc takeDoc() {
    Doc doc;
    while (lineIndex < lines.size()) {
      const std::string trimmed = Trimmed(lines[lineIndex].substr(column));
      if (trimmed.empty()) {
        doc.clear();
      } else if (trimmed.starts_with("//")) {
        doc.push_back(CommentText(lines[lineIndex].substr(column)));
      } else {
        size_t at = column;
        while (std::isspace(static_cast<unsigned char>(lines[lineIndex][at]))) at++;
        column = at;
        return doc;
      }
      lineIndex++;
      column = 0;
    }
    return doc;
  }

  void skipSpace() {
    const std::string& line = lines[lineIndex];
    while (column < line.size() && std::isspace(static_cast<unsigned char>(line[column]))) column++;
  }
  [[nodiscard]] bool atLineEnd() {
    skipSpace();
    const std::string& line = lines[lineIndex];
    return column >= line.size() || line.compare(column, 2, "//") == 0;
  }
  char peek() {
    skipSpace();
    const std::string& line = lines[lineIndex];
    return column < line.size() ? line[column] : '\0';
  }
  std::string peekWord() {
    const size_t saved = column;
    skipSpace();
    std::string word;
    const std::string& line = lines[lineIndex];
    while (column < line.size() && IsIdentifierChar(line[column])) word += line[column++];
    column = saved;
    return word;
  }
  std::string identifier() {
    skipSpace();
    const std::string& line = lines[lineIndex];
    if (column >= line.size() || !IsIdentifierStart(line[column])) fail("a name expected");
    std::string word;
    while (column < line.size() && IsIdentifierChar(line[column])) word += line[column++];
    return word;
  }
  void expectWord(const std::string& word) {
    if (identifier() != word) fail("'" + word + "' expected");
  }
  void expect(char c) {
    if (peek() != c) fail(std::string("'") + c + "' expected");
    column++;
  }
  bool take(char c) {
    if (peek() != c) return false;
    column++;
    return true;
  }
  void endLine() {
    if (!atLineEnd()) fail("unexpected text: " + lines[lineIndex].substr(column));
    lineIndex++;
    column = 0;
  }
  // a number, a name, null, true, false or a "string", as written
  std::string value() {
    skipSpace();
    const std::string& line = lines[lineIndex];
    if (column >= line.size()) fail("a value expected");
    if (line[column] == '[') {
      const size_t end = line.find(']', column + 1);
      if (end == std::string::npos) fail("unterminated [");
      std::string text = line.substr(column, end + 1 - column);
      column = end + 1;
      return text;
    }
    if (line[column] == '"') {
      const size_t end = line.find('"', column + 1);
      if (end == std::string::npos) fail("unterminated string");
      std::string text = line.substr(column, end + 1 - column);
      column = end + 1;
      return text;
    }
    std::string text;
    while (column < line.size() && (IsIdentifierChar(line[column]) || line[column] == '.' || line[column] == '-' || line[column] == '+')) text += line[column++];
    if (text.empty()) fail("a value expected");
    return text;
  }
  static bool IsNumber(const std::string& text) {
    if (text.empty()) return false;
    char* end = nullptr;
    std::strtod(text.c_str(), &end);
    return end == text.c_str() + text.size() && (std::isdigit(static_cast<unsigned char>(text[0])) || text[0] == '-');
  }
  std::vector<Attribute> attributes() {
    std::vector<Attribute> list;
    while (take('@')) {
      Attribute attribute{identifier(), {}};
      if (take('(')) {
        if (!take(')')) {
          do attribute.args.push_back(value());
          while (take(','));
          expect(')');
        }
      }
      list.push_back(attribute);
    }
    return list;
  }

  Enum readEnum(const Doc& doc) {
    expectWord("enum");
    Enum declared{doc, identifier(), "", {}};
    if (take(':')) {
      declared.storage = identifier();
      static const std::set<std::string> STORAGE{"u8", "u16", "u32", "i32"};
      if (!STORAGE.contains(declared.storage)) fail("an enum's storage is u8, u16, u32 or i32");
    }
    expect('{');
    // one line, { A B C }, or a member a line
    for (;;) {
      Doc memberDoc;
      if (atLineEnd()) {
        lineIndex++;
        column = 0;
        memberDoc = takeDoc();
        if (lineIndex >= lines.size()) fail("unterminated enum " + declared.name);
      }
      if (take('}')) break;
      EnumMember member{memberDoc, identifier(), std::nullopt};
      if (take('=')) {
        const std::string text = value();
        if (!IsNumber(text) || text.find_first_of(".e") != std::string::npos) fail("an enum value is an integer");
        member.value = std::strtoll(text.c_str(), nullptr, 10);
      }
      take(',');
      if (member.value.has_value() != declared.numeric()) fail("a numeric enum (enum Name : u8) gives every member a value, a named one none");
      declared.members.push_back(member);
    }
    endLine();
    if (declared.members.empty()) fail("enum " + declared.name + " has no members");
    return declared;
  }

  Constant readConstant(const Doc& doc) {
    expectWord("const");
    Constant constant{doc, identifier(), "", ""};
    expect(':');
    constant.type = identifier();
    if (constant.type != "i32" && constant.type != "f64") fail("a constant is i32 or f64");
    expect('=');
    constant.value = value();
    if (!IsNumber(constant.value)) fail("a constant's value is a number");
    endLine();
    return constant;
  }

  Alias readAlias(const Doc& doc) {
    expectWord("type");
    Alias alias{doc, identifier(), ""};
    expect('=');
    alias.builtin = identifier();
    if (alias.builtin != "rgb" && alias.builtin != "hash64") fail("type aliases name a built-in: rgb or hash64");
    endLine();
    return alias;
  }

  // An array of structs' default list, [{"member": value, ...}, ...]: fewer elements than the
  // array (the elements past it are the struct's defaults, as a list given whole leaves them),
  // each naming numbers, enum members and booleans of the struct.
  std::vector<std::vector<std::pair<std::string, std::string>>> ListDefault(const Definition& definition, const Field& field, const Struct& element) const {
    JsonValue list;
    try {
      list = ParseJson(*field.initial);
    } catch (const std::exception& error) {
      failAt(field.line, field.name + "'s default is not JSON: " + error.what());
    }
    if (list.type != JsonValue::Type::Array || list.items.size() >= static_cast<size_t>(field.arrayLength))
      failAt(field.line, field.name + "'s default is a list of fewer than " + std::to_string(field.arrayLength) + " objects");
    std::vector<std::vector<std::pair<std::string, std::string>>> out;
    for (const JsonValue& item : list.items) {
      if (item.type != JsonValue::Type::Object) failAt(field.line, field.name + "'s default is a list of objects");
      std::vector<std::pair<std::string, std::string>>& members = out.emplace_back();
      for (const JsonMember& member : item.members) {
        const auto declared = std::ranges::find_if(element.fields, [&](const Field& f) { return f.name == member.first; });
        if (declared == element.fields.end()) failAt(field.line, member.first + " is not a member of " + element.name);
        std::string text;
        if (declared->typeName == "f64" && member.second.type == JsonValue::Type::Number) {
          char buffer[32];
          std::snprintf(buffer, sizeof buffer, "%.17g", member.second.number);
          text = buffer;
        } else if (const Enum* type = definition.findEnum(declared->typeName); type && member.second.type == JsonValue::Type::String) {
          if (std::ranges::none_of(type->members, [&](const EnumMember& m) { return m.name == member.second.text; })) failAt(field.line, member.second.text + " is not one of " + type->name + "'s values");
          text = member.second.text;
        } else if (declared->typeName == "bool" && member.second.type == JsonValue::Type::Boolean) {
          text = member.second.boolean ? "true" : "false";
        } else {
          failAt(field.line, field.name + "'s default sets " + member.first + ": a number, an enum member or a boolean");
        }
        members.emplace_back(member.first, text);
      }
    }
    return out;
  }

  Struct readStruct(const Doc& doc) {
    expectWord("struct");
    Struct declared{doc, identifier(), attributes(), {}};
    expect('{');
    endLine();
    for (;;) {
      Doc fieldDoc = takeDoc();
      if (lineIndex >= lines.size()) fail("unterminated struct " + declared.name);
      if (take('}')) break;
      Field field;
      field.doc = fieldDoc;
      field.line = static_cast<int>(lineIndex + 1);
      field.name = identifier();
      field.optional = take('?');
      expect(':');
      field.typeName = identifier();
      // T[] (a list, or the orders), T[N], and in a list's element f64[N][M]
      while (take('[')) {
        if (take(']')) {
          if (!field.dims.empty()) fail("a list of fixed arrays");
          field.typeName += "[]";
          break;
        }
        const std::string length = value();
        if (!IsNumber(length) || length.find_first_of(".e-") != std::string::npos || std::strtoll(length.c_str(), nullptr, 10) < 1) fail("a fixed array's length is a whole number");
        expect(']');
        if (field.dims.empty()) field.elementType = field.typeName;
        field.dims.push_back(static_cast<int>(std::strtoll(length.c_str(), nullptr, 10)));
        field.typeName += "[" + length + "]";
        field.arrayLength = field.dims.front();
        field.base = FieldBase::Array;
      }
      field.nullable = take('?');
      if (take('=')) field.initial = value();
      for (const Attribute& attribute : attributes()) {
        if (attribute.name == "range" && attribute.args.size() == 2 && IsNumber(attribute.args[0]) && IsNumber(attribute.args[1])) {
          field.range = {attribute.args[0], attribute.args[1]};
        } else if (attribute.name == "chroma" && attribute.args.size() == 4 && IsNumber(attribute.args[0]) && IsNumber(attribute.args[1]) && IsNumber(attribute.args[2]) && IsNumber(attribute.args[3])) {
          field.chroma = std::array<std::string, 4>{attribute.args[0], attribute.args[1], attribute.args[2], attribute.args[3]};
        } else if (attribute.name == "core" && attribute.args.size() == 1) {
          field.coreName = attribute.args[0];
        } else if (attribute.name == "wholePlant" && attribute.args.empty()) {
          field.wholePlant = true;
        } else if (attribute.name == "orders" && attribute.args.empty()) {
          field.base = FieldBase::OrderList;
        } else if (attribute.name == "upTo" && attribute.args.size() == 1 && IsNumber(attribute.args[0]) && attribute.args[0].find_first_of(".e-") == std::string::npos &&
                   std::strtoll(attribute.args[0].c_str(), nullptr, 10) >= 2 && std::strtoll(attribute.args[0].c_str(), nullptr, 10) <= 9) {
          field.upTo = static_cast<int>(std::strtoll(attribute.args[0].c_str(), nullptr, 10));
        } else {
          fail("unknown field attribute @" + attribute.name);
        }
      }
      if (field.coreName.empty()) field.coreName = field.name;
      declared.fields.push_back(field);
      endLine();
    }
    endLine();
    return declared;
  }

  Record readRecord(const Doc& doc) {
    expectWord("record");
    Record declared{doc, identifier(), attributes(), {}};
    for (const Attribute& attribute : declared.attributes) {
      if (attribute.name != "root" || !attribute.args.empty()) fail("unknown record attribute @" + attribute.name);
    }
    expect('{');
    endLine();
    std::vector<WrittenType> types;
    for (;;) {
      Doc fieldDoc = takeDoc();
      if (lineIndex >= lines.size()) fail("unterminated record " + declared.name);
      if (take('}')) break;
      RecordField field;
      field.doc = fieldDoc;
      field.line = static_cast<int>(lineIndex + 1);
      field.name = identifier();
      field.optional = take('?');
      expect(':');
      const WrittenType written = writtenType();
      for (const Attribute& attribute : attributes()) {
        if (attribute.name == "c" && attribute.args.size() == 1)
          field.cName = attribute.args[0];
        else
          fail("unknown record field attribute @" + attribute.name);
      }
      if (field.cName.empty()) field.cName = field.name;
      static const std::set<std::string> KEYWORDS{"auto", "bool", "break", "case", "catch", "char", "class", "const", "continue", "default", "delete", "do", "double", "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto", "if", "inline", "int", "long", "namespace", "new", "operator", "private", "protected", "public", "register", "restrict", "return", "short", "signed", "sizeof", "static", "struct", "switch", "template", "this", "throw", "true", "try", "typedef", "typename", "union", "unsigned", "using", "virtual", "void", "volatile", "while"};
      if (KEYWORDS.contains(field.cName)) fail(field.cName + " is a C or C++ keyword: give the field a C name, @c(name)");
      types.push_back(written);
      declared.fields.push_back(field);
      endLine();
    }
    endLine();
    writtenTypes.push_back(types);
    return declared;
  }

  // a type as written: a name or "literal", then [], [N] and ? suffixes
  WrittenType writtenType() {
    WrittenType written;
    if (peek() == '"') {
      written.base = value();
      written.base = written.base.substr(1, written.base.size() - 2);
      written.literal = true;
    } else {
      written.base = identifier();
    }
    for (;;) {
      if (take('[')) {
        if (take(']')) {
          written.suffixes.push_back(-1);
        } else {
          const std::string length = value();
          if (!IsNumber(length) || length.find_first_of(".e-") != std::string::npos || std::strtoll(length.c_str(), nullptr, 10) < 1) fail("a fixed array's length is a whole number");
          written.suffixes.push_back(std::strtoll(length.c_str(), nullptr, 10));
          expect(']');
        }
      } else if (take('?')) {
        written.suffixes.push_back(-2);
      } else {
        break;
      }
    }
    return written;
  }

  Import readImport() {
    expectWord("import");
    std::string path = value();
    if (path.size() < 2 || path.front() != '"') fail("import \"File.vdef\"");
    path = path.substr(1, path.size() - 2);
    Import imported{path, "", "", nullptr};
    while (!atLineEnd()) {
      const std::string language = identifier();
      std::string name = value();
      if (name.size() < 2 || name.front() != '"') fail("import \"File.vdef\" c \"Header.h\" ts \"./module\"");
      name = name.substr(1, name.size() - 2);
      if (language == "c")
        imported.cHeader = name;
      else if (language == "ts")
        imported.tsModule = name;
      else
        fail("an import names its c and ts outputs");
    }
    endLine();
    if (!load) fail("this reader can't load " + path);
    imported.definition = std::make_shared<const Definition>(ReadDefinition(load(path), path, load));
    return imported;
  }

  // (name: Type [= value] [@ts(Type)], ...)
  std::vector<Argument> readArguments(std::vector<WrittenType>& types) {
    std::vector<Argument> arguments;
    expect('(');
    if (take(')')) return arguments;
    do {
      Argument argument;
      argument.name = identifier();
      expect(':');
      types.push_back(writtenType());
      if (take('=')) {
        if (peek() == '[') {
          expect('[');
          expect(']');
          argument.initial = "[]";
        } else {
          argument.initial = value();
        }
      }
      for (const Attribute& attribute : attributes()) {
        if (attribute.name == "ts" && attribute.args.size() == 1)
          argument.tsType = attribute.args[0];
        else
          fail("unknown argument attribute @" + attribute.name);
      }
      arguments.push_back(argument);
    } while (take(','));
    expect(')');
    return arguments;
  }

  Event readEvent(const Doc& doc) {
    expectWord("event");
    Event declared{doc, identifier(), {}};
    std::vector<WrittenType> types;
    declared.arguments = readArguments(types);
    endLine();
    eventTypes.push_back(types);
    return declared;
  }

  Function readFunction(const Doc& doc) {
    expectWord("function");
    Function declared;
    declared.doc = doc;
    declared.line = static_cast<int>(lineIndex + 1);
    declared.name = identifier();
    std::vector<WrittenType> types;
    declared.arguments = readArguments(types);
    std::optional<WrittenType> result;
    if (take('-')) {
      expect('>');
      result = writtenType();
    }
    for (const Attribute& attribute : attributes()) {
      if (attribute.name == "ts" && attribute.args.size() == 1)
        declared.tsResult = attribute.args[0];
      else if (attribute.name == "events" && !attribute.args.empty())
        declared.events = attribute.args;
      else if (attribute.name == "local" && attribute.args.empty())
        declared.local = true;
      else if (attribute.name == "latest" && attribute.args.empty())
        declared.latest = true;
      else
        fail("unknown function attribute @" + attribute.name);
    }
    endLine();
    functionTypes.push_back(types);
    resultTypes.push_back(result);
    return declared;
  }

  // An argument's type: bool u32 f64 hash64 string json bytes (or an alias of one), or a
  // list of hash64.
  TypeRef argumentType(const Definition& definition, const WrittenType& written, int line, bool event) const {
    TypeRef type;
    std::string base = written.base;
    if (const Alias* alias = definition.findAlias(base)) {
      type.alias = base;
      base = alias->builtin;
    }
    type.name = base;
    static const std::set<std::string> SCALARS{"bool", "u32", "f64"};
    if (written.literal) failAt(line, "an argument is not a literal");
    if (SCALARS.contains(base))
      type.kind = TypeRef::Kind::Scalar;
    else if (base == "hash64")
      type.kind = TypeRef::Kind::Hash;
    else if (base == "string" && event)
      type.kind = TypeRef::Kind::String;
    else if (base == "json" && !event)
      type.kind = TypeRef::Kind::Json;
    else if (base == "bytes")
      type.kind = TypeRef::Kind::Bytes;
    else
      failAt(line, "an argument is bool, u32, f64, hash64, bytes, json (a function's) or string (an event's): not " + base);
    if (written.suffixes.empty()) return type;
    if (written.suffixes.size() != 1 || written.suffixes[0] != -1 || type.kind != TypeRef::Kind::Hash) failAt(line, "the one list an argument may be is of hash64");
    TypeRef list;
    list.kind = TypeRef::Kind::List;
    list.element = std::make_shared<const TypeRef>(type);
    return list;
  }

  // A function's result: a @root record (T? for absent), bool, u32, json, or f32[] (f32[]?).
  TypeRef resultType(const Definition& definition, const WrittenType& written, int line) const {
    const bool optional = !written.suffixes.empty() && written.suffixes.back() == -2;
    std::vector<int64_t> inner = written.suffixes;
    if (optional) inner.pop_back();
    TypeRef type;
    type.name = written.base;
    if (const Record* record = definition.findRecord(written.base); record && inner.empty()) {
      if (!record->root()) failAt(line, written.base + " is not a @root record");
      type.kind = TypeRef::Kind::Record;
    } else if ((written.base == "bool" || written.base == "u32") && inner.empty() && !optional) {
      type.kind = TypeRef::Kind::Scalar;
    } else if (written.base == "json" && inner.empty() && !optional) {
      type.kind = TypeRef::Kind::Json;
    } else if (written.base == "f32" && inner.size() == 1 && inner[0] == -1) {
      TypeRef element;
      element.name = "f32";
      type.kind = TypeRef::Kind::List;
      type.element = std::make_shared<const TypeRef>(element);
    } else {
      failAt(line, "a result is a @root record, bool, u32, json or f32[]");
    }
    if (!optional) return type;
    TypeRef outer;
    outer.kind = TypeRef::Kind::Optional;
    outer.element = std::make_shared<const TypeRef>(type);
    return outer;
  }

  Union readUnion(const Doc& doc) {
    expectWord("union");
    Union declared{doc, identifier(), {}};
    expect('{');
    while (!take('}')) declared.variants.push_back(identifier());
    endLine();
    if (declared.variants.empty()) fail("union " + declared.name + " has no records");
    return declared;
  }

  // A record field's type built from what was written, its names looked up.
  TypeRef recordType(const Definition& definition, const WrittenType& written, int line) const {
    static const std::set<std::string> SCALARS{"u8", "u16", "u32", "u64", "i8", "i16", "i32", "f32", "f64", "bool"};
    TypeRef type;
    type.name = written.base;
    if (written.literal) {
      type.kind = TypeRef::Kind::Literal;
      if (!written.suffixes.empty()) failAt(line, "a literal type stands alone");
      return type;
    }
    std::string base = written.base;
    for (const Alias& alias : definition.aliases) {
      if (alias.name == base) {
        type.alias = base;
        base = alias.builtin;
      }
    }
    if (SCALARS.contains(base)) {
      type.kind = TypeRef::Kind::Scalar;
    } else if (base == "hash64") {
      type.kind = TypeRef::Kind::Hash;
    } else if (base == "string") {
      type.kind = TypeRef::Kind::String;
    } else if (base == "index") {
      type.kind = TypeRef::Kind::Index;
    } else if (definition.findEnum(base)) {
      type.kind = TypeRef::Kind::Enum;
    } else if (definition.findRecord(base)) {
      type.kind = TypeRef::Kind::Record;
    } else if (definition.findUnion(base)) {
      type.kind = TypeRef::Kind::Union;
    } else {
      failAt(line, "unknown type " + base + " (a record holds scalars, hash64, string, index, enums, records and unions)");
    }
    type.name = base;
    for (const int64_t suffix : written.suffixes) {
      TypeRef outer;
      outer.element = std::make_shared<const TypeRef>(type);
      if (suffix == -1) {
        outer.kind = TypeRef::Kind::List;
        if (type.kind == TypeRef::Kind::Index) failAt(line, "index is a list of its own");
      } else if (suffix == -2) {
        outer.kind = TypeRef::Kind::Optional;
        if (type.kind == TypeRef::Kind::Optional) failAt(line, "T?? is T?");
      } else {
        outer.kind = TypeRef::Kind::Fixed;
        outer.length = static_cast<uint32_t>(suffix);
        if (type.kind == TypeRef::Kind::List || type.kind == TypeRef::Kind::Optional || type.kind == TypeRef::Kind::String || type.kind == TypeRef::Kind::Index || type.kind == TypeRef::Kind::Union) failAt(line, "a fixed array holds scalars, enums, records and fixed arrays");
      }
      type = outer;
    }
    return type;
  }

  TsBlock readTs() {
    expectWord("ts");
    expect('{');
    endLine();
    TsBlock block;
    while (lineIndex < lines.size() && lines[lineIndex] != "}") block.text += lines[lineIndex++] + "\n";
    if (lineIndex >= lines.size()) fail("unterminated ts block (it ends with a line holding only })");
    lineIndex++;
    return block;
  }

  // Types and values checked against the declarations.
  void resolve(Definition& definition) const {
    std::set<std::string> names;
    const auto declare = [&](const std::string& name) {
      if (!names.insert(name).second) fail("two declarations named " + name);
    };
    for (const Enum& declared : definition.enums) declare(declared.name);
    for (const Struct& declared : definition.structs) declare(declared.name);
    for (const Alias& alias : definition.aliases) declare(alias.name);
    for (const Constant& constant : definition.constants) declare(constant.name);
    for (const Record& declared : definition.records) declare(declared.name);
    for (const Event& declared : definition.events) declare(declared.name);
    for (const Function& declared : definition.functions) declare(declared.name);
    for (size_t e = 0; e < definition.events.size(); e++) {
      Event& declared = definition.events[e];
      for (size_t a = 0; a < declared.arguments.size(); a++) {
        Argument& argument = declared.arguments[a];
        argument.type = argumentType(definition, eventTypes[e][a], 0, true);
        if (argument.initial) fail("event " + declared.name + ": an event's arguments have no defaults");
      }
    }
    for (size_t f = 0; f < definition.functions.size(); f++) {
      Function& declared = definition.functions[f];
      bool defaulted = false;
      for (size_t a = 0; a < declared.arguments.size(); a++) {
        Argument& argument = declared.arguments[a];
        argument.type = argumentType(definition, functionTypes[f][a], declared.line, false);
        if (argument.initial) {
          defaulted = true;
        } else if (defaulted) {
          failAt(declared.line, declared.name + ": " + argument.name + " follows an argument with a default, so needs one");
        }
        if (!argument.tsType.empty() && argument.type.kind != TypeRef::Kind::Json) failAt(declared.line, "@ts is for a json argument");
      }
      if (resultTypes[f]) declared.result = resultType(definition, *resultTypes[f], declared.line);
      if (!declared.tsResult.empty() && !(declared.result && declared.result->kind == TypeRef::Kind::Json)) failAt(declared.line, "@ts is for a json result");
      for (const std::string& event : declared.events) {
        if (!definition.findEvent(event)) failAt(declared.line, declared.name + ": no event " + event);
      }
      if (declared.local && (declared.latest || !declared.events.empty())) failAt(declared.line, "a @local function has no @latest or @events");
    }
    for (const Union& declared : definition.unions) {
      declare(declared.name);
      for (const std::string& variant : declared.variants) {
        if (!definition.findRecord(variant)) fail("union " + declared.name + ": " + variant + " is not a record");
      }
    }
    for (size_t r = 0; r < definition.records.size(); r++) {
      Record& declared = definition.records[r];
      std::set<std::string> fieldNames;
      for (size_t f = 0; f < declared.fields.size(); f++) {
        RecordField& field = declared.fields[f];
        if (!fieldNames.insert(field.name).second) failAt(field.line, declared.name + " has two fields named " + field.name);
        field.type = recordType(definition, writtenTypes[r][f], field.line);
        if (field.optional) {
          if (field.type.kind == TypeRef::Kind::Optional) failAt(field.line, "name?: T? is name?: T");
          if (field.type.kind == TypeRef::Kind::Literal) failAt(field.line, "a literal field is always there");
          TypeRef optional;
          optional.kind = TypeRef::Kind::Optional;
          optional.element = std::make_shared<const TypeRef>(field.type);
          field.type = optional;
        }
      }
    }
    const auto findStructToEdit = [&definition](const std::string& name) -> Struct* {
      for (Struct& declared : definition.structs)
        if (declared.name == name) return &declared;
      return nullptr;
    };
    for (const Struct& declared : definition.structs)
      for (const Field& field : declared.fields)
        if (field.base != FieldBase::OrderList && field.typeName.ends_with("[]")) {
          Struct* element = findStructToEdit(field.typeName.substr(0, field.typeName.size() - 2));
          if (!element) failAt(field.line, "a list is of a struct: " + field.typeName);
          element->listElement = true;
        }
    for (Struct& declared : definition.structs) {
      for (Field& field : declared.fields) {
        std::string type = field.typeName;
        if (field.base == FieldBase::OrderList) {
          if (!type.ends_with("[]") || !definition.findStruct(type.substr(0, type.size() - 2))) failAt(field.line, "@orders is on a field of type Struct[]");
          continue;
        }
        if (type.ends_with("[]")) {
          if (field.initial || field.nullable || field.range) failAt(field.line, "a list has no default (it is empty), null or range");
          field.base = FieldBase::List;
          continue;
        }
        if (field.base == FieldBase::Array) {
          field.numberArray = field.elementType == "f64";
          if (declared.listElement) {
            if (!field.numberArray || field.dims.size() > 2) failAt(field.line, "a list's element's fixed array is f64[N] or f64[N][M]");
            continue;
          }
          if (field.dims.size() > 1) failAt(field.line, "f64[N][M] is for a list's element");
          if (!field.numberArray && !definition.findStruct(field.elementType)) failAt(field.line, "a fixed array holds f64 or a struct");
          if (field.range && !field.numberArray) failAt(field.line, "@range is for numbers and colours (each channel)");
          if (field.chroma) failAt(field.line, "@chroma is for colours");
          if (!field.numberArray) {
            if (field.nullable) failAt(field.line, "an array of structs is not nullable");
            if (field.initial) field.listDefault = ListDefault(definition, field, *definition.findStruct(field.elementType));
            continue;
          }
          if (!field.initial) failAt(field.line, field.name + " needs a default (null, or [n, ...])");
          if (*field.initial == "null") {
            if (!field.nullable) failAt(field.line, field.name + " is not nullable (T?)");
          } else if (ArrayNumbers(*field.initial).size() != static_cast<size_t>(field.arrayLength)) {
            failAt(field.line, field.name + "'s default is not " + std::to_string(field.arrayLength) + " numbers");
          }
          continue;
        }
        for (const Alias& alias : definition.aliases) {
          if (alias.name == type) type = alias.builtin;
        }
        if (type == "f64")
          field.base = FieldBase::Number;
        else if (type == "bool")
          field.base = FieldBase::Boolean;
        else if (type == "tristate")
          field.base = FieldBase::TriState;
        else if (type == "rgb")
          field.base = FieldBase::Colour;
        else if (definition.findEnum(type))
          field.base = FieldBase::Enum;
        else if (definition.findStruct(type))
          field.base = FieldBase::Struct;
        else
          failAt(field.line, "unknown type " + type);
        if (field.base == FieldBase::Struct) {
          if (field.initial) failAt(field.line, "a struct field has no default");
          continue;
        }
        if (!field.initial) {
          if (!field.optional && !declared.listElement) failAt(field.line, field.name + " needs a default (or name?: to be optional)");
          continue;
        }
        const std::string& initial = *field.initial;
        if (initial == "null") {
          if (!field.nullable) failAt(field.line, field.name + " is not nullable (T?)");
          continue;
        }
        switch (field.base) {
        case FieldBase::Number:
          if (!IsNumber(initial)) failAt(field.line, "not a number: " + initial);
          break;
        case FieldBase::Boolean:
          if (initial != "true" && initial != "false") failAt(field.line, "not true or false: " + initial);
          break;
        case FieldBase::TriState:
          if (initial != "Auto" && initial != "No" && initial != "Yes") failAt(field.line, "not Auto, No or Yes: " + initial);
          break;
        case FieldBase::Colour: {
          std::array<double, 3> triple{};
          try {
            triple = ColourTriple(initial);
          } catch (const DefinitionError&) {
            failAt(field.line, "not a colour [r, g, b] (linear, 0..1): " + initial);
          }
          if (field.range) {
            const double low = std::strtod(field.range->first.c_str(), nullptr), high = std::strtod(field.range->second.c_str(), nullptr);
            for (const double channel : triple) {
              if (channel < low || channel > high) failAt(field.line, field.name + "'s default " + initial + " lies outside its range " + field.range->first + " .. " + field.range->second);
            }
          }
          if (const std::string fault = ChromaFault(field, triple); !fault.empty()) failAt(field.line, field.name + "'s default " + initial + ": " + fault);
          break;
        }
        case FieldBase::Enum: {
          bool found = false;
          for (const EnumMember& member : definition.findEnum(type)->members) found = found || member.name == initial;
          if (!found) failAt(field.line, initial + " is not one of " + type + "'s values");
          break;
        }
        case FieldBase::Struct:
        case FieldBase::OrderList:
        case FieldBase::Array:
        case FieldBase::List:
          break;
        }
        if (field.range && field.base != FieldBase::Number && field.base != FieldBase::Colour) failAt(field.line, "@range is for numbers and colours (each channel)");
        if (field.upTo && (field.base != FieldBase::Number || field.nullable || !declared.has("options"))) failAt(field.line, "@upTo(N) is for a host option's number (f64, not nullable)");
        if (field.chroma && field.base != FieldBase::Colour) failAt(field.line, "@chroma is for colours");
      }
    }
    for (const Struct& declared : definition.structs) {
      if (!declared.listElement) continue;
      for (const Field& field : declared.fields) {
        if (field.base != FieldBase::Number && !(field.base == FieldBase::Array && field.numberArray)) failAt(field.line, "a list's element holds numbers: f64, f64[N] or f64[N][M]");
        if (field.nullable || field.optional || field.initial) failAt(field.line, "a list's element's numbers are each required: no default or null");
      }
    }
    if (const Struct* orders = definition.orderStruct()) {
      const std::function<void(const Struct&)> noArrays = [&](const Struct& declared) {
        for (const Field& field : declared.fields) {
          if (field.base == FieldBase::Array || field.base == FieldBase::List) failAt(field.line, "a fixed array or a list is for plant-wide values, not inside the orders");
          if (field.base == FieldBase::Struct) noArrays(*definition.findStruct(field.typeName));
        }
      };
      noArrays(*orders);
    }
    if (const Struct* root = definition.paramsRoot()) {
      std::set<std::string> coreNames;
      for (const Param& param : definition.params()) {
        if (!coreNames.insert(param.coreName).second) failAt(param.field->line, "two parameters the core calls " + param.coreName);
      }
      (void)root;
    }
  }
};

} // namespace

int Struct::numberCount() const {
  int count = 0;
  for (const Field& field : fields) {
    int values = 1;
    for (const int length : field.dims) values *= length;
    count += values;
  }
  return count;
}

bool Struct::has(const std::string& attribute) const {
  for (const Attribute& declared : attributes) {
    if (declared.name == attribute) return true;
  }
  return false;
}

const Enum* Definition::findEnum(const std::string& name) const {
  for (const Enum& declared : enums) {
    if (declared.name == name) return &declared;
  }
  return nullptr;
}

const Struct* Definition::findStruct(const std::string& name) const {
  for (const Struct& declared : structs) {
    if (declared.name == name) return &declared;
  }
  return nullptr;
}

bool Record::root() const {
  for (const Attribute& declared : attributes) {
    if (declared.name == "root") return true;
  }
  return false;
}

const Record* Definition::findRecord(const std::string& name) const {
  for (const Record& declared : records) {
    if (declared.name == name) return &declared;
  }
  for (const Import& imported : imports) {
    if (const Record* found = imported.definition->findRecord(name)) return found;
  }
  return nullptr;
}

const Union* Definition::findUnion(const std::string& name) const {
  for (const Union& declared : unions) {
    if (declared.name == name) return &declared;
  }
  for (const Import& imported : imports) {
    if (const Union* found = imported.definition->findUnion(name)) return found;
  }
  return nullptr;
}

const Alias* Definition::findAlias(const std::string& name) const {
  for (const Alias& declared : aliases) {
    if (declared.name == name) return &declared;
  }
  for (const Import& imported : imports) {
    if (const Alias* found = imported.definition->findAlias(name)) return found;
  }
  return nullptr;
}

const Event* Definition::findEvent(const std::string& name) const {
  for (const Event& declared : events) {
    if (declared.name == name) return &declared;
  }
  return nullptr;
}

const Definition* Definition::declaring(const std::string& name) const {
  const auto named = [&](const auto& list) {
    for (const auto& declared : list)
      if (declared.name == name) return true;
    return false;
  };
  if (named(records) || named(enums) || named(unions) || named(aliases) || named(structs)) return this;
  for (const Import& imported : imports) {
    if (const Definition* found = imported.definition->declaring(name)) return found;
  }
  return nullptr;
}

const Struct* Definition::paramsRoot() const {
  for (const Struct& declared : structs) {
    if (declared.has("params")) return &declared;
  }
  return nullptr;
}

const Struct* Definition::orderStruct() const {
  const Struct* root = paramsRoot();
  if (!root) return nullptr;
  for (const Field& field : root->fields) {
    if (field.base == FieldBase::OrderList) return findStruct(field.typeName.substr(0, field.typeName.size() - 2));
  }
  return nullptr;
}

std::vector<Param> Definition::params() const {
  std::vector<Param> list;
  // (an array's elements' members are named for it: lights[1].positionM[2], @core light, is light1Position2)
  const auto memberName = [](const std::string& corePrefix, const std::string& name) {
    if (corePrefix.empty()) return name;
    std::string out = corePrefix + name;
    out[corePrefix.size()] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[corePrefix.size()])));
    return out;
  };
  // (given: an element's members in its array's default list)
  using Given = std::vector<std::pair<std::string, std::string>>;
  const std::function<void(const Struct&, const std::string&, const std::string&, bool, const Given*)> walk = [&](const Struct& declared, const std::string& prefix, const std::string& corePrefix, bool inOrders, const Given* given) {
    for (const Field& field : declared.fields) {
      const Scope scope = !inOrders ? Scope::Plant : field.wholePlant ? Scope::WholePlant
                                                                      : Scope::Order;
      if (field.base == FieldBase::OrderList) {
        walk(*findStruct(field.typeName.substr(0, field.typeName.size() - 2)), "", "", true, nullptr);
      } else if (field.base == FieldBase::Struct) {
        walk(*findStruct(field.typeName), prefix + field.name + ".", corePrefix, inOrders, nullptr);
      } else if (field.base == FieldBase::List) {
        continue;
      } else if (field.base == FieldBase::Array) {
        for (int i = 0; i < field.arrayLength; i++) {
          const std::string element = prefix + field.name + "[" + std::to_string(i) + "]", core = memberName(corePrefix, field.coreName) + std::to_string(i);
          if (field.numberArray)
            list.push_back({&field, element, scope, core, i, {}});
          else
            walk(*findStruct(field.elementType), element + ".", core, inOrders, static_cast<size_t>(i) < field.listDefault.size() ? &field.listDefault[static_cast<size_t>(i)] : nullptr);
        }
      } else {
        std::string initial;
        if (given) {
          for (const auto& [name, value] : *given) {
            if (name == field.name) initial = value;
          }
        }
        list.push_back({&field, prefix + field.name, scope, memberName(corePrefix, field.coreName), -1, initial});
      }
    }
  };
  if (const Struct* root = paramsRoot()) walk(*root, "", "", false, nullptr);
  for (const Struct& declared : structs) {
    if (!declared.has("options")) continue;
    for (const Field& field : declared.fields) {
      list.push_back({&field, field.name, Scope::Option, field.coreName, -1, {}});
      for (int i = 1; i < field.upTo; i++) list.push_back({&field, field.name + "[" + std::to_string(i) + "]", Scope::Option, field.coreName + std::to_string(i), i, {}});
    }
  }
  return list;
}

std::vector<ParamList> Definition::paramLists() const {
  std::vector<ParamList> list;
  const std::function<void(const Struct&, const std::string&)> walk = [&](const Struct& declared, const std::string& prefix) {
    for (const Field& field : declared.fields) {
      if (field.base == FieldBase::Struct) walk(*findStruct(field.typeName), prefix + field.name + ".");
      if (field.base == FieldBase::List) list.push_back({&field, prefix + field.name, findStruct(field.typeName.substr(0, field.typeName.size() - 2))});
    }
  };
  if (const Struct* root = paramsRoot()) walk(*root, "");
  return list;
}

Definition ReadDefinition(const std::string& text, const std::string& sourceName, const std::function<std::string(const std::string&)>& load) {
  return Reader(text, sourceName, load).read();
}

std::string SnakeName(const std::string& pascal) {
  std::string out;
  for (size_t i = 0; i < pascal.size(); i++) {
    const char c = pascal[i];
    if (std::isupper(static_cast<unsigned char>(c))) {
      if (i > 0) out += '_';
      out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    } else {
      out += c;
    }
  }
  return out;
}

std::string UpperSnakeName(const std::string& pascal) {
  std::string out;
  for (const char c : SnakeName(pascal)) out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return out;
}

std::vector<double> ArrayNumbers(const std::string& text) {
  std::vector<double> out;
  if (text.size() < 2 || text.front() != '[' || text.back() != ']') return out;
  size_t at = 1;
  while (at < text.size() - 1) {
    const size_t end = std::min(text.find(',', at), text.size() - 1);
    const std::string item = text.substr(at, end - at);
    char* stop = nullptr;
    const double number = std::strtod(item.c_str(), &stop);
    if (stop == item.c_str() || std::string(stop).find_first_not_of(' ') != std::string::npos) return {};
    out.push_back(number);
    at = end + 1;
  }
  return out;
}

std::array<double, 3> ColourTriple(const std::string& text) {
  std::array<double, 3> out{};
  if (text.size() < 2 || text.front() != '[' || text.back() != ']') throw DefinitionError("not [r, g, b]: " + text);
  const char* at = text.c_str() + 1;
  for (size_t channel = 0; channel < 3; channel++) {
    char* end = nullptr;
    out.at(channel) = std::strtod(at, &end);
    if (end == at || !(out.at(channel) >= 0 && out.at(channel) <= 1)) throw DefinitionError("not [r, g, b], each 0..1: " + text);
    at = end;
    while (*at == ' ') at++;
    if (*at != (channel < 2 ? ',' : ']')) throw DefinitionError("not [r, g, b]: " + text);
    at++;
  }
  if (*at != '\0') throw DefinitionError("not [r, g, b]: " + text);
  return out;
}

std::string ColourHex(const std::array<double, 3>& linear) {
  static constexpr char DIGITS[] = "0123456789abcdef";
  std::string out = "#";
  for (const double channel : linear) {
    const double srgb = channel <= 0.0031308 ? channel * 12.92 : 1.055 * std::pow(channel, 1 / 2.4) - 0.055;
    const int byte = static_cast<int>(std::floor(std::min(1.0, std::max(0.0, srgb)) * 255 + 0.5));
    out += DIGITS[byte / 16];
    out += DIGITS[byte % 16];
  }
  return out;
}

std::string ChromaFault(const Field& field, const std::array<double, 3>& linear) {
  if (!field.chroma) return "";
  const double red = linear[0], green = linear[1], blue = linear[2];
  if (green < red || green < blue || green <= 0) return ""; // not a green: another pigment
  const auto share = [&](size_t at) { return std::strtod((*field.chroma)[at].c_str(), nullptr); };
  constexpr double SLACK = 1e-9;
  if (red < share(0) * green - SLACK || red > share(1) * green + SLACK || blue < share(2) * green - SLACK || blue > share(3) * green + SLACK)
    return "a green with its red and blue outside the shares measured for this tissue (" + ChromaText(field).substr(1) + ")";
  return "";
}

std::string ChromaText(const Field& field) {
  if (!field.chroma) return "";
  const std::array<std::string, 4>& shares = *field.chroma;
  return " When green is its largest channel: red " + shares[0] + " .. " + shares[1] + " and blue " + shares[2] + " .. " + shares[3] + " of the green.";
}

} // namespace verdant::gen
