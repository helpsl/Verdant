/* verdant-check [--golden FILE | --record FILE | --medium SHAPE | --litter-map | --lights | --bounds | --bounds-season | --bounds-survey | --stalk-ends | --organ-mesh | --fruit-stalks | --loaded-fruit-stalks | --blade-levels | --outline-levels | --axes | --leaf-crossings] PRESET.json ...
 *
 * Grows each preset (presets/<name>.json: its "params" member, the JSON VerdantGenerate
 * takes) and prints a line of hashes of what the library gave:
 *
 *   <name> plant=<hash> forms=<hash> materials=<hash> site=<hash>
 *
 * plant is the plant's output block, its key (PlantOutput.key) taken as 0: the key holds the
 * API and generator versions and every parameter, so it moves with any of them, and keyCheck
 * checks it instead; forms every recorded organ set's form evaluated at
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
 * 0.75 and 1: each of its parts (its stems and roots as tubes, every instance's template
 * placed, its organs with organsAsMesh and its organ sets evaluated without it, each kind of
 * them on its own), as grown and under the full crop (PlantOutput.cropLoad 1), to within
 * BOUND_SLACK_M, and its fruit on their stalks' ends as grown without the bounds (no more off
 * them, nor further); and that grown there on each built-in support (environment.support.kind)
 * the plant does too and the support's shapes (PlantOutput.supports) lie inside it, their
 * radius included, and some do (a Pillar, standing outside it, and a Pod, not drawn, may have
 * none).
 *
 * --bounds-season checks the same once, at the preset's own age and season, with no support.
 *
 * --bounds-survey measures instead each preset grown once in the box as it is (its own age and
 * season): a line of how far each kind of part reaches past it (m) and how many of its fruit
 * are off their stalks, failing on none (for a sweep over every preset).
 *
 * --stalk-ends checks instead that each preset's stalks that bear a flower or fruit are never
 * left bare: through the year, each at its full size holds on its end a flower, a fruit or
 * another stalk shown then, or is closed (an unset flower's stub, fruit.pedicelAbscissionAt01).
 *
 * --organ-mesh checks instead that each preset grown with HostOptions organsAsMesh has its organ
 * mesh (PlantOutput.organMesh, its triangles by material from organMeshReproductiveFirstIndex) and
 * that it holds every organ set it records grown without the option: each vertex of a recorded or
 * linear set evaluated at the plant's age lies within 5 mm of the mesh's part of its material, and
 * with blade or frond sets the leaves part has vertices. --fruit-stalks checks that too, and
 * that every fruit's origin is within 1 mm of a stalk's end in the reproductive mesh, and each
 * stalk starts on or within 1 mm of a stem's surface or another stalk's (one on a clustered
 * twig within 20 mm of its twig cluster's template, a stand-in for the twig, counted apart).
 * --loaded-fruit-stalks checks the same under the full crop: every tube point, organ-mesh vertex
 * and instance moved by its loadOffset (PlantOutput.cropLoad 1).
 *
 * --blade-levels checks instead that each preset's blades keep their margin's lobes at the first
 * two coarse levels and their area at every level: grown with organsAsMesh at HostOptions.bladeLod
 * 0 to 5, its organ mesh's blades at 1 and 2 have at least the lobes a side most have at 0, at 1
 * their area to within 5%, as each leaf template's lods[1] does its lods[0]'s (lods[2] its lobes
 * too); at 2 to 5 their area within 10% of level 0's (a ruffled blade's: level 1's); and
 * PlantOutput.bladeFeatureDroppedM is 0 at 0, over 0 at a level that loses lobes. It prints each
 * level's triangles, area and lobes, and each leaf template's.
 *
 * --outline-levels checks instead that HostOptions.outlineToleranceM as a list gives each
 * template it shapes a full level for each tolerance: grown without it, at 0.25 mm, at 1 mm and
 * at [0.25 mm, 1 mm, 0], each leaf or fruit template with Template.lodDeviationM has three full
 * levels, the first as at 0.25 mm alone, the second as at 1 mm alone, the third (if not null) as
 * without the option, and its coarse levels after them as without it; each level's distance at
 * most its tolerance (0.25 mm, 1 mm; a blade's twice it, where its rows stop short of a sharp
 * tip); a template without lodDeviationM as at 0.25 mm alone. It prints each such template's
 * triangles and distance a level, and the grows' times.
 *
 * --axes checks instead that each preset's inflorescence axes (a stalk others start on short
 * of its end: a raceme's rachis, a cyme's or a panicle's axis) are each one stalk: one side count
 * along it, each ring square to the mean direction of the segments either side, its base ring
 * its only open edge (closed at its tip), no vertex past its tip, and no stalk carrying it on,
 * from its tip or to its base (a scape under its axis: one stalk from the scape's foot). It
 * prints the sharpest turn between an axis's segments and the largest step in radius from ring
 * to ring, and of the axes that start on a stalk's end (one turned 45 degrees or more off it,
 * as a branch) the turn and the step in radius there.
 *
 * --leaf-crossings checks instead that each preset's leaves don't cut through each other: every
 * leaf as drawn at its season (each leaf instance's template at its finest level, placed and
 * sized, and each meshed leaf of organsAsMesh, a part of the organ mesh's leaves joined by its
 * triangles), where two leaves' triangles pass through each other by more than 0.5 mm either
 * side (less is a contact), the lines where they do are at most 1 mm in all a leaf. It prints
 * the leaf pairs that cross, and how far.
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
#include <time.h>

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
static const VerdantBlock* whole(const VerdantBlock* block);
/* The grown plant's output block's bytes with PlantOutput.key taken as 0: what the plant is,
 * not the versions and parameters the key also covers, so a new API or generator version, or
 * a parameter added at a default that changes nothing, leaves it as it was. */
static uint64_t plantHash(const VerdantBlock* grown) {
  if (!grown) return fnv(FNV_OFFSET, "none", 4);
  const VerdantBlock* joined = whole(grown);
  uint8_t* copy = (uint8_t*)malloc(joined->byteCount);
  memcpy(copy, joined, joined->byteCount);
  const VerdantBlock* block = (const VerdantBlock*)copy;
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(block)->plant;
  memset(copy + ((const uint8_t*)&plant->key - copy), 0, sizeof plant->key);
  const uint64_t h = fnv(FNV_OFFSET, copy, joined->byteCount);
  free(copy);
  return h;
}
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
  const uint64_t plant = ok ? plantHash(grown) : 0;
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
    } else if (plantHash(VerdantGenerate(params, count, 1, NULL, 0)) != plant) {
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

/* The organ meshes (--organ-mesh). */
#define STALK_GAP_M 0.001
#define CLUSTER_NEAR_M 0.02
/* (the most rings a stalk's tube has: an inflorescence's axis has one a point) */
#define STALK_RINGS_MAX 128
typedef struct {
  double start[3], end[3];
  /* its rings' centres and radii along it, base first */
  double ring[STALK_RINGS_MAX][3], radius[STALK_RINGS_MAX];
  int rings;
  /* a vertex of its end ring; whether a pole closes its end (a healed stub's dome); its length
   * along its rings */
  uint32_t endVertex;
  int closed;
  double length;
} Stalk;
static int rootOf(int* parent, int i) {
  while (parent[i] != i) i = parent[i] = parent[parent[i]];
  return i;
}
/* The distance from x to a tube's surface from a to b (radii ra, rb), less than 0 within it. */
static double tubeGap(const double x[3], const double a[3], const double b[3], double ra, double rb) {
  double ab[3], ax[3], lengthSquared = 0, t = 0, gapSquared = 0;
  for (int k = 0; k < 3; k++) {
    ab[k] = b[k] - a[k];
    ax[k] = x[k] - a[k];
    lengthSquared += ab[k] * ab[k];
    t += ab[k] * ax[k];
  }
  t = lengthSquared > 0 ? t / lengthSquared : 0;
  t = t < 0 ? 0 : t > 1 ? 1
                        : t;
  for (int k = 0; k < 3; k++) gapSquared += (ax[k] - t * ab[k]) * (ax[k] - t * ab[k]);
  return sqrt(gapSquared) - (ra + t * (rb - ra));
}
/* Each stalk in a mesh (a part of it joined by its triangles whose uv's v runs 0 at its base to
 * 1 at its end, as each ring's): its rings' centres (a ring's seam vertex, u 1, left out).
 * Returns how many, the stalks malloc'd in *stalks. */
/* (the stalks among a mesh's vertices from firstVertex on) */
static size_t meshStalks(const VerdantBlock* block, const VerdantMeshStream* mesh, uint32_t firstVertex, int loaded, Stalk** stalks) {
  uint32_t count = 0, indexCount = 0;
  const float* drawn = VerdantMeshStreamGetPosition(block, mesh, &count);
  const float* loadOffset = loaded ? VerdantMeshStreamGetLoadOffset(block, mesh, &count) : NULL;
  /* (under the full crop: each vertex moved by its loadOffset) */
  float* position = (float*)malloc(sizeof(float) * 3 * (mesh->vertexCount ? mesh->vertexCount : 1));
  for (uint32_t i = 0; i < mesh->vertexCount * 3; i++) position[i] = drawn[i] + (loadOffset ? loadOffset[i] : 0);
  const float* uv = VerdantMeshStreamGetUv(block, mesh, &count);
  const uint32_t* index = VerdantMeshStreamGetIndex(block, mesh, &indexCount);
  const uint32_t vertexCount = mesh->vertexCount;
  int* parent = (int*)malloc(sizeof(int) * (vertexCount ? vertexCount : 1));
  int* ringOf = (int*)malloc(sizeof(int) * (vertexCount ? vertexCount : 1));
  for (uint32_t i = 0; i < vertexCount; i++) parent[i] = (int)i;
  for (uint32_t i = 0; i + 2 < indexCount; i += 3) {
    const int a = rootOf(parent, (int)index[i]);
    parent[rootOf(parent, (int)index[i + 1])] = a;
    parent[rootOf(parent, (int)index[i + 2])] = a;
  }
  size_t found = 0;
  *stalks = NULL;
  for (uint32_t root = firstVertex; root < vertexCount; root++) {
    if (rootOf(parent, (int)root) != (int)root) continue;
    Stalk stalk;
    double v[STALK_RINGS_MAX], sum[STALK_RINGS_MAX][4];
    stalk.rings = 0;
    int fits = 1;
    for (uint32_t i = root; i < vertexCount && fits; i++) {
      if (rootOf(parent, (int)i) != (int)root || uv[i * 2] >= 1) continue;
      int ring = -1;
      for (int r = 0; r < stalk.rings; r++)
        if (fabs(v[r] - uv[i * 2 + 1]) < 1e-6) ring = r;
      if (ring < 0) {
        if (stalk.rings == STALK_RINGS_MAX) fits = 0;
        if (!fits) break;
        ring = stalk.rings++;
        v[ring] = uv[i * 2 + 1];
        memset(sum[ring], 0, sizeof sum[ring]);
      }
      ringOf[i] = ring;
      for (int k = 0; k < 3; k++) sum[ring][k] += position[i * 3 + k];
      sum[ring][3]++;
    }
    if (!fits || stalk.rings < 2) continue;
    /* the rings in order along it */
    int order[STALK_RINGS_MAX];
    for (int r = 0; r < stalk.rings; r++) order[r] = r;
    for (int a = 0; a < stalk.rings; a++)
      for (int b = a + 1; b < stalk.rings; b++)
        if (v[order[b]] < v[order[a]]) {
          const int swap = order[a];
          order[a] = order[b];
          order[b] = swap;
        }
    if (v[order[0]] != 0 || v[order[stalk.rings - 1]] != 1) continue;
    for (int r = 0; r < stalk.rings; r++) {
      for (int k = 0; k < 3; k++) stalk.ring[r][k] = sum[order[r]][k] / sum[order[r]][3];
      stalk.radius[r] = 0;
    }
    for (uint32_t i = root; i < vertexCount; i++) {
      if (rootOf(parent, (int)i) != (int)root || uv[i * 2] >= 1) continue;
      for (int r = 0; r < stalk.rings; r++)
        if (order[r] == ringOf[i]) {
          double d = 0;
          for (int k = 0; k < 3; k++) d += (position[i * 3 + k] - stalk.ring[r][k]) * (position[i * 3 + k] - stalk.ring[r][k]);
          if (sqrt(d) > stalk.radius[r]) stalk.radius[r] = sqrt(d);
        }
    }
    memcpy(stalk.start, stalk.ring[0], sizeof stalk.start);
    memcpy(stalk.end, stalk.ring[stalk.rings - 1], sizeof stalk.end);
    stalk.endVertex = root;
    stalk.closed = 0;
    stalk.length = 0;
    for (int r = 0; r + 1 < stalk.rings; r++) {
      double d = 0;
      for (int k = 0; k < 3; k++) d += (stalk.ring[r + 1][k] - stalk.ring[r][k]) * (stalk.ring[r + 1][k] - stalk.ring[r][k]);
      stalk.length += sqrt(d);
    }
    for (uint32_t i = root; i < vertexCount; i++) {
      if (rootOf(parent, (int)i) != (int)root || uv[i * 2 + 1] != 1) continue;
      double d = 0;
      for (int k = 0; k < 3; k++) d += (position[i * 3 + k] - stalk.end[k]) * (position[i * 3 + k] - stalk.end[k]);
      /* (a closed end's pole or point lies on the axis: a stub's dome at u 1, an axis's tip at 0.5) */
      if (sqrt(d) < 0.9 * stalk.radius[stalk.rings - 1] || sqrt(d) < 1e-9)
        stalk.closed = 1;
      else if (uv[i * 2] < 1)
        stalk.endVertex = i;
    }
    *stalks = (Stalk*)realloc(*stalks, sizeof(Stalk) * (found + 1));
    (*stalks)[found++] = stalk;
  }
  free(parent);
  free(ringOf);
  free(position);
  return found;
}
/* A mesh's vertices by cells of ORGAN_MATCH_M, to find a vertex near a place. */
#define ORGAN_MATCH_M 0.005
#define GRID_SLOTS 65536
typedef struct {
  const float* position;
  int* head; /* GRID_SLOTS: the first vertex in a slot's cells, -1 none */
  int* next;
} VertexGrid;
static uint32_t gridSlot(long x, long y, long z) { return (uint32_t)((x * 73856093L) ^ (y * 19349663L) ^ (z * 83492791L)) % GRID_SLOTS; }
static long gridCell(double coordinate) { return (long)floor(coordinate / ORGAN_MATCH_M); }
/* (of a mesh's vertices firstVertex to endVertex) */
static void gridOf(VertexGrid* grid, const VerdantBlock* block, const VerdantMeshStream* mesh, uint32_t firstVertex, uint32_t endVertex) {
  uint32_t count = 0;
  grid->position = VerdantMeshStreamGetPosition(block, mesh, &count);
  grid->head = (int*)malloc(sizeof(int) * GRID_SLOTS);
  grid->next = (int*)malloc(sizeof(int) * (mesh->vertexCount + 1));
  for (int i = 0; i < GRID_SLOTS; i++) grid->head[i] = -1;
  for (uint32_t i = firstVertex; i < endVertex; i++) {
    const uint32_t slot = gridSlot(gridCell(grid->position[i * 3]), gridCell(grid->position[i * 3 + 1]), gridCell(grid->position[i * 3 + 2]));
    grid->next[i] = grid->head[slot];
    grid->head[slot] = (int)i;
  }
}
/* The furthest any vertex of mesh lies from the grid's nearest (ORGAN_MATCH_M and more: further
 * than the cells round it reach). */
static double gridFurthest(const VertexGrid* grid, const VerdantBlock* block, const VerdantMeshStream* mesh) {
  uint32_t count = 0;
  const float* position = VerdantMeshStreamGetPosition(block, mesh, &count);
  double furthest = 0;
  for (uint32_t i = 0; i < mesh->vertexCount; i++) {
    double nearest = INFINITY;
    const long cx = gridCell(position[i * 3]), cy = gridCell(position[i * 3 + 1]), cz = gridCell(position[i * 3 + 2]);
    for (long dx = -1; dx <= 1; dx++)
      for (long dy = -1; dy <= 1; dy++)
        for (long dz = -1; dz <= 1; dz++)
          for (int j = grid->head[gridSlot(cx + dx, cy + dy, cz + dz)]; j >= 0; j = grid->next[j]) {
            double d = 0;
            for (int k = 0; k < 3; k++) d += (position[i * 3 + k] - grid->position[j * 3 + k]) * (position[i * 3 + k] - grid->position[j * 3 + k]);
            if (d < nearest) nearest = d;
          }
    nearest = sqrt(nearest);
    if (!(nearest <= ORGAN_MATCH_M)) return INFINITY;
    if (nearest > furthest) furthest = nearest;
  }
  return furthest;
}
/* The nearest any vertex of a twig cluster's template (its first level placed by its instance)
 * lies to a place: a stalk on a clustered twig starts on its cluster, a stand-in for the twig
 * (habit.clusterMaxSizeRatio), not on the twig's own surface. */
static double clusterGap(const VerdantBlock* block, const double at[3], int loaded) {
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantPlantOutput* plant = &result->plant;
  uint32_t count = 0, templateCount = 0, setCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  double nearest = INFINITY;
  for (uint32_t s = 0; s < setCount; s++) {
    const VerdantTemplate* tmpl = NULL;
    for (uint32_t i = 0; i < templateCount; i++)
      if (templates[i].id == sets[s].templateId) tmpl = &templates[i];
    if (!tmpl || tmpl->kind != VerdantTemplateKindCluster) continue;
    uint32_t partCount = 0;
    const VerdantTemplatePart* parts = VerdantTemplateGetParts(block, tmpl, &partCount);
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    const int16_t* loadOffset = loaded ? VerdantInstanceSetGetLoadOffset(block, &sets[s], &count) : NULL;
    const double* loadOffsetMax = loadOffset ? VerdantInstanceSetGetLoadOffsetMax(block, &sets[s]) : NULL;
    for (uint32_t i = 0; i < sets[s].count; i++) {
      const uint8_t* row = instances + (size_t)i * 24;
      double base[3], q[4];
      uint16_t value = 0;
      int16_t rotation[4];
      for (int k = 0; k < 3; k++) {
        memcpy(&value, row + k * 2, 2);
        base[k] = sets[s].positionMin[k] + value / 65535.0 * sets[s].positionRange[k] + (loadOffsetMax ? loadOffset[i * 3 + k] / 32767.0 * *loadOffsetMax : 0);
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
          double local[3], d = 0;
          for (int k = 0; k < 3; k++) local[k] = mesh->positionMin[k] + positions[v * 3 + k] / 65535.0 * mesh->positionRange[k];
          for (int k = 0; k < 3; k++) {
            const double p = base[k] + scale * (turn[k][0] * local[0] + turn[k][1] * local[1] + turn[k][2] * local[2]);
            d += (p - at[k]) * (p - at[k]);
          }
          if (sqrt(d) < nearest) nearest = sqrt(d);
        }
      }
    }
  }
  return nearest;
}
/* The preset grown with HostOptions organsAsMesh (and trueNormals, roots above ground left out)
 * has its organ mesh; its reproductive part holds every reproductive organ set's organs; every
 * fruit's origin is within STALK_GAP_M of a stalk's end, and each stalk starts on or within
 * STALK_GAP_M of a stem's surface (a tube that is no root's) or another stalk's. */
