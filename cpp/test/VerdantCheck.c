/* verdant-check [--golden FILE | --record FILE | --medium SHAPE | --litter-map | --lights | --bounds] PRESET.json ...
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
 * --litter-map checks instead that each preset grown with HostOptions.litterMapTexelM has a
 * litter map (PlantOutput.litterMap) where it has litter (InstanceSet.litter), and none at 0 g;
 * that the option leaves the instances as they are; and that the map agrees with the litter
 * instances: its covered ground is what their footprints (their templates' areas seen from above
 * at their scales) cover, overlapping at random, and its colour by coverage their mean colour.
 *
 * --lights checks instead that each preset grows with every light of environment.lights set,
 * each through every one of its keyframes, at its gravity and at 0 g, and that the last
 * light's last keyframe is read (without it the key is another).
 *
 * --bounds checks instead that each preset grown in a growing space (environment.bounds: a box
 * 0.59 m wide, 0.44 m high, 1.25 m deep from the ground up) stays inside it at ages 0.25, 0.5,
 * 0.75 and 1: its tubes, every instance's template placed and its organs (organsAsMesh), to
 * within BOUND_SLACK_M.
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

/* The litter map (--litter-map). */
#define LITTER_TEXEL_M 0.25
static double halfFloat(uint16_t bits) {
  const int exponent = (bits >> 10) & 31, mantissa = bits & 1023;
  const double value = exponent == 0 ? mantissa / 1024.0 * pow(2, -14) : (1 + mantissa / 1024.0) * pow(2, exponent - 15);
  return bits & 0x8000 ? -value : value;
}
/* A template's footprint as it lies (a leaf face up, its Y up; a fruit on its side, its X up, of
 * which only the side facing up counts): its area seen from above, and its colour by that area
 * (a fruit's ripe colour, color2); in pieces each triangle's middle and area seen from above
 * (4 doubles each, malloc'd, *pieceCount of them). Template units. */
