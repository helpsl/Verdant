// PASS 5: flowers and fruit. The inflorescence scaffolds (stalks, rachis, culms) as mesh
// with per-vertex timelines; every flower, fruit, cone, ray, spathe and spikelet as an
// instance of its template, on the plant's year; the sites they are borne at, the same at
// every age.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

std::array<double, 6> BendLeafVertex(double px, double py, double pz, double nx, double ny, double nz, double bx, double by,
                                     double th) {
  if (th < 1e-6) return {px, py, pz, nx, ny, nz};
  const double ph = th * pz, c = js::Cos(ph), sn = js::Sin(ph);
  const double h = px * bx + py * by, rx = px - h * bx, ry = py - h * by;
  const double zP = sn / th - h * sn, hP = (1 - c) / th + h * c;
  const double nh = nx * bx + ny * by, nrx = nx - nh * bx, nry = ny - nh * by;
  const double zN = nz * c - nh * sn, hN = nz * sn + nh * c;
  return {rx + hP * bx, ry + hP * by, zP, nrx + hN * bx, nry + hN * by, zN};
}
namespace {
inline double JsMod(double a, double b) { return std::fmod(a, b); }
inline uint32_t Nz(uint32_t h) { return h ? h : 1; }
double VariantDraw(int v, uint32_t salt, int i) { return Hash32(0x5eed5eed, salt, v, i) / 4294967296.0 * 2 - 1; }
constexpr Timeline NO_BEND = {0, 0, 0, 0};
enum Name { Flower,
            Fruit,
            FruitRest,
            Spathe,
            Ray,
            Spikelet };

double MeshVolume(const MeshBuf& m) {
  const auto& p = m.pos;
  const auto& ix = m.idx;
  double v = 0;
  for (size_t i = 0; i < ix.size(); i += 3) {
    const size_t a = ix[i] * 3, b = ix[i + 1] * 3, d = ix[i + 2] * 3;
    v += p[a] * (p[b + 1] * p[d + 2] - p[b + 2] * p[d + 1]) - p[a + 1] * (p[b] * p[d + 2] - p[b + 2] * p[d]) +
         p[a + 2] * (p[b] * p[d + 1] - p[b + 1] * p[d]);
  }
  return js::Max(0, v / 6);
}
Col Cat(const Vec3& a, const Vec3& b) {
  Col c = Col::sized(6);
  for (int k = 0; k < 3; k++) {
    c[k] = a[k];
    c[3 + k] = b[k];
  }
  return c;
}
} // namespace

struct ReproPass {
  using Site = Grower::Site;
  Grower& g;
  const Params& cfg;
  explicit ReproPass(Grower& g) : g(g), cfg(g.cfg) {}

  struct Sock {
    Vec3 pos, dir;
    std::optional<Vec3> side;
    Vec3 wind;
    double order, ao;
  };
  static Sock sockOf(const Site& s) { return {s.pos, s.dir, std::nullopt, s.wind, s.order, s.occlusion}; }
  struct OrganVar {
    int v = 0;
    double petal = 0;
    bool fruit = false;
    double asym = 0, lean = 0, thA = 0;
  };
  struct PericarpOpt {
    double maxR = 0, elong = 1, peak = 0.5, taper = 0, pInd = 0, ribK = 0, ribD = 0, flat = 0, lom = 0, fGrav = 0, fCurve = 0;
    bool packed = false, groundRest = false, noCalyx = false;
  };

  Vec3 colImm{}, colMat{}, bractRgb{}, petalRgb{};
  PlantYear plantYear{};
  double fallT = 0;
  Timeline flowerTimeline{}, fruitTimeline{}, coneTimeline{}, spikeletTimeline{}, stalkTimeline{};
  std::vector<double> cycles;
  double siteShift = 0;
  std::optional<MeshBuf::Anchor> siteAnchor;
  bool noFruitGrav = false;
  double unitSerial = 0, organSerial = 0;
  uint32_t siteSeed = 0;
  const OrganVar* organVar = nullptr;
  double fruitR0 = 0, fruitLen = 0;
  int fruitRings = 0;
  double reproAppear = 0, reproAnchor = -1;

