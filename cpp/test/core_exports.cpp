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

// ---- organ sets: test/parity.mjs packSet() writes a set's fields in this order; the
// leaf settings come from the last decoded parameters (t_params_decode).
#include <memory>
#include "../src/organset.hpp"

static OrganSet gSet;
static std::unique_ptr<LightKeys> gLight;

TEST_EXPORT(t_set_load) void t_set_load(const double* a) {
  size_t i = 0;
  auto nx = [&]() { return a[i++]; };
  auto flag = [&]() { return nx() != 0; };
  auto v3 = [&]() { const double x = nx(), y = nx(), z = nx(); return Vec3{x, y, z}; };
  auto col = [&]() {
    const int n = static_cast<int>(nx());
    if (n == 0) return Col();
    Col c = Col::sized(n);
    for (int k = 0; k < n; k++) c[k] = nx();
    return c;
  };
  auto vec = [&]() {
    std::vector<double> v(static_cast<size_t>(nx()));
    for (double& x : v) x = nx();
    return v;
  };
  OrganSet& s = gSet;
  s = OrganSet{};
  s.kind = static_cast<OrganKind>(static_cast<int>(nx()));
  s.years = nx(); s.x = nx(); s.gpu = flag(); s.axis = flag();
  s.rows = static_cast<int>(nx()); s.cols = static_cast<int>(nx());
  s.coilK = nx(); s.coilRows = nx();
  s.blade = gPP.cfg;
  s.derived.peakPow = nx(); s.derived.vFoldRad = nx();
  s.derived.varCol = col(); s.derived.abaxCol = col(); s.derived.stipeCol = col();
  s.scene.s_g = nx(); s.scene.gravDir = v3(); s.scene.upAxis = v3(); s.scene.waterY = nx(); s.scene.floor = nx();
  if (flag()) s.scene.S = buildSupport(gPP.cfg);
  if (flag()) {
    CrownAnchor an;
    const int n = static_cast<int>(nx());
    for (int k = 0; k < n; k++) {
      an.t.push_back(nx()); an.pos.push_back(v3()); an.dir.push_back(v3()); an.normal.push_back(v3()); an.wind.push_back(v3());
      an.radius.push_back(nx()); an.ao.push_back(nx());
    }
    an.r = nx(); an.upTo = nx();
    s.anchor = std::move(an);
  }
  gLight.reset();
  if (flag()) {
    gLight = std::make_unique<LightKeys>();
    LightKeys& L = *gLight;
    L.ext = nx(); L.res = static_cast<int>(nx()); L.k = nx(); L.dir = v3();
    const int ns = static_cast<int>(nx());
    for (int k = 0; k < ns; k++) L.sky.push_back(v3());
    L.skyF = nx(); L.end = nx();
    const int nsn = static_cast<int>(nx()), cells = static_cast<int>(nx());
    for (int k = 0; k < nsn; k++) {
      std::vector<float> c(cells);
      for (float& f : c) f = static_cast<float>(nx());
      L.snaps.push_back(std::move(c));
    }
    L.last = static_cast<int>(nx());
    const int niv = static_cast<int>(nx());
    for (int k = 0; k < niv; k++) {
      const double t0 = nx(), t1 = nx();
      const int ia = static_cast<int>(nx()), ib = static_cast<int>(nx());
      L.iv.push_back({t0, t1, ia, ib});
    }
    s.light = gLight.get();
  }
  if (flag()) { s.hasLightK = true; s.lightK = vec(); }
  if (s.kind == OrganKind::linear) {
    MeshBuf& m = s.mesh;
    m.count = static_cast<uint32_t>(nx());
    auto arr = [&](std::vector<double>& v, size_t n) { v.resize(n); for (double& x : v) x = nx(); };
    arr(m.pos, m.count * 3); arr(m.norm, m.count * 3); arr(m.uv, m.count * 2); arr(m.col, m.count * 3);
    arr(m.wind, m.count * 3); arr(m.order, m.count); arr(m.ao, m.count);
    m.idx.resize(static_cast<size_t>(nx()));
    for (uint32_t& x : m.idx) x = static_cast<uint32_t>(nx());
    const int nk = static_cast<int>(nx());
    m.hasColK = nk > 0;
    m.colK.resize(nk);
    for (auto& c : m.colK) arr(c, m.count * 3);
    arr(s.rate, m.count * 3);
  }
  const int no = static_cast<int>(nx());
  for (int k = 0; k < no; k++) {
    Organ o;
    o.base[0] = v3(); o.base[1] = v3(); o.dir = v3(); o.side = v3(); o.len[0] = nx(); o.len[1] = nx();
    o.aspect = nx(); o.arch = nx(); o.camber = nx(); o.ruffle = nx(); o.pet = nx(); o.wind = v3(); o.ord = nx(); o.tint = nx();
    o.col = col(); o.light = nx(); o.phase = nx();
    if (flag()) { const double t0 = nx(), t1 = nx(), t2 = nx(), t3 = nx(); o.tl = Timeline{t0, t1, t2, t3}; }
    if (flag()) { o.hasDraws = true; o.draws = vec(); }
    if (flag()) { const double az = nx(), p = nx(); o.crown = Organ::Crown{az, p}; }
    if (flag()) { const double s0 = nx(), s1 = nx(), f = nx(); o.sheath = Organ::Sheath{{s0, s1}, f, col()}; }
    if (flag()) { const double l0 = nx(), l1 = nx(); o.life = Lin{l0, l1}; }
    o.rv = v3();
    if (flag()) { o.hasRk = true; o.rk = vec(); }
    if (flag()) { o.hasLk = true; o.lk = vec(); }
    if (flag()) { o.hasBend = true; o.bend = vec(); }
    o.furl = nx(); o.wilt = nx(); o.ageF = nx();
    o.pos = v3(); o.rad = v3(); o.coils = nx(); o.r = nx(); o.ao = nx();
    s.organs.push_back(std::move(o));
  }
}

