#include "Support.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace verdant {

std::optional<Support> BuildSupport(const Params& cfg) {
  const SupportMode mode = cfg.supportMode;
  if (mode == SupportMode::None) return std::nullopt;
  Support support{mode, {}, std::nullopt, std::nullopt};
  const double height = js::Max(0.2, cfg.supportHeight), off = cfg.supportOffset, span = js::Max(0.2, cfg.supportSpan);
  const double gap = js::Max(0.05, cfg.supportWireSpacing), post = js::Max(0.004, cfg.supportRadius), wire = 0.003;
  using K = Support::Kind;
  auto cap = [&](const Vec3& a, const Vec3& b, double r, K kind) -> Support::Cap& {
    const Vec3 v = vector3::Sub(b, a);
    const double len = vector3::Len(v);
    support.caps.push_back({a, b, r, kind, len, vector3::Scale(v, 1 / js::Max(1e-9, len))});
    return support.caps.back();
  };
  if (mode == SupportMode::Pillar) {
    // an unbounded column (drawn to 4.5 m)
    Support::Cap& c = cap({0.35, -100, 0}, {0.35, 100, 0}, 0.22, K::Post);
    c.hasDraw = true;
    c.draw0 = {0.35, 0, 0};
    c.draw1 = {0.35, 4.5, 0};
  } else if (mode == SupportMode::Stake) {
    cap({off, 0, 0}, {off, height, 0}, post, K::Post);
  } else if (mode == SupportMode::Trellis || mode == SupportMode::Mesh) {
    // two posts in the plane x = supportOffset, wires strung between them; a mesh adds
    // vertical wires (a fence or netting)
    const double z0 = -span / 2, z1 = span / 2;
    cap({off, 0, z0}, {off, height, z0}, post, K::Post);
    cap({off, 0, z1}, {off, height, z1}, post, K::Post);
    for (double y = js::Min(height, cfg.supportWireStart); y <= height + 1e-6; y += gap) cap({off, y, z0}, {off, y, z1}, wire, K::Wire);
    if (mode == SupportMode::Mesh)
      for (double z = z0 + gap; z < z1 - 1e-6; z += gap) cap({off, 0, z}, {off, height, z}, wire, K::Wire);
  } else if (mode == SupportMode::Pergola) {
    // four posts round the plant, a frame on top and rafters across it
    const double h = span / 2;
    const double c[4][2] = {{-h, -h}, {h, -h}, {h, h}, {-h, h}};
    for (const auto& xz : c) cap({xz[0], 0, xz[1]}, {xz[0], height, xz[1]}, post, K::Post);
    for (int k = 0; k < 4; k++) {
      const double* p0 = c[k];
      const double* p1 = c[(k + 1) % 4];
      cap({p0[0], height, p0[1]}, {p1[0], height, p1[1]}, post * 0.8, K::Beam);
    }
    for (double z = -h + gap; z < h - 1e-6; z += gap) cap({-h, height, z}, {h, height, z}, post * 0.5, K::Beam);
  } else if (mode == SupportMode::Wall) {
    support.wall = Support::Wall{off, 4.5, 5}; // its face at x = supportOffset
  } else if (mode == SupportMode::Pod) {
    support.pod = Support::Pod{2.2, 2.2};
  }
  return support;
}