  MeshBuf& repro() const { return *g.repro; }
  Timeline shifted(const Timeline& t) const { return {t[0] + siteShift, t[1] + siteShift, t[2] + siteShift, t[3] + siteShift}; }
  int pickVariant(double n) {
    const double variantCount = Clamp(js::Round(js::OrElse(n, 1)), 1, 16);
    if (!(variantCount > 1)) return 0;
    return static_cast<int>(Hash32(cfg.seed, 0x7a41, siteSeed, organSerial++) % static_cast<uint32_t>(variantCount));
  }
  template <typename F>
  void withVariant(const OrganVar* o, const F& f) {
    const OrganVar* keep = organVar;
    organVar = o;
    f();
    organVar = keep;
  }
  template <typename F>
  MeshBuf buildInto(const F& fn) {
    MeshBuf* keep = g.repro;
    MeshBuf tm;
    g.repro = &tm;
    fn();
    g.repro = keep;
    return tm;
  }
  std::vector<Vec3> fruitLine(const Vec3& d0, const Vec3& n0, bool grav, int rings) const {
    Vec3 d = d0, n = n0, p = {0, 0, 0};
    std::vector<Vec3> pts = {{0, 0, 0}};
    for (int i = 0; i < rings; i++) {
      const Vec3 fStep = vector3::Add(vector3::Scale(vector3::Perp(g.gravDir, d), grav ? g.sensedGravity * cfg.fruitGrav * 2.15 / rings : 0),
                                      vector3::Scale(n, cfg.fruitCurve * 1.15 / rings));
      const double fm = vector3::Len(fStep);
      if (fm > 1e-5) {
        const double ang = js::Min(0.45, fm);
        const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ang)), vector3::Scale(vector3::Scale(fStep, 1 / fm), js::Sin(ang))));
        n = Transport(d, n, nextD);
        d = nextD;
      }
      p = vector3::Add(p, d);
      pts.push_back(p);
    }
    return pts;
  }

  Grower::ReproSet* findSet(int name, int var) {
    for (auto& st : g.reproSets)
      if (st.name == name && st.var == var) return &st;
    return nullptr;
  }
  struct Extra {
    bool fruit = false;
  };
  template <typename B>
  void organInstance(int name, int var, int kind, const B& build, const Vec3& pos, const Vec3& axisX, const Vec3& axisY, const Vec3& axisZ,
                     const Timeline& bend, const Timeline& tl, const Sock& sock, bool fruitExtra) {
    Grower::ReproSet* st = findSet(name, var);
    if (!st) {
      Grower::ReproSet n;
      n.name = name;
      n.var = var;
      n.kind = kind;
      n.tmpl = buildInto(build);
      if (fruitExtra) {
        n.len = fruitLen;
        n.hasCollider = true;
        n.colR = fruitR0;
        n.colH = fruitLen;
        n.massKg = cfg.fruitDensity * MeshVolume(n.tmpl);
      }
      g.reproSets.push_back(std::move(n));
      st = &g.reproSets.back();
    }
    instanceInto(*st, name, kind, pos, axisX, axisY, axisZ, bend, tl, sock);
  }
  void instanceInto(Grower::ReproSet& st, int name, int kind, const Vec3& pos, const Vec3& axisX, const Vec3& axisY, const Vec3& axisZ,
                    const Timeline& bend, const Timeline& tl, const Sock& sock) {
    if (!st.tmpl.count) return;
    const Vec3 sw = siteAnchor ? Vec3{js::Min(1, siteAnchor->wind[0] + siteAnchor->swayPerMetre * vector3::Len(vector3::Sub(pos, siteAnchor->position))), sock.wind[1],
                                      siteAnchor->wind[2]}
                               : sock.wind;
    const Timeline t = shifted(tl);
    if (t[3] <= 0 || t[0] >= 1) return;
    st.inst.insert(st.inst.end(), {pos[0], pos[1], pos[2], axisX[0], axisX[1], axisX[2], axisY[0], axisY[1], axisY[2], axisZ[0], axisZ[1], axisZ[2], bend[0], bend[1],
                                   bend[2], bend[3], 1, sock.order, sock.ao, sw[0], sw[1], sw[2]});
    st.timeline.insert(st.timeline.end(), t.begin(), t.end());
    st.life.insert(st.life.end(), {reproAppear, js::POSITIVE_INFINITY});
    st.anchor.push_back(reproAnchor);
    st.car.push_back(g.carNow);
    if (kind == 1 && name != FruitRest && st.hasCollider && g.carNow >= 0) {
      const double k = vector3::Len(axisZ);
      if (st.massKg > 0) g.loads.push_back({pos, st.massKg * k * k * k, g.carNow, t});
    }
    st.instanceCount++;
  }
  static std::array<Vec3, 3> petalFrame(const Vec3& dir, const Vec3& side, double k) {
    const Vec3 z = vector3::Norm(dir), x = vector3::Norm(vector3::Perp(side, z));
    return {vector3::Scale(x, k), vector3::Scale(vector3::Cross(z, x), k), vector3::Scale(z, k)};
  }
  const Sock unitSock0{{0, 0, 0}, {0, 0, 1}, Vec3{1, 0, 0}, {0, 0, 0}, 0, 1};

  void unitInstances(const Sock& sock, double scM, bool sets) {
    const Vec3 pd = vector3::Norm(sock.dir);
    const bool isCone = cfg.inflorescenceType == InflorescenceType::Strobilus;
    if (!isCone) {
      const auto frame = petalFrame(pd, sock.side ? *sock.side : InitNormal(pd), scM);
      const int fv = pickVariant(cfg.flowerVariants);
      const double pjit = Clamp(js::OrElse(cfg.petalJitter, 0), 0, 1);
      const OrganVar ov{fv, pjit};
      auto build = [&]() { withVariant(&ov, [&]() { emitUnit(unitSock0, 1, 0, 0, 1, true); }); };
      organInstance(Flower, fv, 0, build, sock.pos, frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, sock, false);
    }
    if (!sets) return;
    const int frv = pickVariant(cfg.fruitVariants);
    const double fa = Clamp(js::OrElse(cfg.fruitAsymmetry, 0), 0, 1);
    OrganVar fVar;
    fVar.v = frv;
    fVar.fruit = true;
    fVar.asym = fa * 0.25 * js::Abs(VariantDraw(frv, 0xa5e, 0));
    fVar.lean = fa * 0.1 * VariantDraw(frv, 0xa5e, 1);
    fVar.thA = js::PI * VariantDraw(frv, 0xa5e, 2);
    auto buildFruit = [&]() {
      noFruitGrav = true;
      withVariant(fa > 0 ? &fVar : nullptr, [&]() { emitUnit(unitSock0, 0, 1, 0, 1, true); });
      noFruitGrav = false;
    };
    const Vec3 d0 = {0, 0, 1}, n0 = InitNormal(d0), b0 = vector3::Cross(d0, n0);
    auto frameOf = [&](const Vec3& d, const Vec3& nw) {
      const Vec3 bw = vector3::Cross(d, nw);
      auto ax = [&](const Vec3& e) {
        return vector3::Add(vector3::Scale(nw, vector3::Dot(e, n0)), vector3::Add(vector3::Scale(bw, vector3::Dot(e, b0)), vector3::Scale(d, vector3::Dot(e, d0))));
      };
      return std::array<Vec3, 2>{ax({1, 0, 0}), ax({0, 1, 0})};
    };
    const double fR = cfg.fruitScale * scM, rR = js::Max(0.002, fR), rLen = js::Max(0.004, rR * 2 * cfg.fruitElongation);
    if (!isCone && cfg.prostrate > 0.35 && fR > 0.08 && g.gravityScale > 0.05 && sock.pos[1] - rLen * 0.55 < rR * 0.45) {
      const Vec3 settleTop = {sock.pos[0], rLen * 0.94, sock.pos[2]};
      const auto restFrame = frameOf({0, -1, 0}, {1, 0, 0});
      MeshBuf& rp = repro();
      const std::optional<Timeline> keepTl = rp.tlNow;
      const std::optional<Vec3> keepOrg = rp.orgNow;
      const uint32_t v0 = rp.count;
      if (keepTl) {
        const Timeline tf = shifted(fruitTimeline);
        rp.tlNow = Timeline{tf[0], tf[1], tf[3], tf[3]};
        rp.orgNow = sock.pos;
      }
      Grower::emitStalk(sock.pos, settleTop, rR * 0.14, rR * 0.19, HexRgb(cfg.calyxColor.view()), sock.wind, sock.order, sock.ao, 0.22,
                        std::nullopt, 5, rp);
      rp.tlNow = keepTl;
      rp.orgNow = keepOrg;
      double tipZ = 0;
      auto buildRest = [&]() {
        buildFruit();
        MeshBuf& m = repro();
        for (uint32_t v = 0; v < m.count; v++) tipZ = js::Max(tipZ, m.pos[v * 3 + 2]);
        for (uint32_t v = 0; v < m.count; v++) {
          m.pos[v * 3 + 1] = -m.pos[v * 3 + 1];
          m.pos[v * 3 + 2] = tipZ - m.pos[v * 3 + 2];
          m.norm[v * 3 + 1] = -m.norm[v * 3 + 1];
          m.norm[v * 3 + 2] = -m.norm[v * 3 + 2];
        }
      };
      Grower::ReproSet* rest = findSet(FruitRest, 0);
      if (!rest) {
        Grower::ReproSet n;
        n.name = FruitRest;
        n.kind = 1;
        n.tmpl = buildInto(buildRest);
        n.len = fruitLen;
        n.tipZ = tipZ;
        n.hasCollider = true;
        n.colR = fruitR0;
        n.colH = fruitLen;
        n.massKg = cfg.fruitDensity * MeshVolume(n.tmpl);
        g.reproSets.push_back(std::move(n));
        rest = &g.reproSets.back();
      }
      const double restLength = rest->tipZ * scM;
      if (keepTl) {
        const Vec3 contact = {settleTop[0], settleTop[1] - restLength, settleTop[2]};
        for (uint32_t v = v0; v < rp.count; v++) {
          const Vec3 o = vector3::Lerp(sock.pos, contact, rp.uv[v * 2 + 1]);
          rp.org[v * 3] = o[0];
          rp.org[v * 3 + 1] = o[1];
          rp.org[v * 3 + 2] = o[2];
        }
      }
      instanceInto(*rest, FruitRest, 1, {settleTop[0], settleTop[1] - restLength, settleTop[2]}, vector3::Scale(restFrame[0], scM), vector3::Scale(restFrame[1], -scM),
                   {0, scM, 0}, NO_BEND, fruitTimeline, sock);
      return;
    }
    const Vec3 nw = InitNormal(pd);
    const auto fruitFrame = frameOf(pd, nw);
    const Vec3 axisX = fruitFrame[0], axisY = fruitFrame[1];
    const double step = fruitLen / fruitRings;
    auto tc = [&](const Vec3& p) { return Vec3{vector3::Dot(p, axisX) * step, vector3::Dot(p, axisY) * step, vector3::Dot(p, pd) * step}; };
    std::vector<Vec3> full = fruitLine(pd, nw, true, fruitRings), own = fruitLine(pd, nw, false, fruitRings);
    for (Vec3& p : full) p = tc(p);
    for (Vec3& p : own) p = tc(p);
    const Vec3 dFull = vector3::Norm(full[static_cast<size_t>(fruitRings)]), dOwn = vector3::Norm(own[static_cast<size_t>(fruitRings)]);
    const double ang = 2 * js::Acos(Clamp(vector3::Dot(dFull, dOwn), -1, 1));
    const Vec3 dv = vector3::Sub(dFull, dOwn);
    const double bl = js::Hypot(dv[0], dv[1]);
    Timeline bend = NO_BEND;
    if (ang > 1e-5 && bl > 1e-9) {
      auto err = [&](double phi, double th) {
        const double bx = js::Cos(phi), by = js::Sin(phi);
        double e = 0;
        for (int i = 1; i <= fruitRings; i++) {
          const Vec3& o = own[static_cast<size_t>(i)];
          const Vec3& f = full[static_cast<size_t>(i)];
          const auto q = BendLeafVertex(o[0], o[1], o[2], 0, 0, 1, bx, by, th);
          e += js::Pow(q[0] - f[0], 2) + js::Pow(q[1] - f[1], 2) + js::Pow(q[2] - f[2], 2);
        }
        return e;
      };
      double phi = js::Atan2(dv[1], dv[0]), th = ang / fruitLen, best = err(phi, th), dPhi = 0.25, dTh = th * 0.25;
      for (int it = 0; it < 40 && (dPhi > 1e-4 || dTh > th * 1e-4); it++) {
        bool moved = false;
        const double moves[4][2] = {{dPhi, 0}, {-dPhi, 0}, {0, dTh}, {0, -dTh}};
        for (const auto& mv : moves) {
          const double t2 = js::Max(0, th + mv[1]), e = err(phi + mv[0], t2);
          if (e < best) {
            best = e;
            phi += mv[0];
            th = t2;
            moved = true;
            break;
          }
        }
        if (!moved) {
          dPhi *= 0.5;
          dTh *= 0.5;
        }
      }
      bend = th > 1e-6 ? Timeline{js::Cos(phi), js::Sin(phi), th, 0} : NO_BEND;
    }
    organInstance(Fruit, frv, 1, buildFruit, sock.pos, vector3::Scale(axisX, scM), vector3::Scale(axisY, scM), vector3::Scale(pd, scM), bend,
                  isCone ? coneTimeline : fruitTimeline, sock, true);
  }

  void emitPetal(const Vec3& p0, const Vec3& dir, const Vec3& side, double len, double hw, const Col& c0, const Col& c1,
                 const Vec3& w, double ord, double ao, double cup = 0.14, double apex = 0, double curl = 0) const {
    MeshBuf& rp = repro();
    const Vec3 up = vector3::Norm(vector3::Cross(side, dir));
    const uint32_t baseV = rp.count;
    const int segmentCount = apex > 0 ? 6 : 3;
    auto widthAt = [&](double u) {
      const double wPt = js::Sin(js::Pow(u, 0.7) * js::PI);
      const double wOb = u < 0.65 ? js::Pow(js::Sin((js::PI / 2) * (u / 0.65)), 0.8)
                                  : js::Sqrt(js::Max(0, 1 - js::Pow((u - 0.65) / 0.35, 2)));
      return hw * (apex > 0 ? Mix(wPt, wOb, apex) : wPt);
    };
    if (curl > 0) {
      for (int s = 0; s <= segmentCount; s++) {
        const double u = static_cast<double>(s) / segmentCount, wNow = widthAt(u);
        const Vec3 ctr = vector3::Add(vector3::AddS(p0, dir, u * len), vector3::Scale(up, js::Sin(u * js::PI) * len * cup));
        const Col c = color3::Lerp(c0, c1, u);
        const double lift = wNow * curl * 0.7;
        const Vec3 nL = vector3::Norm(vector3::AddS(up, side, curl * 0.6)), nR = vector3::Norm(vector3::AddS(up, side, -curl * 0.6));
        rp.vert(vector3::AddS(vector3::AddS(ctr, side, -wNow), up, lift), nL, 0, u, c, w, ord, ao);
        rp.vert(ctr, up, 0.5, u, c, w, ord, ao);
        rp.vert(vector3::AddS(vector3::AddS(ctr, side, wNow), up, lift), nR, 1, u, c, w, ord, ao);
      }
      for (int s = 0; s < segmentCount; s++) {
        const uint32_t r = baseV + static_cast<uint32_t>(s * 3);
        rp.quad(r, r + 1, r + 3, r + 4);
        rp.quad(r + 1, r + 2, r + 4, r + 5);
      }
      return;
    }
    for (int s = 0; s <= segmentCount; s++) {
      const double u = static_cast<double>(s) / segmentCount, wNow = widthAt(u);
      const Vec3 ctr = vector3::Add(vector3::AddS(p0, dir, u * len), vector3::Scale(up, js::Sin(u * js::PI) * len * cup));
      const Col c = color3::Lerp(c0, c1, u);
      rp.vert(vector3::AddS(ctr, side, -wNow), up, 0, u, c, w, ord, ao);
      rp.vert(vector3::AddS(ctr, side, wNow), up, 1, u, c, w, ord, ao);
    }
    for (int s = 0; s < segmentCount; s++) {
      const uint32_t r = baseV + static_cast<uint32_t>(s * 2);
      rp.quad(r, r + 1, r + 2, r + 3);
    }
  }
  void emitSphereAxis(const Vec3& ctr, const Vec3& ax, double rx, double ry, const Col& col, const Vec3& w, double ord, double ao,
                      int st = 4, int sl = 6) const {
    MeshBuf& rp = repro();
    const Vec3 e1 = vector3::Norm(vector3::Perp(js::Abs(ax[1]) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, ax)), e2 = vector3::Cross(e1, ax);
    const int stride = sl + 1;
    const uint32_t baseV = rp.count;
    for (int i = 0; i <= st; i++) {
      const double phi = (static_cast<double>(i) / st) * js::PI, sp = js::Sin(phi), cp = js::Cos(phi);
      for (int j = 0; j <= sl; j++) {
        const double th = (static_cast<double>(j) / sl) * js::PI * 2, c = js::Cos(th), sn = js::Sin(th);
        const Vec3 n = vector3::Norm(vector3::Add(vector3::Scale(ax, cp / ry), vector3::Add(vector3::Scale(e1, sp * c / rx), vector3::Scale(e2, sp * sn / rx))));
        const Vec3 p = vector3::Add(ctr, vector3::Add(vector3::Scale(ax, cp * ry), vector3::Add(vector3::Scale(e1, sp * c * rx), vector3::Scale(e2, sp * sn * rx))));
        rp.vert(p, n, static_cast<double>(j) / sl, static_cast<double>(i) / st, color3::Scale(col, 0.85 + 0.15 * cp), w, ord, ao);
      }
    }
    for (int i = 0; i < st; i++)
      for (int j = 0; j < sl; j++) {
        const uint32_t a = baseV + static_cast<uint32_t>(i * stride + j), b = a + static_cast<uint32_t>(stride);
        rp.quad(a, a + 1, b, b + 1);
      }
  }
  void emitSphere(const Vec3& ctr, double rx, double ry, const Col& col, const Vec3& w, double ord, double ao, int st = 4,
                  int sl = 6) const {
    MeshBuf& rp = repro();
    const int stride = sl + 1;
    const uint32_t baseV = rp.count;
    for (int i = 0; i <= st; i++) {
      const double phi = (static_cast<double>(i) / st) * js::PI, sp = js::Sin(phi), cp = js::Cos(phi);
      for (int j = 0; j <= sl; j++) {
        const double th = (static_cast<double>(j) / sl) * js::PI * 2;
        const Vec3 n = {sp * js::Cos(th), cp, sp * js::Sin(th)};
        rp.vert({ctr[0] + n[0] * rx, ctr[1] + n[1] * ry, ctr[2] + n[2] * rx}, n, static_cast<double>(j) / sl, static_cast<double>(i) / st,
                color3::Scale(col, 0.85 + 0.15 * cp), w, ord, ao);
      }
    }
    for (int i = 0; i < st; i++)
      for (int j = 0; j < sl; j++) {
        const uint32_t a = baseV + static_cast<uint32_t>(i * stride + j), b = a + static_cast<uint32_t>(stride);
        rp.quad(a, a + 1, b, b + 1);
      }
  }
  void stalk(const Vec3& p0, const Vec3& p1, double r0, double r1, const Col& col, const Vec3& w, double ord, double ao,
             double archY = 0.08, const std::optional<Vec3>& ctrl = std::nullopt, int segs = 5) const {
    Grower::emitStalk(p0, p1, r0, r1, col, w, ord, ao, archY, ctrl, segs, repro());
  }

  struct Tip {
    Vec3 tipPos, tipDir;
  };
  Tip emitPericarp(const Vec3& baseP, const Vec3& startDir, const PericarpOpt& opt, const Col& col, const Vec3& w, double ord,
                   double ao) {
    const double maxR = js::Max(0.002, opt.maxR), len = js::Max(0.004, maxR * 2 * opt.elong);
    const double ribK = js::OrElse(opt.ribK, 0), ribD = js::OrElse(opt.ribD, 0), flat = js::OrElse(opt.flat, 0),
                 lom = js::OrElse(opt.lom, 0), pInd = js::OrElse(opt.pInd, 0);
    const double peak = std::isnan(opt.peak) ? 0.5 : opt.peak;
    const double pPow = js::Log(0.5) / js::Log(Clamp(peak, 0.18, 0.82));
    const int rings = (ribK >= 8 || pInd > 0.15) ? 10 : (maxR < 0.02 && opt.elong < 1.8 ? 6 : 8);
    const int sides = static_cast<int>(ribK > 0 ? Clamp(ribK * 2, 10, 26) : (maxR < 0.02 ? 7 : 10));
    const int stride = sides + 1;
    Vec3 p = baseP, d = vector3::Norm(startDir), n = InitNormal(d);
    bool resting = false;
    if (opt.groundRest && g.gravityScale > 0.05 && baseP[1] - len * 0.55 < maxR * 0.45) {
      resting = true;
      const Vec3 settleTop = {baseP[0], len * 0.94, baseP[2]};
      stalk(baseP, settleTop, maxR * 0.14, maxR * 0.19, HexRgb(cfg.calyxColor.view()), w, ord, ao, 0.22);
      p = settleTop;
      d = {0, -1, 0};
      n = {1, 0, 0};
    }
    if (!opt.noCalyx) emitSphere(p, maxR * (pInd > 0.1 ? 0.28 : 0.58), maxR * 0.26, HexRgb(cfg.calyxColor.view()), w, ord, ao, 3, 5);
    MeshBuf& rp = repro();
    const double ds = len / rings;
    const uint32_t baseV = rp.count;
    struct Sp {
      Vec3 p, d, n;
      double r;
    };
    std::vector<Sp> spine;
    const OrganVar* fv = organVar && organVar->fruit ? organVar : nullptr;
    for (int i = 0; i <= rings; i++) {
      const double u = static_cast<double>(i) / rings;
      const double endE = !IsNull(cfg.fruitBluntness) ? Mix(1, 0.3, Clamp(cfg.fruitBluntness, 0, 1)) : (opt.elong < 1.3 ? 0.6 : 1);
      double prof = js::Pow(js::Sin(js::Pow(u, pPow) * js::PI), endE);
      if (opt.taper > 0.01 && u > peak) {
        const double tr = (u - peak) / js::Max(0.05, 1 - peak);
        prof = Mix(prof, js::Pow(js::Max(0, 1 - tr), 1.45), opt.taper * js::Pow(tr, 0.65));
      }
      if (lom > 0.005) prof *= 1 + lom * js::Sin(u * js::PI * 10) * js::Sin(u * js::PI);
      const double rB = js::Max(1e-4, maxR * prof);
      double axOff = 0;
      if (pInd > 0.005)
        axOff = (js::Pow(js::Max(0, 1 - u * 4.2), 2) - js::Pow(js::Max(0, (u - 0.76) * 4.2), 2)) * pInd * len * 0.45;
      Vec3 rCtr = vector3::AddS(p, d, axOff);
      const Vec3 bVec = vector3::Cross(d, n);
      const double rFade = js::Sin(u * js::PI), fSc = 1 - flat;
      if (fv && fv->lean != 0)
        rCtr = vector3::Add(rCtr, vector3::Add(vector3::Scale(n, js::Cos(fv->thA) * fv->lean * len * u * u), vector3::Scale(bVec, js::Sin(fv->thA) * fv->lean * len * u * u)));
      spine.push_back({rCtr, d, n, rB});
      for (int j = 0; j <= sides; j++) {
        const double th = (static_cast<double>(j) / sides) * js::PI * 2, ct = js::Cos(th), st = js::Sin(th);
        const double rMod = ribK > 0 ? (1 + ribD * rFade * js::Cos(th * ribK)) : 1;
        const double rAs = fv && fv->asym > 0 ? 1 + fv->asym * rFade * js::Cos(th - fv->thA) : 1;
        const double rx = rB * rMod * rAs, ry = rB * rMod * fSc * rAs;
        const Vec3 vp = vector3::Add(rCtr, vector3::Add(vector3::Scale(n, ct * rx), vector3::Scale(bVec, st * ry)));
        Vec3 vn;
        if (i == 0)
          vn = vector3::Scale(d, -1);
        else if (i == rings)
          vn = d;
        else if (ribK > 0 && ribD > 0.01) {
          const double dr = -rB * ribD * rFade * ribK * js::Sin(th * ribK);
          const Vec3 dTh = vector3::Add(vector3::Scale(n, -st * rx + ct * dr), vector3::Scale(bVec, (ct * rx + st * dr) * fSc));
          vn = vector3::Norm(vector3::Add(vector3::Norm(vector3::Cross(dTh, d)), vector3::Scale(d, -(0.5 - u) * 0.65)));
        } else {
          const Vec3 radN = vector3::Norm(vector3::Add(vector3::Scale(n, ct / js::Max(1e-4, rx)), vector3::Scale(bVec, st / js::Max(1e-4, ry))));
          vn = vector3::Norm(vector3::Add(radN, vector3::Scale(d, -(0.5 - u) * 0.72)));
        }
        const double sh = (0.86 + 0.16 * (1 - u * 0.35)) * (ribK > 0 ? 0.86 + 0.14 * js::Cos(th * ribK) * rFade : 1);
        rp.vert(vp, vn, static_cast<double>(j) / sides, u, color3::Scale(col, sh), w, ord, ao);
      }
      if (i == rings) break;
      if (!resting) {
        const Vec3 fStep = vector3::Add(vector3::Scale(vector3::Perp(g.gravDir, d), g.sensedGravity * opt.fGrav * 2.15 / rings), vector3::Scale(n, opt.fCurve * 1.15 / rings));
        const double fm = vector3::Len(fStep);
        if (fm > 1e-5) {
          const double ang = js::Min(0.45, fm);
          const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ang)), vector3::Scale(vector3::Scale(fStep, 1 / fm), js::Sin(ang))));
          n = Transport(d, n, nextD);
          d = nextD;
        }
      }
      p = vector3::AddS(p, d, ds);
    }
    for (int i = 0; i < rings; i++)
      for (int j = 0; j < sides; j++) {
        const uint32_t a = baseV + static_cast<uint32_t>(i * stride + j), b = a + static_cast<uint32_t>(stride);
        rp.quad(a, a + 1, b, b + 1);
      }
    if (opt.packed) {
      const double nSub = js::Max(1, js::Round(cfg.subunitCount));
      for (double k = 0; k < nSub; k++) {
        const int idx = static_cast<int>(Clamp(js::Floor((0.14 + (k / js::Max(1, nSub - 1)) * 0.74) * rings), 0, rings));
        const Sp& sp = spine[static_cast<size_t>(idx)];
        const Vec3 rad = vector3::RotAxis(sp.n, sp.d, k * 2.39996);
        emitSphere(vector3::AddS(sp.p, rad, sp.r * 0.88), maxR * 0.28, maxR * 0.24, color3::Scale(col, 1.05), w, ord, ao, 3, 5);
      }
    }
    return {p, d};
  }

  void emitTermOrgan(const Vec3& tipPos, const Vec3& tipDir, double sc, TerminalOrgan mode, const Vec3& w, double ord, double ao) {
    if (mode == TerminalOrgan::None) return;
    const Vec3 sr = InitNormal(tipDir);
    if (mode == TerminalOrgan::BractBud) {
      PericarpOpt o;
      o.maxR = js::Max(0.055, sc * 0.24);
      o.elong = 1.25;
      o.peak = 0.35;
      o.taper = 0.55;
      o.noCalyx = true;
      emitPericarp(tipPos, tipDir, o, bractRgb, w, ord, ao);
      for (int k = 0; k < 4; k++) {
        const Vec3 rad = vector3::RotAxis(sr, tipDir, (k / 4.0) * js::PI * 2 + 0.4);
        emitPetal(tipPos, vector3::Norm(vector3::Add(vector3::Scale(tipDir, 0.78), vector3::Scale(rad, 0.58))), vector3::Norm(vector3::Cross(tipDir, rad)), sc * 0.55,
                  sc * 0.18, bractRgb, vector3::Scale(bractRgb, 1.35), w, ord, ao, -0.2);
      }
    } else if (mode == TerminalOrgan::VegetativeCrown) {
      const double bL = js::Max(0.12, sc * 1.35);
      for (int k = 0; k < 12; k++) {
        const double f = k / 11.0, pt = Mix(0.22, 1.05, f);
        const Vec3 rad = vector3::RotAxis(sr, tipDir, k * 2.39996);
        emitPetal(tipPos, vector3::Norm(vector3::Add(vector3::Scale(tipDir, js::Cos(pt)), vector3::Scale(rad, js::Sin(pt)))), vector3::Norm(vector3::Cross(tipDir, rad)),
                  bL * Mix(0.65, 1, f), bL * 0.14, HexRgb(cfg.leafSummerColor.view()), HexRgb(cfg.leafSpringColor.view()), w, ord, ao, 0.12);
      }
    }
  }

  void emitUnit(const Sock& sock, double bloom, double fruit, double ripe, double scM = 1, bool asTemplate = false) {
    (void)ripe;
    if (!asTemplate && cfg.fruitSet < 1) {
      const bool sets = Hash32(cfg.seed, 0x5e7f, siteSeed, unitSerial++) / 4294967296.0 < js::Max(0, cfg.fruitSet);
      if (!sets) fruit = -1;
    }
    if (!asTemplate) {
      unitInstances(sock, scM, fruit >= 0);
      return;
    }
    const Vec3 pd = sock.dir, sr = sock.side ? *sock.side : InitNormal(pd);
    const Col fCol = Cat(colImm, colMat);
    if (bloom > 0.15 && cfg.inflorescenceType != InflorescenceType::Strobilus) {
      const double pL = cfg.petalLength * bloom * scM;
      const double pCnt = Clamp(js::Round(js::OrElse(cfg.petalCount, 5)), 3, 60);
      const double whorls = Clamp(js::Round(js::OrElse(cfg.corollaWhorls, 1)), 1, 4);
      const double fusion = Clamp(js::OrElse(cfg.corollaFusion, 0), 0, 1);
      const bool isZygo = cfg.floralSymmetry == FloralSymmetry::Zygomorphic;
      const Vec3 cBase = vector3::Scale(petalRgb, 0.82), cTip = vector3::Lerp(petalRgb, {1, 1, 1}, 0.22);
      const bool hasLip = !cfg.labellumColor.null && cfg.labellumColor.n > 0;
      const Vec3 lipCol = hasLip ? HexRgb(cfg.labellumColor.view())
                                 : Vec3{Clamp(petalRgb[0] * 1.15, 0, 1), Clamp(petalRgb[1] * 0.55, 0, 1), Clamp(petalRgb[2] * 0.85, 0, 1)};
      const double lipS = !IsNull(cfg.labellumScale) ? cfg.labellumScale : 1.38;
      Vec3 lobeOrigin = sock.pos;
      double tubeRimR = 0;
      MeshBuf& rp = repro();
      if (fusion > 0.12) {
        const double tLen = pL * fusion * 0.92;
        const int rings = 5, sides = static_cast<int>(js::Max(8, pCnt * 2)), stride = sides + 1;
        const uint32_t baseV = rp.count;
        const Vec3 bVec = vector3::Cross(pd, sr);
        for (int ri = 0; ri <= rings; ri++) {
          const double u = static_cast<double>(ri) / rings;
          const double rNow = pL * Mix(0.14, 0.34 + 0.14 * u, js::Pow(u, 0.75)) * Clamp(cfg.corollaTubeWidth, 0.2, 2);
          if (ri == rings) tubeRimR = rNow;
          const Vec3 ctr = vector3::AddS(sock.pos, pd, u * tLen);
          const Vec3 c = vector3::Lerp(cBase, cTip, u);
          for (int j = 0; j <= sides; j++) {
            const double th = (static_cast<double>(j) / sides) * js::PI * 2;
            const Vec3 rad = vector3::Add(vector3::Scale(sr, js::Cos(th)), vector3::Scale(bVec, js::Sin(th)));
            rp.vert(vector3::AddS(ctr, rad, rNow), rad, static_cast<double>(j) / sides, u, c, sock.wind, sock.order, sock.ao);
          }
        }
        for (int ri = 0; ri < rings; ri++)
          for (int j = 0; j < sides; j++) {
            const uint32_t a = baseV + static_cast<uint32_t>(ri * stride + j), b = a + static_cast<uint32_t>(stride);
            rp.quad(a, a + 1, b, b + 1);
          }
        lobeOrigin = vector3::AddS(sock.pos, pd, tLen);
      }
      const double freeLen = pL * (1.0 - fusion * 0.55);
      for (double wh = 0; wh < whorls; wh++) {
        const double wf = whorls > 1 ? wh / (whorls - 1) : 0;
        const double cupX = Clamp(js::OrElse(cfg.corollaCup, 0), 0, 1.5), cupC = js::Min(1, cupX);
        const double pitchUp = js::Min(0.985, Mix(Mix(0.45, 0.86, wf), Mix(0.72, 0.95, wf), cupX));
        const double pitchOut = js::Sqrt(js::Max(0.05, 1 - pitchUp * pitchUp));
        const double whLen = freeLen * Mix(1.0, 0.68, wf);
        const double azOff = JsMod(wh, 2) * (js::PI / pCnt);
        for (double k = 0; k < pCnt; k++) {
          const OrganVar* pj = organVar && organVar->petal > 0 ? organVar : nullptr;
          auto ph = [&](int i) { return VariantDraw(pj->v, 0x9e7a, static_cast<int>(wh * 97 + k * 5 + i)); };
          const double az = azOff + (k / pCnt) * js::PI * 2 + (pj ? pj->petal * 0.3 * (js::PI / pCnt) * ph(0) : 0);
          const Vec3 rad = vector3::RotAxis(sr, pd, az);
          double pLenUse = whLen * (tubeRimR > 0 ? Clamp(cfg.corollaTubeWidth, 0.2, 1) : 1);
          double pHw = whLen * (pCnt > 6 ? 0.30 : 0.42) * (1 + 0.5 * cupC) * (tubeRimR > 0 ? Clamp(cfg.corollaTubeWidth, 0.2, 2) : 1);
          double cup = Mix(0.16, 0.42, cupC) * Mix(1, 0.35, (cupX - cupC) / 0.5);
          Vec3 c0 = cBase, c1 = cTip;
          double dOut = pitchOut, dUp = pitchUp;
          if (isZygo && wh == 0) {
            if (k == 0) {
              pLenUse *= lipS;
              pHw *= !IsNull(cfg.labellumScale) ? lipS * 1.07 : 1.48;
              cup = lipS < 1 ? 0.75 : 0.36;
              c0 = lipCol;
              c1 = hasLip ? vector3::Lerp(lipCol, cTip, 0.3) : cTip;
              dOut = 0.92;
              dUp = 0.38;
            } else if (k == 1 || k == pCnt - 1) {
              pLenUse *= 1.05;
              pHw *= 0.72;
              dOut = 0.96;
              dUp = 0.28;
            } else {
              pLenUse *= 0.95;
              dOut = 0.65;
              dUp = 0.75;
            }
          }
          if (pj) {
            pLenUse *= 1 + pj->petal * 0.22 * ph(1);
            pHw *= 1 + pj->petal * 0.18 * ph(2);
            dUp += pj->petal * 0.15 * ph(3);
          }
          const Vec3 pDir = vector3::Norm(vector3::Add(vector3::Scale(rad, dOut), vector3::Scale(pd, dUp)));
          const Vec3 pStart = tubeRimR > 0 ? vector3::AddS(lobeOrigin, rad, tubeRimR * 0.95) : sock.pos;
          emitPetal(pStart, pDir, vector3::Norm(vector3::Cross(pd, rad)), pLenUse, pHw, c0, c1, sock.wind, sock.order, sock.ao, cup,
                    Clamp(js::OrElse(cfg.petalApexShape, 0), 0, 1), Clamp(js::OrElse(cfg.petalCurl, 0), 0, 1));
        }
      }
      const double tw = Clamp(cfg.corollaTubeWidth, 0.2, 2);
      if (tubeRimR > 0 && tw < 1)
        emitSphere(lobeOrigin, tubeRimR * 0.55, tubeRimR * 0.55, HexRgb(cfg.floralCenterColor.view()), sock.wind, sock.order, sock.ao, 3, 5);
      else
        emitSphere(sock.pos, pL * 0.22, pL * 0.22, HexRgb(cfg.floralCenterColor.view()), sock.wind, sock.order, sock.ao, 3, 5);
    }
    if (fruit > 0.12) {
      const double fR = cfg.fruitScale * fruit * scM;
      PericarpOpt o;
      o.maxR = fR;
      o.elong = cfg.fruitElongation;
      o.peak = cfg.fruitPeak;
      o.taper = cfg.fruitTaper;
      o.pInd = cfg.fruitPolarIndent;
      o.ribK = js::Round(cfg.fruitRibCount);
      o.ribD = cfg.fruitRibDepth;
      o.flat = cfg.fruitFlatness;
      o.lom = cfg.fruitLoment;
      o.fGrav = noFruitGrav ? 0 : cfg.fruitGrav;
      o.fCurve = cfg.fruitCurve;
      o.packed = cfg.fruitAggregation == FruitAggregation::PackedDrupelets;
      o.groundRest = !asTemplate && cfg.prostrate > 0.35 && fR > 0.08;
      o.noCalyx = cfg.inflorescenceType == InflorescenceType::Strobilus;
      const Tip res = emitPericarp(sock.pos, pd, o, fCol, sock.wind, sock.order, sock.ao);
      if (cfg.inflorescenceType == InflorescenceType::Solitary && cfg.terminalOrgan == TerminalOrgan::VegetativeCrown)
        emitTermOrgan(res.tipPos, res.tipDir, fR * 2.2, TerminalOrgan::VegetativeCrown, sock.wind, sock.order, sock.ao);
    }
  }

  void buildScaffold(const Site& site, double bloom, double fruit, double ripe) {
    const InflorescenceType type = cfg.inflorescenceType;
    const Vec3 stalkC = HexRgb(cfg.stalkColor.view());
    const Vec3 pedD = vector3::Norm(vector3::Add(site.dir, vector3::Scale(g.gravDir, g.sensedGravity * cfg.peduncleGrav * 0.85)));
    const Vec3 sr = InitNormal(pedD);
    const Sock ss = sockOf(site);
    if (cfg.spatheWrap > 0.08) {
      const double sLen = js::Max(0.08, cfg.petalLength * (3.2 / 1.65)) * cfg.spatheWrap;
      const auto frame = petalFrame(vector3::Norm(vector3::Add(pedD, vector3::Scale(sr, 0.28))), vector3::Norm(vector3::Cross(pedD, sr)), sLen);
      auto build = [&]() { emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, 0.48, petalRgb, Vec3{1, 1, 1}, {0, 0, 0}, 0, 1, 0.42); };
      organInstance(Spathe, 0, 0, build, site.pos, frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, ss, false);
    }
    if (type == InflorescenceType::Solitary || type == InflorescenceType::Strobilus) {
      const bool isRest = type == InflorescenceType::Solitary && cfg.prostrate > 0.35 && cfg.fruitScale > 0.08;
      const Vec3 headP = site.hasCulm || isRest ? site.pos
                                                : vector3::AddS(site.pos, pedD, type == InflorescenceType::Strobilus ? 0.05 : cfg.peduncleLen * 0.55);
      const double pedR0 = Clamp(cfg.fruitScale * 0.25, 0.0015, 0.005);
      if (!site.hasCulm && !isRest)
        stalk(site.pos, headP, pedR0, pedR0 * 0.8, type == InflorescenceType::Strobilus ? HexRgb(cfg.barkColor.view()) : stalkC, site.wind,
              site.order, site.occlusion, 0.06);
      const Vec3 uD = vector3::Norm(vector3::Add(vector3::Scale(pedD, 0.42), vector3::Scale(g.gravDir, g.sensedGravity * cfg.fruitGrav * 0.88)));
      emitUnit({headP, uD, sr, site.wind, site.order, site.occlusion}, type == InflorescenceType::Strobilus ? 0 : bloom,
               type == InflorescenceType::Strobilus ? js::Max(0.5, fruit) : fruit, ripe);
      return;
    }
    if (type == InflorescenceType::Capitulum) {
      const double capR = cfg.capitulumRadius;
      const bool hasCap = !IsNull(capR);
      const double sc = hasCap ? capR / 0.055 : Clamp(js::Max(0.55, g.effLeafSz * 1.4), 0.55, 1.8);
      Vec3 headP = site.hasCulm ? site.pos : vector3::AddS(site.pos, pedD, 0.08 * sc);
      if (hasCap && !site.hasCulm && site.stem) {
        const double neck = js::Max(0.08 * sc, cfg.peduncleLen);
        const Grower::Stem& st = *site.stem;
        const Vec3 ctrl = vector3::AddS(st.pos, st.dir, neck * 0.7);
        headP = vector3::AddS(ctrl, pedD, neck * 0.6);
        stalk(st.pos, headP, st.radius, js::Max(st.radius, capR * 0.12), stalkC, site.wind, site.order, site.occlusion, 0, ctrl, 10);
      } else if (!site.hasCulm)
        stalk(site.pos, headP, 0.005 * sc, 0.004 * sc, stalkC, site.wind, site.order, site.occlusion);
      if (hasCap)
        emitSphereAxis(headP, pedD, capR, capR * 0.4, HexRgb(cfg.discColor.view()), site.wind, site.order, site.occlusion, 5, 16);
      else
        emitSphere(headP, 0.055 * sc, 0.026 * sc, HexRgb(cfg.discColor.view()), site.wind, site.order, site.occlusion);
      const Vec3 rayRgb = HexRgb(cfg.rayColor.view());
      const double nRays = js::Max(3, js::Round(cfg.rayCount));
      const double rayL = hasCap ? capR * cfg.rayLengthRatio : 0.12 * sc;
      const double rayW = hasCap ? js::Min(capR * 0.5, (2 * js::PI * capR / nRays) * 1.4) : 0.028 * sc;
      for (double r = 0; r < nRays; r++) {
        const Vec3 rad = vector3::RotAxis(sr, pedD, (r / nRays) * js::PI * 2);
        const auto frame = petalFrame(rad, vector3::Norm(vector3::Cross(pedD, rad)), rayL);
        auto build = [&]() {
          emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, rayW / rayL, rayRgb, vector3::Lerp(rayRgb, {1, 1, 0.5}, 0.3), {0, 0, 0}, 0, 1);
        };
        organInstance(Ray, 0, 0, build, vector3::AddS(headP, rad, 0.044 * sc), frame[0], frame[1], frame[2], NO_BEND, flowerTimeline, ss, false);
      }
      return;
    }
    if (type == InflorescenceType::Umbel) {
      const Vec3 apex = vector3::AddS(site.pos, pedD, cfg.peduncleLen);
      stalk(site.pos, apex, 0.006, 0.004, stalkC, site.wind, site.order, site.occlusion);
      const double nU = js::Max(4, js::Round(cfg.unitsPerTier)), rL = js::Max(0.06, cfg.peduncleLen * 0.45);
      for (double k = 0; k < nU; k++) {
        const Vec3 rad = vector3::RotAxis(sr, pedD, (k / nU) * js::PI * 2);
        const Vec3 rD = vector3::Norm(vector3::Add(vector3::Scale(pedD, 0.55), vector3::Scale(rad, 0.84)));
        const Vec3 tip = vector3::AddS(apex, rD, rL);
        stalk(apex, tip, 0.003, 0.002, stalkC, site.wind, site.order, site.occlusion, 0.05);
        emitUnit({tip, rD, vector3::Norm(vector3::Cross(pedD, rad)), site.wind, site.order, site.occlusion}, bloom, fruit, ripe, 0.82);
      }
      return;
    }
    const bool spikelets = type == InflorescenceType::Raceme && site.hasCulm && g.meristem == MeristemLayout::CaespitoseTussock;
    const int steps = 9;
    const double totL = spikelets ? js::Max(0.28, g.effLeafSz * 0.32) : cfg.peduncleLen;
    Vec3 rp = site.pos, rd = vector3::Norm(site.dir), rn = InitNormal(rd);
    std::vector<Vec3> pts = {rp}, dirs = {rd}, norms = {rn};
    for (int s = 1; s <= steps; s++) {
      const double u = static_cast<double>(s) / steps;
      const Vec3 steer = vector3::Add(vector3::Scale(vector3::Perp(g.gravDir, rd), g.sensedGravity * cfg.peduncleGrav * (0.65 + u * 1.45) * 0.85),
                                      vector3::Scale(vector3::Perp(g.lightDir, rd), (1 - js::Abs(cfg.peduncleGrav) * Clamp(g.sensedGravity, 0, 1)) * 0.25));
      const double sm = vector3::Len(steer);
      if (sm > 1e-5) {
        const double ang = js::Min(0.45, sm);
        const Vec3 nd = vector3::Norm(vector3::Add(vector3::Scale(rd, js::Cos(ang)), vector3::Scale(vector3::Scale(steer, 1 / sm), js::Sin(ang))));
        rn = Transport(rd, rn, nd);
        rd = nd;
      }
      rp = vector3::AddS(rp, rd, totL / steps);
      pts.push_back(rp);
      dirs.push_back(rd);
      norms.push_back(rn);
    }
    const double bR = type == InflorescenceType::TieredWhorl ? 0.028
                                                             : (type == InflorescenceType::Panicle ? js::Max(0.007, cfg.fruitScale * 0.16) : 0.007);
    const double pedR = js::Max(0.0025, cfg.fruitScale * 0.07);
    for (int s = 0; s < steps; s++)
      stalk(pts[size_t(s)], pts[size_t(s) + 1], Mix(bR, bR * 0.45, static_cast<double>(s) / steps),
            Mix(bR, bR * 0.45, static_cast<double>(s + 1) / steps), stalkC, site.wind, site.order, site.occlusion, 0);
    struct Smp {
      Vec3 p, d, n;
    };
    auto sample = [&](double u) {
      const double f = Clamp(u, 0, 1) * steps;
      const int i0 = static_cast<int>(js::Min(steps - 1, js::Floor(f)));
      const double t = f - i0;
      return Smp{vector3::Lerp(pts[size_t(i0)], pts[size_t(i0) + 1], t), vector3::Norm(vector3::Lerp(dirs[size_t(i0)], dirs[size_t(i0) + 1], t)),
                 vector3::Norm(vector3::Lerp(norms[size_t(i0)], norms[size_t(i0) + 1], t))};
    };
    const double tiers = js::Round(cfg.whorlTiers), perT = js::Round(cfg.unitsPerTier);
    if (type == InflorescenceType::TieredWhorl) {
      double u0 = 0.2;
      if (g.gravityScale > 0.05)
        for (int s = 1; s <= steps; s++)
          if (vector3::Dot(dirs[size_t(s)], g.gravDir) > 0.35) {
            u0 = js::Max(0.2, js::Min(0.6, static_cast<double>(s) / steps));
            break;
          }
      for (double t = 0; t < tiers; t++) {
        const Smp sp = sample(Mix(u0, u0 + 0.52 * (1 - u0) / 0.8, tiers > 1 ? t / (tiers - 1) : 0.5));
        const double arc = Deg2rad(Clamp(cfg.unitArcDeg, 30, 360));
        const bool full = arc > 6.2;
        for (double k = 0; k < perT; k++) {
          const double az = t * (full ? 1.15 : js::PI * 0.8) + (full ? (k / perT) * arc : (k / js::Max(1, perT - 1) - 0.5) * arc);
          const Vec3 rad = vector3::RotAxis(sp.n, sp.d, az);
          const Vec3 oD = vector3::Norm(vector3::Add(vector3::Scale(rad, cfg.unitSplay), vector3::Scale(sp.d, cfg.unitAlong)));
          emitUnit({vector3::AddS(sp.p, rad, bR * 1.05), oD, vector3::Norm(vector3::Cross(sp.d, rad)), site.wind, site.order, site.occlusion}, bloom,
                   js::Max(0.35, fruit), ripe, Mix(1.06, 0.78, t / js::Max(1, tiers)));
        }
      }
      const Smp tip = sample(1);
      emitTermOrgan(tip.p, tip.d, totL * 0.35, cfg.terminalOrgan, site.wind, site.order, site.occlusion);
    } else if (type == InflorescenceType::Panicle) {
      for (double t = 0; t < tiers; t++) {
        const double u = Mix(0.16, 0.94, tiers > 1 ? t / (tiers - 1) : 0.5), env = Mix(1, 0.24, js::Pow(u, 0.85));
        const Smp sp = sample(u);
        const double rU = js::Max(2, js::Round(perT * env)), lL = totL * 0.24 * env;
        for (double k = 0; k < rU; k++) {
          const Vec3 rad = vector3::RotAxis(sp.n, sp.d, t * 1.618 + (k / rU) * js::PI * 2);
          const Vec3 lD = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.85), vector3::Scale(sp.d, 0.52)));
          const Vec3 subP = vector3::AddS(sp.p, lD, lL);
          stalk(sp.p, subP, pedR, pedR * 0.8, stalkC, site.wind, site.order, site.occlusion, 0);
          const Vec3 bD = vector3::Norm(vector3::Add(vector3::Scale(lD, 0.35), vector3::Scale(g.gravDir, g.sensedGravity * cfg.fruitGrav * 0.85)));
          emitUnit({subP, bD, vector3::Norm(vector3::Cross(sp.d, rad)), site.wind, site.order, site.occlusion}, bloom, js::Max(0.4, fruit), ripe, Mix(1.05, 0.82, u));
        }
      }
      const Smp tip = sample(1);
      emitUnit({tip.p, tip.d, tip.n, site.wind, site.order, site.occlusion}, bloom, js::Max(0.4, fruit), ripe, 0.85);
    } else if (type == InflorescenceType::Raceme) {
      const double cnt = spikelets ? 44 : js::Max(4, tiers * 2);
      for (double k = 0; k < cnt; k++) {
        const double u = Mix(0.10, 0.94, k / js::Max(1, cnt - 1));
        const Smp sp = sample(u);
        const Vec3 rad = vector3::RotAxis(sp.n, sp.d, k * 2.39996);
        const Vec3 oD = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.7), vector3::Scale(sp.d, 0.7)));
        if (spikelets) {
          const double sL = 0.03 * js::Max(0.7, g.effLeafSz) * (1 - u * 0.35);
          const double brL = totL * 0.16 * (1 - u) * JsMod(k * 0.618034, 1);
          const Vec3 sP = vector3::AddS(sp.p, rad, brL);
          const Vec3 sD = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.3), vector3::Scale(sp.d, 0.95)));
          if (brL > 0.004) stalk(sp.p, sP, 0.0012, 0.001, stalkC, site.wind, site.order, site.occlusion, 0);
          const auto frame = petalFrame(sD, vector3::Norm(vector3::Cross(sp.d, rad)), sL);
          auto build = [&]() {
            const Vec3 sc0 = HexRgb(cfg.spikeletColor.view());
            emitPetal({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, 1, 0.32, Cat(sc0, HexRgb(cfg.spikeletRipeColor.view())), vector3::Lerp(sc0, {1, 1, 1}, 0.45),
                      {0, 0, 0}, 0, 1);
          };
          organInstance(Spikelet, 0, 1, build, sP, frame[0], frame[1], frame[2], NO_BEND, spikeletTimeline, ss, false);
        } else {
          const Vec3 subP = vector3::AddS(sp.p, oD, 0.04);
          stalk(sp.p, subP, 0.0025, 0.002, stalkC, site.wind, site.order, site.occlusion, 0);
          const Vec3 fD = vector3::Norm(vector3::Add(oD, vector3::Scale(g.gravDir, g.sensedGravity * cfg.fruitGrav * 0.85)));
          emitUnit({subP, fD, vector3::Norm(vector3::Cross(sp.d, rad)), site.wind, site.order, site.occlusion}, bloom, fruit, ripe, Mix(1, 0.72, u));
        }
      }
      if (cfg.terminalOrgan != TerminalOrgan::None) {
        const Smp tip = sample(1);
        emitTermOrgan(tip.p, tip.d, totL * 0.32, cfg.terminalOrgan, site.wind, site.order, site.occlusion);
      }
    }
  }

  // the sites
  static int nearestIn(const std::vector<Node*>& nodes, const Vec3& p) {
    int bi = 0;
    double bd = js::POSITIVE_INFINITY;
    for (size_t i = 0; i < nodes.size(); i++) {
      const double dd = vector3::Len(vector3::Sub(nodes[i]->pos, p));
      if (dd < bd) {
        bd = dd;
        bi = static_cast<int>(i);
      }
    }
    return bi;
  }
  Site lastYearSite(const Site& st) const {
    if (st.lastYear) return *st.lastYear; // a site on a cluster: its template's
    const Node* nd = st.node;
    const std::vector<Node*>* axisNodes = st.axisN;
    if (!nd || !axisNodes || axisNodes->empty() || st.hasCulm) return st;
    auto indexOf = [&](const Node* q) {
      for (size_t i = 0; i < axisNodes->size(); i++)
        if ((*axisNodes)[i] == q) return static_cast<int>(i);
      return -1;
    };
    const Node* p = nullptr;
    if (nd->formedAt - (*axisNodes)[0]->formedAt >= 1.5)
      for (const Node* q : *axisNodes)
        if (q->formedAt <= nd->formedAt - 0.5 && q->formedAt >= nd->formedAt - 1.5 && (!p || js::Abs(q->formedAt - nd->formedAt + 1) < js::Abs(p->formedAt - nd->formedAt + 1))) p = q;
    if (!p) {
      const int i = indexOf(nd);
      p = i > 0 ? (*axisNodes)[size_t(i) - 1] : nullptr;
    }
    if (!p) return st;
    for (int i = indexOf(p); i > 0 && vector3::Len(vector3::Sub(p->pos, nd->pos)) < fruitLen * 1.1;) p = (*axisNodes)[size_t(--i)];
    const Vec3 ax = vector3::Cross(nd->dir, p->dir);
    const double sa = vector3::Len(ax), ca = Clamp(vector3::Dot(nd->dir, p->dir), -1, 1);
    auto turn = [&](const Vec3& v) {
      return vector3::RotAxis(sa > 1e-9 ? vector3::RotAxis(v, vector3::Scale(ax, 1 / sa), js::Atan2(sa, ca)) : v, p->dir, 2.39996);
    };
    const double k = p->radius / js::Max(1e-9, nd->radius);
    auto at = [&](const Vec3& q) { return vector3::Add(p->pos, vector3::Scale(turn(vector3::Sub(q, nd->pos)), k)); };
    Site o = st;
    o.pos = at(st.pos);
    o.dir = vector3::Norm(turn(st.dir));
    o.wind = p->wind;
    o.occlusion = p->occlusion;
    if (st.stem) o.stem = Grower::Stem{at(st.stem->pos), vector3::Norm(turn(st.stem->dir)), st.stem->radius * k};
    return o;
  }
  // what a site rides on: the node of its axis nearest it, or for a site on a twig
  // cluster the node the cluster grows from, moved as the cluster's base is
  std::map<const Branch*, int32_t> clusterCars;
  int32_t siteCarrier(const Site& st) {
    const Branch* br = st.branch;
    if (!br) return -1;
    if (br->inCluster && g.hasPlaced) {
      const Branch* root = br->clusterRoot;
      if (!root->parentBr) return -1;
      auto it = clusterCars.find(root);
      if (it == clusterCars.end()) it = clusterCars.emplace(root, g.carAt(root->parentBr->nodes[size_t(root->parentIdx)], root->cluster->base)).first; // NOLINT(bugprone-unchecked-optional-access): every cluster root has its cluster (cutClusters)
      return it->second;
    }
    const Node* best = nullptr;
    double bd = js::POSITIVE_INFINITY;
    for (const Node* nd : br->nodes) {
      const double d = vector3::Len(vector3::Sub(nd->pos, st.pos));
      if (d < bd) {
        bd = d;
        best = nd;
      }
    }
    return best ? g.carOf(best) : -1;
  }

  void run();
};

