// A small JSON reader and writer for verdant-gen: the presets it checks, and the text it writes.
//
//   JsonValue ParseJson(text)   throws std::runtime_error with the offset
//   std::string JsonString(s)   s as a JSON string literal
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace verdant::gen {

struct JsonValue {
  enum class Type : uint8_t { Null,
                              Boolean,
                              Number,
                              String,
                              Array,
                              Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string text;
  std::vector<JsonValue> items;
  std::vector<std::pair<std::string, JsonValue>> members; // in the order written
};

JsonValue ParseJson(const std::string& text);
std::string JsonString(const std::string& text);

} // namespace verdant::gen
