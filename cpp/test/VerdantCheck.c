/* verdant-check [--golden FILE | --record FILE | --medium SHAPE] PRESET.json ...
 *
 * Grows each preset (presets/<name>.json: its "params" member, the JSON VerdantGenerate
 * takes) and prints a line of hashes of what the library gave:
 *
 *   <name> plant=<hash> forms=<hash> materials=<hash> site=<hash>
 *
 * plant is the plant's output block; forms every recorded organ set's form evaluated at
 * several ages, with its leaves' and fronds' placements; materials and site those blocks. With a
 * twig-cluster pool baked, it also checks that a library given the pool back grows the same
 * plant without baking again.
 *
 * Each preset's key without growing (VerdantPlantKey) must be the grown plant's
 * (PlantOutput.key), with this build's versions; another seed or playback must change it, and
 * another season must not.
 *
 * Each preset's materials are also asked for without their images (HostOptions
 * bakeSurfaceImages false): there must be none, and the surfaces' descriptions (the bark's,
 * the leaves' venation and underside, the fruit skin's and the petals') must be the same.
 *
 * --medium SHAPE checks instead that each preset grown with its growing medium
 * (environment.medium.shape SHAPE: Surface or Block) has the roots end in it: where each root
 * comes down to the soil line it touches or enters the medium's top, and in soil every root's
 * points under the soil line lie within the medium (PlantOutput.medium). It says how many roots
 * come down to the soil line at all.
 *
 * --golden FILE compares each line with the one recorded in FILE (test/golden.txt) and
 * fails on a difference: every platform's build, the WebAssembly one included, must give
 * the recorded hashes. --record FILE writes the lines there instead, keeping the lines of
 * presets not named: for a deliberate change to the plants.
 *
 * Written in C: it also checks Verdant.h is plain C. */
#include <math.h>
#include <stddef.h>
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
/* The last call's output block's bytes, part by part (block is its first). */
static uint64_t blockHash(uint64_t h, const VerdantBlock* block) {
  if (!block) return fnv(h, "none", 4);
  uint32_t bytes = 0;
  for (uint32_t index = 0;; index++) {
    const uint8_t* part = VerdantOutputPart(index, &bytes);
    if (!part) return h;
    h = fnv(h, part, bytes);
  }
}
/* The last call's output block in one span: its parts joined, when there are more than one. */
static uint8_t* joinedBlock;
static const VerdantBlock* whole(const VerdantBlock* block) {
  uint32_t bytes = 0;
  if (!block || (VerdantOutputPart(0, &bytes), bytes >= block->byteCount)) return block;
  free(joinedBlock);
  joinedBlock = (uint8_t*)malloc(block->byteCount);
  for (uint32_t index = 0, at = 0; at < block->byteCount; index++) {
    const uint8_t* part = VerdantOutputPart(index, &bytes);
    memcpy(joinedBlock + at, part, bytes);
    at += bytes;
  }
  return (const VerdantBlock*)joinedBlock;
}