static double templateFootprint(const VerdantBlock* block, const VerdantTemplate* tmpl, double color[3], double** pieces, size_t* pieceCount) {
  size_t room = 1024;
  *pieces = (double*)malloc(room * 4 * sizeof(double));
  *pieceCount = 0;
  const int fruit = tmpl->kind == VerdantTemplateKindFruit, up = fruit ? 0 : 1;
  uint32_t partCount = 0;
  const VerdantTemplatePart* parts = VerdantTemplateGetParts(block, tmpl, &partCount);
  double area = 0, sum[3] = {0, 0, 0};
  for (uint32_t p = 0; p < partCount; p++) {
    uint32_t lodCount = 0;
    const uint32_t* lods = VerdantTemplatePartGetLods(block, &parts[p], &lodCount);
    const VerdantTemplateMesh* mesh = lodCount ? (const VerdantTemplateMesh*)VerdantBlockData(block, lods[0]) : NULL;
    if (!mesh) continue;
    uint32_t n = 0, width = 0, indexCount = 0;
    const uint16_t* position = VerdantTemplateMeshGetPosition(block, mesh, &n);
    const int8_t* normal = VerdantTemplateMeshGetNormal(block, mesh, &n);
    const uint8_t* colors = fruit && mesh->color2.count ? VerdantTemplateMeshGetColor2(block, mesh, &n) : VerdantTemplateMeshGetColor(block, mesh, &n);
    const void* index = VerdantTemplateMeshGetIndex(block, mesh, &indexCount, &width);
    for (uint32_t k = 0; k + 2 < indexCount; k += 3) {
      double corner[3][3], facing = 0, rgb[3] = {0, 0, 0};
      for (int c = 0; c < 3; c++) {
        const uint32_t v = width == 2 ? ((const uint16_t*)index)[k + c] : ((const uint32_t*)index)[k + c];
        for (int a = 0; a < 3; a++) corner[c][a] = mesh->positionMin[a] + position[v * 3 + a] / 65535.0 * mesh->positionRange[a];
        double x = normal[v * 2] / 127.0, y = normal[v * 2 + 1] / 127.0;
        x = x < -1 ? -1 : x;
        y = y < -1 ? -1 : y;
        const double z = 1 - fabs(x) - fabs(y);
        if (z < 0) {
          x += x > 0 ? z : -z;
          y += y > 0 ? z : -z;
        }
        facing += up == 0 ? x : y;
        for (int a = 0; a < 3; a++) {
          const double code = colors[v * 3 + a] / 255.0;
          rgb[a] += code * code * mesh->colorMax / 3;
        }
      }
      const int across = (up + 1) % 3, along = (up + 2) % 3;
      const double e1x = corner[1][across] - corner[0][across], e1z = corner[1][along] - corner[0][along];
      const double e2x = corner[2][across] - corner[0][across], e2z = corner[2][along] - corner[0][along];
      const double seen = fabs(e1x * e2z - e1z * e2x) / 2;
      if (fruit && !(facing > 0)) continue;
      area += seen;
      for (int a = 0; a < 3; a++) sum[a] += seen * rgb[a];
      if (*pieceCount == room) *pieces = (double*)realloc(*pieces, (room *= 2) * 4 * sizeof(double));
      double* piece = *pieces + *pieceCount * 4;
      for (int a = 0; a < 3; a++) piece[a] = (corner[0][a] + corner[1][a] + corner[2][a]) / 3;
      piece[3] = seen;
      ++*pieceCount;
    }
  }
  for (int a = 0; a < 3; a++) color[a] = area > 0 ? sum[a] / area : 0;
  return area;
}
/* A hash of the instance sets' rows and streams (the litter map must leave them as they are). */
static uint64_t instancesHash(const VerdantBlock* block) {
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(block)->plant;
  uint32_t setCount = 0, count = 0;
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  uint64_t h = fnv(FNV_OFFSET, &setCount, sizeof setCount);
  for (uint32_t s = 0; s < setCount; s++) {
    const uint8_t* rows = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    h = fnv(h, &sets[s].templateId, 8);
    h = fnv(h, rows, count);
    const uint16_t* life = VerdantInstanceSetGetLife(block, &sets[s], &count);
    if (life) h = fnv(h, life, count * 2);
    const uint8_t* timeline = VerdantInstanceSetGetTimeline(block, &sets[s], &count);
    if (timeline) h = fnv(h, timeline, count);
  }
  return h;
}
/* One layer of the map against its instances (fruit or not). Returns 0, with why, if they differ. */
static int litterLayerCheck(const VerdantBlock* block, const VerdantLitterMap* map, const VerdantLitterLayer* layer, int fruit, const char* name) {
  const char* kind = fruit ? "fruit" : "leaves";
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  uint32_t setCount = 0, templateCount = 0, count = 0;
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, &result->plant, &setCount);
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const size_t texels = (size_t)map->size * map->size;
  const double texelArea = map->texelM * map->texelM, half = map->size * map->texelM / 2;
  /* the share of each texel the instances leave bare, each covering its own area of it */
  double* bare = (double*)malloc(texels * sizeof(double));
  for (size_t t = 0; t < texels; t++) bare[t] = 1;
  enum { REACHED_MOST = 256 };
  size_t reachedTexel[REACHED_MOST];
  double reachedArea[REACHED_MOST];
  double instanceArea = 0, instanceColor[3] = {0, 0, 0};
  uint32_t instanceCount = 0;
  for (uint32_t s = 0; s < setCount; s++) {
    if (!sets[s].litter) continue;
    const VerdantTemplate* tmpl = NULL;
    for (uint32_t t = 0; t < templateCount; t++)
      if (templates[t].id == sets[s].templateId) tmpl = &templates[t];
    if (!tmpl || (tmpl->kind == VerdantTemplateKindFruit) != fruit) continue;
    double color[3], *pieces = NULL;
    size_t pieceCount = 0;
    const double footprint = templateFootprint(block, tmpl, color, &pieces, &pieceCount);
    const uint8_t* rows = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    uint32_t timelineBytes = 0;
    const uint8_t* timeline = VerdantInstanceSetGetTimeline(block, &sets[s], &timelineBytes);
    const double* timelineMin = VerdantInstanceSetGetTimelineMin(block, &sets[s]);
    const double* timelineRange = VerdantInstanceSetGetTimelineRange(block, &sets[s]);
    for (uint32_t i = 0; i < sets[s].count; i++) {
      const uint8_t* row = rows + (size_t)i * 24;
      /* (a fruit's cycle across the year's end is also there a year off: once) */
      if (timeline && timeline[i * 4] != 0 && timeline[i * 4] != 255 && timelineMin[0] + (timeline[i * 4] - 1) / 253.0 * timelineRange[0] < -1e-3) continue;
      if (!timeline && timelineMin && timelineMin[0] < -1e-3 && timelineMin[0] > -1.5) continue;
      double place[3], quaternion[4];
      for (int a = 0; a < 3; a++) {
        uint16_t code = 0;
        memcpy(&code, row + a * 2, 2);
        place[a] = sets[s].positionMin[a] + code / 65535.0 * sets[s].positionRange[a] - map->center[a];
      }
      for (int a = 0; a < 4; a++) {
        int16_t code = 0;
        memcpy(&code, row + 8 + a * 2, 2);
        quaternion[a] = code / 32767.0;
      }
      uint16_t scaleBits = 0;
      memcpy(&scaleBits, row + 6, 2);
      const double scale = halfFloat(scaleBits), area = footprint * scale * scale;
      const double colorScale = sets[s].colorRange[0] + row[17] / 255.0 * (sets[s].colorRange[1] - sets[s].colorRange[0]);
      /* each piece where the instance puts it (v + 2w (q × v) + 2 q × (q × v), scaled) */
      size_t reached = 0;
      for (size_t p = 0; p < pieceCount; p++) {
        const double* at = pieces + p * 4;
        const double* q = quaternion;
        const double c1[3] = {q[1] * at[2] - q[2] * at[1], q[2] * at[0] - q[0] * at[2], q[0] * at[1] - q[1] * at[0]};
        const double c2[3] = {q[1] * c1[2] - q[2] * c1[1], q[2] * c1[0] - q[0] * c1[2], q[0] * c1[1] - q[1] * c1[0]};
        double u = 0, v = 0;
        for (int a = 0; a < 3; a++) {
          const double world = place[a] + scale * (at[a] + 2 * q[3] * c1[a] + 2 * c2[a]);
          u += world * map->axisU[a];
          v += world * map->axisV[a];
        }
        const long column = (long)floor((u + half) / map->texelM), line = (long)floor((v + half) / map->texelM);
        if (column < 0 || line < 0 || column >= (long)map->size || line >= (long)map->size) {
          fprintf(stderr, "%s: a litter instance (%s) off its map\n", name, kind);
          free(bare);
          free(pieces);
          return 0;
        }
        const size_t texel = (size_t)line * map->size + (size_t)column;
        size_t entry = 0;
        while (entry < reached && reachedTexel[entry] != texel) entry++;
        if (entry == reached) {
          if (reached == REACHED_MOST)
            entry = 0; /* (an instance over more texels: its last ones on the first) */
          else {
            reachedTexel[reached] = texel;
            reachedArea[reached++] = 0;
          }
        }
        reachedArea[entry] += at[3] * scale * scale;
      }
      for (size_t entry = 0; entry < reached; entry++) bare[reachedTexel[entry]] *= 1 - fmin(1, reachedArea[entry] / texelArea);
      instanceArea += area;
      for (int a = 0; a < 3; a++) instanceColor[a] += area * color[a] * colorScale;
      instanceCount++;
    }
    free(pieces);
  }
  uint32_t keyCount = 0, coverageCount = 0, colorCount = 0;
  const double* keys = VerdantLitterLayerGetKeyYears(block, layer, &keyCount);
  const uint16_t* coverage = VerdantLitterLayerGetCoverage(block, layer, &coverageCount);
  const uint8_t* colors = VerdantLitterLayerGetColor(block, layer, &colorCount);
  int ok = keyCount >= 1 && coverageCount == texels * keyCount && colorCount == texels * 4 && instanceCount > 0;
  for (uint32_t k = 1; ok && k < keyCount; k++) ok = keys[k] > keys[k - 1];
  double covered = 0, expected = 0, mapColor[3] = {0, 0, 0};
  for (size_t t = 0; ok && t < texels; t++) {
    for (uint32_t k = 1; k < keyCount; k++)
      if (coverage[(k - 1) * texels + t] > coverage[k * texels + t]) ok = 0;
    const double share = coverage[(keyCount - 1) * texels + t] / 65535.0;
    covered += share * texelArea;
    expected += (1 - bare[t]) * texelArea;
    for (int a = 0; a < 3; a++) {
      const double code = colors[t * 4 + a] / 255.0;
      mapColor[a] += share * texelArea * code * code * layer->albedoMax;
    }
  }
  free(bare);
  if (!ok) {
    fprintf(stderr, "%s: its %s map's keys or sizes are wrong (%u instances)\n", name, kind, instanceCount);
    return 0;
  }
  double worstColor = 0;
  for (int a = 0; a < 3; a++) {
    const double mapMean = mapColor[a] / covered, instanceMean = instanceColor[a] / instanceArea;
    const double off = fabs(mapMean - instanceMean) / (instanceMean > 1e-3 ? instanceMean : 1e-3);
    worstColor = off > worstColor ? off : worstColor;
  }
  const double areaOff = fabs(covered - expected) / expected;
  printf("     %s %s: %u instances, %.2f m2 of them, %.2f m2 covered (%.2f expected from them overlapping), colour %.1f%% off theirs\n", name, kind, instanceCount, instanceArea, covered, expected,
         worstColor * 100);
  if (areaOff > 0.03 || covered > instanceArea * 1.001 || worstColor > 0.04) {
    fprintf(stderr, "%s: its %s map covers %.3f m2 where its instances would cover %.3f m2, or its colour is %.1f%% off\n", name, kind, covered, expected, worstColor * 100);
    return 0;
  }
  return 1;
}
static int litterMapCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0, gravityLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  Heard heard = {0, NULL, 0, 0};
  VerdantSetEvents(onProgress, onClusterPool, &heard);
  VerdantClearPools();
  int ok = 1;
  /* without the option: no map */
  const VerdantBlock* plain = whole(VerdantGenerate(paramsJson, (uint32_t)paramsLength, 1, NULL, 0));
  ok = plain != NULL && VerdantPlantOutputGetLitterMap(plain, &VerdantPlantResultOf(plain)->plant) == NULL;
  const uint64_t plainInstances = ok ? instancesHash(plain) : 0;
  int hasLitter = 0, hasFruitLitter = 0;
  if (ok) {
    uint32_t setCount = 0, templateCount = 0;
    const VerdantPlantResult* result = VerdantPlantResultOf(plain);
    const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(plain, &result->plant, &setCount);
    const VerdantTemplate* templates = VerdantPlantResultGetTemplates(plain, result, &templateCount);
    for (uint32_t s = 0; s < setCount; s++)
      if (sets[s].litter && sets[s].count) {
        for (uint32_t t = 0; t < templateCount; t++)
          if (templates[t].id == sets[s].templateId && templates[t].kind == VerdantTemplateKindFruit) hasFruitLitter = 1;
        hasLitter = 1;
      }
  }
  char member[64];
  snprintf(member, sizeof member, "\"litterMapTexelM\": %g", LITTER_TEXEL_M);
  char* withMap = withMembers(paramsJson, paramsLength, member);
  const VerdantBlock* mapped = ok ? whole(VerdantGenerate(withMap, (uint32_t)strlen(withMap), 1, NULL, 0)) : NULL;
  const VerdantLitterMap* map = mapped ? VerdantPlantOutputGetLitterMap(mapped, &VerdantPlantResultOf(mapped)->plant) : NULL;
  if (!ok || !mapped) {
    fprintf(stderr, "%s: did not grow, or grew a litter map without the option\n", name);
    ok = 0;
  } else if (instancesHash(mapped) != plainInstances) {
    fprintf(stderr, "%s: the litter map changed the instances\n", name);
    ok = 0;
  } else if (!map != !hasLitter) {
    fprintf(stderr, "%s: a litter map %s, with %s litter\n", name, map ? "present" : "absent", hasLitter ? "" : "no");
    ok = 0;
  } else if (map) {
    const VerdantLitterLayer* leaves = VerdantLitterMapGetLeaves(mapped, map);
    const VerdantLitterLayer* fruit = VerdantLitterMapGetFruit(mapped, map);
    printf("     %s map: %u texels a side of %.3f m\n", name, map->size, map->texelM);
    if (!fruit != !hasFruitLitter || !(map->texelM >= LITTER_TEXEL_M) || map->size == 0 || map->size > 512) {
      fprintf(stderr, "%s: its litter map's fruit layer or size is wrong\n", name);
      ok = 0;
    }
    if (ok && leaves) ok = litterLayerCheck(mapped, map, leaves, 0, name);
    if (ok && fruit) ok = litterLayerCheck(mapped, map, fruit, 1, name);
  }
  free(withMap);
  /* at 0 g nothing lands: no map */
  if (ok && !memberValue(paramsJson, paramsLength, "environment.gravityMps2", &gravityLength)) {
    snprintf(member, sizeof member, "\"litterMapTexelM\": %g, \"environment.gravityMps2\": 0", LITTER_TEXEL_M);
    char* weightless = withMembers(paramsJson, paramsLength, member);
    const VerdantBlock* floating = whole(VerdantGenerate(weightless, (uint32_t)strlen(weightless), 1, NULL, 0));
    free(weightless);
    if (!floating || VerdantPlantOutputGetLitterMap(floating, &VerdantPlantResultOf(floating)->plant)) {
      fprintf(stderr, "%s: a litter map at 0 g\n", name);
      ok = 0;
    }
  }
  if (ok) printf("ok   %s litter map\n", name);
  free(heard.pool);
  free(joinedBlock);
  joinedBlock = NULL;
  VerdantOutputFree();
  VerdantClearPools();
  free(json);
  return ok;
}

