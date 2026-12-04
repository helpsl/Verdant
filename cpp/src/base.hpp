// The core's foundations, ported from the former src/verdant-core.js section 1 (PRNG,
// hashing, vectors, colours, transport frames). Each function does the same floating-point
// operations in the same order as its JavaScript did, so it returns the same bits.
#pragma once

#include <array>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "jsmath.hpp"

namespace verdant {

// A broken invariant: the core has no recovery from one. std::abort is a trap in the wasm
// module (src/platform/wasm.cpp) and the platform's abort in a native build.
[[noreturn]] inline void trap() { std::abort(); }

// ---------------------------------------------------------------------------------
// PRNG (mulberry32), as `class PRNG`.
//
// The JavaScript keeps its state as a number it adds 0x6D2B79F5 to and never wraps;
// the integer operations take it modulo 2^32. Keeping a double here gives the same
// draws however long a stream runs (past 2^53 the sum rounds, in both).
class PRNG {
 public:
  explicit PRNG(double seed) : s_(js::toUint32(seed)) {
    if (s_ == 0) s_ = 1;
  }
  double next() {
    s_ += 0x6D2B79F5;
    uint32_t t = state32();
    t = static_cast<uint32_t>(js::imul(static_cast<int32_t>(t ^ (t >> 15)), static_cast<int32_t>(t | 1)));
    t ^= t + static_cast<uint32_t>(js::imul(static_cast<int32_t>(t ^ (t >> 7)), static_cast<int32_t>(t | 61)));
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
  }
  double range(double a, double b) { return a + (b - a) * next(); }
  double signed_() { return next() * 2 - 1; }
  double state() const { return s_; }
  void setState(double s) { s_ = s; }  // (the JavaScript's rng.s = ...)

 private:
  uint32_t state32() const {
    // Below 2^53 the double is an exact integer: its low 32 bits are ToUint32.
    if (s_ < 9007199254740992.0) return static_cast<uint32_t>(static_cast<uint64_t>(s_));
    return js::toUint32(s_);
  }
  double s_;
};

// ---------------------------------------------------------------------------------
// hash32(...xs): seeds for independent streams. Each argument is taken as `x >>> 0`.
namespace detail {
inline uint32_t hashStep(uint32_t h, double x) {
  h = static_cast<uint32_t>(js::imul(static_cast<int32_t>(h ^ js::toUint32(x)), 0x01000193));
  h ^= h >> 15;
  h = static_cast<uint32_t>(js::imul(static_cast<int32_t>(h), 0x2c1b3c6d));
  h ^= h >> 12;
  return h;
}
}  // namespace detail

template <typename... Xs>
inline uint32_t hash32(Xs... xs) {
  uint32_t h = 0x811c9dc5;
  ((h = detail::hashStep(h, static_cast<double>(xs))), ...);
  return h ? h : 1;
}
inline uint32_t hash32n(const double* xs, int n) {
  uint32_t h = 0x811c9dc5;
  for (int i = 0; i < n; i++) h = detail::hashStep(h, xs[i]);
  return h ? h : 1;
}

// ---------------------------------------------------------------------------------
// Scalars
inline double clamp(double v, double a, double b) { return js::max(a, js::min(b, v)); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double deg2rad(double d) { return d * js::PI / 180; }

// ---------------------------------------------------------------------------------
// Vectors: the V3 helpers on fixed three-number vectors. (Keyed colours, which the
// JavaScript also passes through V3.add/lerp, get their own type.)
using Vec3 = std::array<double, 3>;
using Mat3 = std::array<double, 9>;  // rows

namespace V3 {
inline Vec3 add(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec3 sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec3 scale(const Vec3& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline Vec3 addS(const Vec3& a, const Vec3& b, double s) {
  return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
}
inline double dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline double len(const Vec3& a) { return js::hypot(a[0], a[1], a[2]); }
inline Vec3 norm(const Vec3& a) {
  const double l = js::hypot(a[0], a[1], a[2]);
  return l > 1e-7 ? Vec3{a[0] / l, a[1] / l, a[2] / l} : Vec3{0, 1, 0};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, double t) {
  return {mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)};
}
inline Vec3 perp(const Vec3& d, const Vec3& t) {
  const double k = dot(d, t);
  return {d[0] - t[0] * k, d[1] - t[1] * k, d[2] - t[2] * k};
}
inline Vec3 rotAxis(const Vec3& v, const Vec3& axis, double ang) {
  const double c = js::cos(ang), s = js::sin(ang), d = dot(axis, v);
  const Vec3 cr = cross(axis, v);
  return {v[0] * c + cr[0] * s + axis[0] * d * (1 - c), v[1] * c + cr[1] * s + axis[1] * d * (1 - c),
          v[2] * c + cr[2] * s + axis[2] * d * (1 - c)};
}
}  // namespace V3

inline Vec3 mulR(const Mat3& R, const Vec3& v) {
  return {R[0] * v[0] + R[1] * v[1] + R[2] * v[2], R[3] * v[0] + R[4] * v[1] + R[5] * v[2],
          R[6] * v[0] + R[7] * v[1] + R[8] * v[2]};
}

// Bishop parallel-transport frames (no Frenet-Serret flips).
inline Vec3 initNormal(const Vec3& d) {
  const Vec3 ref = js::abs(d[1]) < 0.92 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
  return V3::norm(V3::cross(ref, d));
}
inline Vec3 transport(const Vec3& d0, const Vec3& n0, const Vec3& d1) {
  const Vec3 ax = V3::cross(d0, d1);
  const double s = V3::len(ax);
  if (s < 1e-6) return n0;
  const double ang = js::atan2(s, clamp(V3::dot(d0, d1), -1, 1));
  return V3::norm(V3::perp(V3::rotAxis(n0, V3::scale(ax, 1 / s), ang), d1));
}

// ---------------------------------------------------------------------------------
// Colours: linear RGB throughout; parameters are sRGB hex.
inline double srgbLin(double c) { return c <= 0.04045 ? c / 12.92 : js::pow((c + 0.055) / 1.055, 2.4); }
inline Vec3 linRgb(double r, double g, double b) { return {srgbLin(r), srgbLin(g), srgbLin(b)}; }

namespace detail {
// parseInt(s, 16) on two characters: the leading hex digits, NaN if there are none.
inline double parseHex2(std::string_view s) {
  double v = 0;
  int n = 0;
  for (char ch : s) {
    int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
    if (d < 0) break;
    v = v * 16 + d;
    n++;
  }
  return n ? v : js::NaN;
}
}  // namespace detail

// hexRgb('#rrggbb'): an empty string is '#808080'; a length other than six is mid grey.
inline Vec3 hexRgb(std::string_view hex) {
  if (hex.empty()) hex = "#808080";
  // .replace('#', '') drops the first '#' only
  char buf[64];
  size_t n = 0;
  bool dropped = false;
  for (char ch : hex) {
    if (ch == '#' && !dropped) { dropped = true; continue; }
    if (n < sizeof buf) buf[n++] = ch;
  }
  if (n != 6) return linRgb(0.5, 0.5, 0.5);
  const std::string_view h(buf, n);
  return linRgb(detail::parseHex2(h.substr(0, 2)) / 255, detail::parseHex2(h.substr(2, 2)) / 255,
                detail::parseHex2(h.substr(4, 2)) / 255);
}

}  // namespace verdant
