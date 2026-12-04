// Exports for test/parity.mjs: the parameters (decode, orderSettings) and MeshBuf.
#include "../src/mesh.hpp"
#include "../src/params.hpp"

#define TEST_EXPORT(name) extern "C" __attribute__((export_name(#name)))

using namespace verdant;

// ---- parameters
static PlantParams gPP;
static Params gOrder;

TEST_EXPORT(t_params_decode) int t_params_decode(const double* buf, int n) {
  const DecodeError e = decodeParams(buf, static_cast<size_t>(n), gPP);
  gOrder = gPP.cfg;
  return static_cast<int>(e);
}
TEST_EXPORT(t_params_order) void t_params_order(int k) { gOrder = orderSettings(gPP, k); }
TEST_EXPORT(t_params_count) int t_params_count() { return kParamsFieldCount; }
// Field i of the current order's settings as its packed value; a string's bytes go to
// out (up to 32) and its length to *len.
TEST_EXPORT(t_params_get) double t_params_get(int i, char* out, int* len) {
  const Str* s = nullptr;
  const double v = getParam(gOrder, i, &s);
  *len = -1;
  if (s) {
    for (int j = 0; j < s->n; j++) out[j] = s->s[j];
    *len = s->n;
  }
  return v;
}

// ---- MeshBuf: a random script of calls (test/parity.mjs runs the same in JavaScript)
static MeshBuf gMesh;

static Vec3 signed3(PRNG& r) {
  const double a = r.signed_(), b = r.signed_(), c = r.signed_();
  return {a, b, c};
}

TEST_EXPORT(t_mesh_build) void t_mesh_build(double seed, int steps) {
  PRNG r(seed);
  gMesh = MeshBuf{};
  MeshBuf& m = gMesh;
  const int K = r.next() < 0.5 ? 1 : 2 + static_cast<int>(js::floor(r.next() * 3));
  for (int s = 0; s < steps; s++) {
    const double a = r.next();
    if (a < 0.55) {
      Vec3 p = signed3(r);
      if (m.count > 0 && r.next() < 0.05) {
        const uint32_t i = static_cast<uint32_t>(js::floor(r.next() * m.count));
        p = {m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]};
      }
      const Vec3 n = signed3(r);
      const double u = r.next(), v = r.next();
      Col c;
      if (K > 1 && r.next() < 0.3) {
        c = Col::sized(3 * K);
        for (int i = 0; i < 3 * K; i++) c[i] = r.range(-0.2, 1.2);
      } else {
        const double x = r.range(-0.2, 1.2), y = r.range(-0.2, 1.2), z = r.range(-0.2, 1.2);
        c = Col(x, y, z);
      }
      const double w0 = r.next(), w1 = r.next(), w2 = r.next();
      const double ord = js::floor(r.next() * 4), ao = r.next();
      m.vert(p, n, u, v, c, {w0, w1, w2}, ord, ao);
    } else if (a < 0.75) {
      if (m.count >= 3) {
        const uint32_t i = js::floor(r.next() * m.count), j = js::floor(r.next() * m.count), k = js::floor(r.next() * m.count);
        m.tri(i, j, k);
      }
    } else if (a < 0.85) {
      if (m.count >= 4) {
        const uint32_t i = js::floor(r.next() * m.count), j = js::floor(r.next() * m.count),
                       k = js::floor(r.next() * m.count), l = js::floor(r.next() * m.count);
        m.quad(i, j, k, l);
      }
    } else if (a < 0.9) {
      if (r.next() < 0.5) {
        m.anchor.reset();
      } else {
        const Vec3 p = signed3(r);
        const double w0 = r.next(), w1 = r.next(), w2 = r.next(), k = r.next();
        m.anchor = MeshBuf::Anchor{p, {w0, w1, w2}, k};
      }
    } else if (a < 0.95) {
      if (r.next() < 0.4) {
        m.tlNow.reset();
      } else {
        const double t0 = r.range(-1, 2), t1 = r.range(-1, 2), t2 = r.range(-1, 2), t3 = r.range(-1, 2);
        m.tlNow = Timeline{t0, t1, t2, t3};
      }
    } else {
      if (r.next() < 0.4) m.orgNow.reset();
      else m.orgNow = signed3(r);
    }
  }
}

// Array `which` of the mesh: its length (-1: absent) and its data pointer in *ptr.
// 0 pos, 1 norm, 2 uv, 3 col, 4 wind, 5 order, 6 ao, 7 idx (uint32), 8 tl, 9 org,
// 10 + k: colK[k]
TEST_EXPORT(t_mesh_arr) int t_mesh_arr(int which, const void** ptr) {
  const MeshBuf& m = gMesh;
  const std::vector<double>* v = nullptr;
  switch (which) {
    case 0: v = &m.pos; break;
    case 1: v = &m.norm; break;
    case 2: v = &m.uv; break;
    case 3: v = &m.col; break;
    case 4: v = &m.wind; break;
    case 5: v = &m.order; break;
    case 6: v = &m.ao; break;
    case 7: *ptr = m.idx.data(); return static_cast<int>(m.idx.size());
    case 8: if (!m.hasTl) return -1; v = &m.tl; break;
    case 9: if (!m.hasOrg) return -1; v = &m.org; break;
    default: {
      const size_t k = which - 10;
      if (!m.hasColK || k >= m.colK.size()) return -1;
      v = &m.colK[k];
    }
  }
  *ptr = v->data();
  return static_cast<int>(v->size());
}

