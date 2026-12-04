// The module's exports: the C ABI the JavaScript glue (src/verdant-wasm.js; later
// engines) calls: memory exchange, the build, cluster pools, recorded organ sets on the
// page, the materials, and the tape the output is read back from.
#include <cstdint>
#include <cstdlib>

#include "base.hpp"

#if defined(__wasm__)
#define VERDANT_EXPORT(name) extern "C" __attribute__((export_name(#name)))
#else
#define VERDANT_EXPORT(name) extern "C" __attribute__((visibility("default")))
#endif

namespace verdant {
// The build version: part of the plant's key (src/verdant-output.js plantKey), so a
// change to the plant a build makes raises it. 17: the JavaScript core's last, which this
// port equalled bit for bit.
inline constexpr int kBuildVersion = 17;
}  // namespace verdant

// Memory for the host to write inputs into and read outputs from (wasm linear memory).
VERDANT_EXPORT(vd_alloc) void* vd_alloc(uint32_t bytes) { return std::malloc(bytes ? bytes : 1); }
VERDANT_EXPORT(vd_free) void vd_free(void* p) { std::free(p); }

VERDANT_EXPORT(vd_build_version) int vd_build_version() { return verdant::kBuildVersion; }

// ---- a plant: grown from the packed parameters (cpp/js/params-pack.js), packed as the
// API's output on a tape (src/pack.hpp) the glue reads back (src/verdant-wasm.js) ----
#include <cstring>
#include <memory>

#include "pack.hpp"
#include "params.hpp"

namespace {
std::unique_ptr<verdant::Tape> gTape;
}  // namespace

// What the host hears while a plant grows (imports; src/verdant-wasm.js gives them):
// each pass as it starts (name, the build's fraction done), and each cluster pool baked (its
// key as two halves, its bytes: vd_adopt_pool takes them back, in this module or another).
#if defined(__wasm__)
#define VERDANT_IMPORT(name) extern "C" __attribute__((import_module("env"), import_name(#name)))
VERDANT_IMPORT(vd_on_pass) void vd_on_pass(const char* name, uint32_t len, double fraction);
VERDANT_IMPORT(vd_on_cluster_pool) void vd_on_cluster_pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len);
#else
static void vd_on_pass(const char*, uint32_t, double) {}
static void vd_on_cluster_pool(uint32_t, uint32_t, const uint8_t*, uint32_t) {}
#endif

namespace {
struct Hooks {
  void pass(const char* name, double f) const { vd_on_pass(name, static_cast<uint32_t>(std::strlen(name)), f); }
  void pool(uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) const {
    std::vector<uint8_t> bytes;
    verdant::writeClusterPool(pool, bytes);
    vd_on_cluster_pool(static_cast<uint32_t>(key), static_cast<uint32_t>(key >> 32), bytes.data(), static_cast<uint32_t>(bytes.size()));
  }
};
}  // namespace

// 0: grown (the tape is ready); otherwise the parameters' DecodeError.
VERDANT_EXPORT(vd_generate) int vd_generate(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams pp;
  const verdant::DecodeError e = verdant::decodeParams(params, n, pp);
  if (e != verdant::DecodeError::ok) return static_cast<int>(e);
  gTape = std::make_unique<verdant::Tape>();
  const Hooks h;
  auto onPass = [&h](const char* name, double f) { h.pass(name, f); };
  auto onPool = [&h](uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) { h.pool(key, pool); };
  verdant::GrowHooks hooks;
  hooks.onPass = onPass;
  hooks.onClusterPool = onPool;
  {
    verdant::Plant plant(pp, &hooks);
    plant.g->grow();
    verdant::packPlant(*gTape, *plant.g);
  }
  return 0;
}
// A pool a module baked (vd_on_cluster_pool's key and bytes), kept here: 1 taken, 0 not
// (bytes of another layout). One already kept stays as it is.
VERDANT_EXPORT(vd_adopt_pool) int vd_adopt_pool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len) {
  const uint64_t key = (uint64_t(keyHi) << 32) | keyLo;
  if (verdant::findClusterPool(key)) return 1;
  std::vector<verdant::ClusterTemplate> pool;
  if (!verdant::readClusterPool(bytes, len, pool)) return 0;
  verdant::keepClusterPool(key, std::move(pool));
  return 1;
}
// the pools kept let go (a test's fresh start)
VERDANT_EXPORT(vd_clear_pools) void vd_clear_pools() { verdant::clearClusterPools(); }
VERDANT_EXPORT(vd_tape_ops) const double* vd_tape_ops(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->ops.size()) : 0;
  return gTape ? gTape->ops.data() : nullptr;
}
VERDANT_EXPORT(vd_tape_chars) const char* vd_tape_chars(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->chars.size()) : 0;
  return gTape ? gTape->chars.data() : nullptr;
}
VERDANT_EXPORT(vd_tape_bufs) uint32_t vd_tape_bufs() { return gTape ? static_cast<uint32_t>(gTape->bufs.size()) : 0; }
// buffer i: its bytes, its type (Tape::BufType) and element count
VERDANT_EXPORT(vd_tape_buf) const uint8_t* vd_tape_buf(uint32_t i, uint32_t* type, uint32_t* count) {
  const verdant::Tape::Buf& b = gTape->bufs[i];
  *type = static_cast<uint32_t>(b.type);
  *count = b.count;
  return b.bytes.data();
}
// the tape let go (after the glue has copied it out)
VERDANT_EXPORT(vd_tape_free) void vd_tape_free() { gTape.reset(); }

