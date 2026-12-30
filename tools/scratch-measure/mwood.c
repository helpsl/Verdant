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

    double low[8]; int lowT[8]; for (int k=0;k<8;k++){low[k]=1e9;lowT[k]=-1;}
    for (uint32_t i = 0; i < n; i++) {
      if (flags[i] & 16) continue;
      const int ord = recs[(size_t)i*16+14] > 7 ? 7 : recs[(size_t)i*16+14];
      for (uint32_t j = firstOf[i]; j < firstOf[i] + drawnOf[i]; j++) { double q[3]; POS(j, q); if (q[1] < low[ord]) { low[ord] = q[1]; lowT[ord] = i; } }
    }
    printf("%-14s lowest wood point (y) by order:", name);
    for (int k=0;k<8;k++) if (lowT[k]>=0) printf(" o%d %.4f", k, low[k]);
    printf("\n"); fflush(stdout);
    free(firstOf); free(drawnOf); free(parentOf); free(seatOf); free(shoots); free(flags);
    VerdantOutputFree(); VerdantClearPools(); free(params); free(json);
  }
  return 0;
}
