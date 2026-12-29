// PRNG, hashing, vectors, colours and transport frames. The floating-point operations and
// their order are fixed: reordering one changes the plant's bits (test/golden.txt).
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "JsMath.hpp"

namespace verdant {

// A broken invariant: the core has no recovery from one. A trap in the wasm module, the
// platform's abort in a native build.
[[noreturn]] inline void Trap() { std::abort(); }

// mulberry32. The state is a double that is never wrapped; the integer steps take it modulo
// 2^32. Past 2^53 the sum rounds, and the draws must round with it.
class PRNG {
public:
  explicit PRNG(double seed) : streamState(js::ToUint32(seed)) {
    if (streamState == 0) streamState = 1;
  }
  double next() {
    streamState += 0x6D2B79F5;
    uint32_t bits = state32();
    bits = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(bits ^ (bits >> 15)), static_cast<int32_t>(bits | 1)));
    bits ^= bits + static_cast<uint32_t>(js::Imul(static_cast<int32_t>(bits ^ (bits >> 7)), static_cast<int32_t>(bits | 61)));
    return static_cast<double>(bits ^ (bits >> 14)) / 4294967296.0;
  }
  double range(double low, double high) { return low + (high - low) * next(); }
  double nextSigned() { return next() * 2 - 1; }
  double state() const { return streamState; }
  void setState(double savedState) { streamState = savedState; }

private:
  uint32_t state32() const {
    // Below 2^53 the double is an exact integer: its low 32 bits are ToUint32.
    if (streamState < 9007199254740992.0) return static_cast<uint32_t>(static_cast<uint64_t>(streamState));
    return js::ToUint32(streamState);
  }
  double streamState;
};

// Seeds for independent streams. Each argument is taken modulo 2^32.
namespace detail {
inline uint32_t HashStep(uint32_t hash, double value) {
  hash = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(hash ^ js::ToUint32(value)), 0x01000193));
  hash ^= hash >> 15;
  hash = static_cast<uint32_t>(js::Imul(static_cast<int32_t>(hash), 0x2c1b3c6d));
  hash ^= hash >> 12;
  return hash;
}
} // namespace detail

template <typename... Xs>
inline uint32_t Hash32(Xs... values) {
  uint32_t hash = 0x811c9dc5;
  ((hash = detail::HashStep(hash, static_cast<double>(values))), ...);
  return hash ? hash : 1;
}

inline double Clamp(double value, double low, double high) { return js::Max(low, js::Min(high, value)); }
inline double Mix(double a, double b, double t) { return a + (b - a) * t; }
inline double SmoothStep(double low, double high, double value) {
  const double t = Clamp((value - low) / (high - low), 0, 1);
  return t * t * (3 - 2 * t);
}
inline double DegreesToRadians(double degrees) { return degrees * js::PI / 180; }

using Vec3 = std::array<double, 3>;
using Mat3 = std::array<double, 9>; // row-major

// whether two arrays hold the same bits (0 and -0 differ, a NaN matches itself)
template <size_t N>
bool SameBits(const std::array<double, N>& a, const std::array<double, N>& b) {
  for (size_t i = 0; i < N; i++)
    if (std::bit_cast<uint64_t>(a[i]) != std::bit_cast<uint64_t>(b[i])) return false;
  return true;
}