std::optional<Surface> QuerySurface(const Vec3& p, const std::optional<Support>& support) {
  if (!support) return std::nullopt;
  const Support& structure = *support;
  if (structure.wall) {
    // the wall as drawn: a face h tall and w wide, 0.12 thick; past its top or ends the
    // nearest point is on its edge (shoots don't cling to the air above it)
    const double wx = structure.wall->x, cy = Clamp(p[1], 0, structure.wall->h), cz = Clamp(p[2], -structure.wall->w / 2, structure.wall->w / 2);
    if (cy == p[1] && cz == p[2]) return Surface{wx - p[0], {-1, 0, 0}, {wx, p[1], p[2]}};
    const Vec3 c = {Clamp(p[0], wx, wx + 0.12), cy, cz}, v = vector3::Sub(p, c);
    const double d = vector3::Len(v);
    return Surface{d, d > 1e-6 ? vector3::Scale(v, 1 / d) : Vec3{0, 1, 0}, c};
  }
  if (structure.pod) {
    const double cy = structure.pod->cy, podRadius = structure.pod->radius;
    const Vec3 v = {p[0], p[1] - cy, p[2]};
    const double d = js::OrElse(vector3::Len(v), 1e-5);
    const Vec3 n = vector3::Scale(v, -1 / d);
    return Surface{podRadius - d, n, {v[0] / d * podRadius, cy + v[1] / d * podRadius, v[2] / d * podRadius}};
  }
  std::optional<Surface> best;
  for (const auto& c : structure.caps) {
    const double t = Clamp(vector3::Dot(vector3::Sub(p, c.a), c.ax), 0, c.len);
    const Vec3 q = vector3::AddS(c.a, c.ax, t), v = vector3::Sub(p, q);
    const double d = vector3::Len(v), dist = d - c.r;
    if (best && dist >= best->dist) continue;
    const Vec3 nrm = d > 1e-6 ? vector3::Scale(v, 1 / d) : Vec3{1, 0, 0};
    Surface s{dist, nrm, vector3::AddS(q, nrm, c.r)};
    if (c.kind != Support::Kind::Post) s.axis = c.ax;
    s.r = c.r;
    best = s;
  }
  return best;
}

MeshBuf SupportMesh(const std::optional<Support>& support, const Params& cfg) {
  MeshBuf buf;
  const double tilt = Deg2rad(js::OrElse(cfg.substrateTilt, 0));
  if (!support && !(tilt > 0.01)) return buf;
  const Col wood = HexRgb(cfg.supportColor.view()), metal = LinRgb(0.56, 0.57, 0.59);
  const Vec3 noWind = {0, 0, 0};
  auto tube = [&](const Vec3& a, const Vec3& b, double r, const Col& col, int sides) {
    const Vec3 ax = vector3::Norm(vector3::Sub(b, a)), n = InitNormal(ax), bn = vector3::Cross(ax, n);
    const uint32_t base = buf.count;
    const std::pair<Vec3, double> ends[2] = {{a, 0}, {b, 1}};
    for (const auto& [p, v] : ends)
      for (int j = 0; j <= sides; j++) {
        const double th = (static_cast<double>(j) / sides) * js::PI * 2;
        const Vec3 nr = vector3::Add(vector3::Scale(n, js::Cos(th)), vector3::Scale(bn, js::Sin(th)));
        buf.vert(vector3::AddS(p, nr, r), nr, static_cast<double>(j) / sides, v, col, noWind, 0, 1);
      }
    for (int j = 0; j < sides; j++) buf.quad(base + j, base + j + 1, base + sides + 1 + j, base + sides + 2 + j);
  };
  auto face = [&](const std::array<Vec3, 4>& ps, const Vec3& nr, const Col& col) {
    const uint32_t b = buf.count;
    for (const Vec3& p : ps) buf.vert(p, nr, 0, 0, col, noWind, 0, 1);
    buf.quad(b, b + 1, b + 2, b + 3);
  };
  // an epiphyte's substrate (substrateTilt): a plank of bark under the plant, its face
  // the tilted plane the plant grows from
  if (tilt > 0.01) {
    const Vec3 up = {js::Sin(tilt), js::Cos(tilt), 0}, sx = {js::Cos(tilt), -js::Sin(tilt), 0}, sz = {0, 0, 1};
    const double plankHalfLength = 0.3, plankHalfWidth = 0.11, plankThickness = 0.03;
    const Col col = HexRgb(cfg.supportColor.view());
    auto at = [&](double a, double b, double h) { return vector3::Add(vector3::Add(vector3::Scale(sx, a), vector3::Scale(sz, b)), vector3::Scale(up, h)); };
    face({at(-plankHalfLength, -plankHalfWidth, -0.004), at(plankHalfLength, -plankHalfWidth, -0.004), at(-plankHalfLength, plankHalfWidth, -0.004), at(plankHalfLength, plankHalfWidth, -0.004)}, up, col);
    face({at(-plankHalfLength, plankHalfWidth, -plankThickness), at(plankHalfLength, plankHalfWidth, -plankThickness), at(-plankHalfLength, -plankHalfWidth, -plankThickness), at(plankHalfLength, -plankHalfWidth, -plankThickness)}, vector3::Scale(up, -1), col);
    for (const double sgn : {-1.0, 1.0}) {
      if (sgn > 0)
        face({at(-plankHalfLength, plankHalfWidth, -plankThickness), at(-plankHalfLength, plankHalfWidth, -0.004), at(plankHalfLength, plankHalfWidth, -plankThickness), at(plankHalfLength, plankHalfWidth, -0.004)}, vector3::Scale(sz, sgn), col);
      else
        face({at(plankHalfLength, -plankHalfWidth, -plankThickness), at(plankHalfLength, -plankHalfWidth, -0.004), at(-plankHalfLength, -plankHalfWidth, -plankThickness), at(-plankHalfLength, -plankHalfWidth, -0.004)}, vector3::Scale(sz, sgn), col);
      if (sgn > 0)
        face({at(plankHalfLength, -plankHalfWidth, -plankThickness), at(plankHalfLength, -plankHalfWidth, -0.004), at(plankHalfLength, plankHalfWidth, -plankThickness), at(plankHalfLength, plankHalfWidth, -0.004)}, vector3::Scale(sx, sgn), col);
      else
        face({at(-plankHalfLength, plankHalfWidth, -plankThickness), at(-plankHalfLength, plankHalfWidth, -0.004), at(-plankHalfLength, -plankHalfWidth, -plankThickness), at(-plankHalfLength, -plankHalfWidth, -0.004)}, vector3::Scale(sx, sgn), col);
    }
  }
  if (!support) return buf;
  for (const auto& c : support->caps) {
    const bool w = c.kind == Support::Kind::Wire;
    tube(c.hasDraw ? c.draw0 : c.a, c.hasDraw ? c.draw1 : c.b, c.r, w ? metal : wood, w ? 4 : 8);
  }
  if (support->wall) {
    const double x = support->wall->x, h = support->wall->h, z = support->wall->w / 2, t = 0.12;
    const Col col = LinRgb(0.62, 0.58, 0.52);
    face({Vec3{x, 0, -z}, Vec3{x, 0, z}, Vec3{x, h, -z}, Vec3{x, h, z}}, {-1, 0, 0}, col);
    face({Vec3{x + t, 0, z}, Vec3{x + t, 0, -z}, Vec3{x + t, h, z}, Vec3{x + t, h, -z}}, {1, 0, 0}, col);
    face({Vec3{x, h, -z}, Vec3{x, h, z}, Vec3{x + t, h, -z}, Vec3{x + t, h, z}}, {0, 1, 0}, col);
  }
  return buf;
}

