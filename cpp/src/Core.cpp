// The C interface (include/Verdant.h). Nothing here is platform-specific: the host's hooks
// are in src/platform, and the build chooses the exports.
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
#include "VerdantConstants.h"
#include "VerdantConstants.hpp"

namespace verdant {
// Part of the plant's key (a host's plant key): raise it whenever the plant a
// build makes changes.
inline constexpr int BUILD_VERSION = 18;
} // namespace verdant

extern "C" void* VerdantAlloc(uint32_t bytes) { return std::malloc(bytes ? bytes : 1); } // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): the host frees it with VerdantFree
extern "C" void VerdantFree(void* memory) { std::free(memory); }                         // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): pairs VerdantAlloc

extern "C" int VerdantBuildVersion(void) { return verdant::BUILD_VERSION; }

namespace {
std::unique_ptr<verdant::Tape> gTape; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the C interface's output, read back by the host
} // namespace

namespace {
struct Hooks {
  static void pass(const char* name, double fraction) { verdant::host::OnPass(name, static_cast<uint32_t>(std::strlen(name)), fraction); }
  static void pool(uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) {
    std::vector<uint8_t> bytes;
    verdant::WriteClusterPool(pool, bytes);
    verdant::host::OnClusterPool(static_cast<uint32_t>(key), static_cast<uint32_t>(key >> 32), bytes.data(), static_cast<uint32_t>(bytes.size()));
  }
};
} // namespace

namespace {
VerdantDecodeError AsCEnum(verdant::DecodeError error) { return static_cast<VerdantDecodeError>(error); }
} // namespace

extern "C" VerdantDecodeError VerdantGenerate(const double* params, uint32_t paramCount) {
  gTape.reset();
  verdant::PlantParams plantParams;
  const verdant::DecodeError decodeError = verdant::DecodeParams({params, paramCount}, plantParams);
  if (decodeError != verdant::DecodeError::None) return AsCEnum(decodeError);
  gTape = std::make_unique<verdant::Tape>();
  auto onPass = [](const char* name, double fraction) { Hooks::pass(name, fraction); };
  auto onPool = [](uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) { Hooks::pool(key, pool); };
  verdant::GrowHooks hooks;
  hooks.onPass = onPass;
  hooks.onClusterPool = onPool;
  {
    verdant::Plant plant(plantParams, &hooks);
    plant.grower->grow();
    verdant::PackPlant(*gTape, *plant.grower);
  }
  return VerdantDecodeErrorNone;
}
// A pool already kept stays as it is.
extern "C" int VerdantAdoptPool(uint32_t keyLow, uint32_t keyHigh, const uint8_t* bytes, uint32_t byteCount) {
  const uint64_t key = (uint64_t(keyHigh) << 32) | keyLow;
  if (verdant::FindClusterPool(key)) return 1;
  std::vector<verdant::ClusterTemplate> pool;
  if (!verdant::ReadClusterPool({bytes, byteCount}, pool)) return 0;
  verdant::KeepClusterPool(key, std::move(pool));
  return 1;
}
// for a test's fresh start
extern "C" void VerdantClearPools() { verdant::ClearClusterPools(); }
extern "C" const double* VerdantTapeOps(uint32_t* count) {
  *count = gTape ? static_cast<uint32_t>(gTape->ops.size()) : 0;
  return gTape ? gTape->ops.data() : nullptr;
}
extern "C" const char* VerdantTapeChars(uint32_t* count) {
  *count = gTape ? static_cast<uint32_t>(gTape->chars.size()) : 0;
  return gTape ? gTape->chars.data() : nullptr;
}
extern "C" uint32_t VerdantTapeBufferCount() { return gTape ? static_cast<uint32_t>(gTape->buffers.size()) : 0; }
extern "C" const uint8_t* VerdantTapeBuffer(uint32_t i, uint32_t* type, uint32_t* count) {
  const verdant::Tape::Buffer& buffer = gTape->buffers[i];
  *type = static_cast<uint32_t>(buffer.type);
  *count = buffer.count;
  return buffer.bytes.data();
}
extern "C" void VerdantTapeFree() { gTape.reset(); }

