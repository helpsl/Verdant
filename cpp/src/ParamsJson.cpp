// A plant's parameters read from JSON, and their packed form.
//
//   ReadParamsJson(json, out, error)   a PlantParams patch (api/PlantParams.vdef) onto the defaults
//   PackParams(plantParams, packed)    what DecodeParams reads back
//   ParseDecimal(text, value)          a JSON number as the nearest double
//
// The JSON names each parameter by its documented name (api/PlantParams.vdef), as nested objects
// ({"leaf": {"sizeM": 0.2}}), dotted paths ({"orders[1].leaf.sizeM": 0.2}, as presets/*.json
// write them) or any mix. A list (PARAM_LISTS: support.capsules) is given whole, each element
// an object holding every one of its members. Numbers are read here, not by the C library: its strtod follows
// the host's locale, and every platform must read the same double.
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <vector>

#include "JsMath.hpp"
#include "ParamDefaults.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"

namespace verdant {

namespace {

// An unsigned integer of any size, least significant word first, with no zero words on top.
struct BigUint {
  std::vector<uint32_t> words;

  void multiplyAdd(uint32_t factor, uint32_t addend) {
    uint64_t carry = addend;
    for (uint32_t& word : words) {
      carry += uint64_t{word} * factor;
      word = static_cast<uint32_t>(carry);
      carry >>= 32;
    }
    if (carry) words.push_back(static_cast<uint32_t>(carry));
  }
  void shiftLeft(uint32_t bits) {
    if (words.empty()) return;
    const uint32_t bitShift = bits % 32;
    if (bitShift) {
      uint32_t carry = 0;
      for (uint32_t& word : words) {
        const uint32_t next = word >> (32 - bitShift);
        word = (word << bitShift) | carry;
        carry = next;
      }
      if (carry) words.push_back(carry);
    }
    words.insert(words.begin(), bits / 32, 0);
  }
  void halve() {
    uint32_t carry = 0;
    for (size_t i = words.size(); i-- > 0;) {
      const uint32_t next = words[i] & 1u;
      words[i] = (words[i] >> 1) | (carry << 31);
      carry = next;
    }
    if (!words.empty() && words.back() == 0) words.pop_back();
  }
  [[nodiscard]] int bitLength() const { return words.empty() ? 0 : static_cast<int>(32 * (words.size() - 1)) + std::bit_width(words.back()); }
  [[nodiscard]] bool atLeast(const BigUint& other) const {
    if (words.size() != other.words.size()) return words.size() > other.words.size();
    for (size_t i = words.size(); i-- > 0;) {
      if (words[i] != other.words[i]) return words[i] > other.words[i];
    }
    return true;
  }
  // other is no greater
  void subtract(const BigUint& other) {
    uint64_t borrow = 0;
    for (size_t i = 0; i < words.size(); i++) {
      const uint64_t taken = (i < other.words.size() ? uint64_t{other.words[i]} : 0) + borrow;
      borrow = words[i] < taken ? 1 : 0;
      words[i] = static_cast<uint32_t>(uint64_t{words[i]} - taken);
    }
    while (!words.empty() && words.back() == 0) words.pop_back();
  }
};

constexpr int MAX_DIGITS = 800;
constexpr int DOUBLE_BITS = 53;
constexpr int QUOTIENT_BITS = 55;        // the quotient is this long or a bit longer: two or three bits to round by
constexpr int SMALLEST_EXPONENT = -1074; // of the least subnormal's one bit
constexpr int EXPONENT_BIAS = 1023;
constexpr uint64_t HIDDEN_BIT = uint64_t{1} << 52;

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

} // namespace

bool ParseDecimal(std::string_view text, double& value) {
  size_t at = 0;
  const bool negative = at < text.size() && text[at] == '-';
  if (negative) at++;
  BigUint numerator;
  int digitCount = 0, exponent = 0;
  bool anyDigit = false, afterPoint = false;
  for (; at < text.size(); at++) {
    const char c = text[at];
    if (c == '.' && !afterPoint) {
      afterPoint = true;
      continue;
    }
    if (!IsDigit(c)) break;
    anyDigit = true;
    if (afterPoint) exponent--;
    if (digitCount == 0 && c == '0') continue;
    if (++digitCount > MAX_DIGITS) return false;
    numerator.multiplyAdd(10, static_cast<uint32_t>(c - '0'));
  }
  if (!anyDigit) return false;
  if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
    at++;
    const bool negativeExponent = at < text.size() && text[at] == '-';
    if (at < text.size() && (text[at] == '-' || text[at] == '+')) at++;
    if (at >= text.size()) return false;
    int written = 0;
    for (; at < text.size() && IsDigit(text[at]); at++) written = written < 100000 ? written * 10 + (text[at] - '0') : written;
    exponent += negativeExponent ? -written : written;
  }
  if (at != text.size()) return false;

