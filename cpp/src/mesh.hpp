// Keyed colours and the unified mesh buffer (src/verdant-core.js section 1: keyed, V3's
// keyed forms, MeshBuf).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "../include/verdant_constants.h"
#include "base.hpp"
#include "jsmath.hpp"

namespace verdant {

// A timeline's "not yet decided" (fruit that never falls), and an organ timeline that is
// there all year (FRUIT_NEVER, ALWAYS).
inline constexpr double FRUIT_NEVER = VD_YEARS_NEVER;
using Timeline = std::array<double, 4>;
inline constexpr Timeline ALWAYS = {-1, -1, FRUIT_NEVER, FRUIT_NEVER};

// ---------------------------------------------------------------------------------
// A colour that may carry several keys (spring, summer, autumn; unripe, ripe) as 3k
// numbers. A plain colour (3) counts the same in every key.
struct Col {
  static constexpr int kMaxKeys = 6;
  std::array<double, 3 * kMaxKeys> v{};
  uint8_t n = 3;

  Col() = default;
  Col(double r, double g, double b) : n(3) {
    v[0] = r;
    v[1] = g;
    v[2] = b;
  }
  Col(const Vec3& c) : Col(c[0], c[1], c[2]) {} // NOLINT: a plain colour is a Vec3
  int size() const { return n; }
  int keys() const { return n / 3; }
  double operator[](int i) const { return v[i]; }
  double& operator[](int i) { return v[i]; }
  Vec3 first() const { return {v[0], v[1], v[2]}; }
  void push(double x) {
    if (n >= v.size()) trap();
    v[n++] = x;
  }
  static Col sized(int n) {
    if (n > 3 * kMaxKeys || n < 3) trap();
    Col c;
    c.n = static_cast<uint8_t>(n);
    return c;
  }
};

// keyed(f, a, b): element-wise over the longer, the shorter (a plain colour) repeating
template <typename F>
inline Col keyed(F f, const Col& a, const Col& b) {
  const int n = a.n > b.n ? a.n : b.n;
  Col o = Col::sized(n);
  for (int i = 0; i < n; i++) o[i] = f(a[a.n == n ? i : i % 3], b[b.n == n ? i : i % 3]);
  return o;
}

// V3.add, scale, addS, lerp on colours (vectors use base.hpp's)
namespace C3 {
inline Col add(const Col& a, const Col& b) {
  if (a.n == 3 && b.n == 3) return Col(a[0] + b[0], a[1] + b[1], a[2] + b[2]);
  return keyed([](double x, double y) { return x + y; }, a, b);
}
inline Col scale(const Col& a, double s) {
  if (a.n == 3) return Col(a[0] * s, a[1] * s, a[2] * s);
  Col o = Col::sized(a.n);
  for (int i = 0; i < a.n; i++) o[i] = a[i] * s;
  return o;
}
inline Col addS(const Col& a, const Col& b, double s) {
  if (a.n == 3 && b.n == 3) return Col(a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s);
  return keyed([s](double x, double y) { return x + y * s; }, a, b);
}
inline Col lerp(const Col& a, const Col& b, double t) {
  if (a.n == 3 && b.n == 3) return Col(mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t));
  return keyed([t](double x, double y) { return mix(x, y, t); }, a, b);
}
} // namespace C3

// ---------------------------------------------------------------------------------
// Indexed geometry with every engine attribute kept aligned (MeshBuf).
struct MeshBuf {
  std::vector<double> pos, norm, uv, col, wind, order, ao;
  std::vector<uint32_t> idx;
  uint32_t count = 0;

  // anchor {p, w, k}: sway rises from the anchor's by k a metre from it, with its phase,
  // so the parts of one structure (a flower stalk and its flower) sway as one, joined
  struct Anchor {
    Vec3 p;
    Vec3 w;
    double k;
  };
  std::optional<Anchor> anchor;