static int organMeshCheck(const char* path, const char* name, int fruitStalks, int loaded) {
  size_t size = 0, paramsLength = 0;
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
  /* the plant as a host drawing its organ sets has it, and with the option */
  char* params = withMembers(paramsJson, paramsLength, "\"trueNormals\": true, \"roots.belowGround\": false");
  const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  free(params);
  /* (kept: evaluating a form or growing again replaces the output) */
  uint8_t* keptSets = grown ? (uint8_t*)malloc(grown->byteCount) : NULL;
  if (keptSets) memcpy(keptSets, grown, grown->byteCount);
  const VerdantBlock* setsBlock = (const VerdantBlock*)keptSets;
  params = withMembers(paramsJson, paramsLength, "\"organsAsMesh\": true, \"trueNormals\": true, \"roots.belowGround\": false");
  grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  free(params);
  uint8_t* kept = grown ? (uint8_t*)malloc(grown->byteCount) : NULL;
  if (kept) memcpy(kept, grown, grown->byteCount);
  const VerdantBlock* block = (const VerdantBlock*)kept;
  const VerdantPlantOutput* plant = block ? &VerdantPlantResultOf(block)->plant : NULL;
  const VerdantMeshStream* organs = plant ? VerdantPlantOutputGetOrganMesh(block, plant) : NULL;
  int ok = setsBlock && organs;
  if (!ok) fprintf(stderr, "%s: did not grow, or no organ mesh with organsAsMesh\n", name);
  /* its leaves material's vertices, then its reproductive material's: the first vertex of the
   * triangles from organMeshReproductiveFirstIndex on */
  uint32_t indexCount = 0, reproductiveFirstVertex = organs ? organs->vertexCount : 0, leafVertexCount = 0;
  const uint32_t* organIndex = organs ? VerdantMeshStreamGetIndex(block, organs, &indexCount) : NULL;
  if (ok && plant->organMeshReproductiveFirstIndex > indexCount) {
    fprintf(stderr, "%s: organMeshReproductiveFirstIndex %u is past the organ mesh's %u indices\n", name, plant->organMeshReproductiveFirstIndex, indexCount);
    ok = 0;
  }
  for (uint32_t i = ok ? plant->organMeshReproductiveFirstIndex : indexCount; i < indexCount; i++)
    if (organIndex[i] < reproductiveFirstVertex) reproductiveFirstVertex = organIndex[i];
  for (uint32_t i = 0; ok && i < plant->organMeshReproductiveFirstIndex; i++) {
    if (organIndex[i] >= reproductiveFirstVertex) {
      fprintf(stderr, "%s: a leaves triangle of the organ mesh uses a reproductive vertex\n", name);
      ok = 0;
    }
    if (organIndex[i] + 1 > leafVertexCount) leafVertexCount = organIndex[i] + 1;
  }
  const VerdantPlantOutput* setsPlant = ok ? &VerdantPlantResultOf(setsBlock)->plant : NULL;
  /* every organ set's organs at the plant's age, each vertex near one of its material's mesh */
  uint32_t setCount = 0, count = 0;
  const VerdantOrganSet* sets = ok ? VerdantPlantOutputGetOrganSets(setsBlock, setsPlant, &setCount) : NULL;
  VertexGrid grids[2] = {{NULL, NULL, NULL}, {NULL, NULL, NULL}};
  if (ok) {
    gridOf(&grids[0], block, organs, 0, reproductiveFirstVertex);
    gridOf(&grids[1], block, organs, reproductiveFirstVertex, organs->vertexCount);
  }
  int setsSeen[4] = {0, 0, 0, 0};
  double furthest = 0;
  for (uint32_t i = 0; ok && i < setCount; i++) {
    const VerdantRecordedOrganSet* recorded = VerdantOrganSetAsRecordedOrganSet(setsBlock, &sets[i]);
    const VerdantLinearOrganSet* linear = VerdantOrganSetAsLinearOrganSet(setsBlock, &sets[i]);
    const VerdantBladeOrganSet* blades = VerdantOrganSetAsBladeOrganSet(setsBlock, &sets[i]);
    const VerdantFrondOrganSet* fronds = VerdantOrganSetAsFrondOrganSet(setsBlock, &sets[i]);
    setsSeen[sets[i].kind < 4 ? sets[i].kind : 0]++;
    /* the shaders' sets (BladeOrganSet, FrondOrganSet): the option builds their organs into the
     * leaf mesh as they grow, which can't be empty */
    if ((blades && blades->organCount) || (fronds && fronds->organCount)) {
      if (!leafVertexCount) {
        fprintf(stderr, "%s: organ set %u's blades or fronds are not in the organ mesh\n", name, i);
        ok = 0;
      }
      continue;
    }
    const VerdantBlock* evaluated = NULL;
    const VerdantMeshStream* mesh = NULL;
    uint32_t handle = 0;
    int material = 0;
    if (linear) {
      mesh = &linear->mesh;
      evaluated = setsBlock;
      material = linear->material;
    } else if (recorded) {
      const uint8_t* form = VerdantRecordedOrganSetGetForm(setsBlock, recorded, &count);
      handle = VerdantFormLoad(form, count);
      const double ageFraction = setsPlant->age / recorded->years;
      evaluated = handle ? whole(VerdantFormEvaluate(handle, ageFraction < 1 ? ageFraction : 1)) : NULL;
      mesh = evaluated ? VerdantMeshStreamOf(evaluated) : NULL;
      material = recorded->material;
    }
    if (mesh) {
      const double off = gridFurthest(&grids[material == VerdantOrganMaterialReproductive], evaluated, mesh);
      if (off > furthest) furthest = off;
      if (!(off <= ORGAN_MATCH_M)) {
        fprintf(stderr, "%s: organ set %u (%s) is not in its organ mesh: a vertex %.4f m from it\n", name, i, material == VerdantOrganMaterialReproductive ? "reproductive" : "leaves", off);
        ok = 0;
      }
    }
    if (handle) VerdantFormFree(handle);
  }
  for (int g = 0; g < 2; g++) {
    free(grids[g].next);
    free(grids[g].head);
  }
  Stalk* stalks = NULL;
  const size_t stalkCount = ok && fruitStalks ? meshStalks(block, organs, reproductiveFirstVertex, loaded, &stalks) : 0;
  /* the fruit, each within STALK_GAP_M of a stalk's end */
  uint32_t templateCount = 0, instanceSetCount = 0;
  const VerdantTemplate* templates = ok ? VerdantPlantResultGetTemplates(block, VerdantPlantResultOf(block), &templateCount) : NULL;
  const VerdantInstanceSet* instanceSets = ok ? VerdantPlantOutputGetInstanceSets(block, plant, &instanceSetCount) : NULL;
  int fruitCount = 0, loose = 0;
  double worstFruit = 0, mostTurn = 0;
  for (uint32_t s = 0; ok && fruitStalks && s < instanceSetCount; s++) {
    int fruitSet = 0;
    for (uint32_t t = 0; t < templateCount; t++)
      if (templates[t].id == instanceSets[s].templateId && templates[t].kind == VerdantTemplateKindFruit) fruitSet = 1;
    if (!fruitSet || instanceSets[s].litter) continue;
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &instanceSets[s], &count);
    const int16_t* loadOffset = loaded ? VerdantInstanceSetGetLoadOffset(block, &instanceSets[s], &count) : NULL;
    const double* loadOffsetMax = loadOffset ? VerdantInstanceSetGetLoadOffsetMax(block, &instanceSets[s]) : NULL;
    const int16_t* loadTurn = loaded ? VerdantInstanceSetGetLoadTurn(block, &instanceSets[s], &count) : NULL;
    const double* loadTurnMax = loadTurn ? VerdantInstanceSetGetLoadTurnMax(block, &instanceSets[s]) : NULL;
    for (uint32_t i = 0; i < instanceSets[s].count; i++) {
      double origin[3], nearest = INFINITY, turn = 0;
      for (int k = 0; loadTurnMax && k < 3; k++) turn += (loadTurn[i * 3 + k] / 32767.0 * *loadTurnMax) * (loadTurn[i * 3 + k] / 32767.0 * *loadTurnMax);
      if (sqrt(turn) > mostTurn) mostTurn = sqrt(turn);
      for (int k = 0; k < 3; k++) {
        uint16_t code = 0;
        memcpy(&code, instances + (size_t)i * 24 + k * 2, 2);
        origin[k] = instanceSets[s].positionMin[k] + code / 65535.0 * instanceSets[s].positionRange[k] + (loadOffsetMax ? loadOffset[i * 3 + k] / 32767.0 * *loadOffsetMax : 0);
      }
      for (size_t j = 0; j < stalkCount; j++) {
        double d = 0;
        for (int k = 0; k < 3; k++) d += (origin[k] - stalks[j].end[k]) * (origin[k] - stalks[j].end[k]);
        if (sqrt(d) < nearest) nearest = sqrt(d);
      }
      fruitCount++;
      if (nearest > worstFruit) worstFruit = nearest;
      /* (an instance's place is quantised to 1/65535 of its set's box) */
      double tolerance = STALK_GAP_M;
      for (int k = 0; k < 3; k++) tolerance += instanceSets[s].positionRange[k] / 65535;
      if (!(nearest <= tolerance)) loose++;
    }
  }
  /* the stalks, each starting on a stem or another stalk */
  const VerdantTubeSet* tubes = plant ? &plant->tubes : NULL;
  uint32_t tubeBytes = 0, pointBytes = 0;
  const uint8_t* tubeRecords = ok ? VerdantTubeSetGetTubes(block, tubes, &tubeBytes) : NULL;
  const uint8_t* points = ok ? VerdantTubeSetGetPoints(block, tubes, &pointBytes) : NULL;
  const int16_t* tubeLoadOffset = ok && loaded ? VerdantTubeSetGetLoadOffset(block, tubes, &pointBytes) : NULL;
  const double* tubeLoadOffsetMax = tubeLoadOffset ? VerdantTubeSetGetLoadOffsetMax(block, tubes) : NULL;
  double tubeTolerance = tubes ? tubes->radiusMax / 65535 : 0;
  for (int k = 0; tubes && k < 3; k++) tubeTolerance += tubes->positionRange[k] / 65535;
  int adrift = 0, onClusters = 0;
  double worstStart = -INFINITY, worstCluster = 0;
  for (size_t j = 0; ok && j < stalkCount; j++) {
    double gap = INFINITY;
    for (uint32_t i = 0; i < tubes->tubeCount; i++) {
      const uint8_t* record = tubeRecords + (size_t)i * 16;
      if (record[15] & 16) continue;
      uint32_t first = 0;
      uint16_t drawn = 0;
      memcpy(&first, record, 4);
      memcpy(&drawn, record + 4, 2);
      double previous[3] = {0, 0, 0}, previousRadius = 0;
      for (uint32_t p = first; p < first + drawn && p < tubes->pointCount; p++) {
        double at[3];
        uint16_t code = 0;
        for (int k = 0; k < 3; k++) {
          memcpy(&code, points + (size_t)p * 16 + k * 2, 2);
          at[k] = tubes->positionMin[k] + code / 65535.0 * tubes->positionRange[k] + (tubeLoadOffsetMax ? tubeLoadOffset[(size_t)p * 3 + k] / 32767.0 * *tubeLoadOffsetMax : 0);
        }
        memcpy(&code, points + (size_t)p * 16 + 8, 2);
        const double radius = code / 65535.0 * tubes->radiusMax;
        const double d = tubeGap(stalks[j].start, p == first ? at : previous, at, p == first ? radius : previousRadius, radius) - tubeTolerance;
        if (d < gap) gap = d;
        memcpy(previous, at, sizeof previous);
        previousRadius = radius;
      }
    }
    for (size_t o = 0; o < stalkCount; o++)
      for (int r = 0; o != j && r + 1 < stalks[o].rings; r++) {
        const double d = tubeGap(stalks[j].start, stalks[o].ring[r], stalks[o].ring[r + 1], stalks[o].radius[r], stalks[o].radius[r + 1]);
        if (d < gap) gap = d;
      }
    if (!(gap <= STALK_GAP_M)) {
      const double off = clusterGap(block, stalks[j].start, loaded);
      if (off <= CLUSTER_NEAR_M) {
        onClusters++;
        if (off > worstCluster) worstCluster = off;
        continue;
      }
      adrift++;
    }
    if (gap > worstStart) worstStart = gap;
  }
  if (ok && fruitStalks && (loose || adrift || !fruitCount || !stalkCount)) {
    fprintf(stderr, "%s: of %d fruit %d not on a stalk's end (the furthest %.4f m off one); of %zu stalks %d not on a stem or stalk (the furthest %.4f m off)\n", name, fruitCount, loose, worstFruit, stalkCount,
            adrift, worstStart);
    ok = 0;
  }
  if (ok) {
    printf("ok   %s organ mesh: %u leaf and %u reproductive vertices hold its %d blade, %d linear, %d frond and %d recorded organ sets (each vertex within %.4f m)", name, reproductiveFirstVertex,
           organs->vertexCount - reproductiveFirstVertex, setsSeen[VerdantOrganSetKindBladeOrganSet], setsSeen[VerdantOrganSetKindLinearOrganSet], setsSeen[VerdantOrganSetKindFrondOrganSet],
           setsSeen[VerdantOrganSetKindRecordedOrganSet], furthest);
    if (fruitStalks) printf("; %d fruit on %zu stalks (the furthest %.5f m off a stalk's end), each stalk on a stem or stalk (the furthest %.5f m off)", fruitCount, stalkCount, worstFruit, worstStart);
    if (loaded) printf(", the fruit turned under the crop by up to %.3f rad", mostTurn);
    if (fruitStalks && onClusters) printf(", %d on twig clusters (each within %.4f m of a cluster's vertex)", onClusters, worstCluster);
    printf("\n");
  }
  free(stalks);
  free(kept);
  free(keptSets);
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