/* Every light (--lights). */
#define LIGHT_COUNT 8
#define KEYFRAME_COUNT 8
/* environment.lights with every light on a Keyframes path through every keyframe, Distant and
 * Point by turns (the last light's last keyframe left out if shortOfOne), malloc'd. */
static char* allLights(int shortOfOne) {
  const size_t room = 32768;
  char* out = (char*)malloc(room);
  size_t at = (size_t)snprintf(out, room, "\"environment.lights\": [");
  for (int light = 0; light < LIGHT_COUNT; light++) {
    at += (size_t)snprintf(out + at, room - at, "%s{\"kind\": \"%s\", \"path\": \"Keyframes\", \"strength\": 0.15, \"keyframes\": [", light ? ", " : "", light % 2 ? "Point" : "Distant");
    for (int key = 0; key < KEYFRAME_COUNT; key++) {
      const double turn = 2 * 3.141592653589793 * (key + 0.25 * light) / KEYFRAME_COUNT;
      char when[32];
      if (shortOfOne && light == LIGHT_COUNT - 1 && key == KEYFRAME_COUNT - 1)
        snprintf(when, sizeof when, "null");
      else
        snprintf(when, sizeof when, "%g", (key + 0.1 * light) / KEYFRAME_COUNT);
      at += (size_t)snprintf(out + at, room - at, "%s{\"at01\": %s, \"azimuthDeg\": %g, \"elevationDeg\": %g, \"positionM\": [%.4f, %.4f, %.4f]}", key ? ", " : "", when,
                             fmod(45.0 * key + 10.0 * light, 360), 20.0 + 5.0 * key, 1.5 * cos(turn), 1.0 + 0.1 * key, 1.5 * sin(turn));
    }
    at += (size_t)snprintf(out + at, room - at, "]}");
  }
  snprintf(out + at, room - at, "]");
  return out;
}
/* The preset grown with every light, at its gravity and at 0 g: it grows, toward a light from
 * the base (a unit PlantOutput.lightDir), and its key without the last light's last keyframe
 * is another: the last of the parameters is read. */
