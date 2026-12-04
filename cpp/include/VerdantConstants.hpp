// The constants and enums the core shares with its hosts. The build generates the C, JavaScript
// and TypeScript versions from this file (cpp/tools/GenerateConstants.mjs), so it is the one
// place they are written. Enums need explicit values; the comment above each declaration or
// member becomes its documentation in every language.
#pragma once

#include <cstdint>

namespace verdant {

// An op on the tape. A value is one op and what follows it: Number its number; String its
// offset and length in the characters; Array its element count, then the elements; Object its
// key count, then each key (a String's operands) and value; Numbers a count, then plain
// numbers (a number[]); Buffer a buffer's index; Concat a count of values, joined as
// JavaScript's String() writes them.
enum class TapeOp : uint8_t {
  Null = 0,
  False = 1,
  True = 2,
  Undefined = 3,
  Number = 4,
  String = 5,
  Array = 6,
  Object = 7,
  Numbers = 8,
  Buffer = 9,
  Concat = 10
};

// A tape buffer's element type.
enum class BufferType : uint8_t {
  F32 = 0,
  U8 = 1,
  U16 = 2,
  I16 = 3,
  U32 = 4,
  I8 = 5,
  F64 = 6
};

// Why packed parameters were not read.
enum class DecodeError : uint8_t {
  None = 0,
  // fewer numbers than the layout needs
  Short = 1,
  // packed for another set of parameters (the field hash differs)
  Hash = 2,
  // packed with another number of fields
  Count = 3,
  // a value out of its range
  Value = 4,
  // a per-order override of a field that doesn't exist
  Field = 5
};

// Floats per organ row: a BladeOrganSet's organs, and VerdantFormAxisPlace's rows.
inline constexpr int ORGAN_STRIDE = 44;
// Floats per frond row: a FrondOrganSet's organs.
inline constexpr int FROND_STRIDE = 40;
// Floats per placed frond (VerdantFormCrownPlace).
inline constexpr int CROWN_PLACE_STRIDE = 20;

// An InstanceSet.timeline code's decoded time for code 0: there from before the year.
inline constexpr double TIME_ALWAYS = -2;
// An InstanceSet.timeline code's decoded time for code 255: not decided (never, this year).
inline constexpr double TIME_NEVER = 3;
// A fall or death time that never comes (fruit that never falls).
inline constexpr double YEARS_NEVER = 1e9;

} // namespace verdant