/* A record's bytes with the offsets in it (at the given places, 0-terminated) taken as 0. */
static uint64_t recordHash(uint64_t h, const void* record, size_t size, const size_t* offsets) {
  if (!record) return fnv(h, "none", 4);
  uint8_t copy[1024];
  if (size > sizeof copy) return fnv(h, "large", 5);
  memcpy(copy, record, size);
  for (; *offsets; offsets++) memset(copy + *offsets - 1, 0, 4);
  return fnv(h, copy, size);
}
#define AT(type, field) (offsetof(type, field) + 1)
/* The surfaces' descriptions in a materials block, without their images' indices. */
static uint64_t descriptionsHash(const VerdantBlock* block) {
  const VerdantPlantMaterials* materials = VerdantPlantMaterialsOf(block);
  uint64_t h = FNV_OFFSET;
  const VerdantMaterialExtras* extras = VerdantMaterialGetExtras(block, &materials->wood);
  if (extras) {
    const VerdantBarkExtras* bark = &extras->bark;
    static const size_t barkOffsets[] = {AT(VerdantBarkExtras, old), AT(VerdantBarkExtras, young), AT(VerdantBarkExtras, outer), AT(VerdantBarkExtras, texture),
                                         AT(VerdantBarkExtras, moss), AT(VerdantBarkExtras, lichen), 0};
    static const size_t oldOffsets[] = {AT(VerdantOldBark, texture), 0}, none[] = {0};
    h = recordHash(h, bark, sizeof *bark, barkOffsets);
    h = recordHash(h, VerdantBarkExtrasGetOld(block, bark), sizeof(VerdantOldBark), oldOffsets);
    h = recordHash(h, VerdantBarkExtrasGetYoung(block, bark), sizeof(VerdantYoungBark), none);
    h = recordHash(h, VerdantBarkExtrasGetOuter(block, bark), sizeof(VerdantOuterBark), none);
    h = recordHash(h, VerdantBarkExtrasGetMoss(block, bark), sizeof(VerdantBarkEpiphyte), none);
    h = recordHash(h, VerdantBarkExtrasGetLichen(block, bark), sizeof(VerdantBarkEpiphyte), none);
  }
  static const size_t none[] = {0}, undersideOffsets[] = {AT(VerdantLeafUnderside, texture), 0};
  h = recordHash(h, VerdantMaterialGetVenation(block, &materials->leaves), sizeof(VerdantLeafVenation), none);
  h = recordHash(h, VerdantMaterialGetUnderside(block, &materials->leaves), sizeof(VerdantLeafUnderside), undersideOffsets);
  const VerdantFruitSkin* skin = VerdantPlantMaterialsGetFruitSkin(block, materials);
  if (skin) {
    VerdantFruitSkin copy = *skin;
    uint32_t count = 0;
    const double* arcs = VerdantFruitSkinGetArcM(block, skin, &count);
    h = fnv(h, arcs, count * sizeof(double));
    const double* girths = VerdantFruitSkinGetGirthM(block, skin, &count);
    h = fnv(h, girths, count * sizeof(double));
    memset(&copy.material, 0, sizeof copy.material);
    copy.pattern = copy.normal = 0;
    copy.arcM.offset = copy.girthM.offset = 0;
    h = fnv(h, &copy, sizeof copy);
  }
  const VerdantPetalPattern* petals = VerdantPlantMaterialsGetPetals(block, materials);
  if (petals) {
    VerdantPetalPattern copy = *petals;
    memset(&copy.material, 0, sizeof copy.material);
    copy.texture = 0;
    h = fnv(h, &copy, sizeof copy);
  }
  return h;
}

/* params with more members after its own (its text up to its last '}', then more), malloc'd */
static char* withMembers(const char* params, size_t length, const char* more) {
  char* joined = (char*)malloc(length + strlen(more) + 4);
  memcpy(joined, params, length);
  size_t end = length;
  while (end > 0 && joined[end - 1] != '}') end--;
  sprintf(joined + (end ? end - 1 : 0), ", %s}", more);
  return joined;
}
static uint64_t keyOf(const char* params) {
  const VerdantBlock* block = VerdantPlantKey(params, (uint32_t)strlen(params), 1);
  return block ? VerdantPlantCacheKeyOf(block)->key : 0;
}
/* PlantKey's key for the parameters is the grown plant's, with this build's versions; a seed
 * or playback changes it, a season does not. Returns 0, with why on stderr, if not. */
static int keyCheck(const char* params, size_t length, uint64_t grownKey, const char* name) {
  const VerdantBlock* block = VerdantPlantKey(params, (uint32_t)length, 1);
  if (!block) {
    fprintf(stderr, "%s: no key\n", name);
    return 0;
  }
  const VerdantPlantCacheKey* key = VerdantPlantCacheKeyOf(block);
  uint32_t versionLength = 0;
  const char* version = VerdantPlantCacheKeyGetVersion(block, key, &versionLength);
  if (key->key != grownKey) {
    fprintf(stderr, "%s: PlantKey %016llx, the grown plant's %016llx\n", name, (unsigned long long)key->key, (unsigned long long)grownKey);
    return 0;
  }
  if (key->apiVersion != VERDANT_API_VERSION || !version || versionLength == 0) {
    fprintf(stderr, "%s: PlantKey's versions are not this build's\n", name);
    return 0;
  }
  const VerdantBlock* still = VerdantPlantKey(params, (uint32_t)length, 0);
  if (!still || VerdantPlantCacheKeyOf(still)->key == grownKey) {
    fprintf(stderr, "%s: playback does not change the key\n", name);
    return 0;
  }
  char* seeded = withMembers(params, length, "\"seed\": 1.25");
  char* reseeded = withMembers(params, length, "\"seed\": 2.5");
  char* autumn = withMembers(params, length, "\"environment.season01\": 0.71");
  char* spring = withMembers(params, length, "\"environment.season01\": 0.07");
  const uint64_t seededKey = keyOf(seeded), reseededKey = keyOf(reseeded), autumnKey = keyOf(autumn), springKey = keyOf(spring);
  free(seeded);
  free(reseeded);
  free(autumn);
  free(spring);
  if (!seededKey || seededKey == reseededKey) {
    fprintf(stderr, "%s: another seed does not change the key\n", name);
    return 0;
  }
  if (!autumnKey || autumnKey != springKey) {
    fprintf(stderr, "%s: another season changes the key\n", name);
    return 0;
  }
  return 1;
}