/* --stalk-ends: the stalks that bear a flower or fruit (one's place within STALK_GAP_M of the
 * stalk's end) through the year: at each of STALK_SEASONS seasons each such stalk at its full size
 * (its organ timeline's size 1) holds on its end a flower or fruit shown then (an organ
 * timeline's size over 0, a fruit's between its t0 and t3) or another stalk shown then, or is
 * closed (a healed stub); none is left bare. It says how many are stubs and their lengths. */
#define STALK_SEASONS 48
static double rampOf(double season, double a, double b) {
  if (b <= a) return season >= a ? 1 : 0;
  const double t = (season - a) / (b - a);
  return t < 0 ? 0 : t > 1 ? 1
                           : t;
}
static double organSize(const double times[4], double season) { return season < times[2] ? rampOf(season, times[0], times[1]) : 1 - rampOf(season, times[2], times[3]); }
typedef struct {
  double at[3], times[4];
  int fruit;
} Borne;
static int stalkEndsCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  char* params = withMembers(paramsJson, paramsLength, "\"organsAsMesh\": true, \"roots.belowGround\": false");
  const VerdantBlock* block = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  free(params);
  const VerdantPlantOutput* plant = block ? &VerdantPlantResultOf(block)->plant : NULL;
  const VerdantMeshStream* organs = plant ? VerdantPlantOutputGetOrganMesh(block, plant) : NULL;
  uint32_t count = 0, indexCount = 0;
  const float* timeline = organs ? VerdantMeshStreamGetTimeline(block, organs, &count) : NULL;
  if (!organs || !timeline || count < organs->vertexCount * 4) {
    fprintf(stderr, "%s: did not grow, or no organ mesh with timelines\n", name);
    free(joinedBlock);
    joinedBlock = NULL;
    free(json);
    return 0;
  }
  const uint32_t* organIndex = VerdantMeshStreamGetIndex(block, organs, &indexCount);
  uint32_t reproductiveFirstVertex = organs->vertexCount;
  for (uint32_t i = plant->organMeshReproductiveFirstIndex; i < indexCount; i++)
    if (organIndex[i] < reproductiveFirstVertex) reproductiveFirstVertex = organIndex[i];
  Stalk* stalks = NULL;
  const size_t stalkCount = meshStalks(block, organs, reproductiveFirstVertex, 0, &stalks);
  /* the flowers and fruit, each with its place and times */
  uint32_t templateCount = 0, setCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, VerdantPlantResultOf(block), &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  Borne* borne = NULL;
  size_t borneCount = 0;
  double placeTolerance = STALK_GAP_M;
  for (uint32_t s = 0; s < setCount; s++) {
    int kind = -1;
    for (uint32_t t = 0; t < templateCount; t++)
      if (templates[t].id == sets[s].templateId) kind = templates[t].kind;
    if ((kind != VerdantTemplateKindFlower && kind != VerdantTemplateKindFruit) || sets[s].litter) continue;
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    const uint8_t* codes = VerdantInstanceSetGetTimeline(block, &sets[s], &count);
    if (!count) codes = NULL;
    const double* timeMin = VerdantInstanceSetGetTimelineMin(block, &sets[s]);
    const double* timeRange = VerdantInstanceSetGetTimelineRange(block, &sets[s]);
    double tolerance = STALK_GAP_M;
    for (int k = 0; k < 3; k++) tolerance += sets[s].positionRange[k] / 65535;
    if (tolerance > placeTolerance) placeTolerance = tolerance;
    borne = (Borne*)realloc(borne, sizeof(Borne) * (borneCount + sets[s].count + 1));
    for (uint32_t i = 0; i < sets[s].count; i++) {
      Borne* item = &borne[borneCount++];
      item->fruit = kind == VerdantTemplateKindFruit;
      for (int k = 0; k < 3; k++) {
        uint16_t code = 0;
        memcpy(&code, instances + (size_t)i * 24 + k * 2, 2);
        item->at[k] = sets[s].positionMin[k] + code / 65535.0 * sets[s].positionRange[k];
      }
      for (int k = 0; k < 4; k++) {
        const int code = codes ? codes[(size_t)i * 4 + k] : -1;
        item->times[k] = code == 0 ? -2 : code == 255 ? 3
                                      : code < 0      ? (timeMin ? timeMin[k] : -2)
                                                      : timeMin[k] + (code - 1) / 253.0 * timeRange[k];
      }
    }
  }
  int pedicels = 0, bare = 0, stubs = 0;
  double shortestStub = INFINITY, longestStub = 0;
  for (size_t j = 0; j < stalkCount; j++) {
    int bears = 0;
    for (size_t b = 0; b < borneCount && !bears; b++) {
      double d = 0;
      for (int k = 0; k < 3; k++) d += (borne[b].at[k] - stalks[j].end[k]) * (borne[b].at[k] - stalks[j].end[k]);
      bears = sqrt(d) <= placeTolerance;
    }
    if (stalks[j].closed) {
      stubs++;
      if (stalks[j].length < shortestStub) shortestStub = stalks[j].length;
      if (stalks[j].length > longestStub) longestStub = stalks[j].length;
    }
    if (!bears) continue;
    pedicels++;
    double times[4];
    for (int k = 0; k < 4; k++) times[k] = timeline[stalks[j].endVertex * 4 + k];
    int isBare = 0;
    for (int n = 0; n < STALK_SEASONS && !isBare && !stalks[j].closed; n++) {
      const double season = (n + 0.5) / STALK_SEASONS;
      if (organSize(times, season) < 1 - 1e-6) continue;
      int held = 0;
      for (size_t b = 0; b < borneCount && !held; b++) {
        double d = 0;
        for (int k = 0; k < 3; k++) d += (borne[b].at[k] - stalks[j].end[k]) * (borne[b].at[k] - stalks[j].end[k]);
        if (sqrt(d) > placeTolerance) continue;
        held = borne[b].fruit ? !(season >= borne[b].times[3] || season < borne[b].times[0]) : organSize(borne[b].times, season) > 0;
      }
      for (size_t o = 0; o < stalkCount && !held; o++) {
        if (o == j) continue;
        double d = 0, other[4];
        for (int k = 0; k < 3; k++) d += (stalks[o].start[k] - stalks[j].end[k]) * (stalks[o].start[k] - stalks[j].end[k]);
        for (int k = 0; k < 4; k++) other[k] = timeline[stalks[o].endVertex * 4 + k];
        held = sqrt(d) <= STALK_GAP_M + stalks[j].radius[stalks[j].rings - 1] && organSize(other, season) > 0;
      }
      if (!held) isBare = 1;
    }
    bare += isBare;
  }
  const int ok = pedicels > 0 && !bare;
  if (!ok)
    fprintf(stderr, "%s: of %d stalks bearing a flower or fruit %d left bare on their own at some season (%zu stalks, %d closed)\n", name, pedicels, bare, stalkCount, stubs);
  else {
    printf("ok   %s stalk ends: %d stalks bearing a flower or fruit, none left bare (%zu stalks, %d with a closed end", name, pedicels, stalkCount, stubs);
    if (stubs) printf(", %.4f .. %.4f m long", shortestStub, longestStub);
    printf(")\n");
  }
  free(borne);
  free(stalks);
  free(joinedBlock);
  joinedBlock = NULL;
  VerdantOutputFree();
  free(json);
  return ok;
}

/* --bounds: the growing space each preset is grown in (environment.bounds.primitives, a box
 * 0.59 x 0.44 x 1.25 m from the ground up), and how far past it the plant may reach: a leaf's
 * base on the bark of a stem at the bound, a stalk between the points it is fitted at, the
 * crop's bend and quantisation. */