  const uint64_t signBit = negative ? uint64_t{1} << 63 : 0;
  value = std::bit_cast<double>(signBit);
  if (numerator.words.empty() || digitCount + exponent < -330) return true;
  if (digitCount + exponent > 310) return false;

  BigUint denominator;
  denominator.words.push_back(1);
  for (int i = 0; i < exponent; i++) numerator.multiplyAdd(10, 0);
  for (int i = 0; i > exponent; i--) denominator.multiplyAdd(10, 0);
  // numerator / denominator = quotient * 2^binaryExponent, and a remainder
  const int shift = QUOTIENT_BITS - (numerator.bitLength() - denominator.bitLength());
  if (shift >= 0)
    numerator.shiftLeft(static_cast<uint32_t>(shift));
  else
    denominator.shiftLeft(static_cast<uint32_t>(-shift));
  denominator.shiftLeft(QUOTIENT_BITS + 1);
  uint64_t quotient = 0;
  for (int bit = QUOTIENT_BITS + 1; bit >= 0; bit--) {
    if (numerator.atLeast(denominator)) {
      numerator.subtract(denominator);
      quotient |= uint64_t{1} << bit;
    }
    denominator.halve();
  }
  const bool inexact = !numerator.words.empty();

  // to 53 bits (fewer for a subnormal), ties to even
  int dropped = std::bit_width(quotient) - DOUBLE_BITS;
  int binaryExponent = -shift + dropped;
  if (binaryExponent < SMALLEST_EXPONENT) {
    dropped += SMALLEST_EXPONENT - binaryExponent;
    binaryExponent = SMALLEST_EXPONENT;
  }
  if (dropped > 60) return true;
  const uint64_t half = uint64_t{1} << (dropped - 1);
  const uint64_t low = quotient & ((half << 1) - 1);
  uint64_t mantissa = quotient >> dropped;
  if (low > half || (low == half && (inexact || (mantissa & 1u)))) mantissa++;
  if (mantissa == HIDDEN_BIT << 1) {
    mantissa >>= 1;
    binaryExponent++;
  }
  if (mantissa < HIDDEN_BIT) {
    value = std::bit_cast<double>(signBit | mantissa);
    return true;
  }
  const int biasedExponent = binaryExponent + (DOUBLE_BITS - 1) + EXPONENT_BIAS;
  if (biasedExponent >= 2 * EXPONENT_BIAS + 1) return false;
  value = std::bit_cast<double>(signBit | (static_cast<uint64_t>(biasedExponent) << 52) | (mantissa - HIDDEN_BIT));
  return true;
}

