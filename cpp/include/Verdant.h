/* Verdant: the plant generator's C interface.
 *
 * The same on every platform: the WebAssembly module and the native libraries, all built by cpp/CMakeLists.txt. Plain C with no platform attributes:
 * the build chooses the exports (the module's export list, exports.map or a .def, each
 * from this file).
 *
 * Input: a plant's parameters as JSON (api/PlantParams.d.ts documents each; presets/ holds
 * examples), which VerdantParamsFromJson packs into the doubles the other functions take.
 * Output: a tape of ops (doubles), the characters of its strings, and typed buffers, which
 * a host reads back into api/Verdant.d.ts's PlantOutput (VerdantTapeOp in
 * VerdantConstants.h says how). The library owns the tape; it holds the last call's output
 * until the next call that writes one, or VerdantTapeFree.
 *
 * Not thread-safe: one caller at a time per library instance (the page runs one module
 * per worker).
 */
#pragma once

#include <stdint.h>

#include "VerdantConstants.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Memory the host writes inputs into (in wasm, the module's linear memory). */
void* VerdantAlloc(uint32_t bytes);
void VerdantFree(void* memory);

/* Part of a plant's key; raised whenever the plant a build makes changes. */
int VerdantBuildVersion(void);

/* Packs parameters written as JSON (UTF-8, length bytes): an object holding what differs
 * from the defaults, each parameter under its documented name, as nested objects
 * ({"leaf": {"sizeM": 0.2}}), dotted paths ({"orders[1].leaf.sizeM": 0.2}) or a mix. orders
 * may be an array of objects and nulls. An enum is its value's name ("Sympodial"), a colour
 * sRGB "#rrggbb" or linear [r, g, b], a yes/no/automatic choice "Yes", "No" or "Auto", and
 * null a number left automatic. A host's options stand beside them: "organsAsMesh" (true:
 * leaves and other organs also come as one mesh, for an exporter) and "bladeLod". Members
 * of "view" (a page's camera, in presets) are skipped.
 * Returns the packed parameters, *count doubles, the library's until the next call; or
 * null, when VerdantParamsError says which parameter was not read and why. */
const double* VerdantParamsFromJson(const char* json, uint32_t length, uint32_t* count);
/* The last VerdantParamsFromJson's error: *length characters, not zero-terminated. */
const char* VerdantParamsError(uint32_t* length);

/* Grows the plant of the packed parameters onto the tape. Returns VerdantDecodeErrorNone,
 * or why the parameters were not read (the tape is then empty). */
enum VerdantDecodeError VerdantGenerate(const double* params, uint32_t paramCount);
/* Keeps a twig-cluster pool a library baked (the pool hook's key and bytes) for later
 * builds. Returns 1 if taken or already kept, 0 for bytes of another layout. */
int VerdantAdoptPool(uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount);
/* Drops the kept pools. */
void VerdantClearPools(void);

/* The tape. */
const double* VerdantTapeOps(uint32_t* count);
const char* VerdantTapeChars(uint32_t* count);
uint32_t VerdantTapeBufferCount(void);
/* *type is a VerdantBufferType. */
const uint8_t* VerdantTapeBuffer(uint32_t i, uint32_t* type, uint32_t* count);
void VerdantTapeFree(void);

/* Recorded organ sets (RecordedOrganSet.form), evaluated at any age. */
/* Returns the form's handle, or 0 for bytes of another build. */
uint32_t VerdantFormLoad(const uint8_t* bytes, uint32_t byteCount);
void VerdantFormFree(uint32_t handle);
/* Writes its mesh at ageFraction to the tape as a MeshStream. Returns 1, or 0 for no such form. */
int VerdantFormEvaluate(uint32_t handle, double ageFraction);
/* If its leaves are on axes a shader can draw, writes their BladeOrganSet to the tape and returns 1; else 0. */
int VerdantFormAxis(uint32_t handle);
/* The rows of those leaves living at ageFraction, VERDANT_ORGAN_STRIDE floats each, *count of them. Valid until the next call. */
const float* VerdantFormAxisPlace(uint32_t handle, double ageFraction, uint32_t* count);
/* If it is a crown of fronds a shader can draw, writes an array of FrondOrganSets (one per group) to the tape and returns 1; else 0. */
int VerdantFormCrown(uint32_t handle);
/* The group's fronds placed at ageFraction, VERDANT_CROWN_PLACE_STRIDE floats each, *count of them, or null for no such form or group. Valid until the next call. */
const float* VerdantFormCrownPlace(uint32_t form, uint32_t group, double ageFraction, uint32_t* count);

/* Writes the materials (PlantOutput.materials) of the packed parameters to the tape. Returns as VerdantGenerate. */
enum VerdantDecodeError VerdantMaterials(const double* params, uint32_t paramCount);
/* Writes the plant's vigor on its site (PlantOutput.site) to the tape, without growing it. Returns as VerdantGenerate. */
enum VerdantDecodeError VerdantSite(const double* params, uint32_t paramCount);

/* What the host hears while a plant grows: each pass as it starts (its name and the build's
 * fraction done), and each twig-cluster pool baked (for VerdantAdoptPool). A native library
 * calls the functions given here; either may be null, and user is passed back. Not in the
 * WebAssembly module, which imports them as env.VerdantOnPass and env.VerdantOnClusterPool. */
typedef void (*VerdantPassCallback)(void* user, const char* name, uint32_t nameLength, double fraction);
typedef void (*VerdantPoolCallback)(void* user, uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount);
void VerdantSetHooks(VerdantPassCallback onPass, VerdantPoolCallback onPool, void* user);

#ifdef __cplusplus
}
#endif