// the loaded set at x into the test mesh (mode 0: evalOrganSet; 1: each organ by
// evalOrgan with hooks, recorded to gOut; 2: organSetBounds, to gOut; 3: organLight
// of each organ, to gOut; 4: crownTip and crownTrunk, to gOut)
TEST_EXPORT(t_set_eval) void t_set_eval(int mode, double x) {
  gMesh = MeshBuf{};
  gOut.clear();
  if (mode == 0) evalOrganSet(gSet, x, gMesh);
  else if (mode == 1) {
    auto onPinna = [](int p, int s, int k, int t) { gOut.insert(gOut.end(), {2, double(p), double(s), double(k), double(t)}); };
    auto onBlade = [](double ph, int r, int c) { gOut.insert(gOut.end(), {1, ph, double(r), double(c)}); };
    OrganHooks h{onPinna, onBlade};
    for (const Organ& o : gSet.organs) evalOrgan(gSet, o, x, gMesh, &h, 0);
  } else if (mode == 2) {
    Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    organSetBounds(gSet, x, lo, hi);
    gOut.insert(gOut.end(), {lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]});
  } else if (mode == 3) {
    for (const Organ& o : gSet.organs) gOut.push_back(organLight(gSet, o, x));
  } else if (mode == 4 && gSet.anchor) {
    const TipFrame tp = crownTip(*gSet.anchor, x);
    for (const Vec3* v : {&tp.pos, &tp.dir, &tp.normal, &tp.wind}) gOut.insert(gOut.end(), {(*v)[0], (*v)[1], (*v)[2]});
    for (const NodeFrame& n : crownTrunk(*gSet.anchor, x)) {
      gOut.insert(gOut.end(), {n.pos[0], n.pos[1], n.pos[2], n.dir[0], n.dir[1], n.dir[2], n.radius, n.ao});
    }
  }
}

// ---- growPlant, pass by pass: t_grow(stage) grows the decoded parameters' plant to the
// end of a stage (1: skeleton) and dumps its state to gOut (test/grow-parity.mjs, dump()).
#include "../src/grow.hpp"

static std::unique_ptr<Grower> gGrow;