namespace {

constexpr int MAX_ORDER = 63;
constexpr int MAX_DEPTH = 32;

// Fields that were, with what a plant saved with one should set instead.
struct RemovedField {
  std::string_view path, advice;
};
constexpr std::array<RemovedField, 6> REMOVED_FIELDS = {{
    {"growth.phenologyStage01", "removed (the plant is drawn at environment.season01, with its own dates: growth.bloomTimeYears, floweringTimeYears, ripeTimeYears, fruitFallTimeYears)"},
    {"flower.corollaCup01", "renamed flower.corollaCup (its range is 0 .. 1.5)"},
    {"material.leafTranslucency01", "replaced by material.leafTransmittanceRatio (the leaf's transmittance as a multiple of its albedo: about 1.5 × the old value)"},
    {"material.leafSubsurfaceColor", "replaced by material.leafTransmittance (the share of light through a leaf, linear [r, g, b])"},
    {"material.reproductiveTranslucency01", "replaced by material.reproductiveTransmittance (the share of light through petals, linear [r, g, b])"},
    {"material.reproductiveSubsurfaceColor", "replaced by material.reproductiveTransmittance (the share of light through petals, linear [r, g, b])"},
}};

// 'spine_cluster' is written 'SpineCluster'.
bool IsEnumName(std::string_view outputName, std::string_view written) {
  size_t at = 0;
  bool wordStart = true;
  for (const char c : outputName) {
    if (c == '_') {
      wordStart = true;
      continue;
    }
    const char expected = wordStart && c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    if (at >= written.size() || written[at] != expected) return false;
    at++;
    wordStart = false;
  }
  return at == written.size();
}

int HexDigit(char c) {
  if (IsDigit(c)) return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// A leaf of the JSON: what a parameter is set to.
struct JsonLeaf {
  enum class Type : uint8_t { Null,
                              Boolean,
                              Number,
                              Text,
                              Triple };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string_view text;
  std::array<double, 3> triple{};
};

class JsonParamsReader {
public:
  JsonParamsReader(std::string_view json, PlantParams& out, std::vector<char>& error) : json(json), out(out), error(error) {}

  bool read() {
    skipSpace();
    if (peek() != '{') return fail({"parameters: not an object"});
    if (!readValue(0)) return false;
    skipSpace();
    return at == json.size() || fail({"parameters: text after the object"});
  }

private:
  std::string_view json;
  size_t at = 0;
  PlantParams& out;
  std::vector<char>& error;
  std::vector<char> path, scratch;

  [[nodiscard]] char peek() const { return at < json.size() ? json[at] : '\0'; }
  void skipSpace() {
    while (at < json.size() && (json[at] == ' ' || json[at] == '\t' || json[at] == '\n' || json[at] == '\r')) at++;
  }
  [[nodiscard]] std::string_view pathView() const { return {path.data(), path.size()}; }
  bool fail(std::initializer_list<std::string_view> parts) {
    error.clear();
    for (const std::string_view part : parts) {
      for (const char c : part) error.push_back(c);
    }
    return false;
  }
  bool failHere(std::string_view why) { return fail({path.empty() ? std::string_view("parameters") : pathView(), ": ", why}); }
  bool take(std::string_view word) {
    if (json.substr(at, word.size()) != word) return false;
    at += word.size();
    return true;
  }
  void appendToPath(std::string_view text) {
    for (const char c : text) path.push_back(c);
  }

  // a string's characters into scratch (beyond ASCII as '?': no name or value has any)
  bool readString() {
    scratch.clear();
    at++;
    while (at < json.size() && json[at] != '"') {
      char c = json[at++];
      if (c == '\\') {
        if (at >= json.size()) break;
        const char escape = json[at++];
        switch (escape) {
        case 'n':
          c = '\n';
          break;
        case 't':
          c = '\t';
          break;
        case 'r':
          c = '\r';
          break;
        case 'b':
          c = '\b';
          break;
        case 'f':
          c = '\f';
          break;
        case 'u': {
          int code = 0;
          for (int i = 0; i < 4; i++) {
            const int digit = at < json.size() ? HexDigit(json[at++]) : -1;
            if (digit < 0) return failHere("a string's \\u escape is not four hex digits");
            code = code * 16 + digit;
          }
          c = code < 128 ? static_cast<char>(code) : '?';
          break;
        }
        default:
          c = escape;
        }
      } else if (static_cast<unsigned char>(c) >= 128) {
        c = '?';
      }
      scratch.push_back(c);
    }
    if (at >= json.size()) return failHere("a string does not end");
    at++;
    return true;
  }

  bool readNumber(double& number) {
    const size_t start = at;
    while (at < json.size() && (IsDigit(json[at]) || json[at] == '-' || json[at] == '+' || json[at] == '.' || json[at] == 'e' || json[at] == 'E')) at++;
    if (at == start) return failHere("not a JSON value");
    return ParseDecimal(json.substr(start, at - start), number) || failHere("not a number a double holds");
  }

  bool readObject(int depth) {
    at++;
    skipSpace();
    if (peek() == '}') {
      at++;
      return true;
    }
    for (;;) {
      skipSpace();
      if (peek() != '"') return failHere("a member's name expected");
      if (!readString()) return false;
      const size_t parentLength = path.size();
      if (!path.empty()) path.push_back('.');
      appendToPath({scratch.data(), scratch.size()});
      skipSpace();
      if (peek() != ':') return failHere("':' expected");
      at++;
      if (!readValue(depth + 1)) return false;
      path.resize(parentLength);
      skipSpace();
      if (peek() == ',') {
        at++;
        continue;
      }
      if (peek() != '}') return failHere("',' or '}' expected");
      at++;
      return true;
    }
  }

  // A fixed array's (PlantParams.vdef's T[N]) at a path: its length (0: none there), and
  // whether it holds numbers (each a field, path[k]) or structs (path[k].member).
  struct ArrayShape {
    int length = 0;
    bool numbers = false;
  };
  static ArrayShape arrayShape(std::string_view array) {
    ArrayShape shape;
    for (const ParamField& field : PARAM_FIELDS) {
      const std::string_view fieldPath = field.path;
      if (field.scope != ParamScope::Plant || !fieldPath.starts_with(array) || fieldPath.size() <= array.size() + 2 || fieldPath[array.size()] != '[') continue;
      size_t i = array.size() + 1;
      int index = 0;
      while (i < fieldPath.size() && IsDigit(fieldPath[i])) index = index * 10 + (fieldPath[i++] - '0');
      if (i == array.size() + 1 || i >= fieldPath.size() || fieldPath[i] != ']') continue;
      shape.length = std::max(shape.length, index + 1);
      shape.numbers = i + 1 == fieldPath.size();
    }
    return shape;
  }

  // a fixed array: every number of a vector ([x, y, z]); up to its length of structs, each an
  // object or null (its defaults)
  bool readArray(int depth, ArrayShape shape) {
    at++;
    skipSpace();
    const std::vector<char> listPath = path;
    const std::string_view list(listPath.data(), listPath.size());
    if (!shape.numbers) resetElements(list, shape.length, 0, shape.length, false);
    int k = 0;
    if (peek() == ']') {
      at++;
    } else {
      for (;; k++) {
        skipSpace();
        if (k >= shape.length) return failHere(shape.numbers ? "too many numbers" : "too many elements");
        if (!shape.numbers && take("null")) {
          resetElements(list, shape.length, k, k + 1, true);
          skipSpace();
        } else {
          if (!shape.numbers && peek() != '{') return failHere("each element is an object or null");
          const size_t parentLength = path.size();
          path.push_back('[');
          if (k >= 10) path.push_back(static_cast<char>('0' + k / 10));
          path.push_back(static_cast<char>('0' + k % 10));
          path.push_back(']');
          if (!readValue(depth + 1)) return false;
          path.resize(parentLength);
          skipSpace();
        }
        if (peek() == ',') {
          at++;
          continue;
        }
        if (peek() != ']') return failHere("',' or ']' expected");
        at++;
        k++;
        break;
      }
    }
    if (!shape.numbers) resetElements(list, shape.length, k, shape.length, true);
    return !shape.numbers || k == shape.length || failHere(k == 0 ? "not [x, y, z] (null for none)" : "too few numbers");
  }

  // A list of structs given whole replaces the list: each element given starts from its default
  // (the array's default list's element there, else the struct's defaults), each given null and
  // each past those given takes the struct's defaults, as the array's last element has them (its
  // default list is shorter than the array). Elements from..to-1 to the one or the other.
  void resetElements(std::string_view list, int length, int from, int to, bool structDefaults) {
    static const Params DEFAULTS{};
    // (element k of the list, and what follows its index)
    const auto elementOf = [&](std::string_view fieldPath, std::string_view& rest) {
      if (!fieldPath.starts_with(list) || fieldPath.size() <= list.size() || fieldPath[list.size()] != '[') return -1;
      const size_t close = fieldPath.find(']', list.size());
      if (close == std::string_view::npos) return -1;
      int element = 0;
      for (size_t c = list.size() + 1; c < close; c++) element = element * 10 + (fieldPath[c] - '0');
      rest = fieldPath.substr(close + 1);
      return element;
    };
    for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
      std::string_view rest;
      const int element = PARAM_FIELDS[i].scope == ParamScope::Plant ? elementOf(PARAM_FIELDS[i].path, rest) : -1;
      if (element < from || element >= to) continue;
      int source = i;
      for (int j = 0; structDefaults && j < PARAMS_FIELD_COUNT; j++) {
        std::string_view twinRest;
        if (PARAM_FIELDS[j].scope == ParamScope::Plant && elementOf(PARAM_FIELDS[j].path, twinRest) == length - 1 && twinRest == rest) source = j;
      }
      const Str* text = nullptr;
      const double value = GetParam(DEFAULTS, source, &text);
      SetParam(out.cfg, i, value, text);
    }
  }

  // null for a nullable vector (PlantParams.vdef's f64[N]?): each of its numbers null
  bool setArrayNull(std::string_view array) {
    bool any = false;
    for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
      const std::string_view fieldPath = PARAM_FIELDS[i].path;
      if (PARAM_FIELDS[i].scope != ParamScope::Plant || !fieldPath.starts_with(array) || fieldPath.size() <= array.size() || fieldPath[array.size()] != '[' ||
          fieldPath.find('.', array.size()) != std::string_view::npos)
        continue;
      if (PARAM_FIELDS[i].kind != ParamKind::NullableNumber || !SetParam(out.cfg, i, NULL_NUMBER, nullptr)) return failHere("not nullable");
      any = true;
    }
    return any || failHere("unknown parameter");
  }

