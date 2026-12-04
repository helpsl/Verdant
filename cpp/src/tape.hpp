// The output as a tape the JavaScript glue (src/verdant-wasm.js) reads back into the API's
// objects: values in order (numbers, strings, arrays, objects, parameter values), and
// typed arrays apart, each a buffer the glue copies out of linear memory once.
//
// The ops (one double each, then their operands):
//   NUL, FALSE, TRUE, UNDEF        null, false, true, undefined
//   NUM v                          a number
//   STR off len                    a string (bytes in the string area)
//   ARR n                          an array of n values
//   OBJ n                          an object: n pairs of a key (STR's operands) and a value
//   NUMS n v...                    an array of n numbers
//   BUF i                          typed array i (bufs[i])
//   CAT n v...                     a string: n values (strings, numbers) joined as
//                                  JavaScript's String() writes them
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "../include/verdant_constants.h"
#include "params.gen.hpp"

namespace verdant {

class Tape {
public:
  enum Op : int { // include/verdant_constants.h vd_tape_op
    NUL = VD_TAPE_OP_NULL,
    FALSE_ = VD_TAPE_OP_FALSE,
    TRUE_ = VD_TAPE_OP_TRUE,
    UNDEF = VD_TAPE_OP_UNDEFINED,
    NUM = VD_TAPE_OP_NUMBER,
    STR = VD_TAPE_OP_STRING,
    ARR = VD_TAPE_OP_ARRAY,
    OBJ = VD_TAPE_OP_OBJECT,
    NUMS = VD_TAPE_OP_NUMBERS,
    BUF = VD_TAPE_OP_BUFFER,
    CAT = VD_TAPE_OP_CAT
  };
  enum BufType : int { // vd_buffer_type
    F32 = VD_BUFFER_TYPE_F32,
    U8 = VD_BUFFER_TYPE_U8,
    U16 = VD_BUFFER_TYPE_U16,
    I16 = VD_BUFFER_TYPE_I16,
    U32 = VD_BUFFER_TYPE_U32,
    I8 = VD_BUFFER_TYPE_I8,
    F64 = VD_BUFFER_TYPE_F64
  };
  struct Buf {
    BufType type;
    std::vector<uint8_t> bytes;
    uint32_t count;
  };
  std::vector<double> ops;
  std::vector<char> chars;
  std::vector<Buf> bufs;

  void nul() { ops.push_back(NUL); }
  void undef() { ops.push_back(UNDEF); }
  void boolean(bool b) { ops.push_back(b ? TRUE_ : FALSE_); }
  void num(double v) { ops.insert(ops.end(), {double(NUM), v}); }
  // a string literal (interned: kept by its address)
  void str(const char* s) {
    ops.push_back(STR);
    strRef(s, std::strlen(s), true);
  }
  void str(const char* s, size_t n) {
    ops.push_back(STR);
    strRef(s, n, false);
  }
  // a string of the n values that follow (str, num), joined
  void cat(size_t n) { ops.insert(ops.end(), {double(CAT), double(n)}); }
  void arr(size_t n) { ops.insert(ops.end(), {double(ARR), double(n)}); }
  void obj(size_t n) { ops.insert(ops.end(), {double(OBJ), double(n)}); }
  // a key (in an object)
  void key(const char* s) { strRef(s, std::strlen(s), true); }
  template <class It>
  void nums(It a, It b) {
    ops.push_back(NUMS);
    ops.push_back(double(b - a));
    for (; a != b; ++a) ops.push_back(double(*a));
  }
  void nums(std::initializer_list<double> v) { nums(v.begin(), v.end()); }
  void vec3(const Vec3& v) { nums({v[0], v[1], v[2]}); }
  // a typed array of count elements of type T
  template <class T>
  void buf(BufType t, const T* p, size_t count) {
    ops.insert(ops.end(), {double(BUF), double(bufs.size())});
    Buf b{t, {}, static_cast<uint32_t>(count)};
    b.bytes.resize(count * sizeof(T));
    if (count) std::memcpy(b.bytes.data(), p, count * sizeof(T));
    bufs.push_back(std::move(b));
  }
  // a typed array taken over (its bytes moved in)
  void bufBytes(BufType t, std::vector<uint8_t>&& bytes, size_t count) {
    ops.insert(ops.end(), {double(BUF), double(bufs.size())});
    bufs.push_back({t, std::move(bytes), static_cast<uint32_t>(count)});
  }
  void f32(const std::vector<double>& v) {
    std::vector<float> f(v.begin(), v.end());
    buf(F32, f.data(), f.size());
  }
  void f32(const std::vector<float>& v) { buf(F32, v.data(), v.size()); }
  // parameter field i of p, as the flat form has it (null where unset; an enum its name)
  void param(const Params& p, int i) {
    const Str* s = nullptr;
    const double v = getParam(p, i, &s);
    switch (kParamFields[i].kind) {
    case ParamKind::num:
      num(v);
      break;
    case ParamKind::numN:
      if (isNull(v))
        nul();
      else
        num(v);
      break;
    case ParamKind::bool_:
      boolean(v == 1);
      break;
    case ParamKind::boolN:
      if (v < 0 || isNull(v))
        nul();
      else
        boolean(v == 1);
      break;
    case ParamKind::str:
      if (s)
        str(s->s, s->n);
      else
        nul();
      break;
    case ParamKind::enum_:
      str(kParamFields[i].enumNames[int(v)]);
      break;
    }
  }
  // an object of the named fields of p
  void params(const Params& p, const char* const* names, size_t n) {
    obj(n);
    for (size_t k = 0; k < n; k++) {
      key(names[k]);
      param(p, paramIndex(names[k]));
    }
  }

private:
  std::map<const char*, size_t> interned_;
  void strRef(const char* s, size_t n, bool literal) {
    // (literals interned by address: keys repeat for every organ)
    size_t off;
    auto it = literal ? interned_.find(s) : interned_.end();
    if (it != interned_.end())
      off = it->second;
    else {
      off = chars.size();
      chars.insert(chars.end(), s, s + n);
      if (literal) interned_[s] = off;
    }
    ops.insert(ops.end(), {double(off), double(n)});
  }
};

} // namespace verdant
