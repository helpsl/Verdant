#include "PlantParams.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

#include "JsMath.hpp"
#include "Params.hpp"

namespace verdant {

namespace {

struct Reader {
  std::span<const double> buf;
  size_t i = 0;
  bool ok = true;
  double next() {
    if (i >= buf.size()) {
      ok = false;
      return 0;
    }
    return buf[i++];
  }
};

// The strings come last in the packed form: find them first.
bool ReadStrings(std::span<const double> buf, size_t at, std::vector<Str>& out) {
  Reader r{buf, at};
  const double count = r.next();
  if (!r.ok || !(count >= 0) || count > 100000) return false;
  for (int s = 0; s < static_cast<int>(count); s++) {
    const double len = r.next();
    if (!r.ok || !(len >= 0) || len > 100000) return false;
    char tmp[32];
    size_t m = 0;
    for (int c = 0; c < static_cast<int>(len); c++) {
      const double ch = r.next();
      if (!r.ok) return false;
      if (m < 31) tmp[m++] = ch < 128 ? static_cast<char>(ch) : '?';
    }
    out.push_back(Str(std::string_view(tmp, m)));
  }
  return r.i == buf.size();
}

bool IsStr(int field) { return PARAM_FIELDS[field].kind == ParamKind::String; }

} // namespace

DecodeError DecodeParams(std::span<const double> buf, PlantParams& out) {
  Reader r{buf};
  if (buf.size() < 2) return DecodeError::Short;
  if (static_cast<uint32_t>(r.next()) != PARAMS_FIELD_HASH) return DecodeError::Hash;
  if (r.next() != PARAMS_FIELD_COUNT) return DecodeError::Count;
  // skip ahead to the strings: values, then the perOrder entries
  Reader s = r;
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) s.next();
  const double peekedOrderCount = s.next();
  if (!s.ok || !(peekedOrderCount >= 0) || peekedOrderCount > 64) return DecodeError::Short;
  for (int k = 0; k < static_cast<int>(peekedOrderCount); k++) {
    const double m = s.next();
    if (m == -1) continue;
    if (!(m >= 0) || m > PARAMS_FIELD_COUNT) return DecodeError::Short;
    for (int j = 0; j < static_cast<int>(m) * 2; j++) s.next();
  }
  if (!s.ok) return DecodeError::Short;
  std::vector<Str> strs;
  if (!ReadStrings(buf, s.i, strs)) return DecodeError::Short;
  auto strAt = [&](double v) -> const Str* {
    if (std::isnan(v)) return nullptr;
    const size_t i = static_cast<size_t>(v);
    return v >= 0 && i < strs.size() ? &strs[i] : nullptr;
  };

  out = PlantParams{};
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const double v = r.next();
    if (!SetParam(out.cfg, i, v, IsStr(i) ? strAt(v) : nullptr)) return DecodeError::Value;
  }
  const int orderCount = static_cast<int>(r.next());
  for (int k = 0; k < orderCount; k++) {
    ParamOverride o;
    const double m = r.next();
    if (m != -1) {
      o.present = true;
      for (int j = 0; j < static_cast<int>(m); j++) {
        const double f = r.next(), v = r.next();
        if (!(f >= 0 && f < PARAMS_FIELD_COUNT) || f != js::Floor(f)) return DecodeError::Field;
        ParamOverride::Set set{static_cast<int>(f), v, {}};
        if (IsStr(set.field)) {
          if (const Str* st = strAt(v)) set.s = *st;
        }
        Params probe; // check the value fits now, not at each order
        if (!SetParam(probe, set.field, v, IsStr(set.field) ? &set.s : nullptr)) return DecodeError::Value;
        o.sets.push_back(set);
      }
    }
    out.perOrder.push_back(std::move(o));
  }
  return r.ok ? DecodeError::None : DecodeError::Short;
}

Params OrderSettings(const PlantParams& pp, int k) {
  Params c = pp.cfg;
  static const int GRAVITROPISM_FIELD = ParamIndex("gravTrop");
  bool setGravTrop = false;
  for (int j = 0; j <= k && j < static_cast<int>(pp.perOrder.size()); j++) {
    const ParamOverride& o = pp.perOrder[j];
    if (!o.present) continue;
    for (const auto& s : o.sets) {
      SetParam(c, s.field, s.v, IsStr(s.field) ? &s.s : nullptr);
      if (s.field == GRAVITROPISM_FIELD) setGravTrop = true;
    }
  }
  // LATERAL: a lateral's gravitropism from the flat (Order 0's) value
  if (k > 0 && !setGravTrop) {
    const double g = pp.cfg.gravTrop;
    c.gravTrop = g < -0.5 ? g * 0.95 : g * 0.45;
  }
  // a negative nutation means auto (null). (The old keys noiseAmp and noiseWavelength
  // aren't parameters any more: the packer refuses them.)
  if (!IsNull(c.nutationDegPerM) && c.nutationDegPerM < 0) c.nutationDegPerM = NULL_NUMBER;
  return c;
}

int ParamIndex(const char* name) {
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    if (std::strcmp(PARAM_FIELDS[i].name, name) == 0) return i;
  }
  return -1;
}

} // namespace verdant
