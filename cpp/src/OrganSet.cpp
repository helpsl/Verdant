#include "OrganSet.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace verdant {

TipFrame CrownTip(const CrownAnchor& an, double x) {
  const size_t n = an.times.size();
  size_t k = n;
  while (k > 1 && an.times[k - 1] > x) k--;
  if (k < n) {
    const double f = Clamp((x - an.times[k - 1]) / js::Max(1e-9, an.times[k] - an.times[k - 1]), 0, 1);
    if (f > 1e-3 || k < 2) return {vector3::Lerp(an.pos[k - 1], an.pos[k], js::Max(f, 1e-3)), an.dir[k], an.normal[k], an.wind[k]};
  }
  return {an.pos[k - 1], an.dir[k - 1], an.normal[k - 1], an.wind[k - 1]};
}

const FoliageLight& CrownField(const OrganSet& os, double x) {
  const LightKeys& lf = *os.light;
  if (os.fieldX == x && os.field) return *os.field;
  FoliageLight fl(lf.ext, lf.res);
  const LightKeys::Interval* v = nullptr;
  for (const auto& q : lf.intervals)
    if (x >= q.startAge && x < q.endAge) {
      v = &q;
      break;
    }
  if (!v)
    fl.lad = lf.snaps[x >= lf.end || lf.intervals.empty() ? lf.last : lf.intervals[0].fromSnapshot];
  else {
    const double f = (x - v->startAge) / (v->endAge - v->startAge);
    const std::vector<float>&a = lf.snaps[v->fromSnapshot], &b = lf.snaps[v->toSnapshot];
    for (size_t i = 0; i < a.size(); i++)
      fl.lad[i] = static_cast<float>(static_cast<double>(a[i]) + (static_cast<double>(b[i]) - static_cast<double>(a[i])) * f);
  }
  os.fieldX = x;
  os.field = std::move(fl);
  return *os.field;
}

double LightThrough(const LightKeys& lf, const FoliageLight& fl, const Vec3& p) {
  const double sun = js::Exp(-lf.extinction * fl.depth(p, lf.dir));
  if (lf.skyF <= 0) return sun;
  double sky = 0;
  for (const Vec3& sd : lf.sky) sky += js::Exp(-lf.extinction * fl.depth(p, sd));
  return Mix(sun, sky / static_cast<double>(lf.sky.size()), lf.skyF);
}

std::vector<NodeFrame> CrownTrunk(const CrownAnchor& an, double x) {
  const size_t n = an.times.size();
  auto node = [&](size_t i, const Vec3& pos) { return NodeFrame{pos, an.dir[i], an.normal[i], an.radius[i], an.wind[i], an.occlusion[i]}; };
  size_t k = n;
  while (k > 1 && an.times[k - 1] > x) k--;
  std::vector<NodeFrame> nodes;
  for (size_t i = 0; i < k; i++) nodes.push_back(node(i, an.pos[i]));
  if (k < n) {
    const double f = Clamp((x - an.times[k - 1]) / js::Max(1e-9, an.times[k] - an.times[k - 1]), 0, 1);
    if (f > 1e-3 || k < 2) nodes.push_back(node(k, vector3::Lerp(an.pos[k - 1], an.pos[k], js::Max(f, 1e-3))));
  }
  return nodes;
}

double KeyedLight(const OrganSet& os, const std::vector<double>& lk, double x) {
  const std::vector<double>& ts = os.lightK;
  const size_t n = ts.size();
  if (x <= ts[0]) return lk[0];
  if (x >= ts[n - 1]) return lk[n - 1];
  size_t j = 0;
  while (j + 2 < n && x >= ts[j + 1]) j++;
  return lk[j] + (lk[j + 1] - lk[j]) * (x - ts[j]) / (ts[j + 1] - ts[j]);
}

// the node radius at x, from an axis organ's radius keys
namespace {
double OrganR(const OrganSet& os, const std::vector<double>& radiusKeys, double x) {
  if (!os.light) Trap();
  const auto& iv = os.light->intervals;
  if (x >= os.light->end) return radiusKeys[radiusKeys.size() - 1];
  if (x <= iv[0].startAge) return radiusKeys[0];
  size_t j = 0;
  while (j + 1 < iv.size() && x >= iv[j].endAge) j++;
  const double f = (x - iv[j].startAge) / (iv[j].endAge - iv[j].startAge);
  return radiusKeys[j] + (radiusKeys[j + 1] - radiusKeys[j]) * f;
}
} // namespace

