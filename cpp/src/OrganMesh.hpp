// Organ meshes (src/verdant-core.js: polyTube, frondMesh, leafTube, peltateMesh,
// sleeveMesh, sheathMesh, bladeMesh, tendrilMesh, bendMesh). Module-level functions in the
// JavaScript too: growPlant and the parametric organs' evaluator both run them, each with
// its own context (LeafCtx, the JavaScript's X).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

// bladeIsOpen: no closure, tears or holes; bladeIsFlat: an open simple blade on a flat stalk
inline bool BladeIsOpen(const Params& L) {
  return !(js::OrElse(L.laminaClosure, 0) > 0.12) && !(js::Round(js::OrElse(L.laminaTears, 0)) > 0) &&
         !(js::Round(js::OrElse(L.laminaHoles, 0)) > 0);
}
inline bool BladeIsFlat(const Params& L) {
  return L.leafComplexity == LeafComplexity::Simple && !(L.petioleInsertion > 0.32) && BladeIsOpen(L) &&
         !(L.petioleThickness > 0 && L.petioleRatio > 0.01) && !(L.midribRadius > 0);
}

// Levels of detail for a blade: rows at each level (0: the full blade).
inline constexpr int BLADE_LOD_ROWS[5] = {0, 8, 4, 2, 1};
inline constexpr int BLADE_LOD_LEVELS = 5;

// Where an organ's random draws come from: the build's leaf stream, a replay of the draws
// a build made (a parametric organ: the same at every age), or one fixed value for every
// range() (a blade organ's ruffle phase).
struct DrawSource {
  // (tmpl: a leaf template's, next() 1, signed() 0 and range() the ruffle phase)
  enum class Mode : uint8_t { live,
                              replay,
                              fixed,
                              tmpl };
  Mode mode = Mode::live;
  PRNG* rng = nullptr;
  const std::vector<double>* draws = nullptr;
  size_t di = 0;
  double fixedValue = 0;
  std::vector<double>* log = nullptr; // a live source's draws, kept (an organ's record)

  static DrawSource live(PRNG& r) {
    DrawSource d;
    d.rng = &r;
    return d;
  }
  static DrawSource replay(const std::vector<double>& v) {
    DrawSource d;
    d.mode = Mode::replay;
    d.draws = &v;
    return d;
  }
  static DrawSource fixed(double v) {
    DrawSource d;
    d.mode = Mode::fixed;
    d.fixedValue = v;
    return d;
  }
  static DrawSource tmpl(double phase) {
    DrawSource d;
    d.mode = Mode::tmpl;
    d.fixedValue = phase;
    return d;
  }
  double next() {
    if (mode == Mode::live) {
      const double v = rng->next();
      if (log) log->push_back(v);
      return v;
    }
    if (mode == Mode::tmpl) return 1;
    if (mode == Mode::replay) {
      if (di >= draws->size()) Trap(); // more draws than the build made
      return (*draws)[di++];
    }
    Trap(); // a fixed source has range() only
  }
  double range(double a, double b) {
    if (mode == Mode::fixed || mode == Mode::tmpl) return fixedValue;
    return a + (b - a) * next();
  }
  double nextSigned() {
    if (mode == Mode::fixed) Trap();
    if (mode == Mode::tmpl) return 0;
    return next() * 2 - 1;
  }
};

// A leaf organ's context (the JavaScript's X).
struct LeafCtx {
  const Params* L = nullptr; // the leaf settings
  double LEAF_FLOOR = 0;
  Col abaxCol, baseLeafCol, varCol;
  int bladeLod = 0;
  Vec3 gravDir{0, -1, 0}, upAxis{0, 1, 0};
  DrawSource* leafRNG = nullptr;
  MeshBuf* leaves = nullptr;
  double peakPow = 1, s_g = 1, vFoldRad = 0, vernCoil = 0, waterY = 0, leafAgeNow = 1;
  // a leaf still rolled up, a dead leaf collapsing, and a parametric organ's row count's
  // curl (0: none, as the JavaScript's absent)
  double furl = 0, wilt = 0, coilRows = 0;
  FnRef<double(const Vec3&)> heightOf;
  FnRef<double(const Vec3&)> lightAt;
  FnRef<Vec3(const Vec3&, double)> liftTo;
  FnRef<Vec3(const Vec3&, double)> alongSubstrate;
  FnRef<void(double, int, int)> onBlade;   // (ruffle phase, rows, cols): recording an organ
  FnRef<void(int, int, int, int)> onPinna; // (pair, side, sub-pinna, its side)
  FnRef<void()> counted;
  double* bladeLenMax = nullptr; // while a leaf template is made: its longest blade
};

// A node of an axis, as a sheath runs down it.
struct NodeFrame {
  Vec3 pos, dir, normal;
  double radius;
  Vec3 wind;
  double ao;
};

// What a tendril reads of the scene.
struct TendrilScene {
  const std::optional<Support>* S = nullptr;
  double s_g = 1;
  Vec3 gravDir{0, -1, 0}, upAxis{0, 1, 0};
};

void PolyTube(MeshBuf& buf, const std::vector<Vec3>& pts, double r0, double r1, const Col& col, const Vec3& w, double ord,
              double ao, bool windFade = true);
void LeafTube(MeshBuf& leaves, const Vec3& p0, const Vec3& p1, double r0, double r1, const Col& col, const Vec3& w,
              double ord, double ao);
void FrondMesh(LeafCtx& X, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double sz, const Vec3& windW,
               double ord, double arch, double colTint);
void PeltateMesh(LeafCtx& X, const Vec3& baseP, const Vec3& startDir, double len, double radPad, const Vec3& windW,
                 double ord, double colTint = 1.0);
void SleeveMesh(MeshBuf& leaves, const Vec3& pos, const Vec3& dir, const Vec3& nrm, double r0, double r1, double len,
                double az, double arc, const Col& col, const Vec3& wind, double ord, double ao, double grad0 = 0.9,
                double grad1 = 1.08);
void SheathMesh(MeshBuf& leaves, const std::vector<NodeFrame>& N, double sl, double f, double az, const Col& col);
void BladeMesh(LeafCtx& X, const Vec3& baseP, const Vec3& startDir, const Vec3& sideHint, double len, double maxHalfW,
               double archAmt, double camberAmt, double ruffleAmt, double petRatio, const Vec3& windW, double ord,
               double colTint = 1.0);
// p0 is taken by value: the JavaScript lifts its first point off the ground in place.
void TendrilMesh(MeshBuf& buf, const TendrilScene& sc, Vec3 p0, const Vec3& rad, const Vec3& ndDir, double L0,
                 double coilsP, double nodeR, const Col& col, const Vec3& wind, double ord, double ao);
void BendMesh(MeshBuf& buf, uint32_t b0, const std::vector<double>& bd, const Vec3& up);

} // namespace verdant
