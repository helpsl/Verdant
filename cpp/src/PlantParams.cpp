#include "PlantParams.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "JsMath.hpp"
#include "ParamEnums.hpp"
#include "Params.hpp"
#include "VerdantConstants.hpp"

namespace verdant {

namespace {

struct Reader {
  std::span<const double> buf;
  size_t i = 0;
  bool valid = true;
  double next() {
    if (i >= buf.size()) {
      valid = false;
      return 0;
    }
    return buf[i++];
  }
};

// The strings come last in the packed form: find them first.
bool ReadStrings(std::span<const double> buf, size_t start, std::vector<Str>& out) {
  Reader reader{buf, start};
  const double count = reader.next();
  if (!reader.valid || !(count >= 0) || count > 100000) return false;
  for (int s = 0; s < static_cast<int>(count); s++) {
    const double len = reader.next();
    if (!reader.valid || !(len >= 0) || len > 100000) return false;
    char tmp[32];
    size_t storedLength = 0;
    for (int charIndex = 0; charIndex < static_cast<int>(len); charIndex++) {
      const double charCode = reader.next();
      if (!reader.valid) return false;
      if (storedLength < 31) tmp[storedLength++] = charCode < 128 ? static_cast<char>(charCode) : '?';
    }
    out.emplace_back(std::string_view(tmp, storedLength));
  }
  return reader.i == buf.size();
}

constexpr double MAX_LIST_SIZE = 100000;

bool IsStr(int field) { return PARAM_FIELDS[field].kind == ParamKind::String; }

} // namespace

DecodeError DecodeParams(std::span<const double> buf, PlantParams& out) {
  Reader reader{buf};
  if (buf.size() < 2) return DecodeError::Short;
  if (static_cast<uint32_t>(reader.next()) != PARAMS_FIELD_HASH) return DecodeError::Hash;
  if (reader.next() != PARAMS_FIELD_COUNT) return DecodeError::Count;
  // skip ahead to the strings: values, then the perOrder entries
  Reader lookahead = reader;
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) lookahead.next();
  const double peekedOrderCount = lookahead.next();
  if (!lookahead.valid || !(peekedOrderCount >= 0) || peekedOrderCount > 64) return DecodeError::Short;
  for (int k = 0; k < static_cast<int>(peekedOrderCount); k++) {
    const double overrideCount = lookahead.next();
    if (overrideCount == -1) continue;
    if (!(overrideCount >= 0) || overrideCount > PARAMS_FIELD_COUNT) return DecodeError::Short;
    for (int j = 0; j < static_cast<int>(overrideCount) * 2; j++) lookahead.next();
  }
  for (const ParamListField& list : PARAM_LISTS) {
    const double size = lookahead.next();
    if (!(size >= 0) || size > MAX_LIST_SIZE) return DecodeError::Short;
    for (int j = 0; j < static_cast<int>(size) * list.stride; j++) lookahead.next();
  }
  if (!lookahead.valid) return DecodeError::Short;
  std::vector<Str> strs;
  if (!ReadStrings(buf, lookahead.i, strs)) return DecodeError::Short;
  auto strAt = [&](double stringIndex) -> const Str* {
    if (std::isnan(stringIndex)) return nullptr;
    const auto i = static_cast<size_t>(stringIndex);
    return stringIndex >= 0 && i < strs.size() ? &strs[i] : nullptr;
  };

  ResetParams(out);
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const double value = reader.next();
    if (!SetParam(out.cfg, i, value, IsStr(i) ? strAt(value) : nullptr)) return DecodeError::Value;
  }
  const int orderCount = static_cast<int>(reader.next());
  const auto probe = std::make_unique<Params>(); // check a value fits now, not at each order
  for (int k = 0; k < orderCount; k++) {
    ParamOverride orderOverride;
    const double overrideCount = reader.next();
    if (overrideCount != -1) {
      orderOverride.present = true;
      for (int j = 0; j < static_cast<int>(overrideCount); j++) {
        const double field = reader.next(), value = reader.next();
        if (!(field >= 0 && field < PARAMS_FIELD_COUNT) || field != js::Floor(field)) return DecodeError::Field;
        ParamOverride::Set set{static_cast<int>(field), value, {}};
        if (IsStr(set.field)) {
          if (const Str* stringEntry = strAt(value)) set.stringValue = *stringEntry;
        }
        if (!SetParam(*probe, set.field, value, IsStr(set.field) ? &set.stringValue : nullptr)) return DecodeError::Value;
        orderOverride.sets.push_back(set);
      }
    }
    out.perOrder.push_back(std::move(orderOverride));
  }
  for (int list = 0; list < PARAM_LIST_COUNT; list++) {
    const auto size = static_cast<size_t>(reader.next());
    ParamListResize(out.lists, list, size);
    for (size_t element = 0; element < size; element++)
      for (int place = 0; place < PARAM_LISTS[list].stride; place++) ParamListNumber(out.lists, list, element, place) = reader.next();
  }
  return reader.valid ? DecodeError::None : DecodeError::Short;
}

void ResetParams(PlantParams& out) {
  static const PlantParams DEFAULTS{};
  out = DEFAULTS;
}

void OrderSettings(const PlantParams& plantParams, int k, Params& settings) {
  settings = plantParams.cfg;
  static const int GRAVITROPISM_FIELD = ParamIndex("gravTrop");
  bool setGravTrop = false;
  for (int j = 0; j <= k && j < static_cast<int>(plantParams.perOrder.size()); j++) {
    const ParamOverride& orderOverride = plantParams.perOrder[j];
    if (!orderOverride.present) continue;
    for (const auto& fieldSet : orderOverride.sets) {
      SetParam(settings, fieldSet.field, fieldSet.numberValue, IsStr(fieldSet.field) ? &fieldSet.stringValue : nullptr);
      if (fieldSet.field == GRAVITROPISM_FIELD) setGravTrop = true;
    }
  }
  // LATERAL: a lateral's gravitropism from the flat (Order 0's) value
  if (k > 0 && !setGravTrop) {
    const double baseGravitropism = plantParams.cfg.gravTrop;
    settings.gravTrop = baseGravitropism < -0.5 ? baseGravitropism * 0.95 : baseGravitropism * 0.45;
  }
  // a negative nutation means auto (null)
  if (!IsNull(settings.nutationDegPerM) && settings.nutationDegPerM < 0) settings.nutationDegPerM = NULL_NUMBER;
}

int ParamIndex(const char* name) {
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    if (std::strcmp(PARAM_FIELDS[i].name, name) == 0) return i;
  }
  return -1;
}

} // namespace verdant
