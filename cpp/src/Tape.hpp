// The output as a tape the glue (src/VerdantWasm.js) reads back into the API's objects:
// values in order, and typed arrays apart, each a buffer the glue copies out of linear
// memory once. The ops and their operands: TapeOp (include/VerdantConstants.hpp).
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "../include/VerdantConstants.hpp"
#include "Params.hpp"

namespace verdant {

class Tape {
public:
  struct Buf {
    BufferType type;
    std::vector<uint8_t> bytes;
    uint32_t count;
  };
  std::vector<double> ops;
  std::vector<char> chars;
  std::vector<Buf> bufs;

  void op(TapeOp code) { ops.push_back(static_cast<double>(code)); }
  void nul() { op(TapeOp::Null); }
  void undef() { op(TapeOp::Undefined); }
  void boolean(bool value) { op(value ? TapeOp::True : TapeOp::False); }
  void num(double value) {
    op(TapeOp::Number);
    ops.push_back(value);
  }
  // a string literal (interned: kept by its address)
  void str(const char* text) {
    op(TapeOp::String);
    strRef(text, std::strlen(text), true);
  }
  void str(const char* text, size_t length) {
    op(TapeOp::String);
    strRef(text, length, false);
  }
  // a string of the n values that follow (str, num), joined
  void cat(size_t count) {
    op(TapeOp::Concat);
    ops.push_back(double(count));
  }
  void arr(size_t count) {
    op(TapeOp::Array);
    ops.push_back(double(count));
  }
  void obj(size_t count) {
    op(TapeOp::Object);
    ops.push_back(double(count));
  }
  void key(const char* name) { strRef(name, std::strlen(name), true); }
  template <class It>
  void nums(It first, It last) {
    op(TapeOp::Numbers);
    ops.push_back(double(last - first));
    for (; first != last; ++first) ops.push_back(double(*first));
  }
  void nums(std::initializer_list<double> values) { nums(values.begin(), values.end()); }
  void vec3(const Vec3& value) { nums({value[0], value[1], value[2]}); }
  template <class T>
  void buf(BufferType type, const T* data, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(bufs.size()));
    Buf buffer{type, {}, static_cast<uint32_t>(count)};
    buffer.bytes.resize(count * sizeof(T));
    if (count) std::memcpy(buffer.bytes.data(), data, count * sizeof(T));
    bufs.push_back(std::move(buffer));
  }
  // a typed array taken over (its bytes moved in)
  void bufBytes(BufferType type, std::vector<uint8_t>&& bytes, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(bufs.size()));
    bufs.push_back({type, std::move(bytes), static_cast<uint32_t>(count)});
  }
  void f32(const std::vector<double>& values) {
    std::vector<float> floats(values.begin(), values.end());
    buf(BufferType::F32, floats.data(), floats.size());
  }
  void f32(const std::vector<float>& values) { buf(BufferType::F32, values.data(), values.size()); }
  // parameter field i of p, as the flat form has it (null where unset; an enum its name)
  void param(const Params& settings, int fieldIndex) {
    const Str* text = nullptr;
    const double value = GetParam(settings, fieldIndex, &text);
    switch (PARAM_FIELDS[fieldIndex].kind) {
    case ParamKind::Number:
      num(value);
      break;
    case ParamKind::NullableNumber:
      if (IsNull(value))
        nul();
      else
        num(value);
      break;
    case ParamKind::Boolean:
      boolean(value == 1);
      break;
    case ParamKind::NullableBoolean:
      if (value < 0 || IsNull(value))
        nul();
      else
        boolean(value == 1);
      break;
    case ParamKind::String:
      if (text)
        str(text->s, text->n);
      else
        nul();
      break;
    case ParamKind::Enum:
      str(PARAM_FIELDS[fieldIndex].enumNames[int(value)]);
      break;
    }
  }
  void params(const Params& settings, const char* const* names, size_t count) {
    obj(count);
    for (size_t k = 0; k < count; k++) {
      key(names[k]);
      param(settings, ParamIndex(names[k]));
    }
  }

private:
  std::map<const char*, size_t> literalOffsets;
  void strRef(const char* text, size_t length, bool literal) {
    // literals interned by address: keys repeat for every organ
    size_t off = 0;
    auto found = literal ? literalOffsets.find(text) : literalOffsets.end();
    if (found != literalOffsets.end())
      off = found->second;
    else {
      off = chars.size();
      chars.insert(chars.end(), text, text + length);
      if (literal) literalOffsets[text] = off;
    }
    ops.insert(ops.end(), {double(off), double(length)});
  }
};

} // namespace verdant