static int lightsCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0, gravityLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  Heard heard = {0, NULL, 0, 0};
  VerdantSetEvents(onProgress, onClusterPool, &heard);
  VerdantClearPools();
  char *lights = allLights(0), *fewer = allLights(1);
  char* lit = withMembers(paramsJson, paramsLength, lights);
  char* litShort = withMembers(paramsJson, paramsLength, fewer);
  const uint64_t key = keyOf(lit), shortKey = keyOf(litShort);
  int ok = 1;
  if (!key || !shortKey || key == shortKey) {
    fprintf(stderr, "%s: every light's key %016llx, without the last keyframe %016llx\n", name, (unsigned long long)key, (unsigned long long)shortKey);
    ok = 0;
  }
  const int weightlessToo = !memberValue(paramsJson, paramsLength, "environment.gravityMps2", &gravityLength);
  for (int weightless = 0; ok && weightless <= weightlessToo; weightless++) {
    char* params = weightless ? withMembers(lit, strlen(lit), "\"environment.gravityMps2\": 0") : lit;
    const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 1, NULL, 0));
    if (!grown) {
      uint32_t length = 0;
      const char* why = VerdantError(&length);
      fprintf(stderr, "%s: with every light%s: %.*s\n", name, weightless ? " at 0 g" : "", (int)length, why);
      ok = 0;
    } else {
      const double* toward = VerdantPlantResultOf(grown)->plant.lightDir;
      const double length = sqrt(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
      printf("     %s every light%s: toward (%.3f %.3f %.3f)\n", name, weightless ? " at 0 g" : "", toward[0], toward[1], toward[2]);
      if (!(fabs(length - 1) < 1e-3)) {
        fprintf(stderr, "%s: lightDir not a direction\n", name);
        ok = 0;
      }
    }
    if (weightless) free(params);
    free(joinedBlock);
    joinedBlock = NULL;
  }
  if (ok) printf("ok   %s every light\n", name);
  free(lights);
  free(fewer);
  free(lit);
  free(litShort);
  free(heard.pool);
  VerdantOutputFree();
  VerdantClearPools();
  free(json);
  return ok;
}