/* What the library reported while it grew a plant. */
typedef struct Heard {
  int bakedPool;
  uint8_t* pool; /* the first pool baked */
  uint32_t poolBytes;
  uint64_t poolKey;
} Heard;

static void onProgress(void* user, const char* pass, uint32_t length, double fraction) {
  (void)fraction;
  if (length == 12 && memcmp(pass, "cluster pool", 12) == 0) ((Heard*)user)->bakedPool = 1;
}
static void onClusterPool(void* user, uint64_t key, const uint8_t* pool, uint32_t poolLength) {
  Heard* heard = (Heard*)user;
  if (heard->pool) return;
  heard->pool = (uint8_t*)malloc(poolLength ? poolLength : 1);
  memcpy(heard->pool, pool, poolLength);
  heard->poolBytes = poolLength;
  heard->poolKey = key;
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

/* the recorded organ sets' forms in a grown plant */
static int formsHash(const VerdantBlock* block, uint64_t* hash) {
  static const double AGES[8] = {0.08, 0.2, 0.35, 0.5, 0.65, 0.8, 0.93, 1};
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  uint32_t setCount = 0, count = 0, nf = 0;
  const VerdantOrganSet* sets = VerdantPlantOutputGetOrganSets(block, &result->plant, &setCount);
  uint8_t** forms = (uint8_t**)calloc(setCount ? setCount : 1, sizeof(uint8_t*));
  uint32_t* lengths = (uint32_t*)calloc(setCount ? setCount : 1, sizeof(uint32_t));
  for (uint32_t i = 0; i < setCount; i++) {
    const VerdantRecordedOrganSet* recorded = VerdantOrganSetAsRecordedOrganSet(block, &sets[i]);
    if (!recorded) continue;
    const uint8_t* form = VerdantRecordedOrganSetGetForm(block, recorded, &count);
    forms[nf] = (uint8_t*)malloc(count ? count : 1);
    memcpy(forms[nf], form, count);
    lengths[nf++] = count;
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
      h = blockHash(h, VerdantFormEvaluate(form, AGES[k]));
    }
    const VerdantBlock* axis = VerdantFormAxis(form);
    if (axis) {
      h = blockHash(h, axis);
      for (int k = 0; k < 8; k++) {
        const float* rows = VerdantFormAxisPlace(form, AGES[k], &count);
        h = fnv(h, &count, 4);
        h = fnv(h, rows, (size_t)count * sizeof(float));
      }
    }
    const VerdantBlock* crown = VerdantFormCrown(form);
    if (crown) {
      h = blockHash(h, crown);
      for (uint32_t group = 0;; group++) {
        const float* rows = VerdantFormCrownPlace(form, group, AGES[0], &count);
        if (!rows) break;
        for (int k = 0; k < 8; k++) {
          rows = VerdantFormCrownPlace(form, group, AGES[k], &count);
          h = fnv(h, &count, 4);
          h = fnv(h, rows, (size_t)count * sizeof(float));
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
  if (!paramsJson) {
    fprintf(stderr, "%s: no params\n", name);
    free(json);
    return 0;
  }
  const uint32_t count = (uint32_t)paramsLength;
  char* params = (char*)malloc(paramsLength ? paramsLength : 1);
  memcpy(params, paramsJson, paramsLength);
  free(json);

  Heard heard = {0, NULL, 0, 0};
  VerdantSetEvents(onProgress, onClusterPool, &heard);
  VerdantClearPools();
  const VerdantBlock* grown = VerdantGenerate(params, count, 1, NULL, 0);
  int ok = grown != NULL;
  if (!ok) {
    uint32_t length = 0;
    const char* why = VerdantError(&length);
    fprintf(stderr, "%s: %.*s\n", name, (int)length, why);
  }
  const uint64_t plant = ok ? blockHash(FNV_OFFSET, grown) : 0;
  const uint64_t grownKey = ok ? VerdantPlantResultOf(whole(grown))->plant.key : 0;
  uint64_t forms = 0;
  if (ok && !formsHash(whole(grown), &forms)) {
    fprintf(stderr, "%s: a recorded set's form was not read back\n", name);
    ok = 0;
  }
  if (ok && heard.pool) {
    VerdantClearPools();
    heard.bakedPool = 0;
    if (!VerdantAdoptPool(heard.poolKey, heard.pool, heard.poolBytes)) {
      fprintf(stderr, "%s: its twig-cluster pool was not adopted\n", name);
      ok = 0;
    } else if (blockHash(FNV_OFFSET, VerdantGenerate(params, count, 1, NULL, 0)) != plant) {
      fprintf(stderr, "%s: the adopted pool grows another plant\n", name);
      ok = 0;
    } else if (heard.bakedPool) {
      fprintf(stderr, "%s: the adopted pool was baked again\n", name);
      ok = 0;
    }
  }
  free(heard.pool);
  free(joinedBlock);
  joinedBlock = NULL;
  ok = ok && keyCheck(params, count, grownKey, name);
  uint64_t materials = 0, site = 0;
  if (ok) {
    const VerdantBlock* block = VerdantMaterials(params, count);
    ok = block != NULL;
    materials = blockHash(FNV_OFFSET, block);
    const uint64_t described = block ? descriptionsHash(whole(block)) : 0;
    /* (the same parameters with "bakeSurfaceImages": false after them) */
    static const char BARE[] = ", \"bakeSurfaceImages\": false}";
    char* bare = (char*)malloc(count + sizeof BARE);
    memcpy(bare, params, count);
    size_t end = count;
    while (end > 0 && bare[end - 1] != '}') end--;
    memcpy(bare + (end ? end - 1 : 0), BARE, sizeof BARE);
    const VerdantBlock* bareBlock = VerdantMaterials(bare, (uint32_t)strlen(bare));
    free(bare);
    if (ok && bareBlock) {
      const VerdantBlock* joined = whole(bareBlock);
      uint32_t imageCount = 0;
      VerdantPlantMaterialsGetImages(joined, VerdantPlantMaterialsOf(joined), &imageCount);
      if (imageCount) {
        fprintf(stderr, "%s: %u images without bakeSurfaceImages\n", name, imageCount);
        ok = 0;
      } else if (descriptionsHash(joined) != described) {
        fprintf(stderr, "%s: its surfaces' descriptions differ without bakeSurfaceImages\n", name);
        ok = 0;
      }
    } else if (ok) {
      fprintf(stderr, "%s: no materials without bakeSurfaceImages\n", name);
      ok = 0;
    }
    free(joinedBlock);
    joinedBlock = NULL;
    block = VerdantSite(params, count);
    ok = ok && block != NULL;
    site = blockHash(FNV_OFFSET, block);
    if (!ok) fprintf(stderr, "%s: no materials or site\n", name);
  }
  VerdantOutputFree();
  VerdantClearPools();
  free(params);
  snprintf(line, LINE_LENGTH, "%s plant=%016llx forms=%016llx materials=%016llx site=%016llx", name, (unsigned long long)plant, (unsigned long long)forms, (unsigned long long)materials,
           (unsigned long long)site);
  return ok;
}

/* The preset grown with its medium as `shape` ends its roots in it (--medium). Returns 0, with
 * why on stderr, if not. */
static int mediumShapeCheck(const char* params, size_t length, int inSoil, const char* shape, const char* name) {
  char member[64];
  snprintf(member, sizeof member, "\"environment.medium.shape\": \"%s\"", shape);
  char* withMedium = withMembers(params, length, member);
  const VerdantBlock* grown = whole(VerdantGenerate(withMedium, (uint32_t)strlen(withMedium), 1, NULL, 0));
  free(withMedium);
  if (!grown) {
    fprintf(stderr, "%s: did not grow with a %s medium\n", name, shape);
    return 0;
  }
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(grown)->plant;
  const VerdantGrowingMedium* medium = VerdantPlantOutputGetMedium(grown, plant);
  const int block = strcmp(shape, "Block") == 0;
  if (!medium || medium->shape != (block ? VerdantMediumShapeBlock : VerdantMediumShapeSurface) || !(medium->radiusM > 0) || (block ? !(medium->depthM > 0) : medium->depthM != 0)) {
    fprintf(stderr, "%s: no %s medium in the output\n", name, shape);
    return 0;
  }
  const VerdantTubeSet* tubes = &plant->tubes;
  uint32_t tubeBytes = 0, pointBytes = 0;
  const uint8_t* tubeRecords = VerdantTubeSetGetTubes(grown, tubes, &tubeBytes);
  const uint8_t* points = VerdantTubeSetGetPoints(grown, tubes, &pointBytes);
  /* (a point's place is quantised to 1/65535 of the tubes' box, its radius of radiusMax) */
  double tolerance = 1e-4 + tubes->radiusMax / 65535;
  for (int k = 0; k < 3; k++) tolerance += tubes->positionRange[k] / 65535;
  const double* n = medium->normal;
  int roots = 0, entering = 0, failures = 0;
  for (uint32_t i = 0; i < tubes->tubeCount; i++) {
    const uint8_t* record = tubeRecords + (size_t)i * 16;
    if (!(record[15] & 16)) continue;
    roots++;
    uint32_t first = 0;
    uint16_t drawn = 0;
    memcpy(&first, record, 4);
    memcpy(&drawn, record + 4, 2);
    int entered = 0;
    for (uint32_t j = first; j < first + drawn && j < tubes->pointCount; j++) {
      const uint8_t* point = points + (size_t)j * 16;
      double offset[3], height = 0, along = 0;
      for (int k = 0; k < 3; k++) {
        uint16_t code = 0;
        memcpy(&code, point + k * 2, 2);
        offset[k] = tubes->positionMin[k] + code / 65535.0 * tubes->positionRange[k] - medium->center[k];
        height += offset[k] * n[k];
      }
      for (int k = 0; k < 3; k++) along += (offset[k] - n[k] * height) * (offset[k] - n[k] * height);
      along = sqrt(along);
      uint16_t radiusCode = 0;
      memcpy(&radiusCode, point + 8, 2);
      const double radius = radiusCode / 65535.0 * tubes->radiusMax;
      if (height > radius + tolerance) continue;
      const int inside = along <= medium->radiusM + radius + tolerance && (!block || height >= -(medium->depthM + radius + tolerance));
      /* where a root comes down to the soil line it touches or enters the medium; in soil none
       * runs on outside it */
      if (!entered) {
        entered = 1;
        entering++;
        if (!inside) failures++;
      } else if (inSoil && !inside) {
        failures++;
      }
    }
  }
  if (failures) {
    fprintf(stderr, "%s: %d root points outside its %s medium (radius %.4f m, depth %.4f m); %d of %d roots reach the soil line\n", name, failures, shape, medium->radiusM, medium->depthM, entering, roots);
    return 0;
  }
  printf("ok   %s %s medium: %d roots (%d reach the soil line), radius %.4f m, depth %.4f m\n", name, shape, roots, entering, medium->radiusM, medium->depthM);
  return 1;
}
static int mediumCheck(const char* path, const char* name, const char* shape) {
  size_t size = 0, paramsLength = 0, mediumLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  const char* rootMedium = memberValue(paramsJson, paramsLength, "environment.rootMedium", &mediumLength);
  const int inSoil = !rootMedium || (mediumLength == 6 && memcmp(rootMedium, "\"Soil\"", 6) == 0);
  Heard heard = {0, NULL, 0, 0};
  VerdantSetEvents(onProgress, onClusterPool, &heard);
  VerdantClearPools();
  const int ok = mediumShapeCheck(paramsJson, paramsLength, inSoil, shape, name);
  free(heard.pool);
  free(joinedBlock);
  joinedBlock = NULL;
  VerdantOutputFree();
  VerdantClearPools();
  free(json);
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
  const char* mediumShape = argc > 2 && strcmp(argv[1], "--medium") == 0 ? argv[2] : NULL;
  if (goldenPath || recordPath || mediumShape) first = 3;
  if (first >= argc) {
    fprintf(stderr, "verdant-check [--golden FILE | --record FILE | --medium SHAPE] PRESET.json ...\n");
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
    if (mediumShape) {
      failures += !mediumCheck(argv[i], name, mediumShape);
      continue;
    }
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
