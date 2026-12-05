// The output as a tape the JavaScript glue (src/VerdantWasm.js) reads back into the API's
// objects: values in order (numbers, strings, arrays, objects, parameter values), and
// typed arrays apart, each a buffer the glue copies out of linear memory once.
// The ops and their operands: VerdantTapeOp (include/VerdantConstants.h).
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
  void boolean(bool b) { op(b ? TapeOp::True : TapeOp::False); }
  void num(double v) {
    op(TapeOp::Number);
    ops.push_back(v);
  }
  // a string literal (interned: kept by its address)
  void str(const char* s) {
    op(TapeOp::String);
    strRef(s, std::strlen(s), true);
  }
  void str(const char* s, size_t n) {
    op(TapeOp::String);
    strRef(s, n, false);
  }
  // a string of the n values that follow (str, num), joined
  void cat(size_t n) {
    op(TapeOp::Concat);
    ops.push_back(double(n));
  }
  void arr(size_t n) {
    op(TapeOp::Array);
    ops.push_back(double(n));
  }
  void obj(size_t n) {
    op(TapeOp::Object);
    ops.push_back(double(n));
  }
  // a key (in an object)
  void key(const char* s) { strRef(s, std::strlen(s), true); }
  template <class It>
  void nums(It a, It b) {
    op(TapeOp::Numbers);
    ops.push_back(double(b - a));
    for (; a != b; ++a) ops.push_back(double(*a));
  }
  void nums(std::initializer_list<double> v) { nums(v.begin(), v.end()); }
  void vec3(const Vec3& v) { nums({v[0], v[1], v[2]}); }
  // a typed array of count elements of type T
  template <class T>
  void buf(BufferType t, const T* p, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(bufs.size()));
    Buf b{t, {}, static_cast<uint32_t>(count)};
    b.bytes.resize(count * sizeof(T));
    if (count) std::memcpy(b.bytes.data(), p, count * sizeof(T));
    bufs.push_back(std::move(b));
  }
  // a typed array taken over (its bytes moved in)
  void bufBytes(BufferType t, std::vector<uint8_t>&& bytes, size_t count) {
    op(TapeOp::Buffer);
    ops.push_back(double(bufs.size()));
    bufs.push_back({t, std::move(bytes), static_cast<uint32_t>(count)});
  }
  void f32(const std::vector<double>& v) {
    std::vector<float> f(v.begin(), v.end());
    buf(BufferType::F32, f.data(), f.size());
  }
  void f32(const std::vector<float>& v) { buf(BufferType::F32, v.data(), v.size()); }
  // parameter field i of p, as the flat form has it (null where unset; an enum its name)
  void param(const Params& p, int i) {
    const Str* s = nullptr;
    const double v = GetParam(p, i, &s);
    switch (PARAM_FIELDS[i].kind) {
    case ParamKind::Number:
      num(v);
      break;
    case ParamKind::NullableNumber:
      if (IsNull(v))
        nul();
      else
        num(v);
      break;
    case ParamKind::Boolean:
      boolean(v == 1);
      break;
    case ParamKind::NullableBoolean:
      if (v < 0 || IsNull(v))
        nul();
      else
        boolean(v == 1);
      break;
    case ParamKind::String:
      if (s)
        str(s->s, s->n);
      else
        nul();
      break;
    case ParamKind::Enum:
      str(PARAM_FIELDS[i].enumNames[int(v)]);
      break;
    }
  }
  // an object of the named fields of p
  void params(const Params& p, const char* const* names, size_t n) {
    obj(n);
    for (size_t k = 0; k < n; k++) {
      key(names[k]);
      param(p, ParamIndex(names[k]));
    }
  }

private:
  std::map<const char*, size_t> literalOffsets;
  void strRef(const char* s, size_t n, bool literal) {
    // (literals interned by address: keys repeat for every organ)
    size_t off;
    auto it = literal ? literalOffsets.find(s) : literalOffsets.end();
    if (it != literalOffsets.end())
      off = it->second;
    else {
      off = chars.size();
      chars.insert(chars.end(), s, s + n);
      if (literal) literalOffsets[s] = off;
    }
    ops.insert(ops.end(), {double(off), double(n)});
  }
};

} // namespace verdant
