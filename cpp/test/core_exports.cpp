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
