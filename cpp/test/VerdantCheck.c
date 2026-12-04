/* verdant-check params.bin: grows the plant of the packed parameters (raw little-endian
 * doubles, as test/Native.mjs writes them) with a native library and prints hashes of what
 * it gave: the plant's tape, its materials' tape, and each recorded organ set's form
 * evaluated at three ages. test/Native.mjs computes the same hashes from the WebAssembly
 * module and compares. Written in C: it also checks include/Verdant.h is plain C. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Verdant.h"

static uint64_t fnv(uint64_t h, const void* p, size_t n) {
  const uint8_t* b = (const uint8_t*)p;
  for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
  return h;
}
static size_t bufferElementSize(uint32_t type) {
  switch (type) {
  case VD_BUFFER_TYPE_U8:
  case VD_BUFFER_TYPE_I8:
    return 1;
  case VD_BUFFER_TYPE_U16:
  case VD_BUFFER_TYPE_I16:
    return 2;
  case VD_BUFFER_TYPE_F32:
  case VD_BUFFER_TYPE_U32:
    return 4;
  case VD_BUFFER_TYPE_F64:
    return 8;
  default:
    return 0;
  }
}

static uint64_t tapeHash(void) {
  uint64_t h = 0xcbf29ce484222325ull;
  uint32_t n, type, count;
  const double* ops = vd_tape_ops(&n);
  h = fnv(h, &n, 4);
  h = fnv(h, ops, (size_t)n * 8);
  const char* chars = vd_tape_chars(&n);
  h = fnv(h, &n, 4);
  h = fnv(h, chars, n);
  const uint32_t nb = vd_tape_bufs();
  for (uint32_t i = 0; i < nb; i++) {
    const uint8_t* b = vd_tape_buf(i, &type, &count);
    h = fnv(h, &type, 4);
    h = fnv(h, &count, 4);
    h = fnv(h, b, bufferElementSize(type) * count);
  }
  return h;
}

static void pass(void* user, const char* name, uint32_t len, double f) {
  (void)name;
  (void)len;
  (void)f;
  (*(int*)user)++;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "verdant-check params.bin\n");
    return 2;
  }
  FILE* f = fopen(argv[1], "rb");
  if (!f) {
    fprintf(stderr, "can't read %s\n", argv[1]);
    return 2;
  }
  fseek(f, 0, SEEK_END);
  const long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  double* params = (double*)malloc((size_t)size + 8);
  const uint32_t n = (uint32_t)(fread(params, 1, (size_t)size, f) / 8);
  fclose(f);

  int passes = 0;
  vd_set_hooks(pass, NULL, &passes);
  const int e = vd_generate(params, n);
  if (e != VD_DECODE_ERROR_NONE) {
    printf("error %d\n", e);
    return 1;
  }
  printf("build %d\n", vd_build_version());
  printf("plant %016llx\n", (unsigned long long)tapeHash());

  /* the recorded organ sets' forms: the tape's u8 buffers that start 'form' */
  uint32_t nb = vd_tape_bufs(), type, count, nf = 0;
  uint8_t** forms = (uint8_t**)calloc(nb ? nb : 1, sizeof(uint8_t*));
  uint32_t* lens = (uint32_t*)calloc(nb ? nb : 1, sizeof(uint32_t));
  for (uint32_t i = 0; i < nb; i++) {
    const uint8_t* b = vd_tape_buf(i, &type, &count);
    if (type == VD_BUFFER_TYPE_U8 && count >= 4 && memcmp(b, "form", 4) == 0) {
      forms[nf] = (uint8_t*)malloc(count);
      memcpy(forms[nf], b, count);
      lens[nf++] = count;
    }
  }
  for (uint32_t i = 0; i < nf; i++) {
    const uint32_t h = vd_form_load(forms[i], lens[i]);
    if (!h) {
      printf("form %u unread\n", i);
      return 1;
    }
    const double xs[3] = {0.25, 0.5, 1};
    for (int k = 0; k < 3; k++) {
      vd_form_eval(h, xs[k]);
      printf("form %u %g %016llx\n", i, xs[k], (unsigned long long)tapeHash());
    }
    vd_form_free(h);
    free(forms[i]);
  }
  if (vd_materials(params, n) != VD_DECODE_ERROR_NONE) {
    printf("materials error\n");
    return 1;
  }
  printf("materials %016llx\n", (unsigned long long)tapeHash());
  printf("passes %d\n", passes);
  vd_tape_free();
  free(forms);
  free(lens);
  free(params);
  return 0;
}
