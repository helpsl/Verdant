/* Verdant: the plant generator's C interface.
 *
 * The same functions on every platform, the WebAssembly module (read by src/VerdantWasm.js)
 * and the native libraries, all built by cpp/CMakeLists.txt. Plain C, no platform
 * attributes: which symbols a library exports is the build's business (the module's export
 * list, exports.map, or a .def, each from this file).
 *
 * Inputs are the packed parameters (cpp/build/generated/js/ParamsPack.js packParams: a flat cfg as
 * doubles). Outputs are on a tape: a list of ops (doubles), the characters of its strings
 * and typed buffers, which a host reads back into api/Verdant.d.ts's PlantOutput
 * (src/VerdantWasm.js readTape is the reference reader). The tape belongs to the library
 * and holds the last call's output until the next call that writes one, or VerdantTapeFree.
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

/* ---- memory the host writes inputs into (wasm: the module's linear memory) ---- */
void* VerdantAlloc(uint32_t bytes);
void VerdantFree(void* p);

/* The build version: part of a plant's key; raised whenever the plant a build makes changes. */
int VerdantBuildVersion(void);

/* ---- a plant ---- */
/* Grows the plant of the packed parameters onto the tape. */
enum VerdantDecodeError VerdantGenerate(const double* params, uint32_t n);
/* A twig-cluster pool a library baked (the pool hook's key and bytes) kept for later
 * builds: 1 taken (or already kept), 0 not (bytes of another layout). */
int VerdantAdoptPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
/* The pools kept let go. */
void VerdantClearPools(void);

/* ---- the tape ---- */
const double* VerdantTapeOps(uint32_t* n);
const char* VerdantTapeChars(uint32_t* n);
uint32_t VerdantTapeBufferCount(void);
/* *type is a VerdantBufferType. */
const uint8_t* VerdantTapeBuffer(uint32_t i, uint32_t* type, uint32_t* count);
void VerdantTapeFree(void);

/* ---- a recorded organ set (RecordedOrganSet.form) evaluated at any age ---- */
/* The form's bytes taken: its handle, or 0 (bytes of another build). */
uint32_t VerdantFormLoad(const uint8_t* bytes, uint32_t len);
void VerdantFormFree(uint32_t h);
/* Its mesh at the age fraction x, on the tape as a MeshStream: 1, or 0 for no such form. */
int VerdantFormEvaluate(uint32_t h, double x);
/* Leaves on axes a shader can draw: their BladeOrganSet on the tape, 1; else 0. */
int VerdantFormAxis(uint32_t h);
/* Those living at x, VERDANT_ORGAN_STRIDE floats each: the rows, *n of them (valid until the next call). */
const float* VerdantFormAxisPlace(uint32_t h, double x, uint32_t* n);
/* A crown's fronds a shader can draw: an array of FrondOrganSets on the tape, 1; else 0. */
int VerdantFormCrown(uint32_t h);
/* The fronds of the form's group placed at ageFraction, VERDANT_CROWN_PLACE_STRIDE floats each, or null (valid until the next call). */
const float* VerdantFormCrownPlace(uint32_t form, uint32_t group, double ageFraction);

/* ---- materials ---- */
/* The materials (PlantOutput.materials) of the packed parameters on the tape. */
enum VerdantDecodeError VerdantMaterials(const double* params, uint32_t n);

/* ---- what the host hears while a plant grows ----
 * The WebAssembly module imports these as env.VerdantOnPass and env.VerdantOnClusterPool.
 * A native library calls the functions given here (either may be null; user is passed
 * back). Not in the WebAssembly module. */
typedef void (*VerdantPassCallback)(void* user, const char* name, uint32_t len, double fraction);
typedef void (*VerdantPoolCallback)(void* user, uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
void VerdantSetHooks(VerdantPassCallback onPass, VerdantPoolCallback onPool, void* user);

#ifdef __cplusplus
}
#endif