  // the colour's further keys (keyed colours), one array per key; empty: none yet
  std::vector<std::vector<double>> colK;
  bool hasColK = false;
  // per-vertex timeline (4 a vertex): grows t0..t1, goes t2..t3; tlNow is the one new
  // vertices take
  std::vector<double> tl;
  bool hasTl = false;
  std::optional<Timeline> tlNow;
  // per-vertex growth origin (3 a vertex); orgNow is the one new vertices take
  std::vector<double> org;
  bool hasOrg = false;
  std::optional<Vec3> orgNow;

  // each vertex's further move under the full crop (bendMesh; 3 a vertex)
  std::vector<double> lo;
  bool hasLo = false;

  // runs of vertices by what they ride on (setCar in growPlant): from vertex v, carrier car
  struct CarRun {
    uint32_t v;
    int32_t car;
  };
  std::vector<CarRun> carRuns;
  bool hasCarRuns = false;

  uint32_t vert(const Vec3& p, const Vec3& n, double u, double v, const Col& c, Vec3 w, double ord, double ao) {
    if (anchor) {
      const Anchor& a = *anchor;
      w = {js::min(1, a.w[0] + a.k * js::hypot(p[0] - a.p[0], p[1] - a.p[1], p[2] - a.p[2])), w[1], a.w[2]};
    }
    pos.insert(pos.end(), {p[0], p[1], p[2]});
    norm.insert(norm.end(), {n[0], n[1], n[2]});
    uv.insert(uv.end(), {u, v});
    col.insert(col.end(), {clamp(c[0], 0, 1), clamp(c[1], 0, 1), clamp(c[2], 0, 1)});
    if (c.n > 3 || hasColK) pushKeys(c);
    if (tlNow || hasTl) {
      if (!hasTl) {
        hasTl = true;
        for (uint32_t i = 0; i < count; i++) tl.insert(tl.end(), {-1, -1, FRUIT_NEVER, FRUIT_NEVER});
      }
      const Timeline& t = tlNow ? *tlNow : ALWAYS;
      tl.insert(tl.end(), {t[0], t[1], t[2], t[3]});
    }
    if (orgNow || hasOrg) {
      if (!hasOrg) {
        hasOrg = true;
        org.assign(pos.begin(), pos.end() - 3);
      }
      const Vec3& o = orgNow ? *orgNow : p;
      org.insert(org.end(), {o[0], o[1], o[2]});
    }
    wind.insert(wind.end(), {w[0], w[1], w[2]});
    order.push_back(ord);
    this->ao.push_back(ao);
    return count++;
  }

  // the further keys of a keyed colour (the first is in col); the buffer takes keys at its
  // first keyed colour, and every vertex before has the same colour in each
  void pushKeys(const Col& c) {
    const int K = c.n / 3;
    if (!hasColK) {
      hasColK = true;
      colK.assign(K - 1, std::vector<double>(col.begin(), col.end() - 3));
    }
    // keyed colours of different key counts in one mesh: the JavaScript throws
    if (K > 1 && K != static_cast<int>(colK.size()) + 1) trap();
    for (size_t k = 0; k < colK.size(); k++) {
      const int o = K > 1 ? 3 * static_cast<int>(k + 1) : 0;
      colK[k].insert(colK[k].end(), {clamp(c[o], 0, 1), clamp(c[o + 1], 0, 1), clamp(c[o + 2], 0, 1)});
    }
  }

  // Zero-area triangles (where a blade, petal, sphere or pericarp row collapses to a
  // point) are dropped: they draw nothing and break tangents and normals downstream.
  void tri(uint32_t a, uint32_t b, uint32_t c) {
    const double* P = pos.data();
    const size_t ia = a * 3, ib = b * 3, ic = c * 3;
    const double ux = P[ib] - P[ia], uy = P[ib + 1] - P[ia + 1], uz = P[ib + 2] - P[ia + 2];
    const double vx = P[ic] - P[ia], vy = P[ic + 1] - P[ia + 1], vz = P[ic + 2] - P[ia + 2];
    const double cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
    if (cx * cx + cy * cy + cz * cz < 1e-28) return;
    idx.insert(idx.end(), {a, b, c});
  }
  void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    tri(a, b, c);
    tri(b, d, c);
  }
};

} // namespace verdant
