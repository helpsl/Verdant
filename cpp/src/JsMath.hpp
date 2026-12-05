// JavaScript's Math, for porting src/verdant-core.js line by line.
//
// The transcendental functions are V8's fdlibm (Fdlibm.hpp). The rest follow the
// ECMAScript rules where they differ from <cmath>: Math.round rounds halves up,
// Math.max/min return NaN if any argument is NaN and order -0 below +0, and
// Math.hypot is V8's (scaled by the largest argument, Kahan-summed).
#pragma once

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#include "Fdlibm.hpp"

namespace verdant::js {

using fdlibm::Acos;
using fdlibm::Asin;
using fdlibm::Atan;
using fdlibm::Atan2;
using fdlibm::Cbrt;
using fdlibm::Cos;
using fdlibm::Cosh;
using fdlibm::Exp;
using fdlibm::Expm1;
using fdlibm::Log;
using fdlibm::Log10;
using fdlibm::Log1p;
using fdlibm::Log2;
using fdlibm::Sin;
using fdlibm::Sinh;
using fdlibm::Tan;
using fdlibm::Tanh;

inline constexpr double NOT_A_NUMBER = std::numeric_limits<double>::quiet_NaN();
inline constexpr double POSITIVE_INFINITY = std::numeric_limits<double>::infinity();
inline constexpr double PI = 3.141592653589793;

inline double Abs(double x) { return std::fabs(x); }
inline double Sqrt(double x) { return std::sqrt(x); }
inline double Floor(double x) { return std::floor(x); }
inline double Ceil(double x) { return std::ceil(x); }
inline double Trunc(double x) { return std::trunc(x); }

// Math.pow: fdlibm's pow, with the two places ECMAScript differs from C's pow.
inline double Pow(double x, double y) {
  if (std::isnan(y)) return NOT_A_NUMBER;                        // pow(1, NaN) is NaN in JS
  if (std::isinf(y) && std::fabs(x) == 1.0) return NOT_A_NUMBER; // pow(±1, ±Infinity) is NaN in JS
  return fdlibm::Pow(x, y);
}

// Math.round: the nearest integer, halves toward +Infinity; -0 stays -0, and
// (-0.5, -0) rounds to -0.
inline double Round(double x) {
  if (!std::isfinite(x) || x == 0) return x;
  if (x > 0 && x < 0.5) return 0.0;
  if (x < 0 && x >= -0.5) return -0.0;
  double r = std::floor(x);
  if (x - r >= 0.5) r += 1.0;
  return r;
}

inline double Sign(double x) {
  if (std::isnan(x) || x == 0) return x;
  return x > 0 ? 1.0 : -1.0;
}

// Math.max / Math.min of two numbers.
inline double Max(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) return NOT_A_NUMBER;
  if (a == b) return std::signbit(a) ? b : a; // max(-0, +0) is +0
  return a > b ? a : b;
}
inline double Min(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) return NOT_A_NUMBER;
  if (a == b) return std::signbit(a) ? a : b; // min(-0, +0) is -0
  return a < b ? a : b;
}
inline double Max(std::initializer_list<double> xs) {
  double m = -POSITIVE_INFINITY;
  for (double x : xs) m = Max(m, x);
  return m;
}
inline double Min(std::initializer_list<double> xs) {
  double m = POSITIVE_INFINITY;
  for (double x : xs) m = Min(m, x);
  return m;
}

// Math.hypot as V8 builds it (src/builtins/math.tq).
inline double Hypot(std::initializer_list<double> xs) {
  double mx = 0;
  bool nan = false;
  for (double x : xs) {
    if (std::isnan(x))
      nan = true;
    else if (std::fabs(x) > mx)
      mx = std::fabs(x);
  }
  if (mx == POSITIVE_INFINITY) return POSITIVE_INFINITY;
  if (nan) return NOT_A_NUMBER;
  if (mx == 0) return 0;
  double sum = 0, comp = 0;
  for (double x : xs) {
    if (std::isnan(x)) continue;
    const double n = std::fabs(x) / mx;
    const double summand = n * n - comp;
    const double pre = sum + summand;
    comp = (pre - sum) - summand;
    sum = pre;
  }
  return std::sqrt(sum) * mx;
}
inline double Hypot(double a, double b) { return Hypot({a, b}); }
inline double Hypot(double a, double b, double c) { return Hypot({a, b, c}); }

// `x || d` on a number: d when x is falsy (0, -0 or NaN).
inline double OrElse(double x, double d) { return (x == 0 || std::isnan(x)) ? d : x; }

// Math.imul and the >>> 0 / | 0 conversions on values already in int range.
inline int32_t Imul(int32_t a, int32_t b) {
  return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// ToInt32 / ToUint32 for any double (what `x | 0` and `x >>> 0` do).
inline uint32_t ToUint32(double x) {
  if (!std::isfinite(x)) return 0;
  double t = std::trunc(x);
  t = std::fmod(t, 4294967296.0);
  if (t < 0) t += 4294967296.0;
  return static_cast<uint32_t>(t);
}
inline int32_t ToInt32(double x) { return static_cast<int32_t>(ToUint32(x)); }

} // namespace verdant::js
