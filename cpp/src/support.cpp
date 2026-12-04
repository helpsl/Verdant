#include "support.hpp"
#include "base.hpp"
#include "jsmath.hpp"
#include "mesh.hpp"
#include "params.gen.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace verdant {

std::optional<Support> buildSupport(const Params& cfg) {
  const SupportMode mode = cfg.supportMode;
  if (mode == SupportMode::none) return std::nullopt;
  Support S{mode, {}, std::nullopt, std::nullopt};
  const double H = js::max(0.2, cfg.supportHeight), off = cfg.supportOffset, span = js::max(0.2, cfg.supportSpan);
  const double gap = js::max(0.05, cfg.supportWireSpacing), post = js::max(0.004, cfg.supportRadius), wire = 0.003;
  using K = Support::Kind;
  auto cap = [&](const Vec3& a, const Vec3& b, double r, K kind) -> Support::Cap& {
    const Vec3 v = V3::sub(b, a);
    const double len = V3::len(v);
    S.caps.push_back({a, b, r, kind, len, V3::scale(v, 1 / js::max(1e-9, len))});
    return S.caps.back();
  };
  if (mode == SupportMode::pillar) {
    // an unbounded column (drawn to 4.5 m)
    Support::Cap& c = cap({0.35, -100, 0}, {0.35, 100, 0}, 0.22, K::post);
    c.hasDraw = true;
    c.draw0 = {0.35, 0, 0};
    c.draw1 = {0.35, 4.5, 0};
  } else if (mode == SupportMode::stake) {
    cap({off, 0, 0}, {off, H, 0}, post, K::post);
  } else if (mode == SupportMode::trellis || mode == SupportMode::mesh) {
    // two posts in the plane x = supportOffset, wires strung between them; a mesh adds
    // vertical wires (a fence or netting)
    const double z0 = -span / 2, z1 = span / 2;
    cap({off, 0, z0}, {off, H, z0}, post, K::post);
    cap({off, 0, z1}, {off, H, z1}, post, K::post);
    for (double y = js::min(H, cfg.supportWireStart); y <= H + 1e-6; y += gap) cap({off, y, z0}, {off, y, z1}, wire, K::wire);
    if (mode == SupportMode::mesh)
      for (double z = z0 + gap; z < z1 - 1e-6; z += gap) cap({off, 0, z}, {off, H, z}, wire, K::wire);
  } else if (mode == SupportMode::pergola) {
    // four posts round the plant, a frame on top and rafters across it
    const double h = span / 2;
    const double c[4][2] = {{-h, -h}, {h, -h}, {h, h}, {-h, h}};
    for (const auto& xz : c) cap({xz[0], 0, xz[1]}, {xz[0], H, xz[1]}, post, K::post);
    for (int k = 0; k < 4; k++) {
      const double* p0 = c[k];
      const double* p1 = c[(k + 1) % 4];
      cap({p0[0], H, p0[1]}, {p1[0], H, p1[1]}, post * 0.8, K::beam);
    }
    for (double z = -h + gap; z < h - 1e-6; z += gap) cap({-h, H, z}, {h, H, z}, post * 0.5, K::beam);
  } else if (mode == SupportMode::wall) {
    S.wall = Support::Wall{off, 4.5, 5}; // its face at x = supportOffset
  } else if (mode == SupportMode::pod) {
    S.pod = Support::Pod{2.2, 2.2};
  }
  return S;
}

std::optional<Surface> querySurface(const Vec3& p, const std::optional<Support>& Sopt) {
  if (!Sopt) return std::nullopt;
  const Support& S = *Sopt;
  if (S.wall) {
    // the wall as drawn: a face h tall and w wide, 0.12 thick; past its top or ends the
    // nearest point is on its edge (shoots don't cling to the air above it)
    const double wx = S.wall->x, cy = clamp(p[1], 0, S.wall->h), cz = clamp(p[2], -S.wall->w / 2, S.wall->w / 2);
    if (cy == p[1] && cz == p[2]) return Surface{wx - p[0], {-1, 0, 0}, {wx, p[1], p[2]}};
    const Vec3 c = {clamp(p[0], wx, wx + 0.12), cy, cz}, v = V3::sub(p, c);
    const double d = V3::len(v);
    return Surface{d, d > 1e-6 ? V3::scale(v, 1 / d) : Vec3{0, 1, 0}, c};
  }
  if (S.pod) {
    const double cy = S.pod->cy, R = S.pod->R;
    const Vec3 v = {p[0], p[1] - cy, p[2]};
    const double d = js::orElse(V3::len(v), 1e-5);
    const Vec3 n = V3::scale(v, -1 / d);
    return Surface{R - d, n, {v[0] / d * R, cy + v[1] / d * R, v[2] / d * R}};
  }
  std::optional<Surface> best;
  for (const auto& c : S.caps) {
    const double t = clamp(V3::dot(V3::sub(p, c.a), c.ax), 0, c.len);
    const Vec3 q = V3::addS(c.a, c.ax, t), v = V3::sub(p, q);
    const double d = V3::len(v), dist = d - c.r;
    if (best && dist >= best->dist) continue;
    const Vec3 nrm = d > 1e-6 ? V3::scale(v, 1 / d) : Vec3{1, 0, 0};
    Surface s{dist, nrm, V3::addS(q, nrm, c.r)};
    if (c.kind != Support::Kind::post) s.axis = c.ax;
    s.r = c.r;
    best = s;
  }
  return best;
}

