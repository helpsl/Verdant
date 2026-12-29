#include "Json.hpp"

#include <cstdint>
#include <cstdlib>
#include <stdexcept>

namespace verdant::gen {

namespace {

class Parser {
public:
  explicit Parser(const std::string& text) : text(text) {}

  JsonValue document() {
    JsonValue value = parseValue(0);
    skipSpace();
    if (at != text.size()) fail("text after the value");
    return value;
  }

private:
  const std::string& text;
  size_t at = 0;

  [[noreturn]] void fail(const std::string& why) const { throw std::runtime_error("JSON at offset " + std::to_string(at) + ": " + why); }
  void skipSpace() {
    while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r')) at++;
  }
  bool take(const std::string& word) {
    if (text.compare(at, word.size(), word) != 0) return false;
    at += word.size();
    return true;
  }

  std::string parseString() {
    at++;
    std::string out;
    while (at < text.size() && text[at] != '"') {
      char c = text[at++];
      if (c != '\\') {
        out += c;
        continue;
      }
      if (at >= text.size()) fail("unterminated string");
      c = text[at++];
      switch (c) {
      case 'n':
        out += '\n';
        break;
      case 't':
        out += '\t';
        break;
      case 'r':
        out += '\r';
        break;
      case 'b':
        out += '\b';
        break;
      case 'f':
        out += '\f';
        break;
      case 'u': {
        if (at + 4 > text.size()) fail("bad \\u escape");
        const auto code = static_cast<uint32_t>(std::strtoul(text.substr(at, 4).c_str(), nullptr, 16));
        at += 4;
        if (code < 0x80) {
          out += static_cast<char>(code);
        } else if (code < 0x800) {
          out += static_cast<char>(0xc0 | (code >> 6));
          out += static_cast<char>(0x80 | (code & 0x3f));
        } else {
          out += static_cast<char>(0xe0 | (code >> 12));
          out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
          out += static_cast<char>(0x80 | (code & 0x3f));
        }
        break;
      }
      default:
        out += c;
      }
    }
    if (at >= text.size()) fail("unterminated string");
    at++;
    return out;
  }

  JsonValue parseValue(int depth) {
    if (depth > 64) fail("nested too deep");
    skipSpace();
    if (at >= text.size()) fail("a value expected");
    JsonValue value;
    const char c = text[at];
    if (c == '{') {
      value.type = JsonValue::Type::Object;
      at++;
      skipSpace();
      if (take("}")) return value;
      for (;;) {
        skipSpace();
        if (at >= text.size() || text[at] != '"') fail("a member's name expected");
        std::string name = parseString();
        skipSpace();
        if (!take(":")) fail("':' expected");
        value.members.push_back(JsonMember{name, parseValue(depth + 1)});
        skipSpace();
        if (take(",")) continue;
        if (take("}")) return value;
        fail("',' or '}' expected");
      }
    }
    if (c == '[') {
      value.type = JsonValue::Type::Array;
      at++;
      skipSpace();
      if (take("]")) return value;
      for (;;) {
        value.items.push_back(parseValue(depth + 1));
        skipSpace();
        if (take(",")) continue;
        if (take("]")) return value;
        fail("',' or ']' expected");
      }
    }
    if (c == '"') {
      value.type = JsonValue::Type::String;
      value.text = parseString();
      return value;
    }
    if (take("true") || take("false")) {
      value.type = JsonValue::Type::Boolean;
      value.boolean = text[at - 1] == 'e' && text[at - 2] == 'u';
      return value;
    }
    if (take("null")) return value;
    const char* start = text.c_str() + at;
    char* end = nullptr;
    value.number = std::strtod(start, &end);
    if (end == start) fail("not a JSON value");
    at += static_cast<size_t>(end - start);
    value.type = JsonValue::Type::Number;
    return value;
  }
};

} // namespace

JsonValue ParseJson(const std::string& text) { return Parser(text).document(); }

std::string JsonString(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        static constexpr char HEX[] = "0123456789abcdef";
        out += "\\u00";
        out += HEX[(c >> 4) & 0xf];
        out += HEX[c & 0xf];
      } else {
        out += c;
      }
    }
  }
  return out + "\"";
}

} // namespace verdant::gen