#define BOUND_SLACK_M 0.002
static const double BOUND_LOW[3] = {-0.295, 0, -0.625}, BOUND_HIGH[3] = {0.295, 0.44, 0.625};
static const char* const BOUND_BOX = "\"environment.bounds.primitives\": [{\"center\": [0, 0.22, 0], \"halfAxes\": [[0.295, 0, 0], [0, 0.22, 0], [0, 0, 0.625]], \"radiusM\": 0}]";
static const char* const NO_BOUNDS = "\"environment.bounds.primitives\": []";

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
static void meshExcursion(Excursion* far, const VerdantBlock* block, const VerdantMeshStream* mesh, const char* what, int loaded) {
  uint32_t count = 0;
  const float* positions = mesh ? VerdantMeshStreamGetPosition(block, mesh, &count) : NULL;
  const float* loadOffset = mesh && loaded ? VerdantMeshStreamGetLoadOffset(block, mesh, &count) : NULL;
  if (!count) loadOffset = NULL;
  for (uint32_t i = 0; positions && i < mesh->vertexCount; i++) {
    double p[3] = {positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
    for (int k = 0; loadOffset && k < 3; k++) p[k] += loadOffset[i * 3 + k];
    excursion(far, p, 0, what);
  }
}
/* v turned by the rotation vector r (its axis times its angle, radians) */
static void turnBy(double v[3], const double r[3]) {
  const double angle = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
  if (!(angle > 0)) return;
  const double a[3] = {r[0] / angle, r[1] / angle, r[2] / angle}, c = cos(angle), sn = sin(angle), along = a[0] * v[0] + a[1] * v[1] + a[2] * v[2];
  const double cross[3] = {a[1] * v[2] - a[2] * v[1], a[2] * v[0] - a[0] * v[2], a[0] * v[1] - a[1] * v[0]};
  for (int k = 0; k < 3; k++) v[k] = v[k] * c + cross[k] * sn + a[k] * along * (1 - c);
}
/* The parts a plant's reach past its bounds is told by: its tubes (stems, and roots: a tube
 * record's bit 4), the organ mesh (organsAsMesh) as a whole, and, from the plant grown without
 * it, each recorded organ set by its kind (a form's byte 8, OrganKind in the core: this build's)
 * and each instance by its template's kind. */
enum { PART_STEM,
       PART_ROOT,
       PART_ORGANS,
       PART_BLADE,
       PART_FROND,
       PART_LINEAR,
       PART_TENDRIL,
       PART_STOLON,
       PART_STALK,
       PART_LEAF,
       PART_NEEDLES,
       PART_CLUSTER,
       PART_FLOWER,
       PART_FRUIT,
       PART_COUNT };
static const char* const PART_NAME[PART_COUNT] = {"stem", "root", "organ", "blade", "frond", "linear", "tendril", "stolon", "stalk", "leaf", "needles", "cluster", "flower", "fruit"};
typedef struct Reach {
  Excursion part[PART_COUNT];
  /* the fruit, and how many lie off a stalk's end (further than STALK_GAP_M and their
   * quantisation), the furthest off */
  int fruit, fruitOff;
  double fruitOffFar;
} Reach;
/* the tubes (each point and its radius), every instance's template (its first level placed)
 * and the organs (HostOptions organsAsMesh); loaded: each moved as under the full crop
 * (PlantOutput.cropLoad 1: loadOffset, an instance also turned by its loadTurn) */
static void plantExcursion(Reach* reach, const VerdantBlock* block, int loaded) {
  static const int KIND[5] = {PART_LEAF, PART_NEEDLES, PART_CLUSTER, PART_FLOWER, PART_FRUIT};
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantPlantOutput* plant = &result->plant;
  const VerdantTubeSet* tubes = &plant->tubes;
  uint32_t count = 0, tubeBytes = 0;
  const uint8_t* points = VerdantTubeSetGetPoints(block, tubes, &count);
  const uint8_t* tubeRecords = VerdantTubeSetGetTubes(block, tubes, &tubeBytes);
  const int16_t* tubeLoad = loaded ? VerdantTubeSetGetLoadOffset(block, tubes, &count) : NULL;
  const double* tubeLoadMax = tubeLoad && count ? VerdantTubeSetGetLoadOffsetMax(block, tubes) : NULL;
  for (uint32_t t = 0; t < tubes->tubeCount; t++) {
    const uint8_t* record = tubeRecords + (size_t)t * 16;
    uint32_t firstPoint = 0;
    uint16_t drawn = 0;
    memcpy(&firstPoint, record, 4);
    memcpy(&drawn, record + 4, 2);
    Excursion* part = &reach->part[record[15] & 16 ? PART_ROOT : PART_STEM];
    for (uint32_t j = firstPoint; j < firstPoint + drawn && j < tubes->pointCount; j++) {
      double p[3];
      uint16_t value = 0;
      for (int k = 0; k < 3; k++) {
        memcpy(&value, points + (size_t)j * 16 + k * 2, 2);
        p[k] = tubes->positionMin[k] + value / 65535.0 * tubes->positionRange[k] + (tubeLoadMax ? tubeLoad[(size_t)j * 3 + k] / 32767.0 * *tubeLoadMax : 0);
      }
      memcpy(&value, points + (size_t)j * 16 + 8, 2);
      excursion(part, p, value / 65535.0 * tubes->radiusMax, "tube");
    }
  }
  meshExcursion(&reach->part[PART_ORGANS], block, VerdantPlantOutputGetOrganMesh(block, plant), "organ", loaded);
  uint32_t templateCount = 0, setCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  for (uint32_t s = 0; s < setCount; s++) {
    const VerdantTemplate* tmpl = NULL;
    for (uint32_t i = 0; i < templateCount; i++)
      if (templates[i].id == sets[s].templateId) tmpl = &templates[i];
    if (!tmpl || sets[s].litter) continue;
    Excursion* part = &reach->part[KIND[tmpl->kind < 5 ? tmpl->kind : 0]];
    uint32_t partCount = 0;
    const VerdantTemplatePart* parts = VerdantTemplateGetParts(block, tmpl, &partCount);
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    const int16_t* moveLoad = loaded ? VerdantInstanceSetGetLoadOffset(block, &sets[s], &count) : NULL;
    const double* moveLoadMax = moveLoad && count ? VerdantInstanceSetGetLoadOffsetMax(block, &sets[s]) : NULL;
    const int16_t* turnLoad = loaded ? VerdantInstanceSetGetLoadTurn(block, &sets[s], &count) : NULL;
    const double* turnLoadMax = turnLoad && count ? VerdantInstanceSetGetLoadTurnMax(block, &sets[s]) : NULL;
    for (uint32_t i = 0; i < sets[s].count; i++) {
      const uint8_t* row = instances + (size_t)i * 24;
      double base[3], q[4], loadTurn[3] = {0, 0, 0};
      uint16_t value = 0;
      int16_t rotation[4];
      for (int k = 0; k < 3; k++) {
        memcpy(&value, row + k * 2, 2);
        base[k] = sets[s].positionMin[k] + value / 65535.0 * sets[s].positionRange[k] + (moveLoadMax ? moveLoad[(size_t)i * 3 + k] / 32767.0 * *moveLoadMax : 0);
        if (turnLoadMax) loadTurn[k] = turnLoad[(size_t)i * 3 + k] / 32767.0 * *turnLoadMax;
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
      for (uint32_t piece = 0; piece < partCount; piece++) {
        const uint32_t* levels = (const uint32_t*)VerdantBlockData(block, parts[piece].lods.offset);
        if (!parts[piece].lods.count || !levels[0]) continue;
        const VerdantTemplateMesh* mesh = (const VerdantTemplateMesh*)VerdantBlockData(block, levels[0]);
        const uint16_t* positions = VerdantTemplateMeshGetPosition(block, mesh, &count);
        for (uint32_t v = 0; v < mesh->vertexCount; v++) {
          double local[3], p[3];
          for (int k = 0; k < 3; k++) local[k] = mesh->positionMin[k] + positions[v * 3 + k] / 65535.0 * mesh->positionRange[k];
          double offset[3];
          for (int k = 0; k < 3; k++) offset[k] = scale * (turn[k][0] * local[0] + turn[k][1] * local[1] + turn[k][2] * local[2]);
          turnBy(offset, loadTurn);
          for (int k = 0; k < 3; k++) p[k] = base[k] + offset[k];
          const double before = part->far;
          excursion(part, p, 0, "instance");
        }
      }
    }
  }
}
/* each recorded and linear organ set of a plant grown without organsAsMesh (kept: evaluating a
 * form replaces the output), at the plant's age, by its kind */
static void organSetExcursion(Reach* reach, const VerdantBlock* block, int loaded) {
  static const int KIND[6] = {PART_BLADE, PART_FROND, PART_LINEAR, PART_TENDRIL, PART_STOLON, PART_STALK};
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(block)->plant;
  uint32_t setCount = 0, count = 0;
  const VerdantOrganSet* sets = VerdantPlantOutputGetOrganSets(block, plant, &setCount);
  for (uint32_t i = 0; i < setCount; i++) {
    const VerdantRecordedOrganSet* recorded = VerdantOrganSetAsRecordedOrganSet(block, &sets[i]);
    const VerdantLinearOrganSet* linear = VerdantOrganSetAsLinearOrganSet(block, &sets[i]);
    if (linear) meshExcursion(&reach->part[PART_LINEAR], block, &linear->mesh, "organ set", loaded);
    if (!recorded) continue;
    const uint8_t* form = VerdantRecordedOrganSetGetForm(block, recorded, &count);
    const uint32_t handle = count > 8 ? VerdantFormLoad(form, count) : 0;
    const double ageFraction = plant->age / recorded->years;
    const VerdantBlock* evaluated = handle ? whole(VerdantFormEvaluate(handle, ageFraction < 1 ? ageFraction : 1)) : NULL;
    if (evaluated) meshExcursion(&reach->part[KIND[form[8] < 6 ? form[8] : 0]], evaluated, VerdantMeshStreamOf(evaluated), "organ set", loaded);
    if (handle) VerdantFormFree(handle);
  }
}
/* the fruit on the organ mesh's stalks (its reproductive part): each within STALK_GAP_M (and
 * its place's quantisation) of a stalk's end */
static void fruitOnStalks(Reach* reach, const VerdantBlock* block, int loaded) {
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantPlantOutput* plant = &result->plant;
  const VerdantMeshStream* organs = VerdantPlantOutputGetOrganMesh(block, plant);
  if (!organs) return;
  uint32_t indexCount = 0, count = 0, reproductiveFirstVertex = organs->vertexCount;
  const uint32_t* organIndex = VerdantMeshStreamGetIndex(block, organs, &indexCount);
  for (uint32_t i = plant->organMeshReproductiveFirstIndex; i < indexCount; i++)
    if (organIndex[i] < reproductiveFirstVertex) reproductiveFirstVertex = organIndex[i];
  Stalk* stalks = NULL;
  const size_t stalkCount = meshStalks(block, organs, reproductiveFirstVertex, loaded, &stalks);
  uint32_t templateCount = 0, setCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  for (uint32_t s = 0; s < setCount; s++) {
    int fruitSet = 0;
    for (uint32_t t = 0; t < templateCount; t++)
      if (templates[t].id == sets[s].templateId && templates[t].kind == VerdantTemplateKindFruit) fruitSet = 1;
    if (!fruitSet || sets[s].litter) continue;
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    const int16_t* loadOffset = loaded ? VerdantInstanceSetGetLoadOffset(block, &sets[s], &count) : NULL;
    const double* loadOffsetMax = loadOffset && count ? VerdantInstanceSetGetLoadOffsetMax(block, &sets[s]) : NULL;
    double tolerance = STALK_GAP_M;
    for (int k = 0; k < 3; k++) tolerance += sets[s].positionRange[k] / 65535;
    for (uint32_t i = 0; i < sets[s].count; i++) {
      double origin[3], nearest = INFINITY;
      for (int k = 0; k < 3; k++) {
        uint16_t code = 0;
        memcpy(&code, instances + (size_t)i * 24 + k * 2, 2);
        origin[k] = sets[s].positionMin[k] + code / 65535.0 * sets[s].positionRange[k] + (loadOffsetMax ? loadOffset[i * 3 + k] / 32767.0 * *loadOffsetMax : 0);
      }
      for (size_t j = 0; j < stalkCount; j++) {
        double d = 0;
        for (int k = 0; k < 3; k++) d += (origin[k] - stalks[j].end[k]) * (origin[k] - stalks[j].end[k]);
        if (sqrt(d) < nearest) nearest = sqrt(d);
      }
      reach->fruit++;
      if (!(nearest <= tolerance)) {
        reach->fruitOff++;
        if (nearest > reach->fruitOffFar) reach->fruitOffFar = nearest;
      }
    }
  }
  free(stalks);
}
static Excursion furthestPart(const Reach* reach) {
  Excursion far = {0, "-"};
  for (int k = 0; k < PART_COUNT; k++)
    if (reach->part[k].far > far.far) far = (Excursion){reach->part[k].far, PART_NAME[k]};
  return far;
}

/* the built-in supports' shapes (PlantOutput.supports): each capsule's ends and radius, each
 * box's corners */
static Excursion supportExcursion(const VerdantBlock* block) {
  Excursion far = {0, "-"};
  const VerdantSupports* supports = &VerdantPlantResultOf(block)->plant.supports;
  uint32_t count = 0;
  const VerdantSupportCapsule* capsules = VerdantSupportsGetCapsules(block, supports, &count);
  for (uint32_t i = 0; i < count; i++) {
    excursion(&far, capsules[i].start, capsules[i].radius, "support capsule");
    excursion(&far, capsules[i].end, capsules[i].radius, "support capsule");
  }
  const VerdantSupportBox* boxes = VerdantSupportsGetBoxes(block, supports, &count);
  for (uint32_t i = 0; i < count; i++)
    for (int corner = 0; corner < 8; corner++) {
      double p[3];
      for (int k = 0; k < 3; k++) {
        p[k] = boxes[i].center[k];
        for (int axis = 0; axis < 3; axis++) p[k] += ((corner >> axis) & 1 ? 1 : -1) * boxes[i].halfAxes[axis][k];
      }
      excursion(&far, p, 0, "support box");
    }
  return far;
}

/* grows the preset in a space (BOUND_BOX, or NO_BOUNDS) with more members, and how far each of
 * its parts and its supports reach past the box, as grown and under the full crop (its organ
 * sets evaluated grown without organsAsMesh, the rest with it), with its fruit on their stalks
 * (the worse of the two); 0 if it doesn't grow */
static int growBounded(const char* paramsJson, size_t paramsLength, const char* name, const char* space, const char* more, Reach* reach, Excursion* supports, uint32_t* supportCount) {
  memset(reach, 0, sizeof *reach);
  for (int k = 0; k < PART_COUNT; k++) reach->part[k].what = "-";
  for (int asMesh = 0; asMesh < 2; asMesh++) {
    char members[768];
    snprintf(members, sizeof members, "%s%s%s, \"organsAsMesh\": %s, \"roots.belowGround\": false", space, *more ? ", " : "", more, asMesh ? "true" : "false");
    char* params = withMembers(paramsJson, paramsLength, members);
    const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
    free(params);
    if (!grown) {
      uint32_t length = 0;
      const char* why = VerdantError(&length);
      fprintf(stderr, "%s: in its bounds (%s): %.*s\n", name, more, (int)length, why);
      return 0;
    }
    uint8_t* kept = (uint8_t*)malloc(grown->byteCount);
    memcpy(kept, grown, grown->byteCount);
    const VerdantBlock* block = (const VerdantBlock*)kept;
    if (asMesh) {
      Reach loose = *reach, loadedLoose = *reach;
      plantExcursion(reach, block, 0);
      plantExcursion(reach, block, 1);
      fruitOnStalks(&loose, block, 0);
      fruitOnStalks(&loadedLoose, block, 1);
      const Reach* worse = loadedLoose.fruitOff > loose.fruitOff || (loadedLoose.fruitOff == loose.fruitOff && loadedLoose.fruitOffFar > loose.fruitOffFar) ? &loadedLoose : &loose;
      reach->fruit = worse->fruit;
      reach->fruitOff = worse->fruitOff;
      reach->fruitOffFar = worse->fruitOffFar;
      *supports = supportExcursion(block);
      const VerdantSupports* shapes = &VerdantPlantResultOf(block)->plant.supports;
      *supportCount = shapes->capsules.count + shapes->boxes.count;
    } else {
      organSetExcursion(reach, block, 0);
      organSetExcursion(reach, block, 1);
    }
    free(kept);
  }
  free(joinedBlock);
  joinedBlock = NULL;
  return 1;
}
/* a reach's parts past the slack, and its fruit off their stalks, as text; whether any */
static int reachText(const Reach* reach, char* text, size_t room) {
  size_t at = 0;
  text[0] = 0;
  for (int k = 0; k < PART_COUNT; k++)
    if (reach->part[k].far > BOUND_SLACK_M && at < room) at += (size_t)snprintf(text + at, room - at, "%s%s %.4f m", at ? ", " : "", PART_NAME[k], reach->part[k].far);
  if (reach->fruitOff && at < room) at += (size_t)snprintf(text + at, room - at, "%s%d of %d fruit off their stalks (the furthest %.4f m)", at ? ", " : "", reach->fruitOff, reach->fruit, reach->fruitOffFar);
  return at > 0;
}

/* the fruit the bounds took off their stalks: none unless more are off in them than grown
 * without them (a fruit resting on the ground, a hand of bananas, a head's seeds have none), or
 * further where some were on them */
static void fruitOffTheBounds(Reach* reach, const Reach* unbounded) {
  const int noneOn = unbounded->fruitOff >= unbounded->fruit;
  if (reach->fruitOff <= unbounded->fruitOff && (noneOn || reach->fruitOffFar <= unbounded->fruitOffFar + BOUND_SLACK_M)) reach->fruitOff = 0;
}

static int boundsCheck(const char* path, const char* name) {
  static const double AGES[4] = {0.25, 0.5, 0.75, 1};
  /* SupportKind's built-in props */
  static const char* const KINDS[7] = {"Stake", "Trellis", "Mesh", "Pergola", "Pillar", "Wall", "Pod"};
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  int ok = 1;
  char text[512];
  Excursion worst = {0, "-"};
  for (int a = 0; ok && a < 4; a++) {
    char more[64];
    snprintf(more, sizeof more, "\"age01\": %g", AGES[a]);
    Reach reach, unbounded;
    Excursion supports, unboundedSupports;
    uint32_t supportCount = 0;
    ok = growBounded(paramsJson, paramsLength, name, BOUND_BOX, more, &reach, &supports, &supportCount) && growBounded(paramsJson, paramsLength, name, NO_BOUNDS, more, &unbounded, &unboundedSupports, &supportCount);
    if (!ok) break;
    fruitOffTheBounds(&reach, &unbounded);
    Excursion plant = furthestPart(&reach);
    if (supports.far > plant.far) plant = supports;
    if (plant.far > worst.far) worst = plant;
    if (reachText(&reach, text, sizeof text) || supports.far > BOUND_SLACK_M) {
      fprintf(stderr, "%s: at age %g past its bounds: %s%s%s\n", name, AGES[a], text, supports.far > BOUND_SLACK_M ? ", a support " : "", supports.far > BOUND_SLACK_M ? supports.what : "");
      ok = 0;
    }
  }
  if (ok) printf("ok   %s in its bounds at every age (the furthest %.4f m past, a %s), its fruit on their stalks\n", name, worst.far, worst.what);
  /* with each built-in support (2.2 m tall, 0.5 m across, wires from 0.1 m every 0.1 m): its
   * shapes inside the bounds, their radius included, and the plant on them inside too */
  for (int k = 0; ok && k < 7; k++) {
    char more[256];
    snprintf(more, sizeof more, "\"age01\": 1, \"environment.support.kind\": \"%s\", \"environment.support.heightM\": 2.2, \"environment.support.spanM\": 0.5, \"environment.support.lowestWireM\": 0.1, \"environment.support.wireSpacingM\": 0.1", KINDS[k]);
    Reach reach, unbounded;
    Excursion supports, unboundedSupports;
    uint32_t supportCount = 0, unboundedCount = 0;
    ok = growBounded(paramsJson, paramsLength, name, BOUND_BOX, more, &reach, &supports, &supportCount) && growBounded(paramsJson, paramsLength, name, NO_BOUNDS, more, &unbounded, &unboundedSupports, &unboundedCount);
    if (!ok) break;
    fruitOffTheBounds(&reach, &unbounded);
    const Excursion plant = furthestPart(&reach);
    if (supports.far > 1e-6) {
      fprintf(stderr, "%s: a %s's %s reaches %.6f m past its bounds\n", name, KINDS[k], supports.what, supports.far);
      ok = 0;
    } else if (reachText(&reach, text, sizeof text)) {
      fprintf(stderr, "%s: on a %s past its bounds: %s\n", name, KINDS[k], text);
      ok = 0;
    } else if (!supportCount && strcmp(KINDS[k], "Pod") != 0 && strcmp(KINDS[k], "Pillar") != 0) {
      fprintf(stderr, "%s: a %s has no shape left in its bounds\n", name, KINDS[k]);
      ok = 0;
    } else
      printf("ok   %s on a %s in its bounds: %u support shapes in them, the plant the furthest %.4f m past (a %s)\n", name, KINDS[k], supportCount, plant.far, plant.what);
  }
  VerdantOutputFree();
  free(json);
  return ok;
}

/* --bounds-season: as --bounds, once, at the preset's own age and season, without a support */
static int boundsSeasonCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  Reach reach, unbounded;
  Excursion supports;
  uint32_t supportCount = 0;
  int ok = paramsJson && growBounded(paramsJson, paramsLength, name, BOUND_BOX, "", &reach, &supports, &supportCount) && growBounded(paramsJson, paramsLength, name, NO_BOUNDS, "", &unbounded, &supports, &supportCount);
  if (ok) {
    char text[512];
    fruitOffTheBounds(&reach, &unbounded);
    const Excursion plant = furthestPart(&reach);
    if (reachText(&reach, text, sizeof text)) {
      fprintf(stderr, "%s: in its season past its bounds: %s\n", name, text);
      ok = 0;
    } else
      printf("ok   %s in its bounds in its season (the furthest %.4f m past, a %s), its fruit on their stalks\n", name, plant.far, plant.what);
  }
  VerdantOutputFree();
  free(json);
  return ok;
}

/* --bounds-survey: each preset grown once in the bounds as it is (its own age and season),
 * and how far each of its parts reaches past them (m), with its fruit off their stalks; fails
 * on none (a measure, for a sweep over every preset). */
static int boundsSurvey(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  Reach reach;
  Excursion supports;
  uint32_t supportCount = 0;
  const int grew = paramsJson && growBounded(paramsJson, paramsLength, name, BOUND_BOX, "", &reach, &supports, &supportCount);
  if (grew) {
    printf("%s", name);
    for (int k = 0; k < PART_COUNT; k++)
      if (reach.part[k].far > 0) printf(" %s=%.4f", PART_NAME[k], reach.part[k].far);
    printf(" fruit=%d off=%d offFar=%.4f\n", reach.fruit, reach.fruitOff, reach.fruitOffFar);
    fflush(stdout);
  }
  VerdantOutputFree();
  free(json);
  return grew;
}

/* The inflorescences' axes (--axes). A stalk is a part of the stalk organ set's mesh joined by
 * its triangles; its rings the vertices of one uv v (a ring's seam vertex, u 1, left out), each
 * ring's centre their mean. An axis is a stalk that thinner ones start on between its ends (a
 * raceme's rachis, a cyme's axis, a panicle's). */
#define AXIS_RINGS_MAX 96
#define AXIS_RING_SIDES_MAX 8
/* (a ring's tilt off square, in its radii: the crop's bend, BendMesh, shears the stalks a little) */
#define AXIS_SQUARE_RADII 0.05
/* (a stalk that ends on an axis's base, turned less than this off it, carries it on) */
#define AXIS_CARRIED_DEG 45
typedef struct {
  int rings, sides[AXIS_RINGS_MAX];
  double v[AXIS_RINGS_MAX], centre[AXIS_RINGS_MAX][3], radius[AXIS_RINGS_MAX];
  uint32_t vertex[AXIS_RINGS_MAX][AXIS_RING_SIDES_MAX + 1];
  uint32_t boundaryEdges, firstVertex, vertexCount;
} AxisStalk;
static double distance3(const double a[3], const double b[3]) {
  return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
static int edgeOrder(const void* a, const void* b) {
  const uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
  return x < y ? -1 : x > y;
}
/* where along a stalk's centre line a point is nearest (m from its base), and how far off it */
static double alongStalk(const AxisStalk* stalk, const double at[3], double* off) {
  double nearest = INFINITY, along = 0, run = 0;
  for (int r = 1; r < stalk->rings; r++) {
    const double* a = stalk->centre[r - 1];
    const double* b = stalk->centre[r];
    double ab[3], ax[3], lengthSquared = 0, t = 0, gap = 0;
    for (int k = 0; k < 3; k++) {
      ab[k] = b[k] - a[k];
      ax[k] = at[k] - a[k];
      lengthSquared += ab[k] * ab[k];
      t += ab[k] * ax[k];
    }
    t = lengthSquared > 0 ? t / lengthSquared : 0;
    t = t < 0 ? 0 : t > 1 ? 1
                          : t;
    for (int k = 0; k < 3; k++) gap += (ax[k] - t * ab[k]) * (ax[k] - t * ab[k]);
    if (sqrt(gap) < nearest) {
      nearest = sqrt(gap);
      along = run + t * sqrt(lengthSquared);
    }
    run += sqrt(lengthSquared);
  }
  *off = nearest;
  return along;
}
/* Each axis is one stalk: its rings shared by its segments, each ring square to the mean of
 * their directions, with one side count along it, closed at its tip (its base ring its only
 * open edge, welded at the seam) and no vertex past its tip's end; and no stalk carries it on
 * from its tip. */
static int axesCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  char* params = withMembers(paramsJson, paramsLength, "\"roots.belowGround\": false");
  const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  free(params);
  uint8_t* kept = grown ? (uint8_t*)malloc(grown->byteCount) : NULL;
  if (kept) memcpy(kept, grown, grown->byteCount);
  const VerdantBlock* block = (const VerdantBlock*)kept;
  const VerdantPlantOutput* plant = block ? &VerdantPlantResultOf(block)->plant : NULL;
  uint32_t setCount = 0, count = 0;
  const VerdantOrganSet* sets = plant ? VerdantPlantOutputGetOrganSets(block, plant, &setCount) : NULL;
  int ok = plant != NULL, axes = 0, joints = 0, carried = 0;
  double sharpest = 0, worstSquare = 0, axisLongest = 0, carriedTurn = 0, carriedStep = 0, ringStep = 0;
  for (uint32_t s = 0; ok && s < setCount; s++) {
    const VerdantRecordedOrganSet* recorded = VerdantOrganSetAsRecordedOrganSet(block, &sets[s]);
    if (!recorded || recorded->material != VerdantOrganMaterialReproductive) continue;
    const uint8_t* form = VerdantRecordedOrganSetGetForm(block, recorded, &count);
    const uint32_t handle = VerdantFormLoad(form, count);
    const double ageFraction = plant->age / recorded->years;
    const VerdantBlock* evaluated = handle ? whole(VerdantFormEvaluate(handle, ageFraction < 1 ? ageFraction : 1)) : NULL;
    const VerdantMeshStream* mesh = evaluated ? VerdantMeshStreamOf(evaluated) : NULL;
    if (!mesh) {
      fprintf(stderr, "%s: its stalks' form did not evaluate\n", name);
      ok = 0;
      break;
    }
    uint32_t indexCount = 0;
    const float* position = VerdantMeshStreamGetPosition(evaluated, mesh, &count);
    const float* uv = VerdantMeshStreamGetUv(evaluated, mesh, &count);
    const uint32_t* index = VerdantMeshStreamGetIndex(evaluated, mesh, &indexCount);
    const uint32_t vertexCount = mesh->vertexCount;
    /* the stalks: runs of vertices joined by triangles (each stalk's vertices are its own run) */
    int* parent = (int*)malloc(sizeof(int) * (vertexCount + 1));
    uint32_t* welded = (uint32_t*)malloc(sizeof(uint32_t) * (vertexCount + 1));
    for (uint32_t i = 0; i < vertexCount; i++) parent[i] = (int)i;
    for (uint32_t i = 0; i + 2 < indexCount; i += 3) {
      const int a = rootOf(parent, (int)index[i]);
      parent[rootOf(parent, (int)index[i + 1])] = a;
      parent[rootOf(parent, (int)index[i + 2])] = a;
    }
    AxisStalk* stalks = NULL;
    size_t stalkCount = 0;
    for (uint32_t first = 0; first < vertexCount;) {
      uint32_t end = first + 1;
      while (end < vertexCount && rootOf(parent, (int)end) == rootOf(parent, (int)first)) end++;
      AxisStalk stalk;
      memset(&stalk, 0, sizeof stalk);
      stalk.firstVertex = first;
      stalk.vertexCount = end - first;
      int fits = 1;
      for (uint32_t i = first; i < end; i++) {
        /* (a vertex where one before it lies: the seam's, welded to it) */
        welded[i] = i;
        for (uint32_t j = first; j < i; j++)
          if (position[j * 3] == position[i * 3] && position[j * 3 + 1] == position[i * 3 + 1] && position[j * 3 + 2] == position[i * 3 + 2]) {
            welded[i] = welded[j];
            break;
          }
        if (uv[i * 2] >= 1) continue;
        int ring = -1;
        for (int r = 0; r < stalk.rings; r++)
          if (fabs(stalk.v[r] - uv[i * 2 + 1]) < 1e-6) ring = r;
        if (ring < 0) {
          if (stalk.rings == AXIS_RINGS_MAX) fits = 0;
          if (!fits) break;
          ring = stalk.rings++;
          stalk.v[ring] = uv[i * 2 + 1];
        }
        if (stalk.sides[ring] < AXIS_RING_SIDES_MAX + 1) stalk.vertex[ring][stalk.sides[ring]] = i;
        stalk.sides[ring]++;
      }
      first = end;
      if (!fits || stalk.rings < 2) continue;
      for (int a = 0; a < stalk.rings; a++)
        for (int b = a + 1; b < stalk.rings; b++)
          if (stalk.v[b] < stalk.v[a]) {
            const double v = stalk.v[a];
            stalk.v[a] = stalk.v[b];
            stalk.v[b] = v;
            const int sides = stalk.sides[a];
            stalk.sides[a] = stalk.sides[b];
            stalk.sides[b] = sides;
            uint32_t vertices[AXIS_RING_SIDES_MAX + 1];
            memcpy(vertices, stalk.vertex[a], sizeof vertices);
            memcpy(stalk.vertex[a], stalk.vertex[b], sizeof vertices);
            memcpy(stalk.vertex[b], vertices, sizeof vertices);
          }
      for (int r = 0; r < stalk.rings; r++) {
        if (stalk.sides[r] > AXIS_RING_SIDES_MAX) stalk.sides[r] = AXIS_RING_SIDES_MAX + 1;
        const int n = stalk.sides[r] < AXIS_RING_SIDES_MAX ? stalk.sides[r] : AXIS_RING_SIDES_MAX;
        for (int q = 0; q < n; q++)
          for (int k = 0; k < 3; k++) stalk.centre[r][k] += position[stalk.vertex[r][q] * 3 + k] / n;
        /* (a closed end's centre or point, at its ring's v, is no side of it) */
        int sides = 0;
        for (int q = 0; q < n; q++) {
          double p[3];
          for (int k = 0; k < 3; k++) p[k] = position[stalk.vertex[r][q] * 3 + k];
          const double d = distance3(p, stalk.centre[r]);
          if (d > stalk.radius[r]) stalk.radius[r] = d;
        }
        for (int q = 0; q < n; q++) {
          double p[3];
          for (int k = 0; k < 3; k++) p[k] = position[stalk.vertex[r][q] * 3 + k];
          if (distance3(p, stalk.centre[r]) > 0.01 * stalk.radius[r]) stalk.vertex[r][sides++] = stalk.vertex[r][q];
        }
        stalk.sides[r] = n == 1 ? 1 : sides;
        if (sides < n && sides > 0) {
          memset(stalk.centre[r], 0, sizeof stalk.centre[r]);
          for (int q = 0; q < sides; q++)
            for (int k = 0; k < 3; k++) stalk.centre[r][k] += position[stalk.vertex[r][q] * 3 + k] / sides;
        }
      }
      stalks = (AxisStalk*)realloc(stalks, sizeof(AxisStalk) * (stalkCount + 1));
      stalks[stalkCount++] = stalk;
    }
    /* each stalk's open edges: those of one triangle, the seam welded */
    uint64_t* edges = (uint64_t*)malloc(sizeof(uint64_t) * (indexCount + 1));
    for (uint32_t i = 0; i + 2 < indexCount; i += 3)
      for (int k = 0; k < 3; k++) {
        uint32_t a = welded[index[i + k]], b = welded[index[i + (k + 1) % 3]];
        if (a > b) {
          const uint32_t swap = a;
          a = b;
          b = swap;
        }
        edges[i + k] = (uint64_t)a << 32 | b;
      }
    qsort(edges, indexCount, sizeof(uint64_t), edgeOrder);
    for (uint32_t i = 0; i < indexCount;) {
      uint32_t j = i;
      while (j < indexCount && edges[j] == edges[i]) j++;
      const uint32_t vertex = (uint32_t)(edges[i] >> 32);
      if (j - i == 1)
        for (size_t t = 0; t < stalkCount; t++)
          if (vertex >= stalks[t].firstVertex && vertex < stalks[t].firstVertex + stalks[t].vertexCount) stalks[t].boundaryEdges++;
      i = j;
    }
    free(edges);
    for (size_t a = 0; ok && a < stalkCount; a++) {
      const AxisStalk* axis = &stalks[a];
      double length = 0, off = 0;
      for (int r = 1; r < axis->rings; r++) length += distance3(axis->centre[r], axis->centre[r - 1]);
      int borne = 0;
      for (size_t b = 0; b < stalkCount; b++) {
        const double along = b != a ? alongStalk(axis, stalks[b].centre[0], &off) : 0;
        if (along > 2 * axis->radius[0] && along < length - 2 * axis->radius[0] && off < 0.25 * axis->radius[0] + 1e-5 && stalks[b].radius[0] < axis->radius[0]) borne++;
      }
      if (borne < 2) continue;
      axes++;
      const int last = axis->rings - 1;
      for (int r = 0; r <= last && ok; r++)
        if (axis->sides[r] != axis->sides[0] && !(r == last && axis->sides[r] == 1)) {
          fprintf(stderr, "%s: an axis's ring %d has %d sides, its base %d\n", name, r, axis->sides[r], axis->sides[0]);
          ok = 0;
        }
      if (ok && axis->boundaryEdges != (uint32_t)axis->sides[0]) {
        fprintf(stderr, "%s: an axis has %u open edges, not its base ring's %d alone: open at its tip, or in pieces\n", name, axis->boundaryEdges, axis->sides[0]);
        ok = 0;
      }
      /* each ring square to the mean of its two segments' directions */
      for (int r = 1; ok && r < last; r++) {
        double toRing[3], fromRing[3], bisector[3], before = 0, after = 0, bisectorLength = 0;
        for (int k = 0; k < 3; k++) {
          toRing[k] = axis->centre[r][k] - axis->centre[r - 1][k];
          fromRing[k] = axis->centre[r + 1][k] - axis->centre[r][k];
          before += toRing[k] * toRing[k];
          after += fromRing[k] * fromRing[k];
        }
        for (int k = 0; k < 3; k++) bisectorLength += (bisector[k] = toRing[k] / sqrt(before) + fromRing[k] / sqrt(after)) * bisector[k];
        double turn = 0;
        for (int k = 0; k < 3; k++) turn += toRing[k] * fromRing[k] / sqrt(before * after);
        turn = acos(turn < 1 ? turn : 1) * 180 / acos(-1.0);
        if (turn > sharpest) sharpest = turn;
        joints++;
        for (int q = 0; q < axis->sides[r]; q++) {
          double tilt = 0;
          for (int k = 0; k < 3; k++) tilt += (position[axis->vertex[r][q] * 3 + k] - axis->centre[r][k]) * bisector[k] / sqrt(bisectorLength);
          if (fabs(tilt) / axis->radius[r] > worstSquare) worstSquare = fabs(tilt) / axis->radius[r];
          if (fabs(tilt) > AXIS_SQUARE_RADII * axis->radius[r] + 1e-6) {
            fprintf(stderr, "%s: an axis's ring %d is not square to its segments' mean direction (%.3f radii off)\n", name, r, fabs(tilt) / axis->radius[r]);
            ok = 0;
            break;
          }
        }
      }
      /* nothing past its tip, and nothing carrying it on from there */
      double tipDirection[3], tipLength = 0;
      for (int k = 0; k < 3; k++) tipLength += (tipDirection[k] = axis->centre[last][k] - axis->centre[last - 1][k]) * tipDirection[k];
      for (uint32_t i = axis->firstVertex; ok && i < axis->firstVertex + axis->vertexCount; i++) {
        double past = 0, at[3];
        for (int k = 0; k < 3; k++) past += ((at[k] = position[i * 3 + k]) - axis->centre[last][k]) * tipDirection[k] / sqrt(tipLength);
        /* (a vertex nearest its tip's end: a coiled axis's earlier turns lie anywhere) */
        if (alongStalk(axis, at, &off) >= length - 1e-9 && past > 1e-5) {
          fprintf(stderr, "%s: an axis's vertex lies %.5f m past its tip\n", name, past);
          ok = 0;
        }
      }
      /* a stalk ending on its base (a scape under it): the turn between its last segment and
       * the axis's first, and the step in radius there */
      if (length > axisLongest) axisLongest = length;
      for (int r = 1; r < last; r++)
        if (fabs(axis->radius[r] - axis->radius[r - 1]) > ringStep) ringStep = fabs(axis->radius[r] - axis->radius[r - 1]);
      for (size_t b = 0; b < stalkCount; b++) {
        const AxisStalk* under = &stalks[b];
        const int end = under->rings - 1;
        if (b == a || end < 1 || distance3(under->centre[end], axis->centre[0]) > axis->radius[0] + 1e-5) continue;
        double into[3], onward[3], intoLength = 0, onwardLength = 0, turn = 0;
        for (int k = 0; k < 3; k++) {
          intoLength += (into[k] = under->centre[end][k] - under->centre[end - 1][k]) * into[k];
          onwardLength += (onward[k] = axis->centre[1][k] - axis->centre[0][k]) * onward[k];
        }
        for (int k = 0; k < 3; k++) turn += into[k] * onward[k] / sqrt(intoLength * onwardLength);
        turn = acos(turn < 1 ? turn : 1) * 180 / acos(-1.0);
        const double step = fabs(under->radius[end] - axis->radius[0]);
        carried++;
        if (turn > carriedTurn) carriedTurn = turn;
        if (step > carriedStep) carriedStep = step;
        if (ok && turn < AXIS_CARRIED_DEG) {
          fprintf(stderr, "%s: an axis goes on from a stalk's end (turned %.1f deg off it, their radii %.2f mm apart): a scape and its axis in two pieces\n", name, turn, step * 1000);
          ok = 0;
        }
      }
      for (size_t b = 0; ok && b < stalkCount; b++) {
        const AxisStalk* next = &stalks[b];
        if (b == a || distance3(next->centre[0], axis->centre[last]) > 1e-5) continue;
        double on = 0, nextLength = 0;
        for (int k = 0; k < 3; k++) {
          const double d = next->centre[1][k] - next->centre[0][k];
          on += d * tipDirection[k];
          nextLength += d * d;
        }
        if (on / sqrt(nextLength * tipLength) > 0.87 && fabs(next->radius[0] - axis->radius[last]) < 0.3 * axis->radius[last]) {
          fprintf(stderr, "%s: a stalk carries an axis on from its tip: the axis in pieces\n", name);
          ok = 0;
        }
      }
    }
    free(stalks);
    free(parent);
    free(welded);
    VerdantFormFree(handle);
  }
  if (ok && axes == 0) {
    fprintf(stderr, "%s: no axis bearing stalks\n", name);
    ok = 0;
  }
  if (ok) {
    printf("ok   %s: %d axes, each one stalk, closed (%d joints, the sharpest %.1f deg, rings within %.4f radii of square, their radii %.2f mm apart at most; the longest %.3f m)", name, axes, joints, sharpest, worstSquare, ringStep * 1000, axisLongest);
    if (carried)
      printf("; %d on a stalk's end, turned %.1f deg off it at most, their radii %.2f mm apart\n", carried, carriedTurn, carriedStep * 1000);
    else
      printf("; none on a stalk's end\n");
  }
  free(kept);
  free(json);
  return ok;
}

/* A mesh's blades as a viewer sees them: its area, and each blade's lobes a side. A blade is
 * a run of rows, each row the vertices from one at uv u 0 to one at u 1 (a margin to the other),
 * its v (along the blade) not falling; its width the distance between its two margins. A lobe
 * is a crest of that width with a fall to either side of more than `fall` of it (an unlobed
 * blade: one); the check takes half the preset's leaf.marginLobeDepth01, so teeth don't count. */
#define LOBE_COUNT_MAX 64
typedef struct {
  double area;
  uint32_t triangles;
  int blades;
  int lobeBlades[LOBE_COUNT_MAX + 1]; /* blades by their lobes a side */
} BladeLevel;
static int widthLobes(const double* width, int rows, double fall) {
  int lobes = 0, rising = 1;
  double valley = width[0], peak = width[0];
  for (int i = 1; i < rows; i++) {
    const double w = width[i];
    if (rising) {
      if (w > peak) peak = w;
      if (peak > 0 && peak - valley > fall * peak && w < (1 - fall) * peak) {
        lobes++;
        rising = 0;
        valley = w;
      }
    } else {
      if (w < valley) valley = w;
      if (w - valley > fall * w) {
        rising = 1;
        peak = w;
      }
    }
  }
  return lobes;
}
/* (position, uv: 3 and 2 doubles a vertex; the triangles of index[0 .. indexCount)) */
static void bladeLevelOf(BladeLevel* level, const double* position, const double* uv, uint32_t vertexCount, const uint32_t* index, uint32_t indexCount, double fall) {
  memset(level, 0, sizeof *level);
  for (uint32_t k = 0; k + 2 < indexCount; k += 3) {
    const double* a = position + index[k] * 3;
    const double* b = position + index[k + 1] * 3;
    const double* c = position + index[k + 2] * 3;
    const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
    level->area += sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
    level->triangles++;
  }
  double* width = (double*)malloc(sizeof(double) * (vertexCount + 1));
  int rows = 0;
  double lastV = -1;
  uint32_t i = 0;
  while (i < vertexCount) {
    /* a row: from u 0 rising to u 1, at one v */
    uint32_t end = i;
    int isRow = uv[i * 2] < 1e-4;
    while (isRow && end + 1 < vertexCount && uv[end * 2] < 1 - 1e-4) {
      if (!(uv[(end + 1) * 2] > uv[end * 2]) || fabs(uv[(end + 1) * 2 + 1] - uv[i * 2 + 1]) > 1e-4) {
        isRow = 0;
        break;
      }
      end++;
    }
    isRow = isRow && end > i && uv[end * 2] > 1 - 1e-4;
    const double v = uv[i * 2 + 1];
    /* (a row of no width, its margins one point: a template keeps only the vertex its one
     * triangle uses, where a blade of two columns meets its base or tip) */
    const int point = !isRow && (i == 0 || fabs(uv[(i - 1) * 2 + 1] - v) > 1e-4) && (i + 1 == vertexCount || fabs(uv[(i + 1) * 2 + 1] - v) > 1e-4);
    if (!(isRow || point) || v < lastV - 1e-4) {
      /* the blade so far ends */
      int drawn = 0;
      for (int r = 0; r < rows; r++) drawn += width[r] > 1e-9;
      if (drawn >= 1) {
        const int lobes = widthLobes(width, rows, fall);
        level->blades++;
        level->lobeBlades[lobes < LOBE_COUNT_MAX ? lobes : LOBE_COUNT_MAX]++;
      }
      rows = 0;
      lastV = -1;
    }
    if (point) {
      width[rows++] = 0;
      lastV = v;
      i++;
      continue;
    }
    if (!isRow) {
      i++;
      continue;
    }
    const double* a = position + i * 3;
    const double* b = position + end * 3;
    width[rows++] = sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
    lastV = v;
    i = end + 1;
  }
  int drawn = 0;
  for (int r = 0; r < rows; r++) drawn += width[r] > 1e-9;
  if (drawn >= 1) {
    const int lobes = widthLobes(width, rows, fall);
    level->blades++;
    level->lobeBlades[lobes < LOBE_COUNT_MAX ? lobes : LOBE_COUNT_MAX]++;
  }
  free(width);
}
/* the lobes a side most of a level's blades have (0: no blades) */
static int lobeMode(const BladeLevel* level) {
  int mode = 0;
  for (int k = 1; k <= LOBE_COUNT_MAX; k++)
    if (level->lobeBlades[k] > level->lobeBlades[mode]) mode = k;
  return level->blades ? mode : 0;
}
/* the leaves part of a plant's organ mesh as a level */
static void organLevelOf(BladeLevel* level, const VerdantBlock* block, double fall) {
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(block)->plant;
  const VerdantMeshStream* organs = VerdantPlantOutputGetOrganMesh(block, plant);
  memset(level, 0, sizeof *level);
  if (!organs) return;
  uint32_t count = 0, indexCount = 0;
  const float* position = VerdantMeshStreamGetPosition(block, organs, &count);
  const float* uv = VerdantMeshStreamGetUv(block, organs, &count);
  const uint32_t* index = VerdantMeshStreamGetIndex(block, organs, &indexCount);
  const uint32_t n = organs->vertexCount;
  double* positions = (double*)malloc(sizeof(double) * 3 * (n + 1));
  double* uvs = (double*)malloc(sizeof(double) * 2 * (n + 1));
  for (uint32_t k = 0; k < n * 3; k++) positions[k] = position[k];
  for (uint32_t k = 0; k < n * 2; k++) uvs[k] = uv[k];
  bladeLevelOf(level, positions, uvs, n, index, plant->organMeshReproductiveFirstIndex, fall);
  free(positions);
  free(uvs);
}
/* a template mesh as a level (template units) */
static void templateLevelOf(BladeLevel* level, const VerdantBlock* block, const VerdantTemplateMesh* mesh, double fall) {
  uint32_t count = 0, width = 0, indexCount = 0;
  const uint16_t* position = VerdantTemplateMeshGetPosition(block, mesh, &count);
  const uint16_t* uv = VerdantTemplateMeshGetUv(block, mesh, &count);
  const void* packedIndex = VerdantTemplateMeshGetIndex(block, mesh, &indexCount, &width);
  const uint32_t n = mesh->vertexCount;
  double* positions = (double*)malloc(sizeof(double) * 3 * (n + 1));
  double* uvs = (double*)malloc(sizeof(double) * 2 * (n + 1));
  uint32_t* index = (uint32_t*)malloc(sizeof(uint32_t) * (indexCount + 1));
  for (uint32_t v = 0; v < n; v++) {
    for (int k = 0; k < 3; k++) positions[v * 3 + k] = mesh->positionMin[k] + position[v * 3 + k] / 65535.0 * mesh->positionRange[k];
    for (int k = 0; k < 2; k++) uvs[v * 2 + k] = mesh->uvMin[k] + uv[v * 2 + k] / 65535.0 * mesh->uvRange[k];
  }
  for (uint32_t k = 0; k < indexCount; k++) index[k] = width == 2 ? ((const uint16_t*)packedIndex)[k] : ((const uint32_t*)packedIndex)[k];
  bladeLevelOf(level, positions, uvs, n, index, indexCount, fall);
  free(positions);
  free(uvs);
  free(index);
}
/* The preset's blades at each HostOptions.bladeLod (organsAsMesh) and its leaf templates' levels:
 * at levels 1 and 2 the organ mesh's and each template's blades keep the full level's lobes a
 * side where the preset has lobes (at least as many: the full level's even rows can miss a sinus
 * near the base), at 1 its area to within BLADE_AREA_SLACK (a ruffled blade's area: not checked,
 * its full level holds its waves' surface); levels 2 to 5 keep the full level's area (a ruffled
 * blade's level 1's) to within COARSE_AREA_SLACK (a template's at 2); PlantOutput.bladeFeatureDroppedM is 0 at level
 * 0, and over 0 at a level whose blades have fewer lobes than the full level's. */
#define BLADE_AREA_SLACK 0.05
/* (levels 2 to 5: fewer columns, each row flat between them, so a folded, cupped or ruffled
 * blade's surface comes nearer its outline's area: the kite is flat across its fold) */
#define COARSE_AREA_SLACK 0.1
#define BLADE_LEVELS_CHECKED 6
static int bladeLevelsCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  /* (the first leaf.marginLobeDepth01 the preset gives, or its default) */
  const char* depthAt = strstr(paramsJson, "marginLobeDepth01\":");
  const double fall = (depthAt ? atof(depthAt + strlen("marginLobeDepth01\":")) : 0.5) / 2;
  /* (a ruffled blade's full level holds its waves' surface, which no coarser level's rows can:
   * its coarse levels are held to level 1's area) */
  const char* ruffleAt = strstr(paramsJson, "marginRuffle01\":");
  const int ruffled = ruffleAt && atof(ruffleAt + strlen("marginRuffle01\":")) > 0;
  /* (lobes are checked where the preset has them: an unlobed blade's teeth can read as lobes) */
  const char* lobesAt = strstr(paramsJson, "marginLobeCount\":");
  const int lobed = lobesAt && atof(lobesAt + strlen("marginLobeCount\":")) > 0;
  int ok = 1;
  BladeLevel levels[BLADE_LEVELS_CHECKED] = {{0}};
  double dropped[BLADE_LEVELS_CHECKED] = {0, 0, 0, 0, 0, 0};
  for (int lod = 0; lod < BLADE_LEVELS_CHECKED; lod++) {
    char more[160];
    snprintf(more, sizeof more, "\"organsAsMesh\": true, \"trueNormals\": true, \"roots.belowGround\": false, \"bladeLod\": %d", lod);
    char* params = withMembers(paramsJson, paramsLength, more);
    const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
    free(params);
    if (!grown) {
      fprintf(stderr, "%s: did not grow at bladeLod %d\n", name, lod);
      ok = 0;
      break;
    }
    organLevelOf(&levels[lod], grown, fall);
    dropped[lod] = VerdantPlantResultOf(grown)->plant.bladeFeatureDroppedM;
    printf("     %s organs at bladeLod %d: %u triangles, %.4f m², %d blades, most with %d lobes a side; bladeFeatureDroppedM %.4g\n", name, lod, levels[lod].triangles,
           levels[lod].area, levels[lod].blades, lobeMode(&levels[lod]), dropped[lod]);
    if (lod > 0) continue;
    /* the leaf templates' levels: 1 and 2 keep the full level's lobes, 1 its area; each
     * template's levels printed once for the templates alike */
    const VerdantPlantResult* result = VerdantPlantResultOf(grown);
    uint32_t templateCount = 0;
    const VerdantTemplate* templates = VerdantPlantResultGetTemplates(grown, result, &templateCount);
    char printed[8][400];
    int printedCount = 0;
    for (uint32_t t = 0; t < templateCount; t++) {
      if (templates[t].kind != VerdantTemplateKindLeaf || templates[t].lodKind != VerdantLodKindRows) continue;
      uint32_t partCount = 0, lodCount = 0;
      const VerdantTemplatePart* parts = VerdantTemplateGetParts(grown, &templates[t], &partCount);
      const uint32_t* lods = partCount ? VerdantTemplatePartGetLods(grown, &parts[0], &lodCount) : NULL;
      if (lodCount < 2 || !lods[0] || !lods[1]) continue;
      BladeLevel full;
      templateLevelOf(&full, grown, (const VerdantTemplateMesh*)VerdantBlockData(grown, lods[0]), fall);
      char line[400];
      int used = snprintf(line, sizeof line, "%u triangles, %d lobes a side", full.triangles, lobeMode(&full));
      for (uint32_t k = 1; k < lodCount && k < BLADE_LEVELS_CHECKED; k++) {
        if (!lods[k]) {
          used += snprintf(line + used, sizeof line - (size_t)used, "; null");
          continue;
        }
        BladeLevel coarse;
        templateLevelOf(&coarse, grown, (const VerdantTemplateMesh*)VerdantBlockData(grown, lods[k]), fall);
        const double ratio = coarse.area / (full.area > 0 ? full.area : 1);
        used += snprintf(line + used, sizeof line - (size_t)used, "; %u, %d, area x %.3f", coarse.triangles, lobeMode(&coarse), ratio);
        if ((k <= 2 && lobed && lobeMode(&coarse) < lobeMode(&full)) || (k == 1 && fabs(ratio - 1) > BLADE_AREA_SLACK) || (k == 2 && !ruffled && fabs(ratio - 1) > COARSE_AREA_SLACK)) {
          fprintf(stderr, "%s: leaf template %u's level %u has %d lobes a side and x %.3f the area, its level 0 %d\n", name, t, k, lobeMode(&coarse), ratio, lobeMode(&full));
          ok = 0;
        }
      }
      int seen = 0;
      for (int k = 0; k < printedCount; k++) seen = seen || strcmp(printed[k], line) == 0;
      if (seen) continue;
      if (printedCount < 8) strcpy(printed[printedCount++], line);
      printf("     %s template %u: %s\n", name, t, line);
    }
  }
  if (ok && levels[0].blades) {
    const double ratio = levels[1].area / (levels[0].area > 0 ? levels[0].area : 1);
    if ((lobed && lobeMode(&levels[1]) < lobeMode(&levels[0])) || (!ruffled && fabs(ratio - 1) > BLADE_AREA_SLACK)) {
      fprintf(stderr, "%s: at bladeLod 1 its organs' blades have %d lobes a side and x %.3f the area, at 0 %d\n", name, lobeMode(&levels[1]), ratio, lobeMode(&levels[0]));
      ok = 0;
    }
    if (lobed && lobeMode(&levels[2]) < lobeMode(&levels[0])) {
      fprintf(stderr, "%s: at bladeLod 2 its organs' blades have %d lobes a side, at 0 %d\n", name, lobeMode(&levels[2]), lobeMode(&levels[0]));
      ok = 0;
    }
  }
  /* levels 2 to 5: the full level's area (a ruffled blade's: level 1's) */
  for (int lod = 2; ok && levels[0].blades && lod < BLADE_LEVELS_CHECKED; lod++) {
    const BladeLevel* reference = &levels[ruffled ? 1 : 0];
    const double ratio = levels[lod].area / (reference->area > 0 ? reference->area : 1);
    if (fabs(ratio - 1) > COARSE_AREA_SLACK) {
      fprintf(stderr, "%s: at bladeLod %d its organs' blades have x %.3f the area of level %d's\n", name, lod, ratio, ruffled ? 1 : 0);
      ok = 0;
    }
  }
  if (ok && dropped[0] != 0) {
    fprintf(stderr, "%s: bladeFeatureDroppedM is %g at bladeLod 0\n", name, dropped[0]);
    ok = 0;
  }
  for (int lod = 1; ok && lod < BLADE_LEVELS_CHECKED; lod++)
    if (lobed && lobeMode(&levels[lod]) < lobeMode(&levels[0]) && !(dropped[lod] > 0)) {
      fprintf(stderr, "%s: at bladeLod %d its blades lose lobes, but bladeFeatureDroppedM is %g\n", name, lod, dropped[lod]);
      ok = 0;
    }
  if (ok) printf("ok   %s keeps its blades' lobes at bladeLod 1 and 2 and their area at every level\n", name);
  free(joinedBlock);
  joinedBlock = NULL;
  VerdantOutputFree();
  free(json);
  return ok;
}

