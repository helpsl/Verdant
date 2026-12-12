/* verdant-check [--golden FILE | --record FILE] PRESET.json ...
 *
 * Grows each preset (presets/<name>.json: its "params" member, read by
 * VerdantParamsFromJson) and prints a line of hashes of what the library gave:
 *
 *   <name> plant=<hash> forms=<hash> materials=<hash> site=<hash>
 *
 * plant is the plant's tape; forms every recorded organ set's form evaluated at several ages,
 * with its leaves' and fronds' placements; materials and site those tapes. With a
 * twig-cluster pool baked, it also checks that a library given the pool back grows the same
 * plant without baking again.
 *
 * --golden FILE compares each line with the one recorded in FILE (test/golden.txt) and
 * fails on a difference: every platform's build, the WebAssembly one included, must give
 * the recorded hashes. --record FILE writes the lines there instead, keeping the lines of
 * presets not named: for a deliberate change to the plants.
 *
 * Written in C: it also checks include/Verdant.h is plain C. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Verdant.h"

#define FNV_OFFSET 0xcbf29ce484222325ull
#define LINE_LENGTH 256

static uint64_t fnv(uint64_t h, const void* p, size_t n) {
  const uint8_t* b = (const uint8_t*)p;
  for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
  return h;
}
static size_t bufferElementSize(uint32_t type) {
  switch (type) {
  case VerdantBufferTypeU8:
  case VerdantBufferTypeI8:
    return 1;
  case VerdantBufferTypeU16:
  case VerdantBufferTypeI16:
    return 2;
  case VerdantBufferTypeF32:
  case VerdantBufferTypeU32:
    return 4;
  case VerdantBufferTypeF64:
    return 8;
  default:
    return 0;
  }
}

static uint64_t tapeHash(uint64_t h) {
  uint32_t n, type, count;
  const double* ops = VerdantTapeOps(&n);
  h = fnv(h, &n, 4);
  h = fnv(h, ops, (size_t)n * 8);
  const char* chars = VerdantTapeChars(&n);
  h = fnv(h, &n, 4);
  h = fnv(h, chars, n);
  const uint32_t nb = VerdantTapeBufferCount();
  for (uint32_t i = 0; i < nb; i++) {
    const uint8_t* b = VerdantTapeBuffer(i, &type, &count);
    h = fnv(h, &type, 4);
    h = fnv(h, &count, 4);
    h = fnv(h, b, bufferElementSize(type) * count);
  }
  return h;
}

/* What the library reported while it grew a plant. */
typedef struct Heard {
  int bakedPool;
  uint8_t* pool; /* the first pool baked */
  uint32_t poolBytes, poolKeyLow, poolKeyHigh;
} Heard;

static void onPass(void* user, const char* name, uint32_t length, double fraction) {
  (void)fraction;
  if (length == 12 && memcmp(name, "cluster pool", 12) == 0) ((Heard*)user)->bakedPool = 1;
}
static void onPool(void* user, uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount) {
  Heard* heard = (Heard*)user;
  if (heard->pool) return;
  heard->pool = (uint8_t*)malloc(byteCount ? byteCount : 1);
  memcpy(heard->pool, bytes, byteCount);
  heard->poolBytes = byteCount;
  heard->poolKeyLow = keyLow;
  heard->poolKeyHigh = keyHigh;
}

static char* readFile(const char* path, size_t* size) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  const long length = ftell(f);
  fseek(f, 0, SEEK_SET);
  char* text = (char*)malloc((size_t)length + 1);
  *size = fread(text, 1, (size_t)length, f);
  text[*size] = 0;
  fclose(f);
  return text;
}

/* The value of a JSON object's member: where it starts, and its length. */
static const char* memberValue(const char* json, size_t size, const char* name, size_t* length) {
  const size_t nameLength = strlen(name);
  int depth = 0;
  for (size_t i = 0; i < size; i++) {
    const char c = json[i];
    if (c == '"') {
      const size_t start = ++i;
      while (i < size && json[i] != '"') i += json[i] == '\\' ? 2 : 1;
      size_t after = i + 1;
      while (after < size && (json[after] == ' ' || json[after] == '\n' || json[after] == '\r' || json[after] == '\t')) after++;
      if (depth != 1 || i - start != nameLength || memcmp(json + start, name, nameLength) != 0 || after >= size || json[after] != ':') continue;
      size_t from = after + 1, to;
      while (from < size && (json[from] == ' ' || json[from] == '\n' || json[from] == '\r' || json[from] == '\t')) from++;
      int inner = 0;
      for (to = from; to < size; to++) {
        if (json[to] == '"') {
          for (to++; to < size && json[to] != '"'; to++)
            if (json[to] == '\\') to++;
        } else if (json[to] == '{' || json[to] == '[') {
          inner++;
        } else if (json[to] == '}' || json[to] == ']') {
          if (--inner <= 0) break;
        } else if (inner == 0 && json[to] == ',') {
          break;
        }
      }
      *length = to - from + (inner == 0 && to < size && (json[to] == '}' || json[to] == ']') ? 1 : 0);
      return json + from;
    }
    if (c == '{' || c == '[') depth++;
    if (c == '}' || c == ']') depth--;
  }
  return NULL;
}

