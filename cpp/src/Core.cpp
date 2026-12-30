// The C interface (Verdant.h, from api/Verdant.vdef). Nothing here is platform-specific: the
// host's events are in src/platform, and the build chooses the exports.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Block.hpp"
#include "Grower.hpp"
#include "Host.hpp"
#include "Mesh.hpp"
#include "OrganSet.hpp"
#include "Pack.hpp"
#include "ParamDefaults.hpp"
#include "PlantParams.hpp"
#include "Verdant.h"
#include "VerdantConstants.hpp"
#include "VerdantOutput.h"

namespace verdant {
// Part of the plant's key (a host's plant key): raise it whenever the plant a
// build makes changes.
inline constexpr int BUILD_VERSION = 18;
// the package's version (CMake's VERDANT_VERSION)
#ifdef VERDANT_VERSION_TEXT
inline constexpr std::string_view PACKAGE_VERSION = VERDANT_VERSION_TEXT;
#else
inline constexpr std::string_view PACKAGE_VERSION = "0.0.0-local";
#endif
} // namespace verdant

extern "C" void* VerdantAlloc(uint32_t bytes) { return std::malloc(bytes ? bytes : 1); } // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): the host frees it with VerdantFree
extern "C" void VerdantFree(void* memory) { std::free(memory); }                         // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): pairs VerdantAlloc

namespace {
std::vector<std::vector<uint8_t>> gOutput; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the C interface's output in its parts, read back by the host
std::vector<char> gError;                  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): why the last call failed, read back by the host
// a call's start: no output, no error
void Begin() {
  // (the last output's memory given back, not kept for this one: a large plant's block)
  gOutput = {};
  gError.clear();
}
void Fail(std::string_view why) { gError.assign(why.begin(), why.end()); }
// The block of a writer whose root is this record, kept as the last call's output
template <class T>
const VerdantBlock* Output(verdant::BlockWriter& block, const T& root) {
  const uint32_t offset = block.add(root);
  gOutput = block.finish(offset);
  return reinterpret_cast<const VerdantBlock*>(gOutput[0].data()); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the block starts with its header
}
// FNV-1a 64
uint64_t Fnv(uint64_t hash, const void* data, size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < size; i++) hash = (hash ^ bytes[i]) * 0x100000001b3ull;
  return hash;
}
// PlantOutput.key: the build and the interface, what playback leaves in, and every parameter
// but the season (which changes only what is drawn)
uint64_t PlantKey(const verdant::PlantParams& plantParams, bool playback) {
  const auto keyed = std::make_unique<verdant::PlantParams>(plantParams); // (the parameters are held on the heap: WebAssembly's stack is small)
  keyed->cfg.season = 0;
  std::vector<double> packed;
  verdant::PackParams(*keyed, packed);
  const int build = verdant::BUILD_VERSION, api = VERDANT_API_VERSION;
  const uint8_t played = playback ? 1 : 0;
  uint64_t hash = Fnv(0xcbf29ce484222325ull, &build, sizeof build);
  hash = Fnv(hash, &api, sizeof api);
  hash = Fnv(hash, &played, 1);
  return Fnv(hash, packed.data(), packed.size() * sizeof(double));
}
// The parameters of JSON, or false with why in gError. Packed and decoded again: what a
// plant is grown from is what the packed form holds.
bool ReadParams(const char* json, uint32_t length, verdant::PlantParams& plantParams) {
  const auto read = std::make_unique<verdant::PlantParams>();
  if (!verdant::ReadParamsJson({json, length}, *read, gError)) return false;
  std::vector<double> packed;
  verdant::PackParams(*read, packed);
  if (verdant::DecodeParams(packed, plantParams) != verdant::DecodeError::None) {
    Fail("the parameters did not pack");
    return false;
  }
  return true;
}
} // namespace

