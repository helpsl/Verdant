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


static int cmpd(const void* a, const void* b) { double x = *(const double*)a, y = *(const double*)b; return x < y ? -1 : x > y; }
int main(int argc, char** argv) {
  for (int a = 1; a < argc; a++) {
    size_t size = 0, len = 0;
    char* json = readFile(argv[a], &size);
    char* params = json ? paramsOf(json, &len) : NULL;
    const char* name = strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a];
    if (!params) continue;
    const VerdantBlock* g = whole(VerdantGenerate(params, (uint32_t)len, 1, NULL, 0));
    if (!g) { printf("%s: did not grow\n", name); continue; }
    const VerdantPlantOutput* plant = &VerdantPlantResultOf(g)->plant;
    const VerdantTubeSet* tubes = &plant->tubes;
    uint32_t tb = 0, pb = 0;
    const uint8_t* recs = VerdantTubeSetGetTubes(g, tubes, &tb);
    const uint8_t* pts = VerdantTubeSetGetPoints(g, tubes, &pb);
    uint32_t n = tubes->tubeCount;
    uint32_t* firstOf = calloc(n, 4); uint16_t* drawnOf = calloc(n, 2); int* parentOf = calloc(n, sizeof(int)); uint16_t* seatOf = calloc(n, 2); int* shoots = calloc(n, sizeof(int)); uint8_t* flags = calloc(n, 1);
    for (uint32_t i = 0; i < n; i++) {
      const uint8_t* r = recs + (size_t)i * 16;
      memcpy(&firstOf[i], r, 4); memcpy(&drawnOf[i], r + 4, 2); uint32_t p; memcpy(&p, r + 6, 4); parentOf[i] = p == 0xffffffffu ? -1 : (int)p; memcpy(&seatOf[i], r + 10, 2); flags[i] = r[15];
    }
    #define POS(j, out) do { const uint8_t* pp = pts + (size_t)(j) * 16; for (int k = 0; k < 3; k++) { uint16_t c; memcpy(&c, pp + k * 2, 2); (out)[k] = tubes->positionMin[k] + c / 65535.0 * tubes->positionRange[k]; } } while (0)
    #define RAD(j) ({ uint16_t rc; memcpy(&rc, pts + (size_t)(j) * 16 + 8, 2); rc / 65535.0 * tubes->radiusMax; })
    for (uint32_t i = 0; i < n; i++) { int p = parentOf[i]; if (p >= 0 && drawnOf[i] >= 2 && drawnOf[p] >= 2 && seatOf[i] + 1 == drawnOf[p]) shoots[p]++; }
    double ratios[2][20000], angles[2][20000]; int cnt[2] = {0, 0};
    double worstR[2] = {1e9, 1e9}, worstA[2] = {0, 0}, worstH[2] = {0, 0}, worstRA[2] = {0, 0}, worstRp[2] = {0,0}, worstRc[2]={0,0};
    for (uint32_t i = 0; i < n; i++) {
      int p = parentOf[i];
      if (p < 0 || drawnOf[i] < 2 || drawnOf[p] < 2 || seatOf[i] + 1 != drawnOf[p]) continue;
      const int kind = shoots[p] == 1 ? 0 : 1;
      const int root = (flags[i] & 16) != 0;
      if (root) continue;
      const uint32_t pl = firstOf[p] + seatOf[i];
      double a0[3], a1[3], c0[3], c1[3];
      POS(pl - 1, a0); POS(pl, a1); POS(firstOf[i], c0); POS(firstOf[i] + 1, c1);
      double t0[3], t1[3], l0 = 0, l1 = 0, d = 0;
      for (int k = 0; k < 3; k++) { t0[k] = a1[k] - a0[k]; t1[k] = c1[k] - c0[k]; l0 += t0[k] * t0[k]; l1 += t1[k] * t1[k]; }
      l0 = sqrt(l0); l1 = sqrt(l1);
      for (int k = 0; k < 3; k++) d += t0[k] * t1[k];
      const double ang = acos(fmax(-1, fmin(1, d / (l0 * l1)))) * 180 / M_PI;
      const double rp = RAD(pl), rc = RAD(firstOf[i]);
      const double ratio = rc / rp;
      if (cnt[kind] < 20000) { ratios[kind][cnt[kind]] = ratio; angles[kind][cnt[kind]] = ang; cnt[kind]++; }
      if (fabs(ratio - 1) > fabs(worstR[kind] - 1) || worstR[kind] > 1e8) { worstR[kind] = ratio; worstH[kind] = a1[1]; worstRA[kind] = ang; worstRp[kind] = rp; worstRc[kind] = rc; }
      if (ang > worstA[kind]) worstA[kind] = ang;
    }
    printf("%-14s", name);
    static const char* KN[] = {"single", "multi"};
    for (int k = 0; k < 2; k++) {
      if (!cnt[k]) continue;
      double rs[20000], as[20000]; memcpy(rs, ratios[k], cnt[k] * 8); memcpy(as, angles[k], cnt[k] * 8);
      qsort(rs, cnt[k], 8, cmpd); qsort(as, cnt[k], 8, cmpd);
      printf(" %s: n=%d ratio min %.3f med %.3f max %.3f; angle med %.1f max %.1f; worst ratio %.3f (%.2f->%.2f mm at y %.3f, %.1f deg)", KN[k], cnt[k], rs[0], rs[cnt[k] / 2], rs[cnt[k] - 1], as[cnt[k] / 2], as[cnt[k] - 1], worstR[k], worstRp[k]*1000, worstRc[k]*1000, worstH[k], worstRA[k]);
    }
    printf("\n"); fflush(stdout);
    free(firstOf); free(drawnOf); free(parentOf); free(seatOf); free(shoots); free(flags);
    VerdantOutputFree(); VerdantClearPools(); free(params); free(json);
  }
  return 0;
}
