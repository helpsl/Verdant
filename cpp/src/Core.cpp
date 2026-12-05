// The library's C interface (include/Verdant.h), the same on every platform: memory
// exchange, the build, cluster pools, recorded organ sets, the materials, and the tape the
// output is read back from. Nothing here is platform-specific: the host's hooks are
// src/platform's, and which symbols are exported is the build's.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "../include/Verdant.h"
#include "Base.hpp"
#include "Grower.hpp"
#include "Host.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Pack.hpp"
#include "PlantParams.hpp"
#include "Tape.hpp"

namespace verdant {
// The build version: part of the plant's key (src/VerdantOutput.js plantKey), so a
// change to the plant a build makes raises it. 17: the JavaScript core's last, which this
// port equalled bit for bit.
inline constexpr int BUILD_VERSION = 17;
} // namespace verdant

// Memory for the host to write inputs into and read outputs from (in wasm, linear memory).
extern "C" void* VerdantAlloc(uint32_t bytes) { return std::malloc(bytes ? bytes : 1); }
extern "C" void VerdantFree(void* p) { std::free(p); }

extern "C" int VerdantBuildVersion(void) { return verdant::BUILD_VERSION; }

// ---- a plant: grown from the packed parameters (cpp/build/generated/js/ParamsPack.js), packed as the
// API's output on a tape (src/Pack.hpp) the glue reads back (src/VerdantWasm.js) ----

namespace {
std::unique_ptr<verdant::Tape> gTape;
} // namespace

// What the host hears while a plant grows (src/Host.hpp): each pass as it starts (name,
// the build's fraction done), and each cluster pool baked (its key as two halves, its
// bytes: VerdantAdoptPool takes them back, in this library or another).
namespace {
struct Hooks {
  void pass(const char* name, double f) const { verdant::host::OnPass(name, static_cast<uint32_t>(std::strlen(name)), f); }
  void pool(uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) const {
    std::vector<uint8_t> bytes;
    verdant::WriteClusterPool(pool, bytes);
    verdant::host::OnClusterPool(static_cast<uint32_t>(key), static_cast<uint32_t>(key >> 32), bytes.data(), static_cast<uint32_t>(bytes.size()));
  }
};
} // namespace

namespace {
VerdantDecodeError AsCEnum(verdant::DecodeError error) { return static_cast<VerdantDecodeError>(error); }
} // namespace

extern "C" VerdantDecodeError VerdantGenerate(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams plantParams;
  const verdant::DecodeError decodeError = verdant::DecodeParams({params, n}, plantParams);
  if (decodeError != verdant::DecodeError::None) return AsCEnum(decodeError);
  gTape = std::make_unique<verdant::Tape>();
  const Hooks h;
  auto onPass = [&h](const char* name, double f) { h.pass(name, f); };
  auto onPool = [&h](uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) { h.pool(key, pool); };
  verdant::GrowHooks hooks;
  hooks.onPass = onPass;
  hooks.onClusterPool = onPool;
  {
    verdant::Plant plant(plantParams, &hooks);
    plant.g->grow();
    verdant::PackPlant(*gTape, *plant.g);
  }
  return VerdantDecodeErrorNone;
}
// A pool a module baked (VerdantOnClusterPool's key and bytes), kept here: 1 taken, 0 not
// (bytes of another layout). One already kept stays as it is.
extern "C" int VerdantAdoptPool(uint32_t keyLo, uint32_t keyHi, const uint8_t* bytes, uint32_t len) {
  const uint64_t key = (uint64_t(keyHi) << 32) | keyLo;
  if (verdant::FindClusterPool(key)) return 1;
  std::vector<verdant::ClusterTemplate> pool;
  if (!verdant::ReadClusterPool({bytes, len}, pool)) return 0;
  verdant::KeepClusterPool(key, std::move(pool));
  return 1;
}
// the pools kept let go (a test's fresh start)
extern "C" void VerdantClearPools() { verdant::ClearClusterPools(); }
extern "C" const double* VerdantTapeOps(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->ops.size()) : 0;
  return gTape ? gTape->ops.data() : nullptr;
}
extern "C" const char* VerdantTapeChars(uint32_t* n) {
  *n = gTape ? static_cast<uint32_t>(gTape->chars.size()) : 0;
  return gTape ? gTape->chars.data() : nullptr;
}
extern "C" uint32_t VerdantTapeBufferCount() { return gTape ? static_cast<uint32_t>(gTape->bufs.size()) : 0; }
extern "C" const uint8_t* VerdantTapeBuffer(uint32_t i, uint32_t* type, uint32_t* count) {
  const verdant::Tape::Buf& b = gTape->bufs[i];
  *type = static_cast<uint32_t>(b.type);
  *count = b.count;
  return b.bytes.data();
}
// the tape let go (after the glue has copied it out)
extern "C" void VerdantTapeFree() { gTape.reset(); }

