/* Verdant: the plant generator's C interface.
 *
 * The same on every platform: the WebAssembly module and the native libraries, all built by cpp/CMakeLists.txt. Plain C with no platform attributes:
 * the build chooses the exports (the module's export list, exports.map or a .def, each
 * from this file).
 *
 * Input: a plant's parameters as JSON (api/PlantParams.vdef documents each; presets/ holds
 * examples), which VerdantParamsFromJson packs into the doubles the other functions take.
 * Output: a block (VerdantOutput.h, from api/PlantOutput.vdef): one run of bytes, its root
 * record the one the call names, everything in it found by offsets from its start, so a host
 * can copy it out whole (VerdantBlock.byteCount bytes) and read it there, or send it on. The
 * library owns the block; it holds the last call's output until the next call that returns
 * one, or VerdantOutputFree.
 *
 * Not thread-safe: one caller at a time per library instance (the page runs one module
 * per worker).
 */
#pragma once

#include <stdint.h>

#include "VerdantConstants.h"
#include "VerdantOutput.h"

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

/* Grows the plant of the packed parameters: a block whose root is a VerdantPlantResult. playback
 * 0 leaves out what growth playback alone needs (GenerateOptions.playback in api/Verdant.d.ts).
 * Null when the parameters were not read, and *error (if error is not null) says why. */
const VerdantBlock* VerdantGenerate(const double* params, uint32_t paramCount, int playback, enum VerdantDecodeError* error);
/* Keeps a twig-cluster pool a library baked (the pool hook's key and bytes) for later
 * builds. Returns 1 if taken or already kept, 0 for bytes of another layout. */
int VerdantAdoptPool(uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount);
/* Drops the kept pools. */
void VerdantClearPools(void);

/* Frees the last call's block. */
void VerdantOutputFree(void);

/* Recorded organ sets (RecordedOrganSet.form), evaluated at any age. */
/* Returns the form's handle, or 0 for bytes of another build. */
uint32_t VerdantFormLoad(const uint8_t* bytes, uint32_t byteCount);
void VerdantFormFree(uint32_t handle);
/* Its mesh at ageFraction: a block whose root is a VerdantMeshStream; null for no such form. */
const VerdantBlock* VerdantFormEvaluate(uint32_t handle, double ageFraction);
/* If its leaves are on axes a shader can draw, a block whose root is their VerdantBladeOrganSet; else null. */
const VerdantBlock* VerdantFormAxis(uint32_t handle);
/* The rows of those leaves living at ageFraction, VERDANT_ORGAN_STRIDE floats each, *count of them. Valid until the next call. */
const float* VerdantFormAxisPlace(uint32_t handle, double ageFraction, uint32_t* count);
/* If it is a crown of fronds a shader can draw, a block whose root is a VerdantCrown (a frond set per group); else null. */
const VerdantBlock* VerdantFormCrown(uint32_t handle);
/* The group's fronds placed at ageFraction, VERDANT_CROWN_PLACE_STRIDE floats each, *count of them, or null for no such form or group. Valid until the next call. */
const float* VerdantFormCrownPlace(uint32_t form, uint32_t group, double ageFraction, uint32_t* count);

/* The materials (PlantOutput.materials) of the packed parameters: a block whose root is a VerdantPlantMaterials. Null as VerdantGenerate's. */
const VerdantBlock* VerdantMaterials(const double* params, uint32_t paramCount, enum VerdantDecodeError* error);
/* The plant's vigor on its site (PlantOutput.site), without growing it: a block whose root is a VerdantSiteVigor. Null as VerdantGenerate's. */
const VerdantBlock* VerdantSite(const double* params, uint32_t paramCount, enum VerdantDecodeError* error);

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
