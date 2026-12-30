/* measure PRESET.json ...: per preset, heights (m) above the soil plane (the medium's top, grown
 * once with a Surface medium to read it) of: root tube points (highest first point, highest
 * point), non-root tube points (lowest), instance vertices per template kind (lowest; with bend
 * and ripeNod at 0 and full ripeness). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Verdant.h"

static uint8_t* joined;
static const VerdantBlock* whole(const VerdantBlock* block) {
  uint32_t bytes = 0;
  if (!block || (VerdantOutputPart(0, &bytes), bytes >= block->byteCount)) return block;
  free(joined);
  joined = (uint8_t*)malloc(block->byteCount);
  for (uint32_t index = 0, at = 0; at < block->byteCount; index++) {
    const uint8_t* part = VerdantOutputPart(index, &bytes);
    memcpy(joined + at, part, bytes);
    at += bytes;
  }
  return (const VerdantBlock*)joined;
}
static char* readFile(const char* path, size_t* size) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char* t = (char*)malloc(n + 1);
  *size = fread(t, 1, n, f);
  t[*size] = 0;
  fclose(f);
  return t;
}
/* the "params" object of a preset: crude, finds "params" then matching braces */
static char* paramsOf(const char* json, size_t* len) {
  const char* p = strstr(json, "\"params\"");
  if (!p) return NULL;
  p = strchr(p, '{');
  int depth = 0;
  const char* q = p;
  for (; *q; q++) {
    if (*q == '"') {
      for (q++; *q && *q != '"'; q++)
        if (*q == '\\') q++;
    } else if (*q == '{') depth++;
    else if (*q == '}' && --depth == 0) break;
  }
  *len = q - p + 1;
  char* out = (char*)malloc(*len + 256);
  memcpy(out, p, *len);
  out[*len] = 0;
  return out;
}
static double halfFloat(uint16_t bits) {
  const int e = (bits >> 10) & 31, m = bits & 1023;
  const double v = e == 0 ? m / 1024.0 * pow(2, -14) : (1 + m / 1024.0) * pow(2, e - 15);
  return bits & 0x8000 ? -v : v;
}
static double snorm16(int16_t v) { double x = v / 32767.0; return x < -1 ? -1 : x; }
static void rotate(const double q[4], const double p[3], double out[3]) {
  const double x = q[0], y = q[1], z = q[2], w = q[3];
  const double tx = 2 * (y * p[2] - z * p[1]), ty = 2 * (z * p[0] - x * p[2]), tz = 2 * (x * p[1] - y * p[0]);
  out[0] = p[0] + w * tx + (y * tz - z * ty);
  out[1] = p[1] + w * ty + (z * tx - x * tz);
  out[2] = p[2] + w * tz + (x * ty - y * tx);
}
static const char* KINDS[] = {"leaf", "needles", "cluster", "flower", "fruit"};