/* --bounds: the growing space each preset is grown in (environment.bounds.primitives, a box
 * 0.59 x 0.44 x 1.25 m from the ground up), and how far past it the plant may reach: about the
 * tubes' thickening after they grow (the pipe model) and quantisation. */
#define BOUND_SLACK_M 0.006
static const double BOUND_LOW[3] = {-0.295, 0, -0.625}, BOUND_HIGH[3] = {0.295, 0.44, 0.625};
static const char* const BOUND_BOX = "\"environment.bounds.primitives\": [{\"center\": [0, 0.22, 0], \"halfAxes\": [[0.295, 0, 0], [0, 0.22, 0], [0, 0, 0.625]], \"radiusM\": 0}]";

typedef struct Excursion {
  double far;
  const char* what;
} Excursion;
/* how far a point, or a ball round it, reaches past the box (above the ground only) */
static void excursion(Excursion* excursion, const double p[3], double radius, const char* what) {
  if (p[1] < 0) return;
  for (int k = 0; k < 3; k++) {
    const double below = BOUND_LOW[k] - (p[k] - radius), above = p[k] + radius - BOUND_HIGH[k];
    const double out = k == 1 && p[1] - radius < 0 ? above : (below > above ? below : above);
    if (out > excursion->far) {
      excursion->far = out;
      excursion->what = what;
    }
  }
}
static void meshExcursion(Excursion* far, const VerdantBlock* block, const VerdantMeshStream* mesh, const char* what) {
  uint32_t count = 0;
  const float* positions = mesh ? VerdantMeshStreamGetPosition(block, mesh, &count) : NULL;
  for (uint32_t i = 0; positions && i < mesh->vertexCount; i++) {
    const double p[3] = {positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
    excursion(far, p, 0, what);
  }
}
/* the tubes (each point and its radius), every instance's template (its first level placed)
 * and the organs (HostOptions organsAsMesh) */
static Excursion plantExcursion(const VerdantBlock* block) {
  static const char* const KIND[5] = {"leaf", "needles", "cluster", "flower", "fruit"};
  Excursion far = {0, "-"};
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantPlantOutput* plant = &result->plant;
  const VerdantTubeSet* tubes = &plant->tubes;
  uint32_t count = 0;
  const uint8_t* points = VerdantTubeSetGetPoints(block, tubes, &count);
  for (uint32_t j = 0; j < tubes->pointCount; j++) {
    double p[3];
    uint16_t value = 0;
    for (int k = 0; k < 3; k++) {
      memcpy(&value, points + (size_t)j * 16 + k * 2, 2);
      p[k] = tubes->positionMin[k] + value / 65535.0 * tubes->positionRange[k];
    }
    memcpy(&value, points + (size_t)j * 16 + 8, 2);
    excursion(&far, p, value / 65535.0 * tubes->radiusMax, "tube");
  }
  meshExcursion(&far, block, VerdantPlantOutputGetOrganMesh(block, plant), "organ");
  uint32_t templateCount = 0, setCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  for (uint32_t s = 0; s < setCount; s++) {
    const VerdantTemplate* tmpl = NULL;
    for (uint32_t i = 0; i < templateCount; i++)
      if (templates[i].id == sets[s].templateId) tmpl = &templates[i];
    if (!tmpl || sets[s].litter) continue;
    uint32_t partCount = 0;
    const VerdantTemplatePart* parts = VerdantTemplateGetParts(block, tmpl, &partCount);
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    for (uint32_t i = 0; i < sets[s].count; i++) {
      const uint8_t* row = instances + (size_t)i * 24;
      double base[3], q[4];
      uint16_t value = 0;
      int16_t rotation[4];
      for (int k = 0; k < 3; k++) {
        memcpy(&value, row + k * 2, 2);
        base[k] = sets[s].positionMin[k] + value / 65535.0 * sets[s].positionRange[k];
      }
      memcpy(&value, row + 6, 2);
      const double scale = halfFloat(value);
      memcpy(rotation, row + 8, 8);
      double length = 0;
      for (int k = 0; k < 4; k++) length += (q[k] = rotation[k] / 32767.0) * q[k];
      length = length > 0 ? sqrt(length) : 1;
      const double x = q[0] / length, y = q[1] / length, z = q[2] / length, w = q[3] / length;
      const double turn[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                                 {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                                 {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
      for (uint32_t part = 0; part < partCount; part++) {
        const uint32_t* levels = (const uint32_t*)VerdantBlockData(block, parts[part].lods.offset);
        if (!parts[part].lods.count || !levels[0]) continue;
        const VerdantTemplateMesh* mesh = (const VerdantTemplateMesh*)VerdantBlockData(block, levels[0]);
        const uint16_t* positions = VerdantTemplateMeshGetPosition(block, mesh, &count);
        for (uint32_t v = 0; v < mesh->vertexCount; v++) {
          double local[3], p[3];
          for (int k = 0; k < 3; k++) local[k] = mesh->positionMin[k] + positions[v * 3 + k] / 65535.0 * mesh->positionRange[k];
          for (int k = 0; k < 3; k++) p[k] = base[k] + scale * (turn[k][0] * local[0] + turn[k][1] * local[1] + turn[k][2] * local[2]);
          excursion(&far, p, 0, KIND[tmpl->kind < 5 ? tmpl->kind : 0]);
        }
      }
    }
  }
  return far;
}

static int boundsCheck(const char* path, const char* name) {
  static const double AGES[4] = {0.25, 0.5, 0.75, 1};
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  int ok = 1;
  double worst = 0;
  for (int a = 0; ok && a < 4; a++) {
    char more[512];
    snprintf(more, sizeof more, "%s, \"age01\": %g, \"organsAsMesh\": true, \"roots.belowGround\": false", BOUND_BOX, AGES[a]);
    char* params = withMembers(paramsJson, paramsLength, more);
    const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
    if (!grown) {
      uint32_t length = 0;
      const char* why = VerdantError(&length);
      fprintf(stderr, "%s: in its bounds: %.*s\n", name, (int)length, why);
      ok = 0;
    } else {
      const Excursion far = plantExcursion(grown);
      if (far.far > worst) worst = far.far;
      if (far.far > BOUND_SLACK_M) {
        fprintf(stderr, "%s: at age %g a %s reaches %.4f m past its bounds\n", name, AGES[a], far.what, far.far);
        ok = 0;
      }
    }
    free(params);
    free(joinedBlock);
    joinedBlock = NULL;
  }
  if (ok) printf("ok   %s in its bounds at every age (the furthest %.4f m past)\n", name, worst);
  VerdantOutputFree();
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
  const int litterMap = argc > 1 && strcmp(argv[1], "--litter-map") == 0;
  const int everyLight = argc > 1 && strcmp(argv[1], "--lights") == 0;
  const int inBounds = argc > 1 && strcmp(argv[1], "--bounds") == 0;
  if (goldenPath || recordPath || mediumShape) first = 3;
  if (litterMap || everyLight || inBounds) first = 2;
  if (first >= argc) {
    fprintf(stderr, "verdant-check [--golden FILE | --record FILE | --medium SHAPE | --litter-map | --lights | --bounds] PRESET.json ...\n");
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
    if (litterMap) {
      failures += !litterMapCheck(argv[i], name);
      continue;
    }
    if (everyLight) {
      failures += !lightsCheck(argv[i], name);
      continue;
    }
    if (inBounds) {
      failures += !boundsCheck(argv[i], name);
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