namespace vector3 {
inline Vec3 Add(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec3 Scale(const Vec3& a, double factor) { return {a[0] * factor, a[1] * factor, a[2] * factor}; }
inline Vec3 AddScaled(const Vec3& a, const Vec3& b, double factor) {
  return {a[0] + b[0] * factor, a[1] + b[1] * factor, a[2] + b[2] * factor};
}
inline double Dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline double Len(const Vec3& a) { return js::Hypot(a[0], a[1], a[2]); }
inline Vec3 Norm(const Vec3& a) {
  const double length = js::Hypot(a[0], a[1], a[2]);
  return length > 1e-7 ? Vec3{a[0] / length, a[1] / length, a[2] / length} : Vec3{0, 1, 0};
}
inline Vec3 Lerp(const Vec3& a, const Vec3& b, double t) {
  return {Mix(a[0], b[0], t), Mix(a[1], b[1], t), Mix(a[2], b[2], t)};
}
inline Vec3 Perp(const Vec3& vector, const Vec3& tangent) {
  const double projection = Dot(vector, tangent);
  return {vector[0] - tangent[0] * projection, vector[1] - tangent[1] * projection, vector[2] - tangent[2] * projection};
}
inline Vec3 RotAxis(const Vec3& vector, const Vec3& axis, double angle) {
  const double cosine = js::Cos(angle), sine = js::Sin(angle), axialPart = Dot(axis, vector);
  const Vec3 crossed = Cross(axis, vector);
  return {vector[0] * cosine + crossed[0] * sine + axis[0] * axialPart * (1 - cosine), vector[1] * cosine + crossed[1] * sine + axis[1] * axialPart * (1 - cosine),
          vector[2] * cosine + crossed[2] * sine + axis[2] * axialPart * (1 - cosine)};
}
// a unit vector turned toward another (unit) by a share of the angle between them; turned
// either way about a square axis when they are opposite
inline Vec3 TurnedToward(const Vec3& from, const Vec3& toward, double share) {
  Vec3 pivot = Cross(from, toward);
  if (!(Len(pivot) > 1e-9)) {
    if (Dot(from, toward) > 0) return from;
    pivot = Cross(from, js::Abs(from[0]) < 0.9 ? Vec3{1, 0, 0} : Vec3{0, 0, 1});
  }
  const double angle = js::Atan2(Len(Cross(from, toward)), Dot(from, toward));
  return Norm(RotAxis(from, Norm(pivot), angle * share));
}
} // namespace vector3

inline Vec3 ApplyRotation(const Mat3& rotation, const Vec3& vector) {
  return {rotation[0] * vector[0] + rotation[1] * vector[1] + rotation[2] * vector[2], rotation[3] * vector[0] + rotation[4] * vector[1] + rotation[5] * vector[2],
          rotation[6] * vector[0] + rotation[7] * vector[1] + rotation[8] * vector[2]};
}

// Bishop parallel-transport frames (no Frenet-Serret flips).
inline Vec3 InitialNormal(const Vec3& tangent) {
  const Vec3 referenceAxis = js::Abs(tangent[1]) < 0.92 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
  return vector3::Norm(vector3::Cross(referenceAxis, tangent));
}
inline Vec3 Transport(const Vec3& fromTangent, const Vec3& fromNormal, const Vec3& toTangent) {
  const Vec3 axis = vector3::Cross(fromTangent, toTangent);
  const double sine = vector3::Len(axis);
  if (sine < 1e-6) return fromNormal;
  const double angle = js::Atan2(sine, Clamp(vector3::Dot(fromTangent, toTangent), -1, 1));
  return vector3::Norm(vector3::Perp(vector3::RotAxis(fromNormal, vector3::Scale(axis, 1 / sine), angle), toTangent));
}

// Colours are linear RGB throughout; parameters arrive as albedo, kept as sRGB hex.
inline double SrgbLin(double channel) { return channel <= 0.04045 ? channel / 12.92 : js::Pow((channel + 0.055) / 1.055, 2.4); }
inline Vec3 LinRgb(double r, double g, double b) { return {SrgbLin(r), SrgbLin(g), SrgbLin(b)}; }

namespace detail {
// The value of the leading hex digits, as parseInt(s, 16): NaN if there are none.
inline double ParseHex2(std::string_view digits) {
  double value = 0;
  int digitCount = 0;
  for (const char character : digits) {
    const int digit = character >= '0' && character <= '9' ? character - '0' : character >= 'a' && character <= 'f' ? character - 'a' + 10
                                                                           : character >= 'A' && character <= 'F'   ? character - 'A' + 10
                                                                                                                    : -1;
    if (digit < 0) break;
    value = value * 16 + digit;
    digitCount++;
  }
  return digitCount ? value : js::NOT_A_NUMBER;
}
} // namespace detail

// '#rrggbb'. Only the first '#' is dropped; any length but six digits is mid grey.
inline Vec3 HexRgb(std::string_view hex) {
  if (hex.empty()) hex = "#808080";
  char digitBuffer[64];
  size_t length = 0;
  bool dropped = false;
  for (const char character : hex) {
    if (character == '#' && !dropped) {
      dropped = true;
      continue;
    }
    if (length < sizeof digitBuffer) digitBuffer[length++] = character;
  }
  if (length != 6) return LinRgb(0.5, 0.5, 0.5);
  const std::string_view digits(digitBuffer, length);
  return LinRgb(detail::ParseHex2(digits.substr(0, 2)) / 255, detail::ParseHex2(digits.substr(2, 2)) / 255,
                detail::ParseHex2(digits.substr(4, 2)) / 255);
}

} // namespace verdant
