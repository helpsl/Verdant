// The output as a tape the glue (spider-net's verdant-host/VerdantWasm.js) reads back into the API's objects:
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
  struct Buffer {
    BufferType type;
    std::vector<uint8_t> bytes;
    uint32_t count;
  };
  std::vector<double> ops;
  std::vector<char> chars;
  std::vector<Buffer> buffers;

  void op(TapeOp code) { ops.push_back(static_cast<double>(code)); }
  void writeNull() { op(TapeOp::Null); }
  void writeUndefined() { op(TapeOp::Undefined); }
  void writeBoolean(bool value) { op(value ? TapeOp::True : TapeOp::False); }
  void writeNumber(double value) {
    op(TapeOp::Number);
    ops.push_back(value);
  }
  // a string literal (interned: kept by its address)
  void writeString(const char* text) {
    op(TapeOp::String);
    writeStringReference(text, std::strlen(text), true);
  }
  void writeString(const char* text, size_t length) {
    op(TapeOp::String);
    writeStringReference(text, length, false);
  }
  // a string of the count values that follow (strings, numbers), joined
  void writeConcat(size_t count) {
    op(TapeOp::Concat);
    ops.push_back(double(count));
  }
  void writeArray(size_t count) {
    op(TapeOp::Array);
    ops.push_back(double(count));
  }
  void writeObject(size_t count) {
    op(TapeOp::Object);
    ops.push_back(double(count));
  }
  void writeKey(const char* name) { writeStringReference(name, std::strlen(name), true); }
  template <class It>
  void writeNumbers(It first, It last) {
    op(TapeOp::Numbers);
    ops.push_back(double(last - first));
    for (; first != last; ++first) ops.push_back(double(*first));
  }
  void writeNumbers(std::initializer_list<double> values) { writeNumbers(values.begin(), values.end()); }
  void writeVec3(const Vec3& value) { writeNumbers({value[0], value[1], value[2]}); }
  template <class T>
  void writeTypedArray(BufferType type, const T* data, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(buffers.size()));
    Buffer buffer{type, {}, static_cast<uint32_t>(count)};
    buffer.bytes.resize(count * sizeof(T));
    if (count) std::memcpy(buffer.bytes.data(), data, count * sizeof(T));
    buffers.push_back(std::move(buffer));
  }
  // a typed array taken over (its bytes moved in)
  void adoptTypedArray(BufferType type, std::vector<uint8_t>&& bytes, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(buffers.size()));
    buffers.push_back({type, std::move(bytes), static_cast<uint32_t>(count)});
  }
  void writeFloat32Array(const std::vector<double>& values) {
    std::vector<float> floats(values.begin(), values.end());
    writeTypedArray(BufferType::F32, floats.data(), floats.size());
  }
  void writeFloat32Array(const std::vector<float>& values) { writeTypedArray(BufferType::F32, values.data(), values.size()); }
  // parameter field i of p, as the flat form has it (null where unset; an enum its name)
  void writeParam(const Params& settings, int fieldIndex) {
    const Str* text = nullptr;
    const double value = GetParam(settings, fieldIndex, &text);
    switch (PARAM_FIELDS[fieldIndex].kind) {
    case ParamKind::Number:
      writeNumber(value);
      break;
    case ParamKind::NullableNumber:
      if (IsNull(value))
        writeNull();
      else
        writeNumber(value);
      break;
    case ParamKind::Boolean:
      writeBoolean(value == 1);
      break;
    case ParamKind::NullableBoolean:
      if (value < 0 || IsNull(value))
        writeNull();
      else
        writeBoolean(value == 1);
      break;
    case ParamKind::String:
      if (text)
        writeString(text->s, text->n);
      else
        writeNull();
      break;
    case ParamKind::Enum:
      writeString(PARAM_FIELDS[fieldIndex].enumNames[int(value)]);
      break;
    }
  }
  void writeParams(const Params& settings, const char* const* names, size_t count) {
    writeObject(count);
    for (size_t k = 0; k < count; k++) {
      writeKey(names[k]);
      writeParam(settings, ParamIndex(names[k]));
    }
  }

private:
  std::map<const char*, size_t> literalOffsets;
  void writeStringReference(const char* text, size_t length, bool literal) {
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