  // orders: [ {order 0's}, {order 1's and above}, null, ... ]
  bool readOrders(int depth) {
    at++;
    skipSpace();
    if (peek() == ']') {
      at++;
      return true;
    }
    for (int k = 0;; k++) {
      skipSpace();
      if (!take("null")) {
        if (peek() != '{') return failHere("each order is an object or null");
        if (k > MAX_ORDER) return failHere("too many orders");
        const size_t parentLength = path.size();
        path.push_back('[');
        if (k >= 10) path.push_back(static_cast<char>('0' + k / 10));
        path.push_back(static_cast<char>('0' + k % 10));
        path.push_back(']');
        if (k > 0) orderOverride(k);
        if (!readObject(depth + 1)) return false;
        path.resize(parentLength);
      }
      skipSpace();
      if (peek() == ',') {
        at++;
        continue;
      }
      if (peek() != ']') return failHere("',' or ']' expected");
      at++;
      return true;
    }
  }

  // a list: [ {member: number or [numbers ...], ...}, ... ], replacing the default (empty)
  bool readList(int list) {
    const ParamListField& field = PARAM_LISTS[list];
    ParamListResize(out.lists, list, 0);
    at++;
    skipSpace();
    if (peek() == ']') {
      at++;
      return true;
    }
    for (size_t element = 0;; element++) {
      skipSpace();
      if (peek() != '{') return failHere("each element is an object");
      ParamListResize(out.lists, list, element + 1);
      std::vector<bool> given(field.members.size());
      at++;
      skipSpace();
      while (peek() != '}') {
        if (peek() != '"' || !readString()) return failHere("a member's name expected");
        const std::string_view name{scratch.data(), scratch.size()};
        int place = 0;
        size_t member = 0;
        while (member < field.members.size() && name != field.members[member].name) place += field.members[member++].count;
        if (member == field.members.size()) return fail({pathView(), ": not a member of its elements: ", name});
        given[member] = true;
        skipSpace();
        if (peek() != ':') return failHere("':' expected");
        at++;
        const ParamListMember& shape = field.members[member];
        int read = 0;
        if (!readNumbers(list, element, place, shape, read, 0)) return false;
        if (read != shape.count) return fail({pathView(), ": ", shape.name, " holds the wrong count of numbers"});
        skipSpace();
        if (peek() == ',') {
          at++;
          skipSpace();
        } else if (peek() != '}') {
          return failHere("',' or '}' expected");
        }
      }
      at++;
      for (size_t member = 0; member < field.members.size(); member++)
        if (!given[member]) return fail({pathView(), ": an element without its ", field.members[member].name});
      skipSpace();
      if (peek() == ',') {
        at++;
        continue;
      }
      if (peek() != ']') return failHere("',' or ']' expected");
      at++;
      return true;
    }
  }

