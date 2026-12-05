// A recorded organ set as bytes (a RecordedOrganSet's form): everything EvalOrganSet,
// OrganBase, OrganLight and PlaceInCrown read, so the page can hand it back to the module
// (VerdantFormLoad) and evaluate it at any age. Read only by the same build.
#include "ByteStream.hpp"
#include "OrganSet.hpp"
#include "Pack.hpp"
#include "Params.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace verdant {

namespace {

constexpr uint32_t FORM_MAGIC = 0x6d726f66; // 'form'
constexpr uint32_t FORM_FORMAT = 2;

// Structs with padding are written field by field: a raw copy would carry the padding's
// bytes, which differ build to build, and the form's bytes must depend on the plant alone.

template <class T>
void SerializeVectors(ByteWriter& w, const std::vector<std::vector<T>>& v) {
  w.u32(static_cast<uint32_t>(v.size()));
  for (const auto& e : v) w.vec(e);
}
template <class T>
void SerializeVectors(ByteReader& r, std::vector<std::vector<T>>& v) {
  v.resize(r.count(4));
  for (auto& e : v) r.vec(e);
}

// Writer and reader behind one interface, so each Serialize* lists its fields once, in one
// order.
struct Out {
  ByteWriter& w;
  template <class T>
  void raw(const T& v) { w.raw(v); }
  template <class T>
  void vec(const std::vector<T>& v) { w.vec(v); }
  template <class T>
  void opt(const std::optional<T>& o) { w.opt(o); }
  void flag(const bool& b) { w.flag(b); }
  // an optional of a padded struct: its flag, then its fields
  template <class T, class F>
  void optBy(const std::optional<T>& o, F each) {
    w.flag(o.has_value());
    if (o) each(*o);
  }
};
struct In {
  ByteReader& r;
  template <class T>
  void raw(T& v) { r.raw(v); }
  template <class T>
  void vec(std::vector<T>& v) { r.vec(v); }
  template <class T>
  void opt(std::optional<T>& o) { r.opt(o); }
  void flag(bool& b) { b = r.flag(); }
  template <class T, class F>
  void optBy(std::optional<T>& o, F each) {
    if (r.flag()) {
      o.emplace();
      each(*o);
    } else
      o.reset();
  }
};

template <class IO, class C>
void SerializeCol(IO& io, C& c) {
  io.raw(c.values);
  io.raw(c.count);
}
template <class IO, class S>
void SerializeSheath(IO& io, S& s) {
  io.raw(s.length);
  io.raw(s.radiusScale);
  SerializeCol(io, s.col);
}
template <class IO, class K>
void SerializeOrganKey(IO& io, K& k) {
  io.raw(k.tag.kind);
  io.raw(k.tag.count);
  io.flag(k.tag.spur);
  io.raw(k.tag.values);
  io.raw(k.seq);
}
template <class IO, class C>
void SerializeCap(IO& io, C& c) {
  io.raw(c.start);
  io.raw(c.end);
  io.raw(c.radius);
  io.raw(c.kind);
  io.raw(c.len);
  io.raw(c.axis);
  io.flag(c.hasDraw);
  io.raw(c.draw0);
  io.raw(c.draw1);
}

// Each field's packed value (and a string's Str, which has no padding), through the
// parameters' own getter and setter, then the values derived per order.
void SerializeParams(Out& io, const Params& p) {
  io.w.u32(static_cast<uint32_t>(PARAMS_FIELD_COUNT));
  for (int i = 0; i < PARAMS_FIELD_COUNT; i++) {
    const Str* s = nullptr;
    const double v = GetParam(p, i, &s);
    io.w.f64(v);
    io.w.flag(s != nullptr);
    if (s) io.w.raw(*s);
  }
  io.w.flag(p.leafyWhenYoung);
}
void SerializeParams(In& io, Params& p) {
  if (io.r.u32() != static_cast<uint32_t>(PARAMS_FIELD_COUNT)) {
    io.r.valid = false;
    return;
  }
  for (int i = 0; i < PARAMS_FIELD_COUNT && io.r.valid; i++) {
    const double v = io.r.f64();
    Str s;
    const bool hasStr = io.r.flag();
    if (hasStr) s = io.r.raw<Str>();
    if (io.r.valid && !SetParam(p, i, v, hasStr ? &s : nullptr)) io.r.valid = false;
  }
  p.leafyWhenYoung = io.r.flag();
}

template <class IO, class O>
void SerializeOrgan(IO& io, O& o) {
  io.raw(o.base);
  io.raw(o.dir);
  io.raw(o.side);
  io.raw(o.len);
  io.raw(o.aspect);
  io.raw(o.arch);
  io.raw(o.camber);
  io.raw(o.ruffle);
  io.raw(o.pet);
  io.raw(o.wind);
  io.raw(o.ord);
  io.raw(o.tint);
  SerializeCol(io, o.col);
  io.raw(o.light);
  io.raw(o.phase);
  io.opt(o.timeline);
  io.flag(o.hasDraws);
  io.vec(o.draws);
  io.opt(o.crown);
  io.optBy(o.sheath, [&](auto& s) { SerializeSheath(io, s); });
  io.opt(o.life);
  io.raw(o.radialOffset);
  io.flag(o.hasRk);
  io.flag(o.hasLk);
  io.flag(o.hasBend);
  io.vec(o.radiusKeys);
  io.vec(o.lightKeys);
  io.vec(o.bend);
  io.raw(o.furl);
  io.raw(o.wilt);
  io.raw(o.ageF);
  io.raw(o.pos);
  io.raw(o.rad);
  io.raw(o.coils);
  io.raw(o.radius);
  io.raw(o.occlusion);
  io.vec(o.layout);
  io.raw(o.car);
  io.optBy(o.key, [&](auto& k) { SerializeOrganKey(io, k); });
}

template <class IO, class S>
void SerializeScene(IO& io, S& s) {
  io.raw(s.gravityScale);
  io.raw(s.gravDir);
  io.raw(s.upAxis);
  io.raw(s.waterY);
  io.raw(s.floor);
}

template <class IO, class A>
void SerializeAnchor(IO& io, A& a) {
  io.vec(a.times);
  io.vec(a.radius);
  io.vec(a.occlusion);
  io.vec(a.pos);
  io.vec(a.dir);
  io.vec(a.normal);
  io.vec(a.wind);
  io.raw(a.tipRadius);
  io.raw(a.upTo);
}

template <class IO, class L>
void SerializeLightHead(IO& io, L& l) {
  io.raw(l.ext);
  io.raw(l.res);
  io.raw(l.extinction);
  io.raw(l.dir);
  io.vec(l.sky);
  io.raw(l.skyF);
  io.raw(l.end);
  io.raw(l.last);
  io.vec(l.intervals);
}

template <class IO, class OS>
void SerializeHead(IO& io, OS& os) {
  io.raw(os.kind);
  io.raw(os.years);
  io.raw(os.age);
  io.flag(os.gpu);
  io.flag(os.axis);
  io.raw(os.rows);
  io.raw(os.cols);
  SerializeParams(io, os.blade);
  io.raw(os.derived.peakPow);
  io.raw(os.derived.vFoldRad);
  SerializeCol(io, os.derived.varCol);
  SerializeCol(io, os.derived.abaxCol);
  SerializeCol(io, os.derived.stipeCol);
  io.raw(os.coilK);
  io.raw(os.coilRows);
  SerializeScene(io, os.scene);
  io.flag(os.hasLightK);
  io.vec(os.lightK);
  io.vec(os.rate);
  io.vec(os.layout);
}

} // namespace