Vec3 OrganBase(const OrganSet& os, const Organ& o, double x) { return vector3::AddS(o.base[0], o.radialOffset, OrganR(os, o.radiusKeys, x)); }

CrownPlace PlaceInCrown(const OrganSet& os, const Organ& o, double x) {
  const CrownAnchor& anchor = *os.anchor; // NOLINT(bugprone-unchecked-optional-access): only a crown's sets are placed
  const Organ::Crown& crown = *o.crown;   // NOLINT(bugprone-unchecked-optional-access): and its organs all have a crown
  const TipFrame tp = CrownTip(anchor, js::Min(x, anchor.upTo));
  const Vec3 rad = vector3::RotAxis(tp.normal, tp.dir, crown.azimuth), side = vector3::Norm(vector3::Cross(tp.dir, rad));
  const Vec3 dir = vector3::Norm(vector3::Add(vector3::Scale(tp.dir, js::Cos(crown.pitch)), vector3::Scale(rad, js::Sin(crown.pitch))));
  return {vector3::AddS(tp.pos, rad, anchor.tipRadius * 0.5), dir, side, tp.wind};
}

double OrganLight(const OrganSet& os, const Organ& o, double x) {
  if (o.hasLk) return KeyedLight(os, o.lightKeys, x);
  if (!os.light) return o.light;
  const Vec3 base = os.anchor ? PlaceInCrown(os, o, x).base
                    : o.hasRk ? OrganBase(os, o, x)
                              : Vec3{o.base[0][0] + o.base[1][0] * x, o.base[0][1] + o.base[1][1] * x, o.base[0][2] + o.base[1][2] * x};
  return LightThrough(*os.light, CrownField(os, x), base);
}

