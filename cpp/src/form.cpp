// A recorded organ set as bytes (a RecordedOrganSet's form): everything evalOrganSet,
// organBase, organLight and crownPlace read, for the page to hand back to the module
// (vd_form_load) and evaluate at any age. Read only by this build's module.
#include "pack.hpp"
#include "serial.hpp"

namespace verdant {

namespace {

constexpr uint32_t FORM_MAGIC = 0x6d726f66;  // 'form'
constexpr uint32_t FORM_FORMAT = 1;

static_assert(std::is_trivially_copyable_v<Params>);
static_assert(std::is_trivially_copyable_v<Col>);
static_assert(std::is_trivially_copyable_v<Support::Cap>);
static_assert(std::is_trivially_copyable_v<Organ::Sheath>);
static_assert(std::is_trivially_copyable_v<OrganKey>);

template <class T>
void vecs(ByteWriter& w, const std::vector<std::vector<T>>& v) {
  w.u32(static_cast<uint32_t>(v.size()));
  for (const auto& e : v) w.vec(e);
}
template <class T>
void vecs(ByteReader& r, std::vector<std::vector<T>>& v) {
  v.resize(r.count(4));
  for (auto& e : v) r.vec(e);
}

// ---- the organ: a template over writer and reader (each field once, in one order) ----
struct Out {
  ByteWriter& w;
  template <class T> void raw(const T& v) { w.raw(v); }
  template <class T> void vec(const std::vector<T>& v) { w.vec(v); }
  template <class T> void opt(const std::optional<T>& o) { w.opt(o); }
  void flag(const bool& b) { w.flag(b); }
};
struct In {
  ByteReader& r;
  template <class T> void raw(T& v) { r.raw(v); }
  template <class T> void vec(std::vector<T>& v) { r.vec(v); }
  template <class T> void opt(std::optional<T>& o) { r.opt(o); }
  void flag(bool& b) { b = r.flag(); }
};

template <class IO, class O>
void organ(IO& io, O& o) {
  io.raw(o.base); io.raw(o.dir); io.raw(o.side); io.raw(o.len);
  io.raw(o.aspect); io.raw(o.arch); io.raw(o.camber); io.raw(o.ruffle); io.raw(o.pet);
  io.raw(o.wind); io.raw(o.ord); io.raw(o.tint); io.raw(o.col); io.raw(o.light); io.raw(o.phase);
  io.opt(o.tl);
  io.flag(o.hasDraws); io.vec(o.draws);
  io.opt(o.crown); io.opt(o.sheath); io.opt(o.life);
  io.raw(o.rv);
  io.flag(o.hasRk); io.flag(o.hasLk); io.flag(o.hasBend);
  io.vec(o.rk); io.vec(o.lk); io.vec(o.bend);
  io.raw(o.furl); io.raw(o.wilt); io.raw(o.ageF);
  io.raw(o.pos); io.raw(o.rad); io.raw(o.coils); io.raw(o.r); io.raw(o.ao);
  io.vec(o.layout);
  io.raw(o.car);
  io.opt(o.key);
}

template <class IO, class S>
void scene(IO& io, S& s) {
  io.raw(s.s_g); io.raw(s.gravDir); io.raw(s.upAxis); io.raw(s.waterY); io.raw(s.floor);
}

template <class IO, class A>
void anchor(IO& io, A& a) {
  io.vec(a.t); io.vec(a.radius); io.vec(a.ao);
  io.vec(a.pos); io.vec(a.dir); io.vec(a.normal); io.vec(a.wind);
  io.raw(a.r); io.raw(a.upTo);
}

template <class IO, class L>
void lightHead(IO& io, L& l) {
  io.raw(l.ext); io.raw(l.res); io.raw(l.k); io.raw(l.dir); io.vec(l.sky);
  io.raw(l.skyF); io.raw(l.end); io.raw(l.last); io.vec(l.iv);
}

template <class IO, class OS>
void head(IO& io, OS& os) {
  io.raw(os.kind); io.raw(os.years); io.raw(os.x); io.flag(os.gpu); io.flag(os.axis);
  io.raw(os.rows); io.raw(os.cols);
  io.raw(os.blade);
  io.raw(os.derived.peakPow); io.raw(os.derived.vFoldRad);
  io.raw(os.derived.varCol); io.raw(os.derived.abaxCol); io.raw(os.derived.stipeCol);
  io.raw(os.coilK); io.raw(os.coilRows);
  scene(io, os.scene);
  io.flag(os.hasLightK); io.vec(os.lightK);
  io.vec(os.rate);
  io.vec(os.layout);
}

}  // namespace

void writeOrganSet(const OrganSet& os, std::vector<uint8_t>& out) {
  ByteWriter w{out};
  Out io{w};
  w.u32(FORM_MAGIC);
  w.u32(FORM_FORMAT);
  head(io, os);
  const auto& S = os.scene.S;
  w.flag(S.has_value());
  if (S) { w.raw(S->mode); w.vec(S->caps); w.opt(S->wall); w.opt(S->pod); }
  w.flag(os.anchor.has_value());
  if (os.anchor) anchor(io, *os.anchor);
  w.flag(os.light != nullptr);
  if (os.light) { lightHead(io, *os.light); vecs(w, os.light->snaps); }
  w.mesh(os.mesh);
  w.u32(static_cast<uint32_t>(os.organs.size()));
  for (const Organ& o : os.organs) organ(io, o);
}

bool readOrganSet(const uint8_t* p, size_t n, LoadedForm& f) {
  ByteReader r{p, p + n};
  In io{r};
  if (r.u32() != FORM_MAGIC || r.u32() != FORM_FORMAT) return false;
  OrganSet& os = f.os;
  head(io, os);
  if (static_cast<uint8_t>(os.kind) > static_cast<uint8_t>(OrganKind::tendril)) return false;
  if (r.flag()) {
    Support S;
    r.raw(S.mode); r.vec(S.caps); r.opt(S.wall); r.opt(S.pod);
    os.scene.S = std::move(S);
  }
  if (r.flag()) { os.anchor.emplace(); anchor(io, *os.anchor); }
  if (r.flag()) {
    f.light.emplace();
    lightHead(io, *f.light);
    vecs(r, f.light->snaps);
  }
  r.mesh(os.mesh);
  os.organs.resize(r.count(64));
  for (Organ& o : os.organs) organ(io, o);
  if (!r.ok || r.p != r.end) return false;
  os.light = f.light ? &*f.light : nullptr;
  // the light field's snapshot and interval indices stay inside it
  if (f.light) {
    const LightKeys& L = *f.light;
    const int ns = static_cast<int>(L.snaps.size());
    if (L.last < 0 || (ns && L.last >= ns) || L.res < 1) return false;
    for (const auto& iv : L.iv)
      if (iv.a < 0 || iv.b < 0 || iv.a >= ns || iv.b >= ns) return false;
  }
  return true;
}

}  // namespace verdant