void WriteOrganSet(const OrganSet& os, std::vector<uint8_t>& out) {
  ByteWriter w{out};
  Out io{w};
  w.u32(FORM_MAGIC);
  w.u32(FORM_FORMAT);
  SerializeHead(io, os);
  const auto& support = os.scene.support;
  w.flag(support.has_value());
  if (support) {
    w.raw(support->mode);
    w.u32(static_cast<uint32_t>(support->caps.size()));
    for (const Support::Cap& c : support->caps) SerializeCap(io, c);
    w.opt(support->wall);
    w.opt(support->pod);
  }
  w.flag(os.anchor.has_value());
  if (os.anchor) SerializeAnchor(io, *os.anchor);
  w.flag(os.light != nullptr);
  if (os.light) {
    SerializeLightHead(io, *os.light);
    SerializeVectors(w, os.light->snaps);
  }
  w.mesh(os.mesh);
  w.u32(static_cast<uint32_t>(os.organs.size()));
  for (const Organ& o : os.organs) SerializeOrgan(io, o);
}

bool ReadOrganSet(std::span<const uint8_t> bytes, LoadedForm& f) {
  ByteReader r{bytes.data(), bytes.data() + bytes.size()};
  In io{r};
  if (r.u32() != FORM_MAGIC || r.u32() != FORM_FORMAT) return false;
  OrganSet& os = f.organSet;
  SerializeHead(io, os);
  if (static_cast<uint8_t>(os.kind) > static_cast<uint8_t>(OrganKind::Tendril)) return false;
  if (r.flag()) {
    Support support;
    r.raw(support.mode);
    support.caps.resize(r.count(1));
    for (Support::Cap& c : support.caps) SerializeCap(io, c);
    r.opt(support.wall);
    r.opt(support.pod);
    os.scene.support = std::move(support);
  }
  if (r.flag()) {
    os.anchor.emplace();
    SerializeAnchor(io, *os.anchor);
  }
  if (r.flag()) {
    f.light.emplace();
    SerializeLightHead(io, *f.light);
    SerializeVectors(r, f.light->snaps);
  }
  r.mesh(os.mesh);
  os.organs.resize(r.count(64));
  for (Organ& o : os.organs) SerializeOrgan(io, o);
  if (!r.valid || r.cursor != r.end) return false;
  os.light = f.light ? &*f.light : nullptr;
  // the light field's snapshot and interval indices must stay inside it
  if (f.light) {
    const LightKeys& lightKeys = *f.light;
    const int ns = static_cast<int>(lightKeys.snaps.size());
    if (lightKeys.last < 0 || (ns && lightKeys.last >= ns) || lightKeys.res < 1) return false;
    for (const auto& iv : lightKeys.intervals)
      if (iv.fromSnapshot < 0 || iv.toSnapshot < 0 || iv.fromSnapshot >= ns || iv.toSnapshot >= ns) return false;
  }
  return true;
}

} // namespace verdant