  // a number, or [numbers or [numbers]], into the element's places from place + read
  bool readNumbers(int list, size_t element, int place, const ParamListMember& shape, int& read, int depth) {
    skipSpace();
    if (peek() != '[') {
      double number = 0;
      if (!readNumber(number)) return false;
      if (read >= shape.count) return fail({pathView(), ": ", shape.name, " holds too many numbers"});
      if (shape.low <= shape.high && !(number >= shape.low && number <= shape.high)) return fail({pathView(), ": ", shape.name, " out of range"});
      ParamListNumber(out.lists, list, element, place + read++) = number;
      return true;
    }
    if (depth > 2) return failHere("nested too deep");
    at++;
    for (;;) {
      if (!readNumbers(list, element, place, shape, read, depth + 1)) return false;
      skipSpace();
      if (peek() == ',') {
        at++;
        continue;
      }
      if (peek() != ']') return failHere("',' or ']' expected");
      at++;
      return true;
    }
  }

  bool readValue(int depth) {
    if (depth > MAX_DEPTH) return failHere("nested too deep");
    skipSpace();
    JsonLeaf leaf;
    switch (peek()) {
    case '{':
      return readObject(depth);
    case '[':
      if (pathView() == "orders") return readOrders(depth);
      for (int list = 0; list < PARAM_LIST_COUNT; list++)
        if (pathView() == PARAM_LISTS[list].path) return readList(list);
      if (const ArrayShape shape = arrayShape(pathView()); shape.length > 0) return readArray(depth, shape);
      if (optionListLength(pathView()) > 0) return readOptionList(depth);
      at++;
      leaf.type = JsonLeaf::Type::Triple;
      for (size_t i = 0; i < 3; i++) {
        skipSpace();
        if (!readNumber(leaf.triple.at(i))) return false;
        skipSpace();
        if (peek() != (i < 2 ? ',' : ']')) return failHere("not a colour [r, g, b]");
        at++;
      }
      break;
    case '"':
      if (!readString()) return false;
      leaf.type = JsonLeaf::Type::Text;
      leaf.text = {scratch.data(), scratch.size()};
      break;
    case 't':
    case 'f':
      leaf.type = JsonLeaf::Type::Boolean;
      leaf.boolean = peek() == 't';
      if (!take(leaf.boolean ? "true" : "false")) return failHere("not a JSON value");
      break;
    case 'n':
      if (!take("null")) return failHere("not a JSON value");
      break;
    default:
      leaf.type = JsonLeaf::Type::Number;
      if (!readNumber(leaf.number)) return false;
      // (an @upTo option given one number: a list of it alone)
      if (optionListLength(pathView()) > 0) return set(leaf) && clearOptionList(pathView(), 1);
    }
    return set(leaf);
  }