namespace {
struct FormSlot {
  verdant::LoadedForm form;
  std::vector<std::vector<const verdant::Organ*>> groups; // from VerdantFormCrown
  std::vector<float> rows;                                // the last placement's
};
std::vector<std::unique_ptr<FormSlot>>& Forms() {
  static std::vector<std::unique_ptr<FormSlot>> forms;
  return forms;
}
FormSlot* FormAt(uint32_t handle) {
  auto& forms = Forms();
  return handle && handle <= forms.size() ? forms[handle - 1].get() : nullptr;
}
} // namespace

extern "C" uint32_t VerdantFormLoad(const uint8_t* bytes, uint32_t byteCount) {
  auto slot = std::make_unique<FormSlot>();
  if (!verdant::ReadOrganSet({bytes, byteCount}, slot->form)) return 0;
  auto& forms = Forms();
  for (size_t i = 0; i < forms.size(); i++)
    if (!forms[i]) {
      forms[i] = std::move(slot);
      return static_cast<uint32_t>(i + 1);
    }
  forms.push_back(std::move(slot));
  return static_cast<uint32_t>(forms.size());
}
extern "C" void VerdantFormFree(uint32_t handle) {
  if (FormAt(handle)) Forms()[handle - 1].reset();
}
extern "C" int VerdantFormEvaluate(uint32_t handle, double ageFraction) {
  gTape.reset();
  FormSlot* slot = FormAt(handle);
  if (!slot) return 0;
  verdant::MeshBuffer mesh;
  verdant::EvalOrganSet(slot->form.organSet, ageFraction, mesh);
  gTape = std::make_unique<verdant::Tape>();
  verdant::WriteMesh(*gTape, mesh);
  return 1;
}
// The organ shader can't draw a leaf that bends, replays draws, wilts, furls or has a sheath.
extern "C" int VerdantFormAxis(uint32_t handle) {
  gTape.reset();
  FormSlot* slot = FormAt(handle);
  if (!slot) return 0;
  const verdant::OrganSet& organSet = slot->form.organSet;
  if (organSet.kind != verdant::OrganKind::Blade || !organSet.axis || !organSet.gpu || organSet.anchor || organSet.organs.empty()) return 0;
  std::vector<const verdant::Organ*> all;
  for (const verdant::Organ& organ : organSet.organs) {
    if (organ.hasBend || organ.hasDraws || (organ.wilt != 0.0) || (organ.furl != 0.0) || organ.sheath) return 0;
    all.push_back(&organ);
  }
  gTape = std::make_unique<verdant::Tape>();
  verdant::PackBlade(*gTape, organSet, all);
  return 1;
}
// Where a leaf has radius keys its base comes from them, and the row's second base is zeroed.
extern "C" const float* VerdantFormAxisPlace(uint32_t handle, double ageFraction, uint32_t* count) {
  *count = 0;
  FormSlot* slot = FormAt(handle);
  if (!slot) return nullptr;
  const verdant::OrganSet& organSet = slot->form.organSet;
  const double age = ageFraction * organSet.years;
  constexpr int S = verdant::ORGAN_STRIDE;
  slot->rows.resize(organSet.organs.size() * S);
  uint32_t placedCount = 0;
  for (const verdant::Organ& organ : organSet.organs) {
    if (organ.life && !((*organ.life)[0] <= age && age < (*organ.life)[1])) continue;
    float* row = slot->rows.data() + size_t(placedCount) * S;
    verdant::BladeRow(organ, row);
    if (organ.hasRadiusKeys) {
      const verdant::Vec3 base = verdant::OrganBase(organSet, organ, ageFraction);
      for (int k = 0; k < 3; k++) {
        row[k] = float(base[k]);
        row[3 + k] = 0;
      }
    }
    row[23] = float(verdant::OrganLight(organSet, organ, ageFraction));
    placedCount++;
  }
  *count = placedCount;
  return slot->rows.data();
}
// The frond shader draws fronds round a trunk tip, none wilting, furling, sheathed, falling
// or keyed to a node. One group per layout and draw count, in first-seen order.
extern "C" int VerdantFormCrown(uint32_t handle) {
  gTape.reset();
  FormSlot* slot = FormAt(handle);
  if (!slot) return 0;
  const verdant::OrganSet& organSet = slot->form.organSet;
  slot->groups.clear();
  if (organSet.kind != verdant::OrganKind::Frond || !organSet.anchor || organSet.organs.empty()) return 0;
  for (const verdant::Organ& organ : organSet.organs)
    if ((organ.wilt != 0.0) || (organ.furl != 0.0) || organ.sheath || organ.life || organ.hasRadiusKeys || organ.hasLightKeys) return 0;
  for (const verdant::Organ& organ : organSet.organs) {
    bool found = false;
    for (auto& group : slot->groups)
      if (group[0]->layout == organ.layout && group[0]->draws.size() == organ.draws.size()) {
        group.push_back(&organ);
        found = true;
        break;
      }
    if (!found) slot->groups.push_back({&organ});
  }
  gTape = std::make_unique<verdant::Tape>();
  gTape->writeArray(slot->groups.size());
  for (const auto& group : slot->groups) verdant::PackFrond(*gTape, organSet, group, group[0]->layout);
  return 1;
}
// Each row: base, 3 zeros, direction, side, length, arch, tint, wind, light.
extern "C" const float* VerdantFormCrownPlace(uint32_t form, uint32_t group, double ageFraction, uint32_t* count) {
  *count = 0;
  FormSlot* slot = FormAt(form);
  if (!slot || group >= slot->groups.size()) return nullptr;
  const verdant::OrganSet& organSet = slot->form.organSet;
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
      placed[6 + axis] = float(place.direction[axis]);
      placed[9 + axis] = float(place.side[axis]);
      placed[16 + axis] = float(place.wind[axis]);
    }
    placed[19] = float(verdant::OrganLight(organSet, frond, ageFraction));
  }
  *count = static_cast<uint32_t>(fronds.size());
  return slot->rows.data();
}
namespace {
std::vector<double> gPackedParams; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): VerdantParamsFromJson's result, read back by the host
std::vector<char> gParamsError;    // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): and why it gave none
} // namespace