MeshBuf supportMesh(const std::optional<Support>& S, const Params& cfg) {
  MeshBuf buf;
  const double tilt = deg2rad(js::orElse(cfg.substrateTilt, 0));
  if (!S && !(tilt > 0.01)) return buf;
  const Col wood = hexRgb(cfg.supportColor.view()), metal = linRgb(0.56, 0.57, 0.59);
  const Vec3 W = {0, 0, 0};
  auto tube = [&](const Vec3& a, const Vec3& b, double r, const Col& col, int sides) {
    const Vec3 ax = V3::norm(V3::sub(b, a)), n = initNormal(ax), bn = V3::cross(ax, n);
    const uint32_t base = buf.count;
    const std::pair<Vec3, double> ends[2] = {{a, 0}, {b, 1}};
    for (const auto& [p, v] : ends)
      for (int j = 0; j <= sides; j++) {
        const double th = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 nr = V3::add(V3::scale(n, js::cos(th)), V3::scale(bn, js::sin(th)));
        buf.vert(V3::addS(p, nr, r), nr, static_cast<double>(j) / sides, v, col, W, 0, 1);
      }
    for (int j = 0; j < sides; j++) buf.quad(base + j, base + j + 1, base + sides + 1 + j, base + sides + 2 + j);
  };
  auto face = [&](const std::array<Vec3, 4>& ps, const Vec3& nr, const Col& col) {
    const uint32_t b = buf.count;
    for (const Vec3& p : ps) buf.vert(p, nr, 0, 0, col, W, 0, 1);
    buf.quad(b, b + 1, b + 2, b + 3);
  };
  // an epiphyte's substrate (substrateTilt): a plank of bark under the plant, its face
  // the tilted plane the plant grows from
  if (tilt > 0.01) {
    const Vec3 up = {js::sin(tilt), js::cos(tilt), 0}, sx = {js::cos(tilt), -js::sin(tilt), 0}, sz = {0, 0, 1};
    const double L = 0.3, Wd = 0.11, T = 0.03;
    const Col col = hexRgb(cfg.supportColor.view());
    auto at = [&](double a, double b, double h) { return V3::add(V3::add(V3::scale(sx, a), V3::scale(sz, b)), V3::scale(up, h)); };
    face({at(-L, -Wd, -0.004), at(L, -Wd, -0.004), at(-L, Wd, -0.004), at(L, Wd, -0.004)}, up, col);
    face({at(-L, Wd, -T), at(L, Wd, -T), at(-L, -Wd, -T), at(L, -Wd, -T)}, V3::scale(up, -1), col);
    for (const double sgn : {-1.0, 1.0}) {
      if (sgn > 0)
        face({at(-L, Wd, -T), at(-L, Wd, -0.004), at(L, Wd, -T), at(L, Wd, -0.004)}, V3::scale(sz, sgn), col);
      else
        face({at(L, -Wd, -T), at(L, -Wd, -0.004), at(-L, -Wd, -T), at(-L, -Wd, -0.004)}, V3::scale(sz, sgn), col);
      if (sgn > 0)
        face({at(L, -Wd, -T), at(L, -Wd, -0.004), at(L, Wd, -T), at(L, Wd, -0.004)}, V3::scale(sx, sgn), col);
      else
        face({at(-L, Wd, -T), at(-L, Wd, -0.004), at(-L, -Wd, -T), at(-L, -Wd, -0.004)}, V3::scale(sx, sgn), col);
    }
  }
  if (!S) return buf;
  for (const auto& c : S->caps) {
    const bool w = c.kind == Support::Kind::wire;
    tube(c.hasDraw ? c.draw0 : c.a, c.hasDraw ? c.draw1 : c.b, c.r, w ? metal : wood, w ? 4 : 8);
  }
  if (S->wall) {
    const double x = S->wall->x, h = S->wall->h, z = S->wall->w / 2, t = 0.12;
    const Col col = linRgb(0.62, 0.58, 0.52);
    face({Vec3{x, 0, -z}, Vec3{x, 0, z}, Vec3{x, h, -z}, Vec3{x, h, z}}, {-1, 0, 0}, col);
    face({Vec3{x + t, 0, z}, Vec3{x + t, 0, -z}, Vec3{x + t, h, z}, Vec3{x + t, h, -z}}, {1, 0, 0}, col);
    face({Vec3{x, h, -z}, Vec3{x, h, z}, Vec3{x + t, h, -z}, Vec3{x + t, h, z}}, {0, 1, 0}, col);
  }
  return buf;
}

// ---------------------------------------------------------------------------------
namespace {
constexpr std::array<double, 5> STAGE_KNOTS = {0, 0.08, 0.34, 0.60, 0.82};
int seg(const std::array<double, 5>& xs, double x) {
  const int n = 4;
  int i = 0;
  while (i < n - 1 && x > xs[i + 1]) i++;
  return i;
}
} // namespace

PlantYear plantYear(const Params& cfg) {
  PlantYear Y;
  Y.bloomT = cfg.bloomTime;
  Y.ripeT = js::max(cfg.ripeTime, cfg.bloomTime + 0.02);
  const double F = clamp(cfg.floweringTime, 0.005, 1.6 * (Y.ripeT - Y.bloomT));
  Y.T = {Y.bloomT - F, Y.bloomT - 0.5 * F, Y.bloomT, Y.bloomT + 0.5 * F, Y.ripeT};
  Y.rate = (0.82 - 0.34) / (Y.ripeT - Y.bloomT); // stages a year, bloom to ripe
  return Y;
}
double PlantYear::yr(double st) const {
  const auto& S = STAGE_KNOTS;
  const int i = seg(S, st);
  return T[i] + (st - S[i]) * (T[i + 1] - T[i]) / (S[i + 1] - S[i]);
}
double PlantYear::stageAt(double t) const {
  const auto& S = STAGE_KNOTS;
  const int i = seg(T, t);
  return clamp(S[i] + (t - T[i]) * (S[i + 1] - S[i]) / (T[i + 1] - T[i]), 0, 1);
}

} // namespace verdant