void EvalOrgan(const OrganSet& os, const Organ& o, double x, MeshBuf& buf, const OrganHooks* hooks, int lod) {
  const auto& sc = os.scene;
  auto lin = [x](const Lin& v) { return v[0] + v[1] * x; };
  Vec3 b0 = o.base[0], b1 = o.base[1], oDir = o.dir, oSide = o.side, oWind = o.wind;
  if (o.hasRk) {
    b0 = OrganBase(os, o, x);
    b1 = {0, 0, 0};
  }
  if (os.anchor) {
    const CrownPlace cp = PlaceInCrown(os, o, x);
    const double xa = js::Min(x, os.anchor->upTo);
    if (o.sheath) {
      // the trunk's nodes lit as the build lights them, by the field at their centres
      std::vector<NodeFrame> trunkNodes = CrownTrunk(*os.anchor, xa);
      if (os.light) {
        const auto& light = *os.light;
        const FoliageLight& fl = CrownField(os, x);
        for (NodeFrame& n : trunkNodes) n.occlusion = Clamp(LightThrough(light, fl, n.pos), 0.15, 1.0);
      }
      SheathMesh(buf, trunkNodes, o.sheath->length[0] + o.sheath->length[1] * xa, o.sheath->radiusScale, o.crown->azimuth, o.sheath->col); // NOLINT(bugprone-unchecked-optional-access): an anchored set's organs all have a crown
    }
    b0 = cp.base;
    b1 = {0, 0, 0};
    oDir = cp.dir;
    oSide = cp.side;
    oWind = cp.wind;
  }
  const Vec3 base = {b0[0] + b1[0] * x, b0[1] + b1[1] * x, b0[2] + b1[2] * x};
  const Vec3 up = sc.upAxis;
  auto heightOf = [&up](const Vec3& p) { return vector3::Dot(p, up); };
  auto along = [&up](const Vec3& d, double lift) { return vector3::Norm(vector3::AddS(d, up, lift - vector3::Dot(d, up))); };
  auto liftTo = [&up](const Vec3& p, double floor) { return vector3::AddS(p, up, floor - vector3::Dot(p, up)); };
  auto counted = []() {};
  DrawSource phase = DrawSource::fixed(o.phase);
  LeafCtx leafContext;
  leafContext.leafSettings = &os.blade;
  leafContext.leafFloor = sc.floor;
  leafContext.abaxCol = os.derived.abaxCol;
  leafContext.baseLeafCol = o.col;
  leafContext.bladeLod = lod;
  leafContext.alongSubstrate = along;
  leafContext.gravDir = sc.gravDir;
  leafContext.heightOf = heightOf;
  leafContext.liftTo = liftTo;
  leafContext.leafRNG = &phase;
  leafContext.leaves = &buf;
  leafContext.peakPow = os.derived.peakPow;
  leafContext.gravityScale = sc.gravityScale;
  leafContext.upAxis = up;
  leafContext.vFoldRad = os.derived.vFoldRad;
  leafContext.varCol = os.derived.varCol;
  leafContext.vernCoil = (1 - x) * os.coilK;
  leafContext.waterY = sc.waterY;
  leafContext.coilRows = os.coilRows;
  leafContext.counted = counted;
  leafContext.furl = o.furl;
  leafContext.wilt = o.wilt;
  const double own = o.light;
  auto lightOwn = [own](const Vec3&) { return own; };
  const FoliageLight* fl = os.light ? &CrownField(os, x) : nullptr;
  auto lightField = [&os, fl](const Vec3& p) { return LightThrough(*os.light, *fl, p); };
  const double keyed = !os.light && o.hasLk ? KeyedLight(os, o.lightKeys, x) : 0;
  auto lightKeyed = [keyed](const Vec3&) { return keyed; };
  if (os.light)
    leafContext.lightAt = lightField;
  else if (o.hasLk)
    leafContext.lightAt = lightKeyed;
  else
    leafContext.lightAt = lightOwn;
  const double len = lin(o.len);
  const std::optional<Timeline> keepT = buf.tlNow;
  const std::optional<Vec3> keepO = buf.orgNow;
  buf.tlNow = o.timeline;
  buf.orgNow = o.timeline ? std::optional<Vec3>(base) : std::nullopt;
  if (os.kind == OrganKind::Frond) {
    // the build's draws, replayed so the frond is the same at every age
    DrawSource draws = DrawSource::replay(o.draws);
    leafContext.leafRNG = &draws;
    leafContext.leafAgeNow = o.ageF;
    if (hooks) {
      leafContext.onPinna = hooks->onPinna;
      leafContext.onBlade = hooks->onBlade;
    }
    FrondMesh(leafContext, base, oDir, oSide, len, oWind, 1, o.arch, o.tint);
    buf.tlNow = keepT;
    buf.orgNow = keepO;
    if (draws.drawIndex != o.draws.size()) Trap();
    return;
  }
  DrawSource draws = o.hasDraws ? DrawSource::replay(o.draws) : phase;
  leafContext.leafRNG = &draws;
  const uint32_t first = buf.count;
  BladeMesh(leafContext, base, oDir, oSide, len, len * o.aspect * 0.5, o.arch, o.camber, o.ruffle, o.pet, oWind, o.ord, o.tint);
  buf.tlNow = keepT;
  buf.orgNow = keepO;
  if (o.hasBend) BendMesh(buf, first, o.bend, sc.upAxis);
  if (o.hasDraws && draws.drawIndex != o.draws.size()) Trap();
}

// lit through the plant's field at its node's centre, as the stem is there
void EvalTendril(const OrganSet& os, const Organ& o, double x, MeshBuf& buf) {
  const double r = o.hasRk ? 0 + 1 * OrganR(os, o.radiusKeys, x) : o.radius;
  const double ao = os.light  ? Clamp(LightThrough(*os.light, CrownField(os, x), o.pos), 0.15, 1.0)
                    : o.hasLk ? Clamp(KeyedLight(os, o.lightKeys, x), 0.15, 1.0)
                              : o.occlusion;
  const uint32_t b0 = buf.count;
  const TendrilScene sc{&os.scene.support, os.scene.gravityScale, os.scene.gravDir, os.scene.upAxis};
  TendrilMesh(buf, sc, vector3::AddS(o.pos, o.rad, r * 0.9), o.rad, o.dir, o.len[0] + o.len[1] * x, o.coils, r, o.col, o.wind, o.ord, ao);
  if (o.hasBend) BendMesh(buf, b0, o.bend, os.scene.upAxis);
}

