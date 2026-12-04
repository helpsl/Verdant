// JavaScript's Math, for porting src/verdant-core.js line by line.
//
// The transcendental functions are V8's fdlibm (fdlibm.hpp). The rest follow the
// ECMAScript rules where they differ from <cmath>: Math.round rounds halves up,
// Math.max/min return NaN if any argument is NaN and order -0 below +0, and
// Math.hypot is V8's (scaled by the largest argument, Kahan-summed).
#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#include "fdlibm.hpp"

namespace verdant::js {

using fdlibm::acos;
using fdlibm::asin;
using fdlibm::atan;
using fdlibm::atan2;
using fdlibm::cbrt;
using fdlibm::cos;
using fdlibm::cosh;
using fdlibm::exp;
using fdlibm::expm1;
using fdlibm::log;
using fdlibm::log10;
using fdlibm::log1p;
using fdlibm::log2;
using fdlibm::sin;
using fdlibm::sinh;
using fdlibm::tan;
using fdlibm::tanh;

inline constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
inline constexpr double Infinity = std::numeric_limits<double>::infinity();
inline constexpr double PI = 3.141592653589793;

inline double abs(double x) { return std::fabs(x); }
inline double sqrt(double x) { return std::sqrt(x); }
inline double floor(double x) { return std::floor(x); }
inline double ceil(double x) { return std::ceil(x); }
inline double trunc(double x) { return std::trunc(x); }

// Math.pow: fdlibm's pow, with the two places ECMAScript differs from C's pow.
inline double pow(double x, double y) {
  if (std::isnan(y)) return NaN;                         // pow(1, NaN) is NaN in JS
  if (std::isinf(y) && std::fabs(x) == 1.0) return NaN;  // pow(±1, ±Infinity) is NaN in JS
  return fdlibm::pow(x, y);
}

// Math.round: the nearest integer, halves toward +Infinity; -0 stays -0, and
// (-0.5, -0) rounds to -0.
inline double round(double x) {
  if (!std::isfinite(x) || x == 0) return x;
  if (x > 0 && x < 0.5) return 0.0;
  if (x < 0 && x >= -0.5) return -0.0;
  double r = std::floor(x);
  if (x - r >= 0.5) r += 1.0;
  return r;
}

inline double sign(double x) {
  if (std::isnan(x) || x == 0) return x;
  return x > 0 ? 1.0 : -1.0;
}

// Math.max / Math.min of two numbers.
inline double max(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) return NaN;
  if (a == b) return std::signbit(a) ? b : a;  // max(-0, +0) is +0
  return a > b ? a : b;
}
inline double min(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) return NaN;
  if (a == b) return std::signbit(a) ? a : b;  // min(-0, +0) is -0
  return a < b ? a : b;
}
inline double max(std::initializer_list<double> xs) {
  double m = -Infinity;
  for (double x : xs) m = max(m, x);
  return m;
}
inline double min(std::initializer_list<double> xs) {
  double m = Infinity;
  for (double x : xs) m = min(m, x);
  return m;
}

// Math.hypot as V8 builds it (src/builtins/math.tq).
inline double hypot(std::initializer_list<double> xs) {
  double mx = 0;
  bool nan = false;
  for (double x : xs) {
    if (std::isnan(x)) nan = true;
    else if (std::fabs(x) > mx) mx = std::fabs(x);
  }
  if (mx == Infinity) return Infinity;
  if (nan) return NaN;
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
inline double hypot(double a, double b) { return hypot({a, b}); }
inline double hypot(double a, double b, double c) { return hypot({a, b, c}); }

// `x || d` on a number: d when x is falsy (0, -0 or NaN).
inline double orElse(double x, double d) { return (x == 0 || std::isnan(x)) ? d : x; }

// Math.imul and the >>> 0 / | 0 conversions on values already in int range.
inline int32_t imul(int32_t a, int32_t b) {
  return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// ToInt32 / ToUint32 for any double (what `x | 0` and `x >>> 0` do).
inline uint32_t toUint32(double x) {
  if (!std::isfinite(x)) return 0;
  double t = std::trunc(x);
  t = std::fmod(t, 4294967296.0);
  if (t < 0) t += 4294967296.0;
  return static_cast<uint32_t>(t);
}
inline int32_t toInt32(double x) { return static_cast<int32_t>(toUint32(x)); }

}  // namespace verdant::js