/* --outline-levels: each template's levels as hashes of their positions and indices (0: null),
 * their triangles, and its lodDeviationM, in one grow */
#define OUTLINE_TEMPLATES_MAX 256
#define OUTLINE_LEVELS_MAX 12
typedef struct OutlineTemplate {
  int kind, levelCount, deviationCount;
  uint64_t level[OUTLINE_LEVELS_MAX];
  uint32_t triangles[OUTLINE_LEVELS_MAX];
  double deviation[OUTLINE_LEVELS_MAX];
} OutlineTemplate;
typedef struct OutlineGrow {
  int count;
  double seconds;
  OutlineTemplate templates[OUTLINE_TEMPLATES_MAX];
} OutlineGrow;
static int outlineGrow(OutlineGrow* grow, const char* paramsJson, size_t paramsLength, const char* tolerance, const char* name) {
  char more[200];
  snprintf(more, sizeof more, "\"roots.belowGround\": false%s%s", tolerance ? ", \"outlineToleranceM\": " : "", tolerance ? tolerance : "");
  char* params = withMembers(paramsJson, paramsLength, more);
  struct timespec start, end;
  timespec_get(&start, TIME_UTC);
  const VerdantBlock* grown = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  timespec_get(&end, TIME_UTC);
  grow->seconds = (double)(end.tv_sec - start.tv_sec) + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
  free(params);
  memset(grow->templates, 0, sizeof grow->templates);
  grow->count = 0;
  if (!grown) {
    fprintf(stderr, "%s: did not grow with outlineToleranceM %s\n", name, tolerance ? tolerance : "absent");
    return 0;
  }
  uint32_t templateCount = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(grown, VerdantPlantResultOf(grown), &templateCount);
  for (uint32_t t = 0; t < templateCount && t < OUTLINE_TEMPLATES_MAX; t++) {
    OutlineTemplate* out = &grow->templates[t];
    out->kind = templates[t].kind;
    uint32_t partCount = 0, lodCount = 0, deviationCount = 0;
    const VerdantTemplatePart* parts = VerdantTemplateGetParts(grown, &templates[t], &partCount);
    for (uint32_t p = 0; p < partCount; p++) {
      const uint32_t* lods = VerdantTemplatePartGetLods(grown, &parts[p], &lodCount);
      for (uint32_t k = 0; k < lodCount && k < OUTLINE_LEVELS_MAX; k++) {
        if ((int)k >= out->levelCount) out->levelCount = (int)k + 1;
        if (!lods[k]) continue;
        const VerdantTemplateMesh* mesh = (const VerdantTemplateMesh*)VerdantBlockData(grown, lods[k]);
        uint32_t count = 0, indexCount = 0, width = 0;
        const uint16_t* position = VerdantTemplateMeshGetPosition(grown, mesh, &count);
        const void* index = VerdantTemplateMeshGetIndex(grown, mesh, &indexCount, &width);
        uint64_t h = out->level[k] ? out->level[k] : FNV_OFFSET;
        h = fnv(h, position, (size_t)mesh->vertexCount * 3 * sizeof(uint16_t));
        h = fnv(h, mesh->positionMin, sizeof mesh->positionMin);
        h = fnv(h, mesh->positionRange, sizeof mesh->positionRange);
        h = fnv(h, index, (size_t)indexCount * width);
        out->level[k] = h;
        out->triangles[k] += indexCount / 3;
      }
    }
    const double* deviations = VerdantTemplateGetLodDeviationM(grown, &templates[t], &deviationCount);
    for (uint32_t k = 0; deviations && k < deviationCount && k < OUTLINE_LEVELS_MAX; k++) out->deviation[k] = deviations[k];
    out->deviationCount = deviations ? (int)deviationCount : 0;
    grow->count++;
  }
  return 1;
}
#define OUTLINE_FINE "0.00025"
#define OUTLINE_MIDDLE "0.001"
static int outlineLevelsCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  static OutlineGrow plain, fine, middle, listed, two;
  /* (grown twice without the option: the first grow also sets up what later ones reuse) */
  int ok = paramsJson && outlineGrow(&plain, paramsJson, paramsLength, NULL, name) && outlineGrow(&plain, paramsJson, paramsLength, NULL, name) && outlineGrow(&fine, paramsJson, paramsLength, OUTLINE_FINE, name) &&
           outlineGrow(&middle, paramsJson, paramsLength, OUTLINE_MIDDLE, name) &&
           outlineGrow(&listed, paramsJson, paramsLength, "[" OUTLINE_FINE ", " OUTLINE_MIDDLE ", 0]", name) &&
           outlineGrow(&two, paramsJson, paramsLength, "[" OUTLINE_FINE ", " OUTLINE_MIDDLE "]", name);
  if (ok && (listed.count != plain.count || fine.count != plain.count || middle.count != plain.count)) {
    fprintf(stderr, "%s: %d templates with the list, %d without the option\n", name, listed.count, plain.count);
    ok = 0;
  }
  const double tolerances[2] = {atof(OUTLINE_FINE), atof(OUTLINE_MIDDLE)};
  int shaped = 0;
  for (int t = 0; ok && t < listed.count; t++) {
    const OutlineTemplate *got = &listed.templates[t], *alone = &fine.templates[t], *mid = &middle.templates[t], *before = &plain.templates[t];
    if (got->deviationCount == 0) {
      int same = got->levelCount == alone->levelCount;
      for (int k = 0; same && k < got->levelCount; k++) same = got->level[k] == alone->level[k];
      if (!same) {
        fprintf(stderr, "%s: template %d (no lodDeviationM) is not as at " OUTLINE_FINE " alone\n", name, t);
        ok = 0;
      }
      continue;
    }
    shaped++;
    int same = got->deviationCount == 3 && got->level[0] == alone->level[0] && (!got->level[1] || got->level[1] == mid->level[0]) &&
               (!got->level[2] || got->level[2] == before->level[0]) && got->levelCount - 2 <= before->levelCount;
    for (int k = 1; same && k + 2 < got->levelCount; k++) same = got->level[k + 2] == before->level[k];
    /* (within its tolerance, or twice it where a blade's tip or base turns sharper than its rows
     * can follow: their spans stop at 1/2048 of the blade) */
    for (int k = 0; same && k < 2; k++) same = got->deviation[k] <= tolerances[k] * (got->kind == VerdantTemplateKindLeaf ? 2 : 1 + 1e-9);
    printf("     %s %s template %d:", name, got->kind == VerdantTemplateKindFruit ? "fruit" : got->kind == VerdantTemplateKindFlower ? "flower"
                                                                                                                                     : "leaf",
           t);
    for (int k = 0; k < got->levelCount; k++) {
      if (k < got->deviationCount)
        printf(" [%u tris, %.3g mm]", got->triangles[k], got->deviation[k] * 1000);
      else
        printf(" %u", got->triangles[k]);
    }
    printf("\n");
    if (!same) {
      fprintf(stderr, "%s: template %d's full levels are not those of its tolerances, or lie farther than them\n", name, t);
      ok = 0;
    }
  }
  if (ok)
    printf("ok   %s: %d templates with a level a tolerance; grown in %.2f s without the option, %.2f s at " OUTLINE_FINE ", %.2f s at " OUTLINE_MIDDLE ", %.2f s with the list, %.2f s with [" OUTLINE_FINE ", " OUTLINE_MIDDLE "]\n", name,
           shaped, plain.seconds, fine.seconds, middle.seconds, listed.seconds, two.seconds);
  free(joinedBlock);
  joinedBlock = NULL;
  VerdantOutputFree();
  free(json);
  return ok;
}