namespace {
struct Hooks {
  static void pass(const char* name, double fraction) { verdant::host::OnProgress(name, static_cast<uint32_t>(std::strlen(name)), fraction); }
  static void pool(uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) {
    std::vector<uint8_t> bytes;
    verdant::WriteClusterPool(pool, bytes);
    verdant::host::OnClusterPool(key, bytes.data(), static_cast<uint32_t>(bytes.size()));
  }
};
} // namespace

extern "C" const char* VerdantError(uint32_t* length) {
  *length = static_cast<uint32_t>(gError.size());
  return gError.data();
}

extern "C" const VerdantBlock* VerdantGenerate(const char* params, uint32_t paramsLength, int playback, const uint64_t* knownTemplates, uint32_t knownTemplatesCount) {
  Begin();
  const auto plantParams = std::make_unique<verdant::PlantParams>();
  if (!ReadParams(params, paramsLength, *plantParams)) return nullptr;
  auto onPass = [](const char* name, double fraction) { Hooks::pass(name, fraction); };
  auto onPool = [](uint64_t key, const std::vector<verdant::ClusterTemplate>& pool) { Hooks::pool(key, pool); };
  verdant::GrowHooks hooks;
  hooks.onPass = onPass;
  hooks.onClusterPool = onPool;
  const auto plant = std::make_unique<verdant::Plant>(*plantParams, &hooks);
  plant->grower->grow();
  verdant::BlockWriter block;
  const verdant::PackOptions options{PlantKey(*plantParams, playback != 0), playback != 0, {knownTemplates, knownTemplatesCount}};
  return Output(block, verdant::PackPlant(block, *plant->grower, options));
}
// A pool already kept stays as it is.
extern "C" int VerdantAdoptPool(uint64_t key, const uint8_t* pool, uint32_t poolLength) {
  Begin();
  if (verdant::FindClusterPool(key)) return 1;
  std::vector<verdant::ClusterTemplate> read;
  if (!verdant::ReadClusterPool({pool, poolLength}, read)) return 0;
  verdant::KeepClusterPool(key, std::move(read));
  return 1;
}
extern "C" void VerdantClearPools() {
  Begin();
  verdant::ClearClusterPools();
}
extern "C" const char* VerdantDefaults(uint32_t* length) {
  Begin();
  *length = sizeof verdant::PARAM_DEFAULTS_JSON - 1;
  return verdant::PARAM_DEFAULTS_JSON;
}
extern "C" void VerdantOutputFree() { gOutput = {}; }
extern "C" const uint8_t* VerdantOutputPart(uint32_t index, uint32_t* bytes) {
  if (index >= gOutput.size()) {
    *bytes = 0;
    return nullptr;
  }
  *bytes = static_cast<uint32_t>(gOutput[index].size());
  return gOutput[index].data();
}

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

