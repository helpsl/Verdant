/* Verdant: the plant generator's C interface.
 *
 * The same functions on every platform: the WebAssembly module (cpp/build.sh; read by
 * src/verdant-wasm.js) and the native libraries (cpp/CMakeLists.txt). Plain C, no
 * platform attributes: which symbols a library exports is the build's business
 * (cpp/build.sh's export list, cpp/exports.map and the .def CMake writes from this file).
 *
 * Inputs are the packed parameters (cpp/js/params-pack.js packParams: a flat cfg as
 * doubles). Outputs are on a tape: a list of ops (doubles), the characters of its strings
 * and typed buffers, which a host reads back into api/verdant.d.ts's PlantOutput
 * (src/verdant-wasm.js readTape is the reference reader). The tape belongs to the library
 * and holds the last call's output until the next call that writes one, or vd_tape_free.
 *
 * Not thread-safe: one caller at a time per library instance (the page runs one module
 * per worker).
 */
#ifndef VERDANT_H
#define VERDANT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- memory the host writes inputs into (wasm: the module's linear memory) ---- */
void* vd_alloc(uint32_t bytes);
void vd_free(void* p);

/* The build version: part of a plant's key; raised whenever the plant a build makes changes. */
int vd_build_version(void);

/* ---- a plant ---- */
/* Grows the plant of the packed parameters onto the tape: 0, or the parameters' decode error. */
int vd_generate(const double* params, uint32_t n);
/* A twig-cluster pool a library baked (the pool hook's key and bytes) kept for later
 * builds: 1 taken (or already kept), 0 not (bytes of another layout). */
int vd_adopt_pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
/* The pools kept let go. */
void vd_clear_pools(void);

/* ---- the tape ---- */
const double* vd_tape_ops(uint32_t* n);
const char* vd_tape_chars(uint32_t* n);
uint32_t vd_tape_bufs(void);
/* Buffer i: its bytes, its type (0 f32, 1 u8, 2 u16, 3 i16, 4 u32, 5 i8, 6 f64) and element count. */
const uint8_t* vd_tape_buf(uint32_t i, uint32_t* type, uint32_t* count);
void vd_tape_free(void);

/* ---- a recorded organ set (RecordedOrganSet.form) evaluated at any age ---- */
/* The form's bytes taken: its handle, or 0 (bytes of another build). */
uint32_t vd_form_load(const uint8_t* bytes, uint32_t len);
void vd_form_free(uint32_t h);
/* Its mesh at the age fraction x, on the tape as a MeshStream: 1, or 0 for no such form. */
int vd_form_eval(uint32_t h, double x);
/* Leaves on axes a shader can draw: their BladeOrganSet on the tape, 1; else 0. */
int vd_form_axis(uint32_t h);
/* Those living at x, 44 floats each: the rows, *n of them (valid until the next call). */
const float* vd_form_axis_place(uint32_t h, double x, uint32_t* n);
/* A crown's fronds a shader can draw: an array of FrondOrganSets on the tape, 1; else 0. */
int vd_form_crown(uint32_t h);
/* Group g's fronds placed at x, 20 floats each, or null (valid until the next call). */
const float* vd_form_crown_place(uint32_t h, uint32_t g, double x);

/* ---- materials ---- */
/* The materials (PlantOutput.materials) of the packed parameters on the tape: 0, or the decode error. */
int vd_materials(const double* params, uint32_t n);

/* ---- what the host hears while a plant grows ----
 * The WebAssembly module imports these as env.vd_on_pass and env.vd_on_cluster_pool.
 * A native library calls the functions given here (either may be null; user is passed
 * back). Not in the WebAssembly module. */
typedef void (*vd_pass_fn)(void* user, const char* name, uint32_t len, double fraction);
typedef void (*vd_pool_fn)(void* user, uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
void vd_set_hooks(vd_pass_fn onPass, vd_pool_fn onPool, void* user);

#ifdef __cplusplus
}
#endif

#endif /* VERDANT_H */