/* The recorded lines, one a preset, sorted by name. */
/* Leaves cutting through each other (--leaf-crossings). Every leaf as drawn at the plant's age
 * and season: each leaf instance's template (its finest level) placed and scaled by its size
 * then, and each meshed leaf (organsAsMesh: a part of the organ mesh's leaves joined by its
 * triangles) grown from its origin. Leaves whose boxes meet (found by a coarse spatial hash)
 * have their triangles there tested where they share a cell of a fine one; a pair of triangles
 * that passes through each other by less than CROSS_CONTACT_M either side of the other's plane
 * is a contact, not a crossing. */
#define CROSS_LEAF_CELL_M 0.05
#define CROSS_CELL_M 0.005
#define CROSS_CONTACT_M 0.0005
/* (the crossings' length in all a plant may have, a leaf) */
#define CROSS_PER_LEAF_M 0.001
typedef struct {
  const float* triangles; /* 9 floats each: the template's, or the plant's for a meshed leaf */
  uint32_t count;
  double base[3], turn[3][3]; /* placed at base + turn p (turn holds its scale) */
  double low[3], high[3];
} CrossLeaf;
typedef struct {
  CrossLeaf* leaves;
  size_t count, room;
  float** owned;
  size_t ownedCount, triangleCount;
} CrossLeaves;
typedef struct {
  double corner[3][3], low[3], high[3];
  int side;
} CrossTriangle;
typedef struct {
  int x, y, z;
  uint32_t item;
} CellEntry;
typedef struct {
  int a, b;
  double length;
} LeafCrossing;
static int cellOrder(const void* a, const void* b) {
  const CellEntry *left = (const CellEntry*)a, *right = (const CellEntry*)b;
  if (left->x != right->x) return left->x < right->x ? -1 : 1;
  if (left->y != right->y) return left->y < right->y ? -1 : 1;
  if (left->z != right->z) return left->z < right->z ? -1 : 1;
  return left->item < right->item ? -1 : left->item > right->item;
}
static int lengthOrder(const void* a, const void* b) {
  const double left = ((const LeafCrossing*)a)->length, right = ((const LeafCrossing*)b)->length;
  return left > right ? -1 : left < right;
}
static float* ownedTriangles(CrossLeaves* all, size_t count) {
  all->owned = (float**)realloc(all->owned, (all->ownedCount + 1) * sizeof(float*));
  return all->owned[all->ownedCount++] = (float*)malloc((count ? count : 1) * 9 * sizeof(float));
}
static void placedTriangle(const CrossLeaf* leaf, uint32_t i, double corner[3][3]) {
  const float* p = leaf->triangles + (size_t)i * 9;
  for (int c = 0; c < 3; c++)
    for (int a = 0; a < 3; a++) corner[c][a] = leaf->base[a] + leaf->turn[a][0] * p[c * 3] + leaf->turn[a][1] * p[c * 3 + 1] + leaf->turn[a][2] * p[c * 3 + 2];
}
static void addCrossLeaf(CrossLeaves* all, const float* triangles, uint32_t count, const double base[3], const double turn[3][3]) {
  if (all->count == all->room) all->leaves = (CrossLeaf*)realloc(all->leaves, (all->room = all->room ? all->room * 2 : 256) * sizeof(CrossLeaf));
  CrossLeaf* leaf = &all->leaves[all->count++];
  leaf->triangles = triangles;
  leaf->count = count;
  memcpy(leaf->base, base, sizeof leaf->base);
  memcpy(leaf->turn, turn, sizeof leaf->turn);
  for (int k = 0; k < 3; k++) leaf->low[k] = INFINITY, leaf->high[k] = -INFINITY;
  for (uint32_t i = 0; i < count; i++) {
    double corner[3][3];
    placedTriangle(leaf, i, corner);
    for (int c = 0; c < 3; c++)
      for (int k = 0; k < 3; k++) {
        if (corner[c][k] < leaf->low[k]) leaf->low[k] = corner[c][k];
        if (corner[c][k] > leaf->high[k]) leaf->high[k] = corner[c][k];
      }
  }
  all->triangleCount += count;
}
/* where the segment p..q passes through triangle t (Möller–Trumbore), into hit; 1 if it does */
static int segmentThrough(const double p[3], const double q[3], const double t[3][3], double hit[3]) {
  double e1[3], e2[3], d[3], s[3], h[3], qv[3];
  for (int k = 0; k < 3; k++) {
    e1[k] = t[1][k] - t[0][k];
    e2[k] = t[2][k] - t[0][k];
    d[k] = q[k] - p[k];
    s[k] = p[k] - t[0][k];
  }
  h[0] = d[1] * e2[2] - d[2] * e2[1], h[1] = d[2] * e2[0] - d[0] * e2[2], h[2] = d[0] * e2[1] - d[1] * e2[0];
  const double det = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
  if (fabs(det) < 1e-18) return 0;
  const double u = (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]) / det;
  if (u < 0 || u > 1) return 0;
  qv[0] = s[1] * e1[2] - s[2] * e1[1], qv[1] = s[2] * e1[0] - s[0] * e1[2], qv[2] = s[0] * e1[1] - s[1] * e1[0];
  const double v = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) / det;
  if (v < 0 || u + v > 1) return 0;
  const double along = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) / det;
  if (along < 0 || along > 1) return 0;
  for (int k = 0; k < 3; k++) hit[k] = p[k] + along * d[k];
  return 1;
}
/* how far triangle a passes through b's plane: the lesser of its reach either side */
static double throughPlane(const double a[3][3], const double b[3][3]) {
  double e1[3], e2[3], n[3];
  for (int k = 0; k < 3; k++) e1[k] = b[1][k] - b[0][k], e2[k] = b[2][k] - b[0][k];
  n[0] = e1[1] * e2[2] - e1[2] * e2[1], n[1] = e1[2] * e2[0] - e1[0] * e2[2], n[2] = e1[0] * e2[1] - e1[1] * e2[0];
  const double length = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (!(length > 0)) return 0;
  double above = 0, below = 0;
  for (int c = 0; c < 3; c++) {
    const double d = ((a[c][0] - b[0][0]) * n[0] + (a[c][1] - b[0][1]) * n[1] + (a[c][2] - b[0][2]) * n[2]) / length;
    if (d > above) above = d;
    if (-d > below) below = -d;
  }
  return above < below ? above : below;
}
/* the length of the line where two triangles cut through each other; 0 if they don't, or only touch */
static double crossingLength(const CrossTriangle* a, const CrossTriangle* b) {
  double hits[6][3];
  int n = 0;
  for (int e = 0; e < 3; e++) {
    n += segmentThrough(a->corner[e], a->corner[(e + 1) % 3], b->corner, hits[n]);
    n += segmentThrough(b->corner[e], b->corner[(e + 1) % 3], a->corner, hits[n]);
  }
  if (n < 2) return 0;
  const double through = throughPlane(a->corner, b->corner), back = throughPlane(b->corner, a->corner);
  if ((through < back ? through : back) < CROSS_CONTACT_M) return 0;
  double longest = 0;
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++) {
      const double d = distance3(hits[i], hits[j]);
      if (d > longest) longest = d;
    }
  return longest;
}
/* items with boxes into cells of a spatial hash (entries malloc'd, sorted by cell); returns how many */
static size_t hashedBoxes(const double (*low)[3], const double (*high)[3], size_t stride, size_t count, double cellM, CellEntry** entries) {
  size_t entryCount = 0, room = count * 2 + 16;
  *entries = (CellEntry*)malloc(room * sizeof(CellEntry));
  for (size_t i = 0; i < count; i++) {
    const double* lo = (const double*)((const char*)low + i * stride);
    const double* hi = (const double*)((const char*)high + i * stride);
    int from[3], to[3];
    for (int k = 0; k < 3; k++) from[k] = (int)floor(lo[k] / cellM), to[k] = (int)floor(hi[k] / cellM);
    for (int x = from[0]; x <= to[0]; x++)
      for (int y = from[1]; y <= to[1]; y++)
        for (int z = from[2]; z <= to[2]; z++) {
          if (entryCount == room) *entries = (CellEntry*)realloc(*entries, (room *= 2) * sizeof(CellEntry));
          (*entries)[entryCount++] = (CellEntry){x, y, z, (uint32_t)i};
        }
  }
  qsort(*entries, entryCount, sizeof(CellEntry), cellOrder);
  return entryCount;
}
/* whether two boxes meet, and first is the lowest cell they share (each pair counted once) */
static int boxesMeetIn(const double aLow[3], const double aHigh[3], const double bLow[3], const double bHigh[3], const CellEntry* first, double cellM) {
  const int cell[3] = {first->x, first->y, first->z};
  for (int k = 0; k < 3; k++) {
    if (aLow[k] > bHigh[k] || bLow[k] > aHigh[k]) return 0;
    if ((int)floor((aLow[k] > bLow[k] ? aLow[k] : bLow[k]) / cellM) != cell[k]) return 0;
  }
  return 1;
}
/* how long the lines are where two leaves cut through each other (their triangles within each
 * other's boxes) */
