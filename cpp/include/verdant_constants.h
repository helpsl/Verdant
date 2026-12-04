/* Verdant: the constants and enums shared by the core and its hosts.
 *
 * The one place these values are written. The core uses them (C++), and
 * cpp/tools/gen_constants.mjs reads this file to make the JavaScript and TypeScript
 * (cpp/js/verdant-constants.js, api/verdant-constants.d.ts): edit here, then run
 * `cmake --build --preset native --target constants` (or node cpp/tools/gen_constants.mjs).
 *
 * Plain C, and kept to what the generator reads: enums with explicit values, and
 * `static VD_CONST double` / `static VD_CONST int` constants, each with a comment above it
 * that becomes its documentation. VD_CONST is constexpr in C++, so the core can build
 * other constants from them.
 */
#pragma once

#ifdef __cplusplus
#define VD_CONST constexpr
#else
#define VD_CONST const
#endif

/* ---- the tape (verdant.h): how a host reads the core's output ---- */

/* An op on the tape. A value is one op and what follows it: NUMBER its number; STRING its
 * offset and length in the characters; ARRAY its element count, then the elements; OBJECT
 * its key count, then each key (a STRING op) and value; NUMBERS a count, then plain
 * numbers (a number[]); BUFFER a buffer's index; CAT a count of STRING ops to join. */
enum vd_tape_op {
  VD_TAPE_OP_NULL = 0,
  VD_TAPE_OP_FALSE = 1,
  VD_TAPE_OP_TRUE = 2,
  VD_TAPE_OP_UNDEFINED = 3,
  VD_TAPE_OP_NUMBER = 4,
  VD_TAPE_OP_STRING = 5,
  VD_TAPE_OP_ARRAY = 6,
  VD_TAPE_OP_OBJECT = 7,
  VD_TAPE_OP_NUMBERS = 8,
  VD_TAPE_OP_BUFFER = 9,
  VD_TAPE_OP_CAT = 10
};

/* A tape buffer's element type (vd_tape_buf). */
enum vd_buffer_type {
  VD_BUFFER_TYPE_F32 = 0,
  VD_BUFFER_TYPE_U8 = 1,
  VD_BUFFER_TYPE_U16 = 2,
  VD_BUFFER_TYPE_I16 = 3,
  VD_BUFFER_TYPE_U32 = 4,
  VD_BUFFER_TYPE_I8 = 5,
  VD_BUFFER_TYPE_F64 = 6
};

/* What vd_generate and vd_materials return: OK, or why the packed parameters were not read. */
enum vd_decode_error {
  VD_DECODE_ERROR_OK = 0,
  /* fewer numbers than the layout needs */
  VD_DECODE_ERROR_SHORT = 1,
  /* packed for another set of parameters (the field hash differs) */
  VD_DECODE_ERROR_HASH = 2,
  /* packed with another number of fields */
  VD_DECODE_ERROR_COUNT = 3,
  /* a value out of its range */
  VD_DECODE_ERROR_VALUE = 4,
  /* a per-order override of a field that doesn't exist */
  VD_DECODE_ERROR_FIELD = 5
};

/* ---- sizes ---- */

/* Floats per organ row: a BladeOrganSet's organs, and vd_form_axis_place's rows. */
static VD_CONST int VD_ORGAN_STRIDE = 44;
/* Floats per frond row: a FrondOrganSet's organs. */
static VD_CONST int VD_FROND_STRIDE = 40;
/* Floats per placed frond (vd_form_crown_place). */
static VD_CONST int VD_CROWN_PLACE_STRIDE = 20;

/* ---- times ---- */

/* An InstanceSet.timeline code's decoded time for code 0: there from before the year. */
static VD_CONST double VD_TIME_ALWAYS = -2;
/* An InstanceSet.timeline code's decoded time for code 255: not decided (never, this year). */
static VD_CONST double VD_TIME_NEVER = 3;
/* A fall or death time that never comes (fruit that never falls). */
static VD_CONST double VD_YEARS_NEVER = 1e9;