extern "C" const double* VerdantParamsFromJson(const char* json, uint32_t length, uint32_t* count) {
  verdant::PlantParams plantParams;
  *count = 0;
  gPackedParams.clear();
  if (!verdant::ReadParamsJson({json, length}, plantParams, gParamsError)) return nullptr;
  verdant::PackParams(plantParams, gPackedParams);
  *count = static_cast<uint32_t>(gPackedParams.size());
  return gPackedParams.data();
}
extern "C" const char* VerdantParamsError(uint32_t* length) {
  *length = static_cast<uint32_t>(gParamsError.size());
  return gParamsError.data();
}
extern "C" VerdantDecodeError VerdantMaterials(const double* params, uint32_t paramCount) {
  gTape.reset();
  verdant::PlantParams plantParams;
  const verdant::DecodeError decodeError = verdant::DecodeParams({params, paramCount}, plantParams);
  if (decodeError != verdant::DecodeError::None) return AsCEnum(decodeError);
  gTape = std::make_unique<verdant::Tape>();
  verdant::WriteMaterials(*gTape, plantParams.cfg);
  return VerdantDecodeErrorNone;
}
extern "C" VerdantDecodeError VerdantSite(const double* params, uint32_t paramCount) {
  gTape.reset();
  verdant::PlantParams plantParams;
  const verdant::DecodeError decodeError = verdant::DecodeParams({params, paramCount}, plantParams);
  if (decodeError != verdant::DecodeError::None) return AsCEnum(decodeError);
  gTape = std::make_unique<verdant::Tape>();
  verdant::WriteSite(*gTape, plantParams.cfg);
  return VerdantDecodeErrorNone;
}