static double leavesCrossing(const CrossLeaf* a, const CrossLeaf* b, CrossTriangle** near, size_t* room) {
  size_t count = 0;
  for (int side = 0; side < 2; side++) {
    const CrossLeaf *leaf = side ? b : a, *other = side ? a : b;
    for (uint32_t i = 0; i < leaf->count; i++) {
      CrossTriangle t;
      placedTriangle(leaf, i, t.corner);
      int meets = 1;
      for (int k = 0; k < 3; k++) {
        t.low[k] = t.high[k] = t.corner[0][k];
        for (int c = 1; c < 3; c++) {
          if (t.corner[c][k] < t.low[k]) t.low[k] = t.corner[c][k];
          if (t.corner[c][k] > t.high[k]) t.high[k] = t.corner[c][k];
        }
        meets = meets && t.low[k] <= other->high[k] && t.high[k] >= other->low[k];
      }
      if (!meets) continue;
      t.side = side;
      if (count == *room) *near = (CrossTriangle*)realloc(*near, (*room = *room ? *room * 2 : 1024) * sizeof(CrossTriangle));
      (*near)[count++] = t;
    }
  }
  CellEntry* entries = NULL;
  const size_t entryCount = hashedBoxes((const double(*)[3])(*near)->low, (const double(*)[3])(*near)->high, sizeof(CrossTriangle), count, CROSS_CELL_M, &entries);
  double length = 0;
  for (size_t first = 0, last = 0; first < entryCount; first = last) {
    last = first + 1;
    while (last < entryCount && entries[last].x == entries[first].x && entries[last].y == entries[first].y && entries[last].z == entries[first].z) last++;
    for (size_t i = first; i < last; i++)
      for (size_t j = i + 1; j < last; j++) {
        const CrossTriangle *s = &(*near)[entries[i].item], *t = &(*near)[entries[j].item];
        if (s->side != t->side && boxesMeetIn(s->low, s->high, t->low, t->high, &entries[first], CROSS_CELL_M)) length += crossingLength(s, t);
      }
  }
  free(entries);
  return length;
}
/* every leaf instance's template placed as drawn at the season (decoded as in plantExcursion) */
static void instanceLeaves(const VerdantBlock* block, double season, CrossLeaves* all) {
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantPlantOutput* plant = &result->plant;
  uint32_t templateCount = 0, setCount = 0, count = 0;
  const VerdantTemplate* templates = VerdantPlantResultGetTemplates(block, result, &templateCount);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, plant, &setCount);
  for (uint32_t s = 0; s < setCount; s++) {
    const VerdantTemplate* tmpl = NULL;
    for (uint32_t i = 0; i < templateCount; i++)
      if (templates[i].id == sets[s].templateId) tmpl = &templates[i];
    if (!tmpl || tmpl->kind != VerdantTemplateKindLeaf || sets[s].litter) continue;
    /* its finest level's triangles, every part's */
    uint32_t partCount = 0, triangleCount = 0;
    const VerdantTemplatePart* parts = VerdantTemplateGetParts(block, tmpl, &partCount);
    for (int fill = 0; fill < 2; fill++) {
      float* triangles = fill ? ownedTriangles(all, triangleCount) : NULL;
      uint32_t at = 0;
      for (uint32_t part = 0; part < partCount; part++) {
        const uint32_t* levels = (const uint32_t*)VerdantBlockData(block, parts[part].lods.offset);
        if (!parts[part].lods.count || !levels[0]) continue;
        const VerdantTemplateMesh* mesh = (const VerdantTemplateMesh*)VerdantBlockData(block, levels[0]);
        uint32_t indexCount = 0, width = 0;
        const uint16_t* positions = VerdantTemplateMeshGetPosition(block, mesh, &count);
        const void* index = VerdantTemplateMeshGetIndex(block, mesh, &indexCount, &width);
        for (uint32_t k = 0; k + 2 < indexCount; k += 3, at++)
          for (int c = 0; fill && c < 3; c++) {
            const uint32_t v = width == 2 ? ((const uint16_t*)index)[k + c] : ((const uint32_t*)index)[k + c];
            for (int a = 0; a < 3; a++) triangles[(size_t)at * 9 + c * 3 + a] = (float)(mesh->positionMin[a] + positions[v * 3 + a] / 65535.0 * mesh->positionRange[a]);
          }
      }
      triangleCount = at;
    }
    const float* triangles = all->owned[all->ownedCount - 1];
    const uint8_t* instances = VerdantInstanceSetGetInstances(block, &sets[s], &count);
    const uint16_t* life = VerdantInstanceSetGetLife(block, &sets[s], &count);
    if (!count) life = NULL;
    const uint8_t* codes = VerdantInstanceSetGetTimeline(block, &sets[s], &count);
    if (!count) codes = NULL;
    const double* timeMin = VerdantInstanceSetGetTimelineMin(block, &sets[s]);
    const double* timeRange = VerdantInstanceSetGetTimelineRange(block, &sets[s]);
    for (uint32_t i = 0; i < sets[s].count; i++) {
      if (life && life[(size_t)i * 2 + 1] != 65535) continue;
      double times[4] = {-2, -2, 3, 3};
      for (int k = 0; k < 4 && (codes || timeMin); k++) {
        const int code = codes ? codes[(size_t)i * 4 + k] : -1;
        times[k] = code == 0 ? -2 : code == 255 ? 3
                                : code < 0      ? timeMin[k]
                                                : timeMin[k] + (code - 1) / 253.0 * timeRange[k];
      }
      const double size = organSize(times, season);
      if (!(size > 0)) continue;
      const uint8_t* row = instances + (size_t)i * 24;
      double base[3], q[4];
      uint16_t value = 0;
      int16_t rotation[4];
      for (int k = 0; k < 3; k++) {
        memcpy(&value, row + k * 2, 2);
        base[k] = sets[s].positionMin[k] + value / 65535.0 * sets[s].positionRange[k];
      }
      memcpy(&value, row + 6, 2);
      const double scale = halfFloat(value) * size;
      memcpy(rotation, row + 8, 8);
      double length = 0;
      for (int k = 0; k < 4; k++) length += (q[k] = rotation[k] / 32767.0) * q[k];
      length = length > 0 ? sqrt(length) : 1;
      const double x = q[0] / length, y = q[1] / length, z = q[2] / length, w = q[3] / length;
      const double turn[3][3] = {{scale * (1 - 2 * (y * y + z * z)), scale * 2 * (x * y - z * w), scale * 2 * (x * z + y * w)},
                                 {scale * 2 * (x * y + z * w), scale * (1 - 2 * (x * x + z * z)), scale * 2 * (y * z - x * w)},
                                 {scale * 2 * (x * z - y * w), scale * 2 * (y * z + x * w), scale * (1 - 2 * (x * x + y * y))}};
      addCrossLeaf(all, triangles, triangleCount, base, turn);
    }
  }
}
/* the organ mesh's leaves (its triangles before organMeshReproductiveFirstIndex), each part
 * joined by its triangles a leaf, every vertex grown from its origin by its size at the season */