  // A host option that is a number or a list of up to N (PlantParams.vdef's @upTo(N)): N, its
  // first number the field at path, the others at path[k] (null where not given); 0 for none.
  static int optionListLength(std::string_view option) {
    int length = 0;
    for (const ParamField& field : PARAM_FIELDS) {
      const std::string_view fieldPath = field.path;
      if (field.scope == ParamScope::Option && fieldPath.size() == option.size() + 3 && fieldPath.starts_with(option) && fieldPath[option.size()] == '[' && IsDigit(fieldPath[option.size() + 1]))
        length = std::max(length, fieldPath[option.size() + 1] - '0' + 1);
    }
    return length;
  }
  // its numbers from the k-th on null
  bool clearOptionList(std::string_view option, int from) {
    for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
      const std::string_view fieldPath = PARAM_FIELDS[i].path;
      if (PARAM_FIELDS[i].scope == ParamScope::Option && fieldPath.size() == option.size() + 3 && fieldPath.starts_with(option) && fieldPath[option.size()] == '[' &&
          fieldPath[option.size() + 1] - '0' >= from)
        SetParam(out.cfg, i, NULL_NUMBER, nullptr);
    }
    return true;
  }
  // [n, ...]: 1 to N numbers, the first at path, the k-th at path[k], those past them null
  bool readOptionList(int depth) {
    const std::vector<char> optionPath = path;
    const std::string_view option(optionPath.data(), optionPath.size());
    const int length = optionListLength(option);
    at++;
    int k = 0;
    for (;; k++) {
      skipSpace();
      if (k >= length) return failHere("too many numbers");
      if (peek() != '-' && !IsDigit(peek())) return failHere("not a number");
      const size_t parentLength = path.size();
      if (k > 0) {
        path.push_back('[');
        path.push_back(static_cast<char>('0' + k));
        path.push_back(']');
      }
      if (!readValue(depth + 1)) return false;
      path.resize(parentLength);
      skipSpace();
      if (peek() == ',') {
        at++;
        continue;
      }
      if (peek() != ']') return failHere("',' or ']' expected");
      at++;
      break;
    }
    return clearOptionList(option, k + 1);
  }

  ParamOverride& orderOverride(int k) {
    if (out.perOrder.size() <= static_cast<size_t>(k)) out.perOrder.resize(static_cast<size_t>(k) + 1);
    out.perOrder[static_cast<size_t>(k)].present = true;
    return out.perOrder[static_cast<size_t>(k)];
  }

  // the packed value of what the JSON gives a field
  bool convert(const ParamField& field, const JsonLeaf& leaf, double& value, Str& text) {
    using Type = JsonLeaf::Type;
    switch (field.kind) {
    case ParamKind::Number:
    case ParamKind::NullableNumber:
      if (leaf.type == Type::Null && field.kind == ParamKind::NullableNumber) {
        value = NULL_NUMBER;
        return true;
      }
      value = leaf.number;
      return leaf.type == Type::Number || failHere(field.kind == ParamKind::NullableNumber ? "not a number or null" : "not a number");
    case ParamKind::Boolean:
      value = leaf.boolean ? 1 : 0;
      return leaf.type == Type::Boolean || failHere("not true or false");
    case ParamKind::NullableBoolean:
      value = leaf.text == "Yes" ? 1 : leaf.text == "No" ? 0
                                                         : -1;
      return (leaf.type == Type::Text && (value >= 0 || leaf.text == "Auto")) || failHere(R"(expected "Auto", "No" or "Yes")");
    case ParamKind::Enum:
      for (int k = 0; k < field.enumCount; k++) {
        if (leaf.type == Type::Text && IsEnumName(field.enumNames[k], leaf.text)) {
          value = k;
          return true;
        }
      }
      return failHere("not one of its values");
    case ParamKind::String:
      return convertColour(field, leaf, value, text);
    }
    return false;
  }

  // an albedo or transmittance: linear [r, g, b], each channel within the field's measured
  // range; kept as the core keeps colours, sRGB "#rrggbb" to the byte
  bool convertColour(const ParamField& field, const JsonLeaf& leaf, double& value, Str& text) {
    static constexpr std::string_view HEX_DIGITS = "0123456789abcdef";
    std::array<char, 7> hex{'#'};
    value = 0;
    if (leaf.type == JsonLeaf::Type::Null) {
      value = NULL_NUMBER;
      text = Str{};
      return true;
    }
    if (leaf.type != JsonLeaf::Type::Triple) return failHere(R"(not linear [r, g, b] reflectance (a colour is an albedo, not sRGB "#rrggbb"))");
    const ParamColourRange* measured = nullptr;
    for (const ParamColourRange& range : PARAM_COLOUR_RANGES) {
      if (range.path != nullptr && std::string_view(range.path) == field.path) measured = &range;
    }
    const double low = measured != nullptr ? measured->low : 0, high = measured != nullptr ? measured->high : 1;
    // a green (green its largest channel) keeps its red and blue within the shares measured
    const double red = leaf.triple.at(0), green = leaf.triple.at(1), blue = leaf.triple.at(2);
    constexpr double SLACK = 1e-9;
    if (measured != nullptr && measured->chroma && green >= red && green >= blue && green > 0 &&
        (red < measured->redLow * green - SLACK || red > measured->redHigh * green + SLACK || blue < measured->blueLow * green - SLACK || blue > measured->blueHigh * green + SLACK))
      return failHere("a green with its red and blue outside the shares of the green measured for this tissue (see its doc)");
    for (size_t channel = 0; channel < 3; channel++) {
      const double linear = leaf.triple.at(channel);
      if (!(linear >= low && linear <= high)) return failHere(low == 0 && high == 1 ? "a channel outside 0 .. 1" : "a channel outside the range measured for this surface (see its doc)");
      const double srgb = linear <= 0.0031308 ? linear * 12.92 : 1.055 * js::Pow(linear, 1 / 2.4) - 0.055;
      const int byte = static_cast<int>(js::Round(js::Min(1, js::Max(0, srgb)) * 255));
      hex.at(1 + 2 * channel) = HEX_DIGITS.at(static_cast<size_t>(byte / 16));
      hex.at(2 + 2 * channel) = HEX_DIGITS.at(static_cast<size_t>(byte % 16));
    }
    text = Str({hex.data(), hex.size()});
    return true;
  }

  bool set(const JsonLeaf& leaf) {
    std::string_view name = pathView();
    if (name == "view" || name.starts_with("view.")) return true; // a page's camera, saved with presets
    int order = -1;
    if (name.starts_with("orders[")) {
      size_t i = 7;
      order = 0;
      while (i < name.size() && IsDigit(name[i]) && order <= MAX_ORDER) order = order * 10 + (name[i++] - '0');
      if (i == 7 || order > MAX_ORDER || name.substr(i, 2) != "].") return failHere("unknown parameter");
      name = name.substr(i + 2);
    }
    int found = -1;
    for (int i = 0; i < PARAMS_FIELD_COUNT && found < 0; i++) {
      const bool inOrders = PARAM_FIELDS[i].scope == ParamScope::Order || PARAM_FIELDS[i].scope == ParamScope::WholePlant;
      if (inOrders == (order >= 0) && name == PARAM_FIELDS[i].path) found = i;
    }
    if (found < 0 && order < 0 && leaf.type == JsonLeaf::Type::Null) {
      const ArrayShape shape = arrayShape(name);
      if (shape.numbers) return setArrayNull(name);
      if (shape.length > 0) return failHere("an array, not null");
    }
    if (found < 0) {
      for (const RemovedField& removed : REMOVED_FIELDS) {
        if (order < 0 && name == removed.path) return failHere(removed.advice);
      }
      if (name.ends_with("Color") || name.ends_with(".color")) return failHere("renamed: a colour is an albedo, ...Albedo for ...Color (albedo for color), as linear [r, g, b] reflectance");
      return failHere("unknown parameter");
    }
    const ParamField& field = PARAM_FIELDS[found];
    if (order > 0 && field.scope == ParamScope::WholePlant) return failHere("read for the whole plant; set it on orders[0]");
    double value = 0;
    Str text;
    if (!convert(field, leaf, value, text)) return false;
    const bool isString = field.kind == ParamKind::String;
    if (order <= 0) return SetParam(out.cfg, found, value, isString && !text.null ? &text : nullptr) || failHere("out of range");
    ParamOverride& orderOverrides = orderOverride(order);
    for (ParamOverride::Set& existing : orderOverrides.sets) {
      if (existing.field == found) {
        existing = {found, value, text};
        return true;
      }
    }
    orderOverrides.sets.push_back({found, value, text});
    return true;
  }
};

} // namespace