static const char* PARTMAT[] = {"wood","leaves","repro","skin","petals"};
int main(int argc, char** argv) {
  for (int a = 1; a < argc; a++) {
    size_t size = 0, len = 0;
    char* json = readFile(argv[a], &size);
    char* params = json ? paramsOf(json, &len) : NULL;
    const char* name = strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a];
    if (!params) { printf("%s: no params\n", name); continue; }
    char* withMedium = (char*)malloc(len + 128);
    memcpy(withMedium, params, len);
    size_t end = len;
    while (end > 0 && withMedium[end - 1] != '}') end--;
    sprintf(withMedium + end - 1, ", \"environment.medium.shape\": \"Surface\"}");
    double center[3] = {0, 0, 0}, normal[3] = {0, 1, 0};
    const VerdantBlock* m = whole(VerdantGenerate(withMedium, (uint32_t)strlen(withMedium), 1, NULL, 0));
    if (m) {
      const VerdantGrowingMedium* medium = VerdantPlantOutputGetMedium(m, &VerdantPlantResultOf(m)->plant);
      if (medium) { memcpy(center, medium->center, sizeof center); memcpy(normal, medium->normal, sizeof normal); }
    }
    free(withMedium);
    VerdantOutputFree();
    VerdantClearPools();
    const VerdantBlock* g = whole(VerdantGenerate(params, (uint32_t)len, 1, NULL, 0));
    if (!g) { printf("%s: did not grow\n", name); continue; }
    const VerdantPlantResult* result = VerdantPlantResultOf(g);
    const VerdantPlantOutput* plant = &result->plant;
#define HEIGHT(pos) (((pos)[0] - center[0]) * normal[0] + ((pos)[1] - center[1]) * normal[1] + ((pos)[2] - center[2]) * normal[2])
    uint32_t tc = 0, sc = 0;
    const VerdantTemplate* templates = VerdantPlantResultGetTemplates(g, result, &tc);
    const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(g, plant, &sc);
    /* per kind (leaf, needles, cluster-leaves, cluster-wood): lowest vertex of instances with base above 0, count under 0, worst base */
    double kmin[4] = {1e9,1e9,1e9,1e9}, kbase[4] = {0}, kup[4]={0}, kscale[4]={0}; int kunder[4] = {0}, kcount[4]={0}, kunder4[4]={0};
    double restMin[4] = {1e9,1e9,1e9,1e9};
    for (uint32_t s = 0; s < sc; s++) {
      const VerdantInstanceSet* set = &sets[s];
      if (set->litter || set->swells) continue;
      const VerdantTemplate* tmpl = NULL;
      for (uint32_t t = 0; t < tc; t++) if (templates[t].id == set->templateId) tmpl = &templates[t];
      if (!tmpl || tmpl->kind > 2) continue;
      uint32_t pc = 0, lc = 0, n = 0, cnt = 0;
      const VerdantTemplatePart* parts = VerdantTemplateGetParts(g, tmpl, &pc);
      const uint8_t* inst = VerdantInstanceSetGetInstances(g, set, &cnt);
      for (uint32_t i = 0; i < set->count; i++) {
        const uint8_t* row = inst + (size_t)i * 24;
        double pos[3], q[4];
        for (int k = 0; k < 3; k++) { uint16_t c; memcpy(&c, row + k * 2, 2); pos[k] = set->positionMin[k] + c / 65535.0 * set->positionRange[k]; }
        uint16_t sh; memcpy(&sh, row + 6, 2);
        const double scale = halfFloat(sh);
        for (int k = 0; k < 4; k++) { int16_t v; memcpy(&v, row + 8 + k * 2, 2); q[k] = snorm16(v); }
        const double ql = sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]); for (int k=0;k<4;k++) q[k]/=ql;
        const double baseH = HEIGHT(pos);
        for (uint32_t p = 0; p < pc; p++) {
          const uint32_t* lods = VerdantTemplatePartGetLods(g, &parts[p], &lc);
          const VerdantTemplateMesh* mesh = lc ? (const VerdantTemplateMesh*)VerdantBlockData(g, lods[0]) : NULL;
          if (!mesh) continue;
          const int slot = tmpl->kind == 2 ? (parts[p].material == 0 ? 3 : 2) : tmpl->kind;
          const uint16_t* position = VerdantTemplateMeshGetPosition(g, mesh, &n);
          double lo = 1e9;
          for (uint32_t v = 0; v < n / 3; v++) {
            double tp[3], w[3];
            for (int k = 0; k < 3; k++) tp[k] = (mesh->positionMin[k] + position[v * 3 + k] / 65535.0 * mesh->positionRange[k]) * scale;
            rotate(q, tp, w);
            for (int k = 0; k < 3; k++) w[k] += pos[k];
            const double h = HEIGHT(w);
            if (h < lo) lo = h;
          }
          if (baseH <= 0.002) { if (lo < restMin[slot]) restMin[slot] = lo; continue; }
          kcount[slot]++;
          if (lo < 0) kunder[slot]++;
          if (lo < 0.004 - 1e-4) kunder4[slot]++;
          if (getenv("DIAG") && slot >= 2 && lo < -0.05) { double ax[3][3]; for (int c=0;c<3;c++){ double e[3]={c==0,c==1,c==2}; rotate(q,e,ax[c]); } fprintf(stderr, "cluster set %u tmpl %u part %u base %.3f (%.3f %.3f %.3f) lo %.3f scale %.3f X.y %.2f Y.y %.2f Z.y %.2f tmplMin %.3f %.3f %.3f range %.3f %.3f %.3f\n", s, tmpl->id, p, baseH, pos[0],pos[1],pos[2], lo, scale, ax[0][1], ax[1][1], ax[2][1], mesh->positionMin[0], mesh->positionMin[1], mesh->positionMin[2], mesh->positionRange[0], mesh->positionRange[1], mesh->positionRange[2]); }
          if (lo < kmin[slot]) { double z[3]={0,0,1}, wz[3]; rotate(q,z,wz); kmin[slot] = lo; kbase[slot] = baseH; kscale[slot]=scale; kup[slot]=HEIGHT(wz)+ (center[0]*normal[0]+center[1]*normal[1]+center[2]*normal[2]); }
        }
      }
    }
    /* leaves in organ sets (material 0) */
    double organMin = 1e9; uint32_t oc = 0;
    const VerdantOrganSet* osets = VerdantPlantOutputGetOrganSets(g, plant, &oc);
    for (uint32_t s = 0; s < oc; s++) {
      const VerdantRecordedOrganSet* rec = VerdantOrganSetAsRecordedOrganSet(g, &osets[s]);
      const VerdantLinearOrganSet* lin = VerdantOrganSetAsLinearOrganSet(g, &osets[s]);
      if (lin && lin->material == 0) {
        uint32_t n = 0; const float* pos = VerdantMeshStreamGetPosition(g, &lin->mesh, &n);
        for (uint32_t v = 0; v + 2 < n; v += 3) { double w[3] = {pos[v], pos[v+1], pos[v+2]}; double h = HEIGHT(w); if (h < organMin) organMin = h; }
      }
      if (!rec || rec->material != 0) continue;
      uint32_t count = 0;
      const uint8_t* form = VerdantRecordedOrganSetGetForm(g, rec, &count);
      uint8_t* copy = (uint8_t*)malloc(count ? count : 1); memcpy(copy, form, count);
      double x = rec->years > 0 ? plant->age / rec->years : 1; if (x > 1) x = 1;
      const uint32_t handle = VerdantFormLoad(copy, count); free(copy);
      if (!handle) continue;
      const VerdantBlock* mb = whole(VerdantFormEvaluate(handle, x));
      if (mb) {
        const VerdantMeshStream* ms = (const VerdantMeshStream*)VerdantBlockData(mb, mb->root);
        uint32_t n = 0; const float* pos = VerdantMeshStreamGetPosition(mb, ms, &n);
        for (uint32_t v = 0; v + 2 < n; v += 3) { double w[3] = {pos[v], pos[v+1], pos[v+2]}; double h = HEIGHT(w); if (h < organMin) organMin = h; }
      }
      VerdantFormFree(handle);
      g = NULL; /* the form block may replace joined output; stop using g */
      break;
    }
    static const char* SL[] = {"leaf","needles","clusterLeaves","clusterWood"};
    printf("%-18s", name);
    for (int k = 0; k < 4; k++) if (kcount[k]) printf(" %s=%.4f(n%d under0 %d under4mm %d; base %.3f up %.2f s %.3f)", SL[k], kmin[k], kcount[k], kunder[k], kunder4[k], kbase[k], kup[k], kscale[k]);
    for (int k = 0; k < 4; k++) if (restMin[k] < 1e8) printf(" rest%s=%.4f", SL[k], restMin[k]);
    if (organMin < 1e8) printf(" organLeaves=%.4f", organMin);
    printf("\n"); fflush(stdout);
    VerdantOutputFree(); VerdantClearPools(); free(params); free(json);
  }
  return 0;
}