// ---- recorded organ sets on the page (a RecordedOrganSet's form, src/Form.cpp) ----
namespace {
struct FormSlot {
  verdant::LoadedForm f;
  std::vector<std::vector<const verdant::Organ*>> groups; // VerdantFormCrown's
  std::vector<float> rows;                                // the last place's
};
std::vector<std::unique_ptr<FormSlot>>& Forms() {
  static std::vector<std::unique_ptr<FormSlot>> v;
  return v;
}
FormSlot* FormAt(uint32_t h) {
  auto& forms = Forms();
  return h && h <= forms.size() ? forms[h - 1].get() : nullptr;
}
} // namespace

// A form's bytes taken: its handle (0: not read, bytes of another build)
extern "C" uint32_t VerdantFormLoad(const uint8_t* bytes, uint32_t len) {
  auto slot = std::make_unique<FormSlot>();
  if (!verdant::ReadOrganSet({bytes, len}, slot->f)) return 0;
  auto& forms = Forms();
  for (size_t i = 0; i < forms.size(); i++)
    if (!forms[i]) {
      forms[i] = std::move(slot);
      return static_cast<uint32_t>(i + 1);
    }
  forms.push_back(std::move(slot));
  return static_cast<uint32_t>(forms.size());
}
extern "C" void VerdantFormFree(uint32_t h) {
  if (FormAt(h)) Forms()[h - 1].reset();
}
// its mesh at the age fraction x (evalOrganSet), on the tape as a MeshStream; 0: no form
extern "C" int VerdantFormEvaluate(uint32_t h, double x) {
  gTape.reset();
  FormSlot* s = FormAt(h);
  if (!s) return 0;
  verdant::MeshBuf b;
  verdant::EvalOrganSet(s->f.os, x, b);
  gTape = std::make_unique<verdant::Tape>();
  verdant::WriteMesh(*gTape, b);
  return 1;
}
// Leaves on axes the page's organ shader can draw (a blade set on axes, none bending,
// replaying draws, wilting, furling or sheathed): their BladeOrganSet on the tape, 1; else
// 0 (no tape).
extern "C" int VerdantFormAxis(uint32_t h) {
  gTape.reset();
  FormSlot* s = FormAt(h);
  if (!s) return 0;
  const verdant::OrganSet& os = s->f.os;
  if (os.kind != verdant::OrganKind::Blade || !os.axis || !os.gpu || os.anchor || os.organs.empty()) return 0;
  std::vector<const verdant::Organ*> all;
  for (const verdant::Organ& o : os.organs) {
    if (o.hasBend || o.hasDraws || o.wilt || o.furl || o.sheath) return 0;
    all.push_back(&o);
  }
  gTape = std::make_unique<verdant::Tape>();
  verdant::PackBlade(*gTape, os, all);
  return 1;
}
// Those living at x (their life), each its row (bladeRow) with its base from its node's
// radius keys (organBase, the second base zeroed) where it has them and its light at x
// (organLight): the rows, *n of them.
extern "C" const float* VerdantFormAxisPlace(uint32_t h, double x, uint32_t* n) {
  *n = 0;
  FormSlot* s = FormAt(h);
  if (!s) return nullptr;
  const verdant::OrganSet& os = s->f.os;
  const double t = x * os.years;
  constexpr int S = verdant::ORGAN_STRIDE;
  s->rows.resize(os.organs.size() * S);
  uint32_t m = 0;
  for (const verdant::Organ& o : os.organs) {
    if (o.life && !((*o.life)[0] <= t && t < (*o.life)[1])) continue;
    float* r = s->rows.data() + size_t(m) * S;
    verdant::BladeRow(o, r);
    if (o.hasRk) {
      const verdant::Vec3 b = verdant::OrganBase(os, o, x);
      for (int k = 0; k < 3; k++) {
        r[k] = float(b[k]);
        r[3 + k] = 0;
      }
    }
    r[23] = float(verdant::OrganLight(os, o, x));
    m++;
  }
  *n = m;
  return s->rows.data();
}
// A crown's fronds the page's frond shader can draw (fronds round a trunk tip, none
// wilting, furling, sheathed, falling or keyed to a node): an array of FrondOrganSets, one
// per layout (its pinnae's grids and draw count, in first-seen order), 1; else 0.
extern "C" int VerdantFormCrown(uint32_t h) {
  gTape.reset();
  FormSlot* s = FormAt(h);
  if (!s) return 0;
  const verdant::OrganSet& os = s->f.os;
  s->groups.clear();
  if (os.kind != verdant::OrganKind::Frond || !os.anchor || os.organs.empty()) return 0;
  for (const verdant::Organ& o : os.organs)
    if (o.wilt || o.furl || o.sheath || o.life || o.hasRk || o.hasLk) return 0;
  for (const verdant::Organ& o : os.organs) {
    bool found = false;
    for (auto& g : s->groups)
      if (g[0]->layout == o.layout && g[0]->draws.size() == o.draws.size()) {
        g.push_back(&o);
        found = true;
        break;
      }
    if (!found) s->groups.push_back({&o});
  }
  gTape = std::make_unique<verdant::Tape>();
  gTape->arr(s->groups.size());
  for (const auto& g : s->groups) verdant::PackFrond(*gTape, os, g, g[0]->layout);
  return 1;
}
// The fronds of the form's group placed at ageFraction: each verdant::CROWN_PLACE_STRIDE floats (base, 3 zeros,
// dir, side, len, arch, tint, wind, light; crownPlace and organLight), in the group's order. Null: no group g.
extern "C" const float* VerdantFormCrownPlace(uint32_t form, uint32_t group, double ageFraction) {
  FormSlot* slot = FormAt(form);
  if (!slot || group >= slot->groups.size()) return nullptr;
  const verdant::OrganSet& organSet = slot->f.os;
  const auto& fronds = slot->groups[group];
  slot->rows.assign(fronds.size() * verdant::CROWN_PLACE_STRIDE, 0.0f);
  float frondRow[verdant::FROND_STRIDE];
  for (size_t index = 0; index < fronds.size(); index++) {
    const verdant::Organ& frond = *fronds[index];
    float* placed = slot->rows.data() + (index * verdant::CROWN_PLACE_STRIDE);
    verdant::FrondRow(frond, frondRow);
    std::copy_n(frondRow, verdant::CROWN_PLACE_STRIDE, placed);
    const verdant::CrownPlace place = verdant::PlaceInCrown(organSet, frond, ageFraction);
    for (int axis = 0; axis < 3; axis++) {
      placed[axis] = float(place.base[axis]);
      placed[3 + axis] = 0;
      placed[6 + axis] = float(place.dir[axis]);
      placed[9 + axis] = float(place.side[axis]);
      placed[16 + axis] = float(place.wind[axis]);
    }
    placed[19] = float(verdant::OrganLight(organSet, frond, ageFraction));
  }
  return slot->rows.data();
}
// The materials (PlantOutput.materials) of these parameters (VerdantGenerate's), on the tape
extern "C" VerdantDecodeError VerdantMaterials(const double* params, uint32_t n) {
  gTape.reset();
  verdant::PlantParams plantParams;
  const verdant::DecodeError decodeError = verdant::DecodeParams({params, n}, plantParams);
  if (decodeError != verdant::DecodeError::None) return AsCEnum(decodeError);
  gTape = std::make_unique<verdant::Tape>();
  verdant::WriteMaterials(*gTape, plantParams.cfg);
  return VerdantDecodeErrorNone;
}