// every axis (the tubes' list once PASS 1A has made it), each as [length, ...fields];
// then the shown axes as indices (stage 2 on)
static void dumpBranches(const Grower& g, int stage) {
  const std::vector<Branch*>& list = g.hasTubeAxes ? g.tubeAxes : g.branches;
  std::map<const Branch*, double> idx;
  for (size_t i = 0; i < list.size(); i++) idx[list[i]] = static_cast<double>(i);
  auto ix = [&](const Branch* b) { return b ? (idx.count(b) ? idx[b] : -2.0) : -1.0; };
  auto put = [](std::initializer_list<double> v) { gOut.insert(gOut.end(), v); };
  auto v3 = [&](const Vec3& v) { put({v[0], v[1], v[2]}); };
  auto vec = [&](bool has, const std::vector<double>& v) {
    if (!has) { put({-1}); return; }
    put({double(v.size())});
    gOut.insert(gOut.end(), v.begin(), v.end());
  };
  put({double(list.size())});
  for (const Branch* br : list) {
    const size_t at = gOut.size();
    put({0});
    put({double(br->order), double(br->cfgOrder), ix(br->parentBr), double(br->parentIdx), br->baseR, br->seed, br->L, br->ds,
         double(br->nMature), br->internode, br->early ? 1.0 : 0.0, br->birth, br->bareFrom, br->death});
    if (br->sucker) put({1, br->sucker->e, br->sucker->f}); else put({0});
    vec(br->hasLA, br->LA);
    put({double(br->nodes.size())});
    for (const Node* nd : br->nodes) {
      v3(nd->pos); v3(nd->dir); v3(nd->normal); put({nd->radius, nd->u}); v3(nd->wind);
      put({nd->ao, nd->stemA, nd->isNode ? 1.0 : 0.0, nd->supported ? 1.0 : 0.0});
      if (nd->supN) v3(*nd->supN); else put({js::NaN, js::NaN, js::NaN});
      put({nd->supR, nd->t});
      if (nd->hasBuds) { put({double(nd->buds.size())}); gOut.insert(gOut.end(), nd->buds.begin(), nd->buds.end()); } else put({-1});
      if (stage >= 2) put({nd->d, nd->ts, nd->th, nd->t0, nd->crownT, nd->rMat, nd->spurOff});
      if (stage >= 3) put({nd->sway});
    }
    if (stage >= 4) {
      put({br->inCluster ? 1.0 : 0.0, ix(br->clusterRoot), double(br->tubeI)});
      if (br->cluster) {
        const ClusterDesc& c = *br->cluster;
        put({1, c.S, c.r0}); v3(c.p0); v3(c.R); v3(c.F); put({c.tilt, c.age, c.light, double(c.sub.size()), double(c.order)});
      } else put({0});
    }
    put({double(br->children.size())});
    for (const Child& ch : br->children) put({ix(ch.branch), double(ch.nodeIdx)});
    if (stage >= 2) {
      if (br->hasTsMap) put({1, br->tsMap(0), br->tsMap(g.Y * 0.3), br->tsMap(g.Y * 0.9)}); else put({0});
      put({br->renewFrom, br->renewFrom0, br->death0, br->deathX, double(br->canLeaf), br->lostShoots ? 1.0 : 0.0});
      vec(br->hasLAt, br->LAt);
      put({br->carried, br->pipeS0, br->rTipMat});
      vec(true, br->LAc);
      put({double(br->crownIdx.size())});
      for (const int32_t c : br->crownIdx) put({double(c)});
      if (br->hasBfGrid) { put({1, br->bfA}); vec(true, br->bfV); } else put({0});
      put({br->hasNodesAll ? double(br->nodesAll.size()) : -1.0, br->hasNodesM ? double(br->nodesM.size()) : -1.0, double(br->childrenM.size())});
      for (const int c : br->childrenM) put({double(c)});
    }
    gOut[at] = static_cast<double>(gOut.size() - at - 1);
  }
  if (stage >= 2) {
    put({double(g.branches.size())});
    for (const Branch* br : g.branches) put({ix(br)});
  }
}

