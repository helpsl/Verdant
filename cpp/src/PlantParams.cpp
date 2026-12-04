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
bool readStrings(std::span<const double> buf, size_t at, std::vector<Str>& out) {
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

bool isStr(int field) { return kParamFields[field].kind == ParamKind::str; }

} // namespace

vd_decode_error decodeParams(std::span<const double> buf, PlantParams& out) {
  Reader r{buf};
  if (buf.size() < 2) return VD_DECODE_ERROR_SHORT;
  if (static_cast<uint32_t>(r.next()) != kParamsFieldHash) return VD_DECODE_ERROR_HASH;
  if (r.next() != kParamsFieldCount) return VD_DECODE_ERROR_COUNT;
  // skip ahead to the strings: values, then the perOrder entries
  Reader s = r;
  for (int i = 0; i < kParamsFieldCount; i++) s.next();
  const double P = s.next();
  if (!s.ok || !(P >= 0) || P > 64) return VD_DECODE_ERROR_SHORT;
  for (int k = 0; k < static_cast<int>(P); k++) {
    const double m = s.next();
    if (m == -1) continue;
    if (!(m >= 0) || m > kParamsFieldCount) return VD_DECODE_ERROR_SHORT;
    for (int j = 0; j < static_cast<int>(m) * 2; j++) s.next();
  }
  if (!s.ok) return VD_DECODE_ERROR_SHORT;
  std::vector<Str> strs;
  if (!readStrings(buf, s.i, strs)) return VD_DECODE_ERROR_SHORT;
  auto strAt = [&](double v) -> const Str* {
    if (std::isnan(v)) return nullptr;
    const size_t i = static_cast<size_t>(v);
    return v >= 0 && i < strs.size() ? &strs[i] : nullptr;
  };

  out = PlantParams{};
  for (int i = 0; i < kParamsFieldCount; i++) {
    const double v = r.next();
    if (!setParam(out.cfg, i, v, isStr(i) ? strAt(v) : nullptr)) return VD_DECODE_ERROR_VALUE;
  }
  const int P2 = static_cast<int>(r.next());
  for (int k = 0; k < P2; k++) {
    ParamOverride o;
    const double m = r.next();
    if (m != -1) {
      o.present = true;
      for (int j = 0; j < static_cast<int>(m); j++) {
        const double f = r.next(), v = r.next();
        if (!(f >= 0 && f < kParamsFieldCount) || f != js::floor(f)) return VD_DECODE_ERROR_FIELD;
        ParamOverride::Set set{static_cast<int>(f), v, {}};
        if (isStr(set.field)) {
          if (const Str* st = strAt(v)) set.s = *st;
        }
        Params probe; // check the value fits now, not at each order
        if (!setParam(probe, set.field, v, isStr(set.field) ? &set.s : nullptr)) return VD_DECODE_ERROR_VALUE;
        o.sets.push_back(set);
      }
    }
    out.perOrder.push_back(std::move(o));
  }
  return r.ok ? VD_DECODE_ERROR_OK : VD_DECODE_ERROR_SHORT;
}

Params orderSettings(const PlantParams& pp, int k) {
  Params c = pp.cfg;
  static const int gravTrop = paramIndex("gravTrop");
  bool setGravTrop = false;
  for (int j = 0; j <= k && j < static_cast<int>(pp.perOrder.size()); j++) {
    const ParamOverride& o = pp.perOrder[j];
    if (!o.present) continue;
    for (const auto& s : o.sets) {
      setParam(c, s.field, s.v, isStr(s.field) ? &s.s : nullptr);
      if (s.field == gravTrop) setGravTrop = true;
    }
  }
  // LATERAL: a lateral's gravitropism from the flat (Order 0's) value
  if (k > 0 && !setGravTrop) {
    const double g = pp.cfg.gravTrop;
    c.gravTrop = g < -0.5 ? g * 0.95 : g * 0.45;
  }
  // a negative nutation means auto (null). (The old keys noiseAmp and noiseWavelength
  // aren't parameters any more: the packer refuses them.)
  if (!isNull(c.nutationDegPerM) && c.nutationDegPerM < 0) c.nutationDegPerM = kNull;
  return c;
}

int paramIndex(const char* name) {
  for (int i = 0; i < kParamsFieldCount; i++) {
    if (std::strcmp(kParamFields[i].name, name) == 0) return i;
  }
  return -1;
}

} // namespace verdant