// ---- section 2: fields, supports, the year
#include "../src/field.hpp"
#include "../src/support.hpp"

static std::vector<double> gOut;
TEST_EXPORT(t_out) const double* t_out(int* n) { *n = static_cast<int>(gOut.size()); return gOut.data(); }

// A random script of adds and queries on a LightField3D and a FoliageLight; the
// queries' results and then both grids go to gOut.
TEST_EXPORT(t_fields) void t_fields(double seed, int steps, double ext, int res) {
  PRNG r(seed);
  LightField3D lf(ext, 24);
  FoliageLight fl(ext, res);
  gOut.clear();
  for (int s = 0; s < steps; s++) {
    const double a = r.next();
    const double px = r.signed_() * ext * 1.2, py = r.range(-0.3, 2.2) * ext, pz = r.signed_() * ext * 1.2;
    const Vec3 p = {px, py, pz};
    if (a < 0.4) {
      lf.add(p, r.next());
    } else if (a < 0.7) {
      fl.add(p, r.next() * 0.05);
    } else if (a < 0.85) {
      const Vec3 g = lf.avoidGrad(p);
      gOut.insert(gOut.end(), {g[0], g[1], g[2]});
    } else {
      const double dx = r.signed_(), dy = r.signed_(), dz = r.signed_();
      gOut.push_back(fl.depth(p, V3::norm({dx, dy, dz})));
    }
  }
  for (float g : lf.grid) gOut.push_back(g);
  for (float g : fl.lad) gOut.push_back(g);
}

// The decoded parameters' support: n random points queried (11 values each: dist,
// normal, closest, axis or NaN, r), into gOut; its mesh into the test mesh.
TEST_EXPORT(t_support) int t_support(double seed, int n) {
  const std::optional<Support> S = buildSupport(gPP.cfg);
  gOut.clear();
  PRNG r(seed);
  for (int i = 0; i < n; i++) {
    const double x = r.signed_() * 3, y = r.range(-1, 6), z = r.signed_() * 3;
    const std::optional<Surface> s = querySurface({x, y, z}, S);
    if (!s) { gOut.insert(gOut.end(), 11, js::NaN); continue; }
    const Vec3 ax = s->axis ? *s->axis : Vec3{js::NaN, js::NaN, js::NaN};
    gOut.insert(gOut.end(), {s->dist, s->normal[0], s->normal[1], s->normal[2], s->closest[0], s->closest[1], s->closest[2], ax[0], ax[1], ax[2], s->r});
  }
  gMesh = supportMesh(S, gPP.cfg);
  return S ? static_cast<int>(S->caps.size()) : -1;
}

// The decoded parameters' year: yr, stageAt and spread at n points, into gOut.
TEST_EXPORT(t_year) void t_year(double seed, int n) {
  const PlantYear Y = plantYear(gPP.cfg);
  PRNG r(seed);
  gOut.clear();
  for (int i = 0; i < n; i++) {
    const double st = r.range(-0.2, 1.1), t = r.range(-1, 2), d = r.signed_();
    gOut.insert(gOut.end(), {Y.yr(st), Y.stageAt(t), Y.spread(d)});
  }
}

// ---- organ meshes: t_organ(kind, args) builds into the test mesh; the hooks' calls go
// to gOut (1 onBlade phase rows cols; 2 onPinna a b c d; 3 counted; 4 bladeLenMax v).
// The leaf settings are the decoded parameters. Layout: test/parity.mjs, organArgs().
#include "../src/organs.hpp"