void ReproPass::run() {
  colImm = HexRgb(cfg.fruitImmatureColor.view());
  colMat = HexRgb(cfg.fruitMatureColor.view());
  bractRgb = HexRgb(cfg.bractColor.view());
  petalRgb = HexRgb(cfg.petalColor.view());
  plantYear = ComputePlantYear(cfg);
  const double ripeT = plantYear.ripeT;
  auto yr = [&](double s) { return plantYear.yr(s); };
  fallT = !IsNull(cfg.fruitFallTime) ? js::Max(cfg.fruitFallTime, ripeT) : ripeT + 0.25;
  flowerTimeline = {yr(0.08), yr(0.34), yr(0.34), yr(0.60)};
  fruitTimeline = {yr(0.42), yr(0.77), yr(0.82), fallT};
  coneTimeline = {yr(0.34), yr(0.82), yr(0.82), fallT};
  spikeletTimeline = {yr(0.08), yr(0.34), ripeT, fallT};
  stalkTimeline = {yr(0), yr(0.08), fallT, fallT};
  double tMax = -js::POSITIVE_INFINITY, tMin = js::POSITIVE_INFINITY;
  for (const Timeline* t : {&flowerTimeline, &fruitTimeline, &coneTimeline, &spikeletTimeline, &stalkTimeline})
    for (const double v : *t) {
      tMax = js::Max(tMax, v);
      tMin = js::Min(tMin, v);
    }
  cycles = {0};
  if (tMax > 1) cycles.push_back(-1);
  if (tMin < 0) cycles.push_back(1);
  fruitR0 = js::Max(0.002, cfg.fruitScale);
  fruitLen = js::Max(0.004, fruitR0 * 2 * cfg.fruitElongation);
  fruitRings = (js::Round(cfg.fruitRibCount) >= 8 || cfg.fruitPolarIndent > 0.15) ? 10 : (fruitR0 < 0.02 && cfg.fruitElongation < 1.8 ? 6 : 8);

  const bool isRibbed = cfg.crossSectionMode == CrossSectionMode::Ribbed;
  const double ageYears = g.ageYears, yearsToMaturity = g.yearsToMaturity, age = g.age;
  std::vector<Branch*>& branches = g.branches;
  PRNG& reproRNG = g.reproRNG;
  const double flowerOn = Clamp((age - 0.45) / 0.25, 0, 1);
  if (!(cfg.inflorescenceType != InflorescenceType::None && flowerOn > 0)) return;
  // the candidates point at the very sites later steps move and key, so they must not relocate
  std::deque<Site> store;
  std::vector<Site*> candPtrs;
  std::vector<Site*> sites;
  auto add = [&](const Site& s) {
    store.push_back(s);
    sites.push_back(&store.back());
  };
  if (g.meristem == MeristemLayout::ApicalRosette && !branches.empty()) {
    Branch& trunk = *branches[0];
    Node* tip = trunk.nodes.back();
    if (cfg.inflPos == InflPos::Axillary) {
      const double nS = !IsNull(cfg.maxInflorescences) ? js::Max(0, js::Round(cfg.maxInflorescences)) : 4;
      Node* nd = trunk.nodes[static_cast<size_t>(js::Max(0, static_cast<double>(trunk.nodes.size()) - 2))];
      const double az0 = reproRNG.range(0, js::PI * 2);
      for (double k = 0; k < nS; k++) {
        const Vec3 rad = vector3::RotAxis(nd->normal, nd->dir, az0 + (k / js::Max(1, nS)) * js::PI * 2 + reproRNG.nextSigned() * 0.3);
        Site s;
        s.pos = vector3::AddS(nd->pos, rad, nd->radius * 0.95);
        s.dir = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.9), vector3::Scale(nd->dir, 0.15)));
        s.wind = nd->wind;
        s.order = 1;
        s.occlusion = nd->occlusion;
        s.node = nd;
        s.axisN = &trunk.nodes;
        add(s);
      }
    } else {
      const Vec3 rad = vector3::RotAxis(tip->normal, tip->dir, reproRNG.range(0, js::PI * 2));
      Site s;
      s.pos = vector3::AddS(tip->pos, tip->dir, tip->radius * 0.6);
      s.dir = vector3::Norm(vector3::Add(tip->dir, vector3::Scale(rad, 0.35)));
      s.wind = tip->wind;
      s.order = 1;
      s.occlusion = tip->occlusion;
      s.node = tip;
      s.axisN = &trunk.nodes;
      add(s);
    }
    for (size_t k = 0; k < sites.size(); k++) {
      Site& st = *sites[k];
      st.key = Hash32(cfg.seed, static_cast<double>(k), 0x666b) / 4294967296.0;
      st.appear = (0.45 + 0.25 * st.key) * yearsToMaturity;
      st.tagK = static_cast<int>(k);
      if (trunk.tubeI >= 0) st.anchorTube = trunk.tubeI;
    }
  } else if (!branches.empty()) {
    const double maxS0 = !IsNull(cfg.maxInflorescences) ? js::Max(0, js::Round(cfg.maxInflorescences))
                                                        : (cfg.inflorescenceType == InflorescenceType::Panicle ? 7 : (cfg.inflorescenceType == InflorescenceType::TieredWhorl ? 3 : 24));
    const bool biasH = !IsNull(cfg.inflHeightBias);
    const double restGap = cfg.inflorescenceType == InflorescenceType::Solitary && cfg.prostrate > 0.35 && cfg.fruitScale > 0.08
                               ? cfg.fruitScale * 2.3
                               : 0;
    const bool recOn = g.recOn;
    const double maxS = biasH || restGap > 0 || recOn ? js::POSITIVE_INFINITY : maxS0;
    const double tgtOrd = js::Max(0, g.effMaxOrd - 1);
    auto nS = [&]() { return static_cast<double>(sites.size()); };
    for (Branch* brp : g.matureList) {
      Branch& br = *brp;
      const std::vector<Node*>& matureNodes = br.nodesM; // the mature plant's
      auto push = [&](Site s) {
        s.branch = brp;
        s.axisN = &br.nodesM;
        add(s);
      };
      if (nS() >= maxS || matureNodes.size() < 2) continue;
      reproRNG.setState(Nz(Hash32(br.seed, 0x666c77)));
      if (cfg.inflPos == InflPos::Cauliflorous && br.order == 0) {
        for (size_t i = 2; i + 1 < matureNodes.size(); i += 2)
          if (nS() < maxS && reproRNG.next() < 0.48) {
            Node* nd = matureNodes[i];
            const Vec3 rad = vector3::RotAxis(nd->normal, nd->dir, reproRNG.range(0, 6.28));
            Site s;
            s.pos = vector3::AddS(nd->pos, rad, nd->radius * 0.95);
            s.dir = rad;
            s.wind = nd->wind;
            s.order = 0.8;
            s.occlusion = nd->occlusion;
            s.node = nd;
            push(s);
          }
      } else if (cfg.inflPos == InflPos::Axillary) {
        const double prob = cfg.prostrate > 0.35 ? 0.55 : (cfg.inflorescenceType == InflorescenceType::Panicle ? 0.45 : 0.72);
        for (const int ci : br.childrenM)
          if (nS() < maxS && (reproRNG.next() < prob || recOn)) {
            Node* nd = matureNodes[size_t(ci)];
            const Vec3 rad = vector3::RotAxis(nd->normal, nd->dir, reproRNG.range(0, 6.28));
            Site s;
            s.pos = vector3::AddS(nd->pos, rad, nd->radius * 0.9);
            s.dir = vector3::Norm(vector3::Add(vector3::Scale(rad, 0.75), vector3::Scale(nd->dir, 0.25)));
            s.wind = nd->wind;
            s.order = br.order + 0.8;
            s.occlusion = nd->occlusion;
            s.node = nd;
            push(s);
          }
      } else if (br.order >= js::Max(0, tgtOrd - 1) && (reproRNG.next() < cfg.apexFlowerProb || recOn)) {
        if (cfg.inflorescenceType == InflorescenceType::Strobilus) {
          Node* nd = matureNodes[size_t(js::Floor(static_cast<double>(matureNodes.size()) * 0.68))];
          Site s;
          s.pos = nd->pos;
          s.dir = nd->dir;
          s.wind = nd->wind;
          s.order = br.order + 0.8;
          s.occlusion = nd->occlusion;
          s.node = nd;
          push(s);
          continue;
        }
        Node* nd = matureNodes.back();
        const double capLen = nd->radius * (isRibbed ? 0.95 : 0.65);
        const double nF = js::Max(1, js::Round(cfg.flowersPerApex));
        if (nF == 1) {
          Vec3 fd = nd->dir;
          if (cfg.apexFlowerTiltDeg > 0) {
            const Vec3 tAx = vector3::RotAxis(nd->normal, nd->dir, reproRNG.range(0, js::PI * 2));
            fd = vector3::Norm(vector3::RotAxis(nd->dir, tAx, Deg2rad(cfg.apexFlowerTiltDeg)));
          }
          Site s;
          s.pos = vector3::AddS(nd->pos, nd->dir, capLen);
          s.dir = fd;
          s.wind = nd->wind;
          s.order = br.order + 0.8;
          s.occlusion = nd->occlusion;
          s.node = nd;
          s.stem = Grower::Stem{nd->pos, nd->dir, nd->radius};
          push(s);
        } else {
          const double phi = Deg2rad(cfg.apexFlowerAngleDeg), az0 = reproRNG.range(0, js::PI * 2);
          for (double f = 0; f < nF && nS() < maxS; f++) {
            double a = az0 + (f / nF) * js::PI * 2 + reproRNG.nextSigned() * (js::PI / nF) * 0.5;
            if (isRibbed) a = (js::Round((a / (js::PI * 2)) * cfg.ribCount) / cfg.ribCount) * js::PI * 2;
            const Vec3 rad = vector3::RotAxis(nd->normal, nd->dir, a);
            Site s;
            s.pos = vector3::Add(vector3::AddS(nd->pos, nd->dir, js::Cos(phi) * capLen), vector3::Scale(rad, js::Sin(phi) * nd->radius));
            s.dir = vector3::Norm(vector3::Add(vector3::Scale(nd->dir, js::Cos(phi)), vector3::Scale(rad, js::Sin(phi))));
            s.wind = nd->wind;
            s.order = br.order + 0.8;
            s.occlusion = nd->occlusion;
            s.node = nd;
            push(s);
          }
        }
      }
    }
    if (recOn) {
      g.hasSiteCands = true;
      std::vector<Site*> cands;
      const std::set<const Branch*> shownC(branches.begin(), branches.end());
      for (Site* stp : sites) {
        const Site& st = *stp;
        const Branch* br = st.branch;
        if (!br || !br->inCluster || !shownC.contains(br)) continue;
        const std::vector<Node*>& matureNodes = br->nodesM;
        const int bi = nearestIn(matureNodes, st.pos);
        if (matureNodes[size_t(bi)]->formedAt > ageYears && bi != static_cast<int>(matureNodes.size()) - 1) continue;
        const Node* tipN = br->nodes.back();
        if (matureNodes[size_t(bi)]->formedAt > ageYears) {
          Site s = st;
          s.pos = vector3::Add(tipN->pos, vector3::Sub(st.pos, matureNodes[size_t(bi)]->pos));
          s.occlusion = tipN->occlusion;
          store.push_back(s);
          cands.push_back(&store.back());
        } else
          cands.push_back(stp);
      }
      if (nS() > maxS0 && !biasH && !(restGap > 0)) sites.resize(static_cast<size_t>(maxS0));
      candPtrs = cands;
    }
    if (ageYears < yearsToMaturity - 1e-9) {
      const std::set<const Branch*> shownA(branches.begin(), branches.end());
      size_t w0 = 0;
      for (size_t k = 0; k < sites.size(); k++) {
        Site& st = *sites[k];
        const Branch* br = st.branch;
        if (!br || !shownA.contains(br)) continue;
        const std::vector<Node*>& matureNodes = br->nodesM;
        const std::vector<Node*>& shownNodes = br->nodes;
        const int bi = nearestIn(matureNodes, st.pos);
        if (matureNodes[size_t(bi)]->formedAt > ageYears && bi != static_cast<int>(matureNodes.size()) - 1) continue;
        st.shownHeight = matureNodes[size_t(bi)]->formedAt > ageYears ? g.heightOf(vector3::Add(shownNodes.back()->pos, vector3::Sub(st.pos, matureNodes[size_t(bi)]->pos))) : g.heightOf(st.pos);
        sites[w0++] = &st;
      }
      sites.resize(w0);
    }
    auto siteH = [&](const Site& st) { return !IsUndef(st.shownHeight) ? st.shownHeight : g.heightOf(st.pos); };
    if (cfg.inflHeightMin > 0 && !sites.empty()) {
      double h0 = js::POSITIVE_INFINITY, h1 = -js::POSITIVE_INFINITY;
      for (const Site* st : sites) {
        const double h = siteH(*st);
        h0 = js::Min(h0, h);
        h1 = js::Max(h1, h);
      }
      const double cut = h0 + Clamp(cfg.inflHeightMin, 0, 0.95) * (h1 - h0);
      std::vector<Site*> kept;
      for (Site* st : sites)
        if (siteH(*st) >= cut) kept.push_back(st);
      sites = kept;
    }
    if (biasH && nS() > maxS0) {
      double h0 = js::POSITIVE_INFINITY, h1 = -js::POSITIVE_INFINITY;
      for (const Site* st : sites) {
        const double h = siteH(*st);
        h0 = js::Min(h0, h);
        h1 = js::Max(h1, h);
      }
      const double k = 4 * Clamp(cfg.inflHeightBias, -1, 1), span = js::Max(1e-6, h1 - h0);
      struct K {
        size_t i;
        double key;
      };
      std::vector<K> keyed;
      for (size_t i = 0; i < sites.size(); i++)
        keyed.push_back({i, js::Log(js::Max(1e-12, reproRNG.next())) / js::Exp(k * (siteH(*sites[i]) - h0) / span)});
      std::sort(keyed.begin(), keyed.end(), [](const K& a, const K& b) { return a.key != b.key ? a.key > b.key : a.i < b.i; });
      keyed.resize(static_cast<size_t>(maxS0));
      std::sort(keyed.begin(), keyed.end(), [](const K& a, const K& b) { return a.i < b.i; });
      std::vector<Site*> kept;
      kept.reserve(keyed.size());
      for (const K& e : keyed) kept.push_back(sites[e.i]);
      sites = kept;
    }
    if (restGap > 0) {
      struct O {
        size_t i;
        uint32_t key;
      };
      std::vector<O> order;
      for (size_t i = 0; i < sites.size(); i++) order.push_back({i, Hash32(cfg.seed, static_cast<double>(i), 0x72657374)});
      std::sort(order.begin(), order.end(), [](const O& a, const O& b) { return a.key != b.key ? a.key < b.key : a.i < b.i; });
      std::vector<Site*> keep;
      for (const O& e : order) {
        if (static_cast<double>(keep.size()) >= maxS0) break;
        bool ok = true;
        for (const Site* k2 : keep)
          if (!(vector3::Len(vector3::Sub(k2->pos, sites[e.i]->pos)) > restGap)) {
            ok = false;
            break;
          }
        if (ok) keep.push_back(sites[e.i]);
      }
      sites = keep;
    }
    const std::set<const Branch*> shownSet(branches.begin(), branches.end());
    std::map<std::pair<double, int>, int> nOn;
    size_t w = 0;
    for (size_t k = 0; k < sites.size(); k++) {
      Site& st = *sites[k];
      Branch* br = st.branch;
      if (!br || !shownSet.contains(br)) continue;
      const std::vector<Node*>& matureNodes = br->nodesM;
      const int bi = nearestIn(matureNodes, st.pos);
      if (matureNodes[size_t(bi)]->formedAt > ageYears) {
        if (bi != static_cast<int>(matureNodes.size()) - 1) continue;
        const Node* tipN = br->nodes.back();
        st.pos = vector3::Add(tipN->pos, vector3::Sub(st.pos, matureNodes[size_t(bi)]->pos));
        st.occlusion = tipN->occlusion;
      }
      const int m = nOn[{br->seed, bi}]++;
      st.phenologyOffset = Hash32(br->seed, bi, m, 0x7068) / 4294967296.0 * 2 - 1;
      st.hasUid = true;
      st.uid = Hash32(br->seed, bi, m, 0x756e);
      st.key = Hash32(br->seed, bi, m, 0x666b) / 4294967296.0;
      const bool apex = bi == static_cast<int>(matureNodes.size()) - 1 && !br->inCluster && br->tubeI >= 0;
      st.appear = js::Max(apex ? g.axisI(*br)[0] : g.formedI(*matureNodes[size_t(bi)])[0], (0.45 + 0.25 * st.key) * yearsToMaturity);
      if (apex) st.anchorTube = br->tubeI;
      st.matureNodeIndex = bi;
      sites[w++] = &st;
    }
    sites.resize(w);
  } else {
    const int culms = g.meristem == MeristemLayout::CaespitoseTussock ? 6 : (g.waterY > 0.05 ? 3 : 1);
    for (int c = 0; c < culms; c++) {
      const double a = (static_cast<double>(c) / culms) * js::PI * 2 + reproRNG.nextSigned() * 0.35;
      const double rb = cfg.crownRadius * reproRNG.range(0.05, 0.55);
      const Vec3 radSub = vector3::Add(vector3::Scale(g.sideAxisX, js::Cos(a)), vector3::Scale(g.sideAxisZ, js::Sin(a)));
      const Vec3 p0 = vector3::AddS(vector3::Scale(radSub, rb), g.upAxis, 0.01);
      double baseH = NAN;
      if (g.waterY > 0.05) {
        baseH = g.waterY + (cfg.buoyancy <= 0.2 ? g.effLeafSz * reproRNG.range(0.6, 0.95) : 0.36 + reproRNG.range(0, 0.18));
      } else
        baseH = g.effLeafSz * reproRNG.range(0.95, 1.32);
      const double lean = culms > 1 ? reproRNG.range(0.14, 0.34) : 0.08;
      const Vec3 targetUp = g.waterY > 0.05 ? Vec3{0, 1, 0} : g.upAxis;
      const Vec3 p1 = vector3::Add(p0, vector3::Add(vector3::Scale(targetUp, baseH), vector3::Scale(radSub, baseH * lean)));
      const double ph = reproRNG.range(0, 6.28);
      const Vec3 w = {js::Min(1, 0.6 * vector3::Len(vector3::Sub(p1, p0))), 0.48, ph};
      const double onKey = Hash32(cfg.seed, c, 0x636c6d) / 4294967296.0;
      if (onKey >= flowerOn) continue;
      repro().anchor = MeshBuf::Anchor{p0, {0, 0.48, ph}, 0.6};
      Grower::emitStalk(p0, p1, 0.012, 0.006, vector3::Lerp(HexRgb(cfg.stalkColor.view()), {1, 1, 1}, 0.08), w, 1.2, 0.92, 0.12, std::nullopt, 5, repro());
      repro().anchor.reset();
      Site s;
      s.pos = p1;
      s.dir = vector3::Norm(vector3::Sub(p1, p0));
      s.wind = w;
      s.order = 1.5;
      s.occlusion = 0.95;
      s.hasCulm = true;
      s.appear = (0.45 + 0.25 * onKey) * yearsToMaturity;
      add(s);
    }
  }
  if (flowerOn < 1) {
    size_t w = 0;
    for (size_t k = 0; k < sites.size(); k++) {
      Site* st = sites[k];
      if (st->hasCulm) {
        sites[w++] = st;
        continue;
      }
      const double key = !IsUndef(st->key) ? st->key : Hash32(cfg.seed, static_cast<double>(w), 0x666b) / 4294967296.0;
      if (key < flowerOn) sites[w++] = st;
    }
    sites.resize(w);
  }
  for (Site* c : candPtrs) g.siteCands.push_back({c->branch->clusterRoot, *c, lastYearSite(*c)});
  // A site on a twig that a cluster replaced goes on the nearest of that cluster's
  // template's sites (not yet taken), in the cluster's frame: so it hangs from wood that
  // is drawn. A template without one drops it.
  if (g.hasPlaced)
    for (Site* sp : sites) {
      Site& site = *sp;
      const Branch* root = site.branch && site.branch->inCluster ? site.branch->clusterRoot : nullptr;
      auto it = root ? g.clusterInst.find(root) : g.clusterInst.end();
      if (it == g.clusterInst.end()) continue;
      Grower::ClusterInst& inst = it->second;
      const auto& cands = inst.clusterTemplate->sites;
      const Vec3 q = inst.local(site.pos);
      int best = -1;
      double bd = js::POSITIVE_INFINITY;
      for (size_t i = 0; i < cands.size(); i++)
        if (static_cast<unsigned int>(inst.used.contains(static_cast<int>(i))) == 0u) {
          const double d = vector3::Len(vector3::Sub(cands[i].site.pos, q));
          if (d < bd) {
            bd = d;
            best = static_cast<int>(i);
          }
        }
      if (best < 0) {
        site.drop = true;
        g.clusterDiag.sitesDropped++;
        continue;
      }
      inst.used.insert(best);
      g.clusterDiag.sitesMoved++;
      g.clusterDiag.siteMove.push_back(bd * inst.scale);
      const Vec3 w = inst.wind0;
      auto put = [&](Site& o, const ClusterTemplate::SiteL& c) {
        o.pos = inst.world(c.pos);
        o.dir = vector3::Norm(inst.dir(c.dir));
        o.wind = {w[0], c.wind[1], w[2]};
        o.order = c.order;
        o.occlusion = c.occlusion;
        if (c.stem) o.stem = Grower::Stem{inst.world(c.stem->pos), vector3::Norm(inst.dir(c.stem->dir)), c.stem->radius * inst.scale};
      };
      put(site, cands[size_t(best)].site);
      site.node = nullptr;
      site.axisN = nullptr;
      store.push_back(Site{});
      put(store.back(), cands[size_t(best)].lastYear);
      site.lastYear = &store.back();
    }
  PRNG phRNG(Hash32(cfg.seed, 0x7068656e));
  for (size_t siteIdx = 0; siteIdx < sites.size(); siteIdx++) {
    const Site& site = *sites[siteIdx];
    const double dph = cfg.phenologySpread > 0 ? (!IsUndef(site.phenologyOffset) ? site.phenologyOffset : phRNG.nextSigned()) * cfg.phenologySpread : 0;
    if (site.drop) continue;
    g.repro->anchor = MeshBuf::Anchor{site.pos, site.wind, 0.6};
    g.wood.anchor = g.repro->anchor;
    reproAppear = Clamp(js::OrElse(site.appear, 0), 0, ageYears);
    siteSeed = site.hasUid ? site.uid : Hash32(cfg.seed, static_cast<double>(siteIdx), 0x756e);
    unitSerial = 0;
    organSerial = 0;
    const double anchorT = site.anchorTube >= 0 && !site.lastYear ? site.anchorTube : -1;
    for (const double cyc : cycles) {
      siteShift = plantYear.spread(dph) + cyc;
      const Timeline st = shifted(stalkTimeline);
      if (st[3] <= 0 || st[0] >= 1) continue;
      const Site cs = cyc < 0 ? lastYearSite(site) : site;
      reproAnchor = cyc < 0 && site.tagK < 0 ? -1 : anchorT;
      g.repro->anchor = MeshBuf::Anchor{cs.pos, cs.wind, 0.6};
      g.wood.anchor = g.repro->anchor;
      siteAnchor = g.repro->anchor;
      g.repro->tlNow = st;
      g.repro->orgNow = cs.pos;
      g.setCar(siteCarrier(cs));
      buildScaffold(cs, 1, 1, 0);
      g.setCar(-1);
      g.repro->tlNow.reset();
      g.repro->orgNow.reset();
    }
    siteShift = 0;
    siteAnchor.reset();
    g.repro->anchor.reset();
    g.wood.anchor.reset();
  }
}

// Optional subterranean storage organ: a taproot, a pericarp grown down
void Grower::taproot() {
  if (cfg.subterranean != Subterranean::Taproot) return;
  ReproPass rp(*this);
  rp.colMat = HexRgb(cfg.fruitMatureColor.view());
  ReproPass::PericarpOpt o;
  o.maxR = js::Max(0.055, cfg.fruitScale * 1.4);
  o.elong = js::Max(1.2, cfg.fruitElongation);
  o.peak = 0.22;
  o.taper = js::Max(0.65, cfg.fruitTaper);
  o.ribK = js::Round(cfg.fruitRibCount);
  o.ribD = cfg.fruitRibDepth;
  o.fGrav = 0.65;
  o.fCurve = 0.12;
  o.noCalyx = true;
  rp.emitPericarp({0, 0.01, 0}, gravityScale > 0.05 ? gravDir : vector3::Norm({0.25, -0.85, 0.2}), o, rp.colMat, {0, 0, 0}, 0, 0.75);
}

void Grower::flowersAndFruit() {
  pass("flowers and fruit", 0.91);
  placeClusters();
  ReproPass(*this).run();
}

} // namespace verdant