// a car as a canonical number: each node by its first place in the axes' lists (shown
// nodes, then all; then the aerial roots'), an axis as -(its index + 2), none -1
static std::map<const void*, double> gCanon;
static void canonIds(const Grower& g) {
  gCanon.clear();
  const std::vector<Branch*>& list = g.hasTubeAxes ? g.tubeAxes : g.branches;
  double n = 0;
  auto add = [&](const Node* nd) { if (!gCanon.count(nd)) gCanon[nd] = n++; };
  for (const Branch* br : list) { for (const Node* nd : br->nodes) add(nd); for (const Node* nd : br->nodesAll) add(nd); }
  for (const Branch* ar : g.aerialRoots) for (const Node* nd : ar->nodes) add(nd);
  for (size_t i = 0; i < list.size(); i++) gCanon[list[i]] = -double(i) - 2;
}
static double carCanon(const Grower& g, int32_t car) {
  if (car < 0) return -1;
  const Car& c = g.cars[car];
  if (c.br) return gCanon.count(c.br) ? gCanon[c.br] : -1e9;
  const double nid = gCanon.count(c.nd) ? gCanon[c.nd] : -1e9;
  return c.hasAt ? nid + 0.5 : nid;
}
static void dumpMesh(const Grower& g, const MeshBuf& m) {
  auto arr = [](const std::vector<double>& v) { gOut.push_back(double(v.size())); gOut.insert(gOut.end(), v.begin(), v.end()); };
  gOut.push_back(m.count);
  arr(m.pos); arr(m.norm); arr(m.uv); arr(m.col); arr(m.wind); arr(m.order); arr(m.ao);
  gOut.push_back(double(m.idx.size()));
  for (const uint32_t i : m.idx) gOut.push_back(i);
  gOut.push_back(m.hasColK ? double(m.colK.size()) : -1);
  for (const auto& k : m.colK) arr(k);
  if (m.hasTl) arr(m.tl); else gOut.push_back(-1);
  if (m.hasOrg) arr(m.org); else gOut.push_back(-1);
  if (m.hasCarRuns) {
    gOut.push_back(double(m.carRuns.size()));
    for (const auto& r : m.carRuns) gOut.insert(gOut.end(), {double(r.v), carCanon(g, r.car)});
  } else gOut.push_back(-1);
}