bool ReadParamsJson(std::string_view json, PlantParams& out, std::vector<char>& error) {
  ResetParams(out);
  error.clear();
  return JsonParamsReader(json, out, error).read();
}

void PackParams(const PlantParams& plantParams, std::vector<double>& packed) {
  std::vector<const Str*> strings;
  const auto packedValue = [&strings](double value, const Str* text, bool isString) {
    if (!isString) return value;
    if (!text || text->null) return NULL_NUMBER;
    strings.push_back(text);
    return static_cast<double>(strings.size() - 1);
  };
  packed.clear();
  packed.push_back(PARAMS_FIELD_HASH);
  packed.push_back(PARAMS_FIELD_COUNT);
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const Str* text = nullptr;
    const double value = GetParam(plantParams.cfg, i, &text);
    packed.push_back(packedValue(value, text, PARAM_FIELDS[i].kind == ParamKind::String));
  }
  packed.push_back(static_cast<double>(plantParams.perOrder.size()));
  for (const ParamOverride& orderOverride : plantParams.perOrder) {
    if (!orderOverride.present) {
      packed.push_back(-1);
      continue;
    }
    packed.push_back(static_cast<double>(orderOverride.sets.size()));
    for (const ParamOverride::Set& fieldSet : orderOverride.sets) {
      packed.push_back(fieldSet.field);
      packed.push_back(packedValue(fieldSet.numberValue, &fieldSet.stringValue, PARAM_FIELDS[fieldSet.field].kind == ParamKind::String));
    }
  }
  for (int list = 0; list < PARAM_LIST_COUNT; list++) {
    const size_t size = ParamListSize(plantParams.lists, list);
    packed.push_back(static_cast<double>(size));
    for (size_t element = 0; element < size; element++)
      for (int place = 0; place < PARAM_LISTS[list].stride; place++) packed.push_back(ParamListNumber(plantParams.lists, list, element, place));
  }
  packed.push_back(static_cast<double>(strings.size()));
  for (const Str* text : strings) {
    packed.push_back(text->n);
    for (const char c : text->view()) packed.push_back(static_cast<unsigned char>(c));
  }
}

} // namespace verdant