TEST_EXPORT(t_organ) void t_organ(int kind, const double* a) {
  size_t i = 0;
  auto nx = [&]() { return a[i++]; };
  auto v3 = [&]() { const double x = nx(), y = nx(), z = nx(); return Vec3{x, y, z}; };
  auto col = [&]() {
    const int n = static_cast<int>(nx());
    Col c = Col::sized(n);
    for (int k = 0; k < n; k++) c[k] = nx();
    return c;
  };
  PRNG rng(nx());
  DrawSource ds = DrawSource::live(rng);
  gMesh = MeshBuf{};
  gOut.clear();
  LeafCtx X;
  X.L = &gPP.cfg;
  X.LEAF_FLOOR = nx();
  X.bladeLod = static_cast<int>(nx());
  X.gravDir = v3();
  X.upAxis = v3();
  X.peakPow = nx(); X.s_g = nx(); X.vFoldRad = nx(); X.vernCoil = nx(); X.waterY = nx(); X.leafAgeNow = nx();
  X.furl = nx(); X.wilt = nx(); X.coilRows = nx();
  const double lightA = nx(), lightB = nx();
  X.baseLeafCol = col(); X.abaxCol = col(); X.varCol = col();
  X.leafRNG = &ds;
  X.leaves = &gMesh;
  const Vec3 up = X.upAxis;
  auto heightOf = [&](const Vec3& p) { return V3::dot(p, up); };
  auto liftTo = [&](const Vec3& p, double f) { return V3::addS(p, up, f - V3::dot(p, up)); };
  auto along = [&](const Vec3& d, double lift) { return V3::norm(V3::addS(d, up, lift - V3::dot(d, up))); };
  auto lightAt = [&](const Vec3& p) { return lightA + lightB * js::sin(p[0] * 3 + p[2] * 2); };
  auto onBlade = [&](double ph, int r, int c) { gOut.insert(gOut.end(), {1, ph, static_cast<double>(r), static_cast<double>(c)}); };
  auto onPinna = [&](int p, int s, int k, int t) { gOut.insert(gOut.end(), {2, static_cast<double>(p), static_cast<double>(s), static_cast<double>(k), static_cast<double>(t)}); };
  auto counted = [&]() { gOut.push_back(3); };
  double lenMax = 0;
  X.heightOf = heightOf; X.liftTo = liftTo; X.alongSubstrate = along; X.lightAt = lightAt;
  X.onBlade = onBlade; X.onPinna = onPinna; X.counted = counted; X.bladeLenMax = &lenMax;

  if (kind == 0 || kind == 8) {
    const Vec3 b = v3(), d = v3(), s = v3();
    const double len = nx(), hw = nx(), arch = nx(), camber = nx(), ruffle = nx(), pet = nx();
    const Vec3 w = v3();
    const double ord = nx(), tint = nx();
    bladeMesh(X, b, d, s, len, hw, arch, camber, ruffle, pet, w, ord, tint);
    if (kind == 8) {
      const int n = static_cast<int>(nx());
      std::vector<double> bd(n);
      for (int k = 0; k < n; k++) bd[k] = nx();
      bendMesh(gMesh, static_cast<uint32_t>(nx()), bd, up);
    }
  } else if (kind == 1) {
    const Vec3 b = v3(), d = v3(), s = v3();
    const double sz = nx();
    const Vec3 w = v3();
    const double ord = nx(), arch = nx(), tint = nx();
    frondMesh(X, b, d, s, sz, w, ord, arch, tint);
  } else if (kind == 2) {
    const Vec3 b = v3(), d = v3();
    const double len = nx(), pad = nx();
    const Vec3 w = v3();
    const double ord = nx(), tint = nx();
    peltateMesh(X, b, d, len, pad, w, ord, tint);
  } else if (kind == 3) {
    const int n = static_cast<int>(nx());
    std::vector<Vec3> pts;
    for (int k = 0; k < n; k++) pts.push_back(v3());
    const double r0 = nx(), r1 = nx();
    const Col c = col();
    const Vec3 w = v3();
    const double ord = nx(), ao = nx(), fade = nx();
    polyTube(gMesh, pts, r0, r1, c, w, ord, ao, fade != 0);
  } else if (kind == 4) {
    const Vec3 p0 = v3(), p1 = v3();
    const double r0 = nx(), r1 = nx();
    const Col c = col();
    const Vec3 w = v3();
    const double ord = nx(), ao = nx();
    leafTube(gMesh, p0, p1, r0, r1, c, w, ord, ao);
  } else if (kind == 5) {
    const Vec3 p = v3(), d = v3(), n = v3();
    const double r0 = nx(), r1 = nx(), len = nx(), az = nx(), arc = nx();
    const Col c = col();
    const Vec3 w = v3();
    const double ord = nx(), ao = nx(), g0 = nx(), g1 = nx();
    sleeveMesh(gMesh, p, d, n, r0, r1, len, az, arc, c, w, ord, ao, g0, g1);
  } else if (kind == 6) {
    const int n = static_cast<int>(nx());
    std::vector<NodeFrame> N;
    for (int k = 0; k < n; k++) {
      NodeFrame f;
      f.pos = v3(); f.dir = v3(); f.normal = v3(); f.radius = nx(); f.wind = v3(); f.ao = nx();
      N.push_back(f);
    }
    const double sl = nx(), f = nx(), az = nx();
    const Col c = col();
    sheathMesh(gMesh, N, sl, f, az, c);
  } else if (kind == 7) {
    const std::optional<Support> S = buildSupport(gPP.cfg);
    TendrilScene sc{&S, X.s_g, X.gravDir, X.upAxis};
    const Vec3 p0 = v3(), rad = v3(), nd = v3();
    const double L0 = nx(), coils = nx(), nodeR = nx();
    const Col c = col();
    const Vec3 w = v3();
    const double ord = nx(), ao = nx();
    tendrilMesh(gMesh, sc, p0, rad, nd, L0, coils, nodeR, c, w, ord, ao);
  }
  gOut.insert(gOut.end(), {4, lenMax});
}

// the test mesh's lo stream (bendMesh): its length (-1: none) and data
TEST_EXPORT(t_mesh_lo) int t_mesh_lo(const double** ptr) {
  if (!gMesh.hasLo) return -1;
  *ptr = gMesh.lo.data();
  return static_cast<int>(gMesh.lo.size());
}