/* the recorded organ sets' forms: the tape's u8 buffers that start 'form' */
static int formsHash(uint64_t* hash) {
  static const double AGES[8] = {0.08, 0.2, 0.35, 0.5, 0.65, 0.8, 0.93, 1};
  uint32_t nb = VerdantTapeBufferCount(), type, count, nf = 0;
  uint8_t** forms = (uint8_t**)calloc(nb ? nb : 1, sizeof(uint8_t*));
  uint32_t* lengths = (uint32_t*)calloc(nb ? nb : 1, sizeof(uint32_t));
  for (uint32_t i = 0; i < nb; i++) {
    const uint8_t* b = VerdantTapeBuffer(i, &type, &count);
    if (type == VerdantBufferTypeU8 && count >= 4 && memcmp(b, "form", 4) == 0) {
      forms[nf] = (uint8_t*)malloc(count);
      memcpy(forms[nf], b, count);
      lengths[nf++] = count;
    }
  }
  uint64_t h = FNV_OFFSET;
  int unread = 0;
  for (uint32_t i = 0; i < nf; i++) {
    const uint32_t form = VerdantFormLoad(forms[i], lengths[i]);
    free(forms[i]);
    if (!form) {
      unread = 1;
      continue;
    }
    for (int k = 0; k < 8; k++) {
      VerdantFormEvaluate(form, AGES[k]);
      h = tapeHash(h);
    }
    if (VerdantFormAxis(form)) {
      h = tapeHash(h);
      for (int k = 0; k < 8; k++) {
        const float* rows = VerdantFormAxisPlace(form, AGES[k], &count);
        h = fnv(h, &count, 4);
        h = fnv(h, rows, (size_t)count * VERDANT_ORGAN_STRIDE * sizeof(float));
      }
    }
    if (VerdantFormCrown(form)) {
      h = tapeHash(h);
      for (uint32_t group = 0;; group++) {
        const float* rows = VerdantFormCrownPlace(form, group, AGES[0], &count);
        if (!rows) break;
        for (int k = 0; k < 8; k++) {
          rows = VerdantFormCrownPlace(form, group, AGES[k], &count);
          h = fnv(h, &count, 4);
          h = fnv(h, rows, (size_t)count * VERDANT_CROWN_PLACE_STRIDE * sizeof(float));
        }
      }
    }
    VerdantFormFree(form);
  }
  free(forms);
  free(lengths);
  *hash = h;
  return !unread;
}

/* A preset's line of hashes into line. Returns 0, with why on stderr, if it did not grow. */
static int presetLine(const char* path, const char* name, char* line) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  if (!json) {
    fprintf(stderr, "%s: can't read %s\n", name, path);
    return 0;
  }
  const char* paramsJson = memberValue(json, size, "params", &paramsLength);
  uint32_t count = 0;
  const double* packedParams = paramsJson ? VerdantParamsFromJson(paramsJson, (uint32_t)paramsLength, &count) : NULL;
  if (!packedParams) {
    uint32_t length = 0;
    const char* why = paramsJson ? VerdantParamsError(&length) : "no params";
    fprintf(stderr, "%s: %.*s\n", name, paramsJson ? (int)length : 9, why);
    free(json);
    return 0;
  }
  double* params = (double*)malloc(count * sizeof(double));
  memcpy(params, packedParams, count * sizeof(double));
  free(json);

  Heard heard = {0, NULL, 0, 0, 0};
  VerdantSetHooks(onPass, onPool, &heard);
  VerdantClearPools();
  int ok = VerdantGenerate(params, count) == VerdantDecodeErrorNone;
  if (!ok) fprintf(stderr, "%s: its packed parameters were not read\n", name);
  const uint64_t plant = ok ? tapeHash(FNV_OFFSET) : 0;
  uint64_t forms = 0;
  if (ok && !formsHash(&forms)) {
    fprintf(stderr, "%s: a recorded set's form was not read back\n", name);
    ok = 0;
  }
  if (ok && heard.pool) {
    VerdantClearPools();
    heard.bakedPool = 0;
    if (!VerdantAdoptPool(heard.poolKeyLow, heard.poolKeyHigh, heard.pool, heard.poolBytes)) {
      fprintf(stderr, "%s: its twig-cluster pool was not adopted\n", name);
      ok = 0;
    } else if (VerdantGenerate(params, count) != VerdantDecodeErrorNone || tapeHash(FNV_OFFSET) != plant) {
      fprintf(stderr, "%s: the adopted pool grows another plant\n", name);
      ok = 0;
    } else if (heard.bakedPool) {
      fprintf(stderr, "%s: the adopted pool was baked again\n", name);
      ok = 0;
    }
  }
  free(heard.pool);
  uint64_t materials = 0, site = 0;
  if (ok) {
    ok = VerdantMaterials(params, count) == VerdantDecodeErrorNone;
    materials = tapeHash(FNV_OFFSET);
    ok = ok && VerdantSite(params, count) == VerdantDecodeErrorNone;
    site = tapeHash(FNV_OFFSET);
    if (!ok) fprintf(stderr, "%s: no materials or site\n", name);
  }
  VerdantTapeFree();
  VerdantClearPools();
  free(params);
  snprintf(line, LINE_LENGTH, "%s plant=%016llx forms=%016llx materials=%016llx site=%016llx", name, (unsigned long long)plant, (unsigned long long)forms, (unsigned long long)materials,
           (unsigned long long)site);
  return ok;
}

