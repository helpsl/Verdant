// The core's foundations, ported from the former src/verdant-core.js section 1 (PRNG,
// hashing, vectors, colours, transport frames). Each function does the same floating-point
// operations in the same order as its JavaScript did, so it returns the same bits.
#pragma once

#include <array>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "JsMath.hpp"

namespace verdant {

// A broken invariant: the core has no recovery from one. std::abort is a trap in the wasm
// module (src/platform/Wasm.cpp) and the platform's abort in a native build.
[[noreturn]] inline void Trap() { std::abort(); }

// ---------------------------------------------------------------------------------
// PRNG (mulberry32), as `class PRNG`.
//
// The JavaScript keeps its state as a number it adds 0x6D2B79F5 to and never wraps;
// the integer operations take it modulo 2^32. Keeping a double here gives the same
// draws however long a stream runs (past 2^53 the sum rounds, in both).
class PRNG {
public:
  explicit PRNG(double seed) : streamState(js::ToUint32(seed)) {
    if (streamState == 0) streamState = 1;
  }
  double next() {
    streamState += 0x6D2B79F5;
    uint32_t t = state32();
    t = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(t ^ (t >> 15)), static_cast<int32_t>(t | 1)));
    t ^= t + static_cast<uint32_t>(js::Imul(static_cast<int32_t>(t ^ (t >> 7)), static_cast<int32_t>(t | 61)));
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
  }
  double range(double a, double b) { return a + (b - a) * next(); }
  double nextSigned() { return next() * 2 - 1; }
  double state() const { return streamState; }
  void setState(double s) { streamState = s; } // (the JavaScript's rng.s = ...)

private:
  uint32_t state32() const {
    // Below 2^53 the double is an exact integer: its low 32 bits are ToUint32.
    if (streamState < 9007199254740992.0) return static_cast<uint32_t>(static_cast<uint64_t>(streamState));
    return js::ToUint32(streamState);
  }
  double streamState;
};

// ---------------------------------------------------------------------------------
// hash32(...xs): seeds for independent streams. Each argument is taken as `x >>> 0`.
namespace detail {
inline uint32_t HashStep(uint32_t h, double x) {
  h = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(h ^ js::ToUint32(x)), 0x01000193));
  h ^= h >> 15;
  h = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(h), 0x2c1b3c6d));
  h ^= h >> 12;
  return h;
}
} // namespace detail

template <typename... Xs>
inline uint32_t Hash32(Xs... xs) {
  uint32_t h = 0x811c9dc5;
  ((h = detail::HashStep(h, static_cast<double>(xs))), ...);
  return h ? h : 1;
}

// ---------------------------------------------------------------------------------
// Scalars
inline double Clamp(double v, double a, double b) { return js::Max(a, js::Min(b, v)); }
inline double Mix(double a, double b, double t) { return a + (b - a) * t; }
inline double Deg2rad(double d) { return d * js::PI / 180; }

// ---------------------------------------------------------------------------------
// Vectors: the V3 helpers on fixed three-number vectors. (Keyed colours, which the
// JavaScript also passes through V3.add/lerp, get their own type.)
using Vec3 = std::array<double, 3>;
using Mat3 = std::array<double, 9>; // rows

namespace vector3 {
inline Vec3 Add(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec3 Scale(const Vec3& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline Vec3 AddS(const Vec3& a, const Vec3& b, double s) {
  return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
}
inline double Dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline double Len(const Vec3& a) { return js::Hypot(a[0], a[1], a[2]); }
inline Vec3 Norm(const Vec3& a) {
  const double l = js::Hypot(a[0], a[1], a[2]);
  return l > 1e-7 ? Vec3{a[0] / l, a[1] / l, a[2] / l} : Vec3{0, 1, 0};
}
inline Vec3 Lerp(const Vec3& a, const Vec3& b, double t) {
  return {Mix(a[0], b[0], t), Mix(a[1], b[1], t), Mix(a[2], b[2], t)};
}
inline Vec3 Perp(const Vec3& d, const Vec3& t) {
  const double k = Dot(d, t);
  return {d[0] - t[0] * k, d[1] - t[1] * k, d[2] - t[2] * k};
}
inline Vec3 RotAxis(const Vec3& v, const Vec3& axis, double ang) {
  const double c = js::Cos(ang), s = js::Sin(ang), d = Dot(axis, v);
  const Vec3 cr = Cross(axis, v);
  return {v[0] * c + cr[0] * s + axis[0] * d * (1 - c), v[1] * c + cr[1] * s + axis[1] * d * (1 - c),
          v[2] * c + cr[2] * s + axis[2] * d * (1 - c)};
}
} // namespace vector3

inline Vec3 MulR(const Mat3& rotation, const Vec3& v) {
  return {rotation[0] * v[0] + rotation[1] * v[1] + rotation[2] * v[2], rotation[3] * v[0] + rotation[4] * v[1] + rotation[5] * v[2],
          rotation[6] * v[0] + rotation[7] * v[1] + rotation[8] * v[2]};
}

// Bishop parallel-transport frames (no Frenet-Serret flips).
inline Vec3 InitNormal(const Vec3& d) {
  const Vec3 ref = js::Abs(d[1]) < 0.92 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
  return vector3::Norm(vector3::Cross(ref, d));
}
inline Vec3 Transport(const Vec3& d0, const Vec3& n0, const Vec3& d1) {
  const Vec3 ax = vector3::Cross(d0, d1);
  const double s = vector3::Len(ax);
  if (s < 1e-6) return n0;
  const double ang = js::Atan2(s, Clamp(vector3::Dot(d0, d1), -1, 1));
  return vector3::Norm(vector3::Perp(vector3::RotAxis(n0, vector3::Scale(ax, 1 / s), ang), d1));
}

// ---------------------------------------------------------------------------------
// Colours: linear RGB throughout; parameters are sRGB hex.
inline double SrgbLin(double c) { return c <= 0.04045 ? c / 12.92 : js::Pow((c + 0.055) / 1.055, 2.4); }
inline Vec3 LinRgb(double r, double g, double b) { return {SrgbLin(r), SrgbLin(g), SrgbLin(b)}; }

namespace detail {
// parseInt(s, 16) on two characters: the leading hex digits, NaN if there are none.
inline double ParseHex2(std::string_view s) {
  double v = 0;
  int n = 0;
  for (char ch : s) {
    int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
                                            : ch >= 'A' && ch <= 'F'   ? ch - 'A' + 10
                                                                       : -1;
    if (d < 0) break;
    v = v * 16 + d;
    n++;
  }
  return n ? v : js::NOT_A_NUMBER;
}
} // namespace detail

// hexRgb('#rrggbb'): an empty string is '#808080'; a length other than six is mid grey.
inline Vec3 HexRgb(std::string_view hex) {
  if (hex.empty()) hex = "#808080";
  // .replace('#', '') drops the first '#' only
  char buf[64];
  size_t n = 0;
  bool dropped = false;
  for (char ch : hex) {
    if (ch == '#' && !dropped) {
      dropped = true;
      continue;
    }
    if (n < sizeof buf) buf[n++] = ch;
  }
  if (n != 6) return LinRgb(0.5, 0.5, 0.5);
  const std::string_view h(buf, n);
  return LinRgb(detail::ParseHex2(h.substr(0, 2)) / 255, detail::ParseHex2(h.substr(2, 2)) / 255,
                detail::ParseHex2(h.substr(4, 2)) / 255);
}

} // namespace verdant