static ClusterCtx gCtx;
// clusterMode: 0 none, 1 the reference tree (recording), 2 the plant drawn from its pool
static std::unique_ptr<Plant> gPlant;
TEST_EXPORT(t_grow) void t_grow(int stage, int clusterMode) {
  gOut.clear();
  gGrow.reset();
  gPlant.reset();
  gCtx = ClusterCtx{};
  gCtx.record = clusterMode == 1;
  if (clusterMode == 2) gPlant = std::make_unique<Plant>(gPP, nullptr);
  else gGrow = std::make_unique<Grower>(gPP, nullptr, clusterMode ? &gCtx : nullptr);
  Grower& g = gPlant ? *gPlant->g : *gGrow;
  g.skeleton();
  if (stage == 1) {
    dumpBranches(g, stage);
    gOut.insert(gOut.end(), {g.twigSp, double(g.earlyCount)});
    for (const float f : g.foliage.lad) gOut.push_back(f);
    for (const float f : g.lightField.grid) gOut.push_back(f);
    return;
  }
  g.shed();
  if (stage == 2) {
    dumpBranches(g, stage);
    gOut.insert(gOut.end(), {g.freshShootR, double(g.rootPlan.size())});
    for (const RootPlan& o : g.rootPlan) {
      const std::vector<Branch*>& L = g.tubeAxes;
      gOut.insert(gOut.end(), {double(std::find(L.begin(), L.end(), o.br) - L.begin()), double(o.i), o.u});
    }
    gOut.push_back(double(g.matureList.size()));
    for (const float f : g.foliage.lad) gOut.push_back(f);
    const FoliageLight fa = g.foliageAt(g.A * 0.5);
    for (const float f : fa.lad) gOut.push_back(f);
    return;
  }
  g.roots();
  g.woodAtAge();
  g.windSway();
  if (stage == 3) {
    dumpBranches(g, stage);
    gOut.push_back(double(g.aerialRoots.size()));
    for (const Branch* ar : g.aerialRoots) {
      gOut.insert(gOut.end(), {ar->isEpiphyte ? 1.0 : 0.0, ar->tb, ar->thickA, ar->tAnchor, double(ar->parPlan), double(ar->nodes.size())});
      for (const Node* nd : ar->nodes)
        gOut.insert(gOut.end(), {nd->pos[0], nd->pos[1], nd->pos[2], nd->dir[0], nd->dir[1], nd->dir[2], nd->normal[0], nd->normal[1], nd->normal[2],
                                 nd->radius, nd->u, nd->wind[0], nd->wind[1], nd->wind[2], nd->ao, nd->tApp, nd->rUn, nd->windF});
    }
    return;
  }
  g.clustersAndTubes();
  if (stage == 4) {
    dumpBranches(g, stage);
    const TubeSet& t = g.tubes;
    gOut.insert(gOut.end(), {double(t.tubes.size())});
    gOut.insert(gOut.end(), t.tubes.begin(), t.tubes.end());
    gOut.insert(gOut.end(), {double(t.points.size())});
    gOut.insert(gOut.end(), t.points.begin(), t.points.end());
    if (t.hasAoK) { gOut.push_back(double(t.aoK.size())); gOut.insert(gOut.end(), t.aoK.begin(), t.aoK.end()); } else gOut.push_back(-1);
    gOut.insert(gOut.end(), {t.years, t.age});
    for (const Vec3& c : t.tintColors) gOut.insert(gOut.end(), {c[0], c[1], c[2]});
    gOut.push_back(double(g.tubePointNode.size()));
    gOut.push_back(g.hasClusterRoots ? double(g.clusterRoots.size()) : -1);
    return;
  }
  g.woodMesh();
  if (stage == 5) {
    canonIds(g);
    dumpBranches(g, stage);
    dumpMesh(g, g.wood);
    for (const Branch* br : g.hasTubeAxes ? g.tubeAxes : g.branches) {
      gOut.push_back(double(br->recW.size()));
      for (const RecRange& r : br->recW) gOut.insert(gOut.end(), {double(r.from.v), double(r.from.i), double(r.to.v), double(r.to.i)});
    }
    return;
  }
  g.foliarOrgans();
  if (stage == 6) {
    canonIds(g);
    dumpBranches(g, stage);
    dumpMesh(g, g.wood);
    dumpMesh(g, *g.leaves);
    auto put = [](std::initializer_list<double> v) { gOut.insert(gOut.end(), v); };
    auto arr = [](const std::vector<double>& v) { gOut.push_back(double(v.size())); gOut.insert(gOut.end(), v.begin(), v.end()); };
    auto v3 = [&](const Vec3& v) { put({v[0], v[1], v[2]}); };
    auto col = [&](const Col& c) { gOut.push_back(c.n); for (int i = 0; i < c.n; i++) gOut.push_back(c[i]); };
    put({g.leafCount, g.organTris});
    auto mark = [&](const RecMark& m) { put({double(m.v), double(m.i), double(m.s.size())}); for (size_t x : m.s) gOut.push_back(double(x)); };
    for (const Branch* br : g.hasTubeAxes ? g.tubeAxes : g.branches) {
      gOut.push_back(double(br->recF.size()));
      for (const RecRange& r : br->recF) { mark(r.from); mark(r.to); }
    }
    put({double(g.leafSets.size())});
    for (const Grower::LeafSet& st : g.leafSets) {
      put({double(st.n), double(st.lods.size())});
      for (const MeshBuf& m : st.lods) dumpMesh(g, m);
      put({st.bladeLods ? 1.0 : 0.0, st.lodSize, st.needleW, double(st.perInst)});
      arr(st.inst); arr(st.timeline); arr(st.life);
      gOut.push_back(double(st.car.size()));
      for (int32_t c : st.car) gOut.push_back(carCanon(g, c));
    }
    put({double(g.bladeOrgans.size())});
    for (const auto& osp : g.bladeOrgans) {
      const OrganSet& os = *osp;
      put({double(os.kind), os.gpu ? 1.0 : 0.0, os.axis ? 1.0 : 0.0, double(os.rows), double(os.cols), os.years, os.x, os.coilK, os.coilRows});
      put({os.derived.peakPow, os.derived.vFoldRad}); col(os.derived.varCol); col(os.derived.abaxCol); col(os.derived.stipeCol);
      put({double(os.layout.size())});
      for (const auto& r : os.layout) for (int v : r) gOut.push_back(v);
      if (os.light) {
        const LightKeys& K = *os.light;
        put({1, K.ext, double(K.res), K.k, K.skyF, K.end, double(K.iv.size())});
        auto sum = [&](int i) { double s = 0; for (float f : K.snaps[size_t(i)]) s += f; return s; };
        for (const auto& q : K.iv) put({q.t0, q.t1, sum(q.a), sum(q.b)});
        put({sum(K.last)});
      } else put({0});
      if (os.hasLightK) arr(os.lightK); else put({-1});
      if (os.anchor) put({1, double(os.anchor->t.size()), os.anchor->r, os.anchor->upTo}); else put({0});
      if (os.kind == OrganKind::linear) { dumpMesh(g, os.mesh); arr(os.rate); }
      put({double(os.organs.size())});
      for (const Organ& o : os.organs) {
        v3(o.base[0]); v3(o.base[1]); v3(o.dir); v3(o.side); put({o.len[0], o.len[1], o.aspect, o.arch, o.camber, o.ruffle, o.pet});
        v3(o.wind); put({o.ord, o.tint}); col(o.col); put({o.light, o.phase});
        if (o.tl) put({(*o.tl)[0], (*o.tl)[1], (*o.tl)[2], (*o.tl)[3]}); else put({-1});
        if (o.hasDraws) arr(o.draws); else put({-1});
        if (o.crown) put({o.crown->az, o.crown->pitch}); else put({-1});
        if (o.sheath) { put({o.sheath->sl[0], o.sheath->sl[1], o.sheath->f}); col(o.sheath->col); } else put({-1});
        if (o.life) put({(*o.life)[0], (*o.life)[1]}); else put({-1});
        v3(o.rv);
        if (o.hasRk) arr(o.rk); else put({-1});
        if (o.hasLk) arr(o.lk); else put({-1});
        put({o.furl, o.wilt, o.ageF}); v3(o.pos); v3(o.rad); put({o.coils, o.r, o.ao, double(o.layout.size())});
        for (const auto& r : o.layout) for (int v : r) gOut.push_back(v);
        put({carCanon(g, o.car)});
      }
      MeshBuf m;
      evalOrganSet(os, os.x, m);
      dumpMesh(g, m);
    }
    return;
  }
  g.flowersAndFruit();
  if (stage == 7) {
    canonIds(g);
    dumpBranches(g, stage);
    auto put = [](std::initializer_list<double> v) { gOut.insert(gOut.end(), v); };
    auto arr = [](const std::vector<double>& v) { gOut.push_back(double(v.size())); gOut.insert(gOut.end(), v.begin(), v.end()); };
    auto v3 = [&](const Vec3& v) { put({v[0], v[1], v[2]}); };
    dumpMesh(g, *g.repro);
    put({double(g.reproSets.size())});
    for (const Grower::ReproSet& st : g.reproSets) {
      put({double(st.kind), double(st.n)});
      dumpMesh(g, st.tmpl);
      arr(st.inst); arr(st.timeline); arr(st.life); arr(st.anchor);
      gOut.push_back(double(st.car.size()));
      for (int32_t c : st.car) gOut.push_back(carCanon(g, c));
      put({isUndef(st.len) ? js::NaN : st.len, isUndef(st.tipZ) ? js::NaN : st.tipZ});
      if (st.hasCollider) put({1, st.colR, st.colH, st.massKg}); else put({0});
    }
    put({double(g.loads.size())});
    for (const Grower::Load& l : g.loads) { v3(l.p); put({l.m, carCanon(g, l.car), l.tl[0], l.tl[1], l.tl[2], l.tl[3]}); }
    const std::vector<Branch*>& list = g.hasTubeAxes ? g.tubeAxes : g.branches;
    auto ix = [&](const Branch* b) {
      if (!b) return -1.0;
      const auto it = std::find(list.begin(), list.end(), b);
      return it == list.end() ? -2.0 : double(it - list.begin());
    };
    auto site = [&](const Grower::Site& st) { v3(st.pos); v3(st.dir); v3(st.wind); put({st.order, st.ao}); };
    if (g.hasSiteCands) {
      put({double(g.siteCands.size())});
      for (const Grower::SiteCand& c : g.siteCands) { put({ix(c.root)}); site(c.site); site(c.ly); }
    } else put({-1});
    return;
  }
  g.cropBend();
  if (stage == 8) {
    canonIds(g);
    dumpBranches(g, stage);
    auto arr = [](const auto& v) { gOut.push_back(double(v.size())); for (const auto x : v) gOut.push_back(double(x)); };
    auto lo = [&](bool has, const auto& v) { if (has) arr(v); else gOut.push_back(-1); };
    gOut.push_back(g.hasLoadBend ? g.cropMaxTurn : -1);
    for (const MeshBuf* m : {&g.wood, g.leaves, g.repro}) { dumpMesh(g, *m); lo(m->hasLo, m->lo); lo(m->hasOrg, m->org); }
    arr(g.tubes.points); lo(g.tubes.hasLo, g.tubes.lo);
    for (const Grower::LeafSet& st : g.leafSets) { arr(st.inst); lo(st.hasLo, st.lo); }
    for (const Grower::ReproSet& st : g.reproSets) { arr(st.inst); lo(st.hasLo, st.lo); }
    for (const auto& os : g.bladeOrgans) for (const Organ& o : os->organs) lo(o.hasBend, o.bend);
    return;
  }
  g.finish();
  if (stage == 9) {
    canonIds(g);
    dumpBranches(g, stage);
    auto put = [](std::initializer_list<double> v) { gOut.insert(gOut.end(), v); };
    auto arr = [](const auto& v) { gOut.push_back(double(v.size())); for (const auto x : v) gOut.push_back(double(x)); };
    auto lo = [&](bool has, const auto& v) { if (has) arr(v); else gOut.push_back(-1); };
    for (const MeshBuf* m : {&g.wood, g.leaves, g.repro}) { dumpMesh(g, *m); lo(m->hasLo, m->lo); }
    put({g.collider.capsule ? 1.0 : 0.0, g.collider.radius, g.collider.height});
    auto gone = [&](const std::optional<Grower::LeafSet::Gone>& gn) {
      if (!gn) { put({-1}); return; }
      put({double(gn->n)}); arr(gn->inst); arr(gn->timeline); arr(gn->life); lo(gn->hasLo, gn->lo);
    };
    put({double(g.outLeafSets.size())});
    for (int i : g.outLeafSets) {
      const Grower::LeafSet& st = g.leafSets[size_t(i)];
      put({double(st.n)}); arr(st.inst); arr(st.timeline); arr(st.life); lo(st.hasLo, st.lo);
      gOut.push_back(double(st.car.size()));
      for (int32_t c : st.car) gOut.push_back(carCanon(g, c));
      gone(st.gone);
    }
    put({double(g.goneLeafSets.size())});
    for (int i : g.goneLeafSets) { put({double(g.leafSets[size_t(i)].n)}); gone(g.leafSets[size_t(i)].gone); }
    put({double(g.outReproSets.size())});
    for (int i : g.outReproSets) { const Grower::ReproSet& st = g.reproSets[size_t(i)]; put({double(st.n)}); arr(st.inst); lo(st.hasLo, st.lo); }
    lo(g.hasCropLoad, g.cropLoad);
    put({g.hasCropLoad ? g.cropMassKg : -1, g.hasCropLoad ? g.cropMaxTurn : -1});
    put({double(g.clusterSets.size())});
    for (const Grower::ClusterSet& st : g.clusterSets) {
      const ClusterTemplate& t = (*gPlant->g->clusterCtx->pool)[size_t(st.tmpl)];
      put({double(st.n), t.bound, t.lodSize, t.needles ? 1.0 : 0.0, double(t.sites.size())});
      dumpMesh(g, t.wood);
      for (const MeshBuf& m : t.levels) dumpMesh(g, m);
      arr(st.inst); arr(st.life); lo(st.hasLo, st.lo);
      gOut.push_back(double(st.car.size()));
      for (int32_t c : st.car) gOut.push_back(carCanon(g, c));
    }
    put({g.stats.tris, g.stats.branches, g.stats.leaves, g.stats.woodAxes});
    for (double k : g.seasonKeys) gOut.push_back(k);
  }
}