static void meshLeaves(const VerdantBlock* block, double season, CrossLeaves* all) {
  static const double AT_ORIGIN[3] = {0, 0, 0}, UNTURNED[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  const VerdantPlantOutput* plant = &VerdantPlantResultOf(block)->plant;
  const VerdantMeshStream* organs = VerdantPlantOutputGetOrganMesh(block, plant);
  uint32_t count = 0, indexCount = 0;
  const float* positions = organs ? VerdantMeshStreamGetPosition(block, organs, &count) : NULL;
  if (!positions || !organs->vertexCount) return;
  const float* timeline = VerdantMeshStreamGetTimeline(block, organs, &count);
  if (count < organs->vertexCount * 4) timeline = NULL;
  const float* origin = VerdantMeshStreamGetOrigin(block, organs, &count);
  if (count < organs->vertexCount * 3) origin = NULL;
  const uint32_t* index = VerdantMeshStreamGetIndex(block, organs, &indexCount);
  const uint32_t end = plant->organMeshReproductiveFirstIndex < indexCount ? plant->organMeshReproductiveFirstIndex : indexCount;
  int* parent = (int*)malloc(sizeof(int) * organs->vertexCount);
  for (uint32_t v = 0; v < organs->vertexCount; v++) parent[v] = (int)v;
  for (uint32_t i = 0; i + 2 < end; i += 3)
    for (int c = 1; c < 3; c++) {
      const int a = rootOf(parent, (int)index[i]), b = rootOf(parent, (int)index[i + c]);
      if (a != b) parent[a] = b;
    }
  /* each part's shown triangles, grown */
  uint32_t* shownOf = (uint32_t*)calloc(organs->vertexCount, sizeof(uint32_t));
  uint32_t* filled = (uint32_t*)calloc(organs->vertexCount, sizeof(uint32_t));
  float** partTriangles = (float**)calloc(organs->vertexCount, sizeof(float*));
  for (int fill = 0; fill < 2; fill++)
    for (uint32_t i = 0; i + 2 < end; i += 3) {
      double corner[3][3];
      int shown = 1;
      for (int c = 0; c < 3 && shown; c++) {
        const uint32_t v = index[i + c];
        double times[4], size = 1;
        if (timeline) {
          for (int k = 0; k < 4; k++) times[k] = timeline[(size_t)v * 4 + k];
          size = organSize(times, season);
        }
        shown = size > 0;
        for (int k = 0; k < 3; k++) {
          const double from = origin ? origin[(size_t)v * 3 + k] : positions[(size_t)v * 3 + k];
          corner[c][k] = from + (positions[(size_t)v * 3 + k] - from) * size;
        }
      }
      if (!shown) continue;
      const int root = rootOf(parent, (int)index[i]);
      if (!fill) {
        shownOf[root]++;
        continue;
      }
      if (!partTriangles[root]) partTriangles[root] = ownedTriangles(all, shownOf[root]);
      float* t = partTriangles[root] + (size_t)filled[root]++ * 9;
      for (int c = 0; c < 3; c++)
        for (int k = 0; k < 3; k++) t[c * 3 + k] = (float)corner[c][k];
    }
  for (uint32_t v = 0; v < organs->vertexCount; v++)
    if (partTriangles[v]) addCrossLeaf(all, partTriangles[v], filled[v], AT_ORIGIN, UNTURNED);
  free(parent);
  free(shownOf);
  free(filled);
  free(partTriangles);
}
/* every pair of leaves that cut through each other, each with its crossing's length, the
 * longest first, into *crossings (malloc'd); returns how many */
static size_t leafCrossings(const CrossLeaves* all, LeafCrossing** crossings) {
  CellEntry* entries = NULL;
  const size_t entryCount = hashedBoxes((const double(*)[3])all->leaves->low, (const double(*)[3])all->leaves->high, sizeof(CrossLeaf), all->count, CROSS_LEAF_CELL_M, &entries);
  size_t found = 0, room = 256, nearRoom = 0;
  CrossTriangle* near = NULL;
  *crossings = (LeafCrossing*)malloc(room * sizeof(LeafCrossing));
  for (size_t first = 0, last = 0; first < entryCount; first = last) {
    last = first + 1;
    while (last < entryCount && entries[last].x == entries[first].x && entries[last].y == entries[first].y && entries[last].z == entries[first].z) last++;
    for (size_t i = first; i < last; i++)
      for (size_t j = i + 1; j < last; j++) {
        const CrossLeaf *a = &all->leaves[entries[i].item], *b = &all->leaves[entries[j].item];
        if (!boxesMeetIn(a->low, a->high, b->low, b->high, &entries[first], CROSS_LEAF_CELL_M)) continue;
        const double length = leavesCrossing(a, b, &near, &nearRoom);
        if (!(length > 0)) continue;
        if (found == room) *crossings = (LeafCrossing*)realloc(*crossings, (room *= 2) * sizeof(LeafCrossing));
        (*crossings)[found++] = (LeafCrossing){(int)entries[i].item, (int)entries[j].item, length};
      }
  }
  free(near);
  free(entries);
  qsort(*crossings, found, sizeof(LeafCrossing), lengthOrder);
  return found;
}
static int leafCrossingsCheck(const char* path, const char* name) {
  size_t size = 0, paramsLength = 0, seasonLength = 0;
  char* json = readFile(path, &size);
  const char* paramsJson = json ? memberValue(json, size, "params", &paramsLength) : NULL;
  if (!paramsJson) {
    fprintf(stderr, "%s: can't read its params\n", name);
    free(json);
    return 0;
  }
  const char* seasonValue = memberValue(paramsJson, paramsLength, "environment.season01", &seasonLength);
  const double season = seasonValue ? atof(seasonValue) : 0.32;
  char* params = withMembers(paramsJson, paramsLength, "\"organsAsMesh\": true, \"roots.belowGround\": false");
  const VerdantBlock* block = whole(VerdantGenerate(params, (uint32_t)strlen(params), 0, NULL, 0));
  free(params);
  if (!block) {
    fprintf(stderr, "%s: did not grow\n", name);
    free(json);
    return 0;
  }
  CrossLeaves all = {NULL, 0, 0, NULL, 0, 0};
  instanceLeaves(block, season, &all);
  const size_t instanced = all.count;
  meshLeaves(block, season, &all);
  LeafCrossing* crossings = NULL;
  const size_t pairs = leafCrossings(&all, &crossings);
  int* crossed = (int*)calloc(all.count + 1, sizeof(int));
  double total = 0;
  for (size_t i = 0; i < pairs; i++) {
    crossed[crossings[i].a] = crossed[crossings[i].b] = 1;
    total += crossings[i].length;
  }
  size_t crossedLeaves = 0;
  for (size_t i = 0; i < all.count; i++) crossedLeaves += crossed[i];
  const int ok = !(total > CROSS_PER_LEAF_M * (double)all.count);
  printf("%s %s: %zu leaves (%zu instanced, %zu meshed), %zu triangles; %zu leaf pairs cut through each other (%zu leaves), crossing %.1f mm in all, the longest %.1f mm, median %.1f mm\n", ok ? "ok  " : "FAIL", name,
         all.count, instanced, all.count - instanced, all.triangleCount, pairs, crossedLeaves, total * 1000, pairs ? crossings[0].length * 1000 : 0, pairs ? crossings[pairs / 2].length * 1000 : 0);
  fflush(stdout);
  free(crossed);
  free(crossings);
  for (size_t i = 0; i < all.ownedCount; i++) free(all.owned[i]);
  free(all.owned);
  free(all.leaves);
  free(joinedBlock);
  joinedBlock = NULL;
  free(json);
  return ok;
}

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
  const int inBounds = argc > 1 && strcmp(argv[1], "--bounds") == 0, stalkEnds = argc > 1 && strcmp(argv[1], "--stalk-ends") == 0;
  const int organMesh = argc > 1 && strcmp(argv[1], "--organ-mesh") == 0, loadedFruitStalks = argc > 1 && strcmp(argv[1], "--loaded-fruit-stalks") == 0;
  const int fruitStalks = loadedFruitStalks || (argc > 1 && strcmp(argv[1], "--fruit-stalks") == 0);
  const int bladeLevels = argc > 1 && strcmp(argv[1], "--blade-levels") == 0;
  const int outlineLevels = argc > 1 && strcmp(argv[1], "--outline-levels") == 0;
  const int inflorescenceAxes = argc > 1 && strcmp(argv[1], "--axes") == 0;
  const int crossingLeaves = argc > 1 && strcmp(argv[1], "--leaf-crossings") == 0;
  const int survey = argc > 1 && strcmp(argv[1], "--bounds-survey") == 0, inSeason = argc > 1 && strcmp(argv[1], "--bounds-season") == 0;
  if (goldenPath || recordPath || mediumShape) first = 3;
  if (litterMap || everyLight || inBounds || stalkEnds || organMesh || fruitStalks || bladeLevels || outlineLevels || inflorescenceAxes || survey || inSeason || crossingLeaves) first = 2;
  if (first >= argc) {
    fprintf(stderr, "verdant-check [--golden FILE | --record FILE | --medium SHAPE | --litter-map | --lights | --bounds | --bounds-season | --bounds-survey | --stalk-ends | --organ-mesh | --fruit-stalks | --loaded-fruit-stalks | --blade-levels | --outline-levels | --axes | --leaf-crossings] PRESET.json ...\n");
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
    if (stalkEnds) {
      failures += !stalkEndsCheck(argv[i], name);
      continue;
    }
    if (inBounds) {
      failures += !boundsCheck(argv[i], name);
      continue;
    }
    if (inSeason) {
      failures += !boundsSeasonCheck(argv[i], name);
      continue;
    }
    if (survey) {
      failures += !boundsSurvey(argv[i], name);
      continue;
    }
    if (organMesh || fruitStalks) {
      failures += !organMeshCheck(argv[i], name, fruitStalks, loadedFruitStalks);
      continue;
    }
    if (bladeLevels) {
      failures += !bladeLevelsCheck(argv[i], name);
      continue;
    }
    if (outlineLevels) {
      failures += !outlineLevelsCheck(argv[i], name);
      continue;
    }
    if (inflorescenceAxes) {
      failures += !axesCheck(argv[i], name);
      continue;
    }
    if (crossingLeaves) {
      failures += !leafCrossingsCheck(argv[i], name);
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
