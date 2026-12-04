// Stands in for V8's src/base/overflowing-math.h: what ieee754.cc uses of it, as V8 has
// them (two's-complement wraparound; division with a defined result for a zero divisor).
#pragma once

#include <cmath>
#include <limits>
#include <type_traits>

namespace v8::base {

template <typename T>
inline T NegateWithWraparound(T a) {
  static_assert(std::is_integral_v<T> && std::is_signed_v<T>);
  return static_cast<T>(std::make_unsigned_t<T>{0} - static_cast<std::make_unsigned_t<T>>(a));
}
template <typename T>
inline T SubWithWraparound(T a, T b) {
  static_assert(std::is_integral_v<T> && std::is_signed_v<T>);
  return static_cast<T>(static_cast<std::make_unsigned_t<T>>(a) - static_cast<std::make_unsigned_t<T>>(b));
}
template <typename T>
inline T Divide(T x, T y) {
  if (y != 0) return x / y;
  if (x == 0 || x != x) return std::numeric_limits<T>::quiet_NaN();
  if ((x >= 0) == (std::signbit(y) == 0)) return std::numeric_limits<T>::infinity();
  return -std::numeric_limits<T>::infinity();
}

}  // namespace v8::base