// ---------------------------------------------------------------------------------
namespace {
constexpr std::array<double, 5> STAGE_KNOTS = {0, 0.08, 0.34, 0.60, 0.82};
int SegmentIndex(const std::array<double, 5>& xs, double x) {
  const int n = 4;
  int i = 0;
  while (i < n - 1 && x > xs[i + 1]) i++;
  return i;
}
} // namespace

PlantYear ComputePlantYear(const Params& cfg) {
  PlantYear year;
  year.bloomT = cfg.bloomTime;
  year.ripeT = js::Max(cfg.ripeTime, cfg.bloomTime + 0.02);
  const double floweringSpan = Clamp(cfg.floweringTime, 0.005, 1.6 * (year.ripeT - year.bloomT));
  year.stageTimes = {year.bloomT - floweringSpan, year.bloomT - 0.5 * floweringSpan, year.bloomT, year.bloomT + 0.5 * floweringSpan, year.ripeT};
  year.rate = (0.82 - 0.34) / (year.ripeT - year.bloomT); // stages a year, bloom to ripe
  return year;
}
double PlantYear::yr(double st) const {
  const auto& stageKnots = STAGE_KNOTS;
  const int i = SegmentIndex(stageKnots, st);
  return stageTimes[i] + (st - stageKnots[i]) * (stageTimes[i + 1] - stageTimes[i]) / (stageKnots[i + 1] - stageKnots[i]);
}
double PlantYear::stageAt(double t) const {
  const auto& stageKnots = STAGE_KNOTS;
  const int i = SegmentIndex(stageTimes, t);
  return Clamp(stageKnots[i] + (t - stageTimes[i]) * (stageKnots[i + 1] - stageKnots[i]) / (stageTimes[i + 1] - stageTimes[i]), 0, 1);
}

} // namespace verdant