extern "C" uint32_t VerdantFormLoad(const uint8_t* form, uint32_t formLength) {
  Begin();
  auto slot = std::make_unique<FormSlot>();
  if (!verdant::ReadOrganSet({form, formLength}, slot->form)) return 0;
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
  Begin();
  if (FormAt(handle)) Forms()[handle - 1].reset();
}
extern "C" const VerdantBlock* VerdantFormEvaluate(uint32_t handle, double ageFraction) {
  Begin();
  FormSlot* slot = FormAt(handle);
  if (!slot) return nullptr;
  verdant::MeshBuffer mesh;
  verdant::EvalOrganSet(slot->form.organSet, ageFraction, mesh);
  verdant::BlockWriter block;
  return Output(block, verdant::WriteMesh(block, mesh));
}
// The organ shader can't draw a leaf that bends, replays draws, wilts, furls or has a sheath.
extern "C" const VerdantBlock* VerdantFormAxis(uint32_t handle) {
  Begin();
  FormSlot* slot = FormAt(handle);
  if (!slot) return nullptr;
  const verdant::OrganSet& organSet = slot->form.organSet;
  if (organSet.kind != verdant::OrganKind::Blade || !organSet.axis || !organSet.gpu || organSet.anchor || organSet.organs.empty()) return nullptr;
  std::vector<const verdant::Organ*> all;
  for (const verdant::Organ& organ : organSet.organs) {
    if (organ.hasBend || organ.hasDraws || (organ.wilt != 0.0) || (organ.furl != 0.0) || organ.sheath) return nullptr;
    all.push_back(&organ);
  }
  verdant::BlockWriter block;
  return Output(block, verdant::PackBlade(block, organSet, all));
}
// Where a leaf has radius keys its base comes from them, and the row's second base is zeroed.
extern "C" const float* VerdantFormAxisPlace(uint32_t handle, double ageFraction, uint32_t* count) {
  Begin();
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
  *count = placedCount * S; // (floats, as the header says)
  return slot->rows.data();
}
// The frond shader draws fronds round a trunk tip, none wilting, furling, sheathed, falling
// or keyed to a node. One group per layout and draw count, in first-seen order.
extern "C" const VerdantBlock* VerdantFormCrown(uint32_t handle) {
  Begin();
  FormSlot* slot = FormAt(handle);
  if (!slot) return nullptr;
  const verdant::OrganSet& organSet = slot->form.organSet;
  slot->groups.clear();
  if (organSet.kind != verdant::OrganKind::Frond || !organSet.anchor || organSet.organs.empty()) return nullptr;
  for (const verdant::Organ& organ : organSet.organs)
    if ((organ.wilt != 0.0) || (organ.furl != 0.0) || organ.sheath || organ.life || organ.hasRadiusKeys || organ.hasLightKeys) return nullptr;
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
  verdant::BlockWriter block;
  VerdantCrown crown{};
  crown.groups = block.records<VerdantFrondOrganSet>(slot->groups.size());
  for (size_t i = 0; i < slot->groups.size(); i++) block.putAt(crown.groups.offset, i, verdant::PackFrond(block, organSet, slot->groups[i], slot->groups[i][0]->layout));
  return Output(block, crown);
}
// Each row: base, 3 zeros, direction, side, length, arch, tint, wind, light.
extern "C" const float* VerdantFormCrownPlace(uint32_t handle, uint32_t group, double ageFraction, uint32_t* count) {
  Begin();
  *count = 0;
  FormSlot* slot = FormAt(handle);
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
  *count = static_cast<uint32_t>(fronds.size() * verdant::CROWN_PLACE_STRIDE); // (floats)
  return slot->rows.data();
}
extern "C" const VerdantBlock* VerdantPlantKey(const char* params, uint32_t paramsLength, int playback) {
  Begin();
  const auto plantParams = std::make_unique<verdant::PlantParams>();
  if (!ReadParams(params, paramsLength, *plantParams)) return nullptr;
  verdant::BlockWriter block;
  VerdantPlantCacheKey cacheKey{};
  cacheKey.key = PlantKey(*plantParams, playback != 0);
  cacheKey.version = block.string(verdant::PACKAGE_VERSION);
  cacheKey.apiVersion = VERDANT_API_VERSION;
  cacheKey.buildVersion = verdant::BUILD_VERSION;
  return Output(block, cacheKey);
}
extern "C" const VerdantBlock* VerdantMaterials(const char* params, uint32_t paramsLength) {
  Begin();
  const auto plantParams = std::make_unique<verdant::PlantParams>();
  if (!ReadParams(params, paramsLength, *plantParams)) return nullptr;
  verdant::BlockWriter block;
  return Output(block, verdant::WriteMaterials(block, plantParams->cfg));
}
extern "C" const VerdantBlock* VerdantSite(const char* params, uint32_t paramsLength) {
  Begin();
  const auto plantParams = std::make_unique<verdant::PlantParams>();
  if (!ReadParams(params, paramsLength, *plantParams)) return nullptr;
  verdant::BlockWriter block;
  return Output(block, verdant::WriteSite(block, plantParams->cfg));
}