/* The recorded lines, one a preset, sorted by name. */
typedef struct Golden {
  char (*lines)[LINE_LENGTH];
  size_t count;
} Golden;

static size_t nameLength(const char* line) {
  const char* space = strchr(line, ' ');
  return space ? (size_t)(space - line) : strlen(line);
}
static int compareLines(const void* a, const void* b) {
  const char *left = (const char*)a, *right = (const char*)b;
  const size_t leftLength = nameLength(left), rightLength = nameLength(right);
  const int order = memcmp(left, right, leftLength < rightLength ? leftLength : rightLength);
  return order ? order : (leftLength > rightLength) - (leftLength < rightLength);
}
static Golden readGolden(const char* path, size_t room, int* found) {
  Golden golden = {NULL, 0};
  size_t size = 0;
  char* text = readFile(path, &size);
  *found = text != NULL;
  size_t lineCount = 0;
  for (size_t i = 0; i < size; i++) lineCount += text[i] == '\n';
  golden.lines = (char(*)[LINE_LENGTH])calloc(lineCount + room + 1, LINE_LENGTH);
  for (char* line = text ? strtok(text, "\r\n") : NULL; line; line = strtok(NULL, "\r\n"))
    if (*line && strlen(line) < LINE_LENGTH) strcpy(golden.lines[golden.count++], line);
  free(text);
  return golden;
}
static char* goldenLine(Golden* golden, const char* name) {
  for (size_t i = 0; i < golden->count; i++)
    if (nameLength(golden->lines[i]) == strlen(name) && memcmp(golden->lines[i], name, strlen(name)) == 0) return golden->lines[i];
  return NULL;
}

int main(int argc, char** argv) {
  const char *goldenPath = NULL, *recordPath = NULL;
  int first = 1;
  if (argc > 2 && strcmp(argv[1], "--golden") == 0) goldenPath = argv[2];
  if (argc > 2 && strcmp(argv[1], "--record") == 0) recordPath = argv[2];
  if (goldenPath || recordPath) first = 3;
  if (first >= argc) {
    fprintf(stderr, "verdant-check [--golden FILE | --record FILE] PRESET.json ...\n");
    return 2;
  }
  Golden golden = {NULL, 0};
  int found = 0;
  if (goldenPath || recordPath) golden = readGolden(goldenPath ? goldenPath : recordPath, (size_t)argc, &found);
  if (goldenPath && !found) {
    fprintf(stderr, "can't read %s\n", goldenPath);
    return 2;
  }

  int failures = 0;
  for (int i = first; i < argc; i++) {
    char name[LINE_LENGTH / 4], line[LINE_LENGTH];
    const char* base = argv[i];
    for (const char* c = argv[i]; *c; c++)
      if (*c == '/' || *c == '\\') base = c + 1;
    const char* dot = strrchr(base, '.');
    snprintf(name, sizeof name, "%.*s", (int)(dot ? dot - base : (long)strlen(base)), base);
    if (!presetLine(argv[i], name, line)) {
      failures++;
      continue;
    }
    char* recorded = goldenPath || recordPath ? goldenLine(&golden, name) : NULL;
    if (goldenPath) {
      if (recorded && strcmp(recorded, line) == 0) {
        printf("ok   %s\n", name);
      } else {
        failures++;
        printf("FAIL %s\n  grown    %s\n  recorded %s\n", name, line, recorded ? recorded : "(nothing: --record records it)");
      }
    } else {
      printf("%s\n", line);
      if (recordPath) strcpy(recorded ? recorded : golden.lines[golden.count++], line);
    }
    fflush(stdout);
  }
  if (recordPath && !failures) {
    qsort(golden.lines, golden.count, LINE_LENGTH, compareLines);
    FILE* f = fopen(recordPath, "wb");
    if (!f) {
      fprintf(stderr, "can't write %s\n", recordPath);
      return 2;
    }
    for (size_t i = 0; i < golden.count; i++) fprintf(f, "%s\n", golden.lines[i]);
    fclose(f);
  }
  free(golden.lines);
  return failures ? 1 : 0;
}