// ---- recorded organ sets on the page (a RecordedOrganSet's form, src/form.cpp) ----
namespace {
struct FormSlot {
  verdant::LoadedForm f;
  std::vector<std::vector<const verdant::Organ*>> groups;  // vd_form_crown's
  std::vector<float> rows;                                // the last place's
};
std::vector<std::unique_ptr<FormSlot>>& forms() {
  static std::vector<std::unique_ptr<FormSlot>> v;
  return v;
}
FormSlot* formAt(uint32_t h) {
  auto& F = forms();
  return h && h <= F.size() ? F[h - 1].get() : nullptr;
}
}  // namespace

// A form's bytes taken: its handle (0: not read, bytes of another build)
VERDANT_EXPORT(vd_form_load) uint32_t vd_form_load(const uint8_t* bytes, uint32_t len) {
  auto slot = std::make_unique<FormSlot>();
  if (!verdant::readOrganSet(bytes, len, slot->f)) return 0;
  auto& F = forms();
  for (size_t i = 0; i < F.size(); i++)
    if (!F[i]) { F[i] = std::move(slot); return static_cast<uint32_t>(i + 1); }
  F.push_back(std::move(slot));
  return static_cast<uint32_t>(F.size());
}
VERDANT_EXPORT(vd_form_free) void vd_form_free(uint32_t h) {
  if (formAt(h)) forms()[h - 1].reset();
}
// its mesh at the age fraction x (evalOrganSet), on the tape as a MeshStream; 0: no form
VERDANT_EXPORT(vd_form_eval) int vd_form_eval(uint32_t h, double x) {
  gTape.reset();
  FormSlot* s = formAt(h);
  if (!s) return 0;
  verdant::MeshBuf b;
  verdant::evalOrganSet(s->f.os, x, b);
  gTape = std::make_unique<verdant::Tape>();
  verdant::writeMesh(*gTape, b);
  return 1;
}
// Leaves on axes the page's organ shader can draw (a blade set on axes, none bending,
// replaying draws, wilting, furling or sheathed): their BladeOrganSet on the tape, 1; else
// 0 (no tape).
VERDANT_EXPORT(vd_form_axis) int vd_form_axis(uint32_t h) {
  gTape.reset();
  FormSlot* s = formAt(h);
  if (!s) return 0;
  const verdant::OrganSet& os = s->f.os;
  if (os.kind != verdant::OrganKind::blade || !os.axis || !os.gpu || os.anchor || os.organs.empty()) return 0;
  std::vector<const verdant::Organ*> all;
  for (const verdant::Organ& o : os.organs) {
    if (o.hasBend || o.hasDraws || o.wilt || o.furl || o.sheath) return 0;
    all.push_back(&o);
  }
  gTape = std::make_unique<verdant::Tape>();
  verdant::packBlade(*gTape, os, all);
  return 1;
}
// Those living at x (their life), each its row (bladeRow) with its base from its node's
// radius keys (organBase, the second base zeroed) where it has them and its light at x
// (organLight): the rows, *n of them.
VERDANT_EXPORT(vd_form_axis_place) const float* vd_form_axis_place(uint32_t h, double x, uint32_t* n) {
  *n = 0;
  FormSlot* s = formAt(h);
  if (!s) return nullptr;
  const verdant::OrganSet& os = s->f.os;
  const double t = x * os.years;
  constexpr int S = verdant::ORGAN_STRIDE;
  s->rows.resize(os.organs.size() * S);
  uint32_t m = 0;
  for (const verdant::Organ& o : os.organs) {
    if (o.life && !((*o.life)[0] <= t && t < (*o.life)[1])) continue;
    float* r = s->rows.data() + size_t(m) * S;
    verdant::bladeRow(o, r);
    if (o.hasRk) {
      const verdant::Vec3 b = verdant::organBase(os, o, x);
      for (int k = 0; k < 3; k++) { r[k] = float(b[k]); r[3 + k] = 0; }
    }
    r[23] = float(verdant::organLight(os, o, x));
    m++;
  }
  *n = m;
  return s->rows.data();
}
// A crown's fronds the page's frond shader can draw (fronds round a trunk tip, none
// wilting, furling, sheathed, falling or keyed to a node): an array of FrondOrganSets, one
// per layout (its pinnae's grids and draw count, in first-seen order), 1; else 0.
VERDANT_EXPORT(vd_form_crown) int vd_form_crown(uint32_t h) {
  gTape.reset();
  FormSlot* s = formAt(h);
  if (!s) return 0;
  const verdant::OrganSet& os = s->f.os;
  s->groups.clear();
  if (os.kind != verdant::OrganKind::frond || !os.anchor || os.organs.empty()) return 0;
  for (const verdant::Organ& o : os.organs)
    if (o.wilt || o.furl || o.sheath || o.life || o.hasRk || o.hasLk) return 0;
  for (const verdant::Organ& o : os.organs) {
    bool found = false;
    for (auto& g : s->groups)
      if (g[0]->layout == o.layout && g[0]->draws.size() == o.draws.size()) { g.push_back(&o); found = true; break; }
    if (!found) s->groups.push_back({&o});
  }
  gTape = std::make_unique<verdant::Tape>();
  gTape->arr(s->groups.size());
  for (const auto& g : s->groups) verdant::packFrond(*gTape, os, g, g[0]->layout);
  return 1;
}
// Group g's fronds placed at x: each 20 floats (base, 3 zeros, dir, side, len, arch,
// tint, wind, light; crownPlace and organLight), in the group's order. Null: no group g.
VERDANT_EXPORT(vd_form_crown_place) const float* vd_form_crown_place(uint32_t h, uint32_t g, double x) {
  FormSlot* s = formAt(h);
  if (!s || g >= s->groups.size()) return nullptr;
  const verdant::OrganSet& os = s->f.os;
  const auto& G = s->groups[g];
  s->rows.assign(G.size() * 20, 0.0f);
  float row[verdant::FROND_STRIDE];
  for (size_t i = 0; i < G.size(); i++) {
    const verdant::Organ& o = *G[i];
    float* r = s->rows.data() + i * 20;
    verdant::frondRow(o, row);
    for (int k = 0; k < 20; k++) r[k] = row[k];
    const verdant::CrownPlace cp = verdant::crownPlace(os, o, x);
    for (int k = 0; k < 3; k++) {
      r[k] = float(cp.base[k]); r[3 + k] = 0; r[6 + k] = float(cp.dir[k]); r[9 + k] = float(cp.side[k]); r[16 + k] = float(cp.wind[k]);
    }
    r[19] = float(verdant::organLight(os, o, x));
  }
  return s->rows.data();
}
// The materials (PlantOutput.materials) of these parameters (vd_generate's), on the tape
VERDANT_EXPORT(vd_materials) int vd_materials(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams pp;
  const verdant::DecodeError e = verdant::decodeParams(params, n, pp);
  if (e != verdant::DecodeError::ok) return static_cast<int>(e);
  gTape = std::make_unique<verdant::Tape>();
  verdant::writeMaterials(*gTape, pp.cfg);
  return 0;
}