void EvalOrganSet(const OrganSet& os, double x, MeshBuf& buf) {
  EvalOrganSetBody(os, x, buf);
  if (buf.hasLo)
    while (buf.cropOffsets.size() < static_cast<size_t>(buf.count) * 3) buf.cropOffsets.push_back(0); // no crop move for the rest
}

Col ColAt(const MeshBuf& m, uint32_t v) {
  if (!m.hasColK) return {m.col[v * 3], m.col[v * 3 + 1], m.col[v * 3 + 2]};
  Col c = Col::sized(3 * (1 + static_cast<int>(m.colK.size())));
  for (int k = 0; k < 3; k++) c[k] = m.col[v * 3 + k];
  for (size_t j = 0; j < m.colK.size(); j++)
    for (int k = 0; k < 3; k++) c[3 * static_cast<int>(j + 1) + k] = m.colK[j][v * 3 + k];
  return c;
}

void EvalOrganSetBody(const OrganSet& os, double x, MeshBuf& buf, int lod) {
  // an organ with a life (a leaf on an axis) is drawn only between appearing and falling
  const double t = x * os.years;
  if (os.kind == OrganKind::Tendril) {
    for (const Organ& o : os.organs)
      if ((*o.life)[0] <= t && t < (*o.life)[1]) // NOLINT(bugprone-unchecked-optional-access): a tendril always has its life
        EvalTendril(os, o, x, buf);
    return;
  }
  if (os.kind == OrganKind::Blade || os.kind == OrganKind::Frond) {
    for (const Organ& o : os.organs)
      if (!o.life || ((*o.life)[0] <= t && t < (*o.life)[1])) EvalOrgan(os, o, x, buf, nullptr, lod);
    return;
  }
  const MeshBuf& m = os.mesh;
  const uint32_t b0 = buf.count;
  for (uint32_t v = 0; v < m.count; v++) {
    const size_t i = v * 3;
    buf.vert({m.pos[i] + (x - 1) * os.rate[i], m.pos[i + 1] + (x - 1) * os.rate[i + 1], m.pos[i + 2] + (x - 1) * os.rate[i + 2]},
             {m.norm[i], m.norm[i + 1], m.norm[i + 2]}, m.uv[v * 2], m.uv[v * 2 + 1], ColAt(m, v),
             {m.wind[i], m.wind[i + 1], m.wind[i + 2]}, m.order[v], m.occlusion[v]);
  }
  for (const uint32_t i : m.idx) buf.idx.push_back(b0 + i);
}

void OrganSetBounds(const OrganSet& os, double x, Vec3& lo, Vec3& hi) {
  if (os.kind == OrganKind::Tendril) {
    const double t = x * os.years;
    for (const Organ& o : os.organs)
      if ((*o.life)[0] <= t && t < (*o.life)[1]) { // NOLINT(bugprone-unchecked-optional-access): a tendril always has its life
        const double r = (o.len[0] + o.len[1] * x) * 1.05 + 0.01;
        for (int k = 0; k < 3; k++) {
          lo[k] = js::Min(lo[k], o.pos[k] - r);
          hi[k] = js::Max(hi[k], o.pos[k] + r);
        }
      }
    return;
  }
  MeshBuf buf;
  EvalOrganSetBody(os, x, buf, os.kind == OrganKind::Frond ? BLADE_LOD_LEVELS - 1 : 1);
  const std::vector<double>& positions = buf.pos;
  Vec3 a{js::POSITIVE_INFINITY, js::POSITIVE_INFINITY, js::POSITIVE_INFINITY}, b{-js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY, -js::POSITIVE_INFINITY};
  for (size_t i = 0; i < positions.size(); i += 3)
    for (int k = 0; k < 3; k++) {
      a[k] = js::Min(a[k], positions[i + k]);
      b[k] = js::Max(b[k], positions[i + k]);
    }
  if (!(a[0] <= b[0])) return;
  const double pad = ORGAN_BOUNDS_PAD * js::Hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]) + 0.005;
  for (int k = 0; k < 3; k++) {
    lo[k] = js::Min(lo[k], a[k] - pad);
    hi[k] = js::Max(hi[k], b[k] + pad);
  }
}

void ExpandOrgans(const std::vector<OrganSet>& sets, double t, MeshBuf& buf) {
  for (const OrganSet& os : sets) EvalOrganSet(os, js::Min(1, js::Max(0.08, t / js::Max(0.05, os.years))), buf);
}

} // namespace verdant
