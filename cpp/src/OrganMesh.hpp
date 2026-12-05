// Organ meshes. Free functions: the grower and the parametric organs' evaluator both run
// them, each with its own LeafCtx.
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

// Open: no closure, tears or holes. Flat: an open simple blade on a flat stalk.
inline bool BladeIsOpen(const Params& leafSettings) {
  return !(js::OrElse(leafSettings.laminaClosure, 0) > 0.12) && !(js::Round(js::OrElse(leafSettings.laminaTears, 0)) > 0) &&
         !(js::Round(js::OrElse(leafSettings.laminaHoles, 0)) > 0);
}
inline bool BladeIsFlat(const Params& leafSettings) {
  return leafSettings.leafComplexity == LeafComplexity::Simple && !(leafSettings.petioleInsertion > 0.32) && BladeIsOpen(leafSettings) &&
         !(leafSettings.petioleThickness > 0 && leafSettings.petioleRatio > 0.01) && !(leafSettings.midribRadius > 0);
}

// Levels of detail for a blade: rows at each level (0: the full blade).
inline constexpr int BLADE_LOD_ROWS[5] = {0, 8, 4, 2, 1};
inline constexpr int BLADE_LOD_LEVELS = 5;

// Where an organ's random draws come from: the build's leaf stream, a replay of the draws
// a build made (a parametric organ: the same at every age), or one fixed value for every
// range() (a blade organ's ruffle phase).
struct DrawSource {
  // Template: a leaf template's; next() 1, nextSigned() 0, range() the ruffle phase
  enum class Mode : uint8_t { Live,
                              Replay,
                              Fixed,
                              Template };
  Mode mode = Mode::Live;
  PRNG* rng = nullptr;
  const std::vector<double>* draws = nullptr;
  size_t drawIndex = 0;
  double fixedValue = 0;
  std::vector<double>* log = nullptr; // a live source's draws, kept (an organ's record)

  static DrawSource live(PRNG& stream) {
    DrawSource source;
    source.rng = &stream;
    return source;
  }
  static DrawSource replay(const std::vector<double>& recordedDraws) {
    DrawSource source;
    source.mode = Mode::Replay;
    source.draws = &recordedDraws;
    return source;
  }
  static DrawSource fixed(double value) {
    DrawSource source;
    source.mode = Mode::Fixed;
    source.fixedValue = value;
    return source;
  }
  static DrawSource tmpl(double phase) {
    DrawSource source;
    source.mode = Mode::Template;
    source.fixedValue = phase;
    return source;
  }
  double next() {
    if (mode == Mode::Live) {
      const double draw = rng->next();
      if (log) log->push_back(draw);
      return draw;
    }
    if (mode == Mode::Template) return 1;
    if (mode == Mode::Replay) {
      if (drawIndex >= draws->size()) Trap(); // more draws than the build made
      return (*draws)[drawIndex++];
    }
    Trap(); // a fixed source has range() only
  }
  double range(double low, double high) {
    if (mode == Mode::Fixed || mode == Mode::Template) return fixedValue;
    return low + (high - low) * next();
  }
  double nextSigned() {
    if (mode == Mode::Fixed) Trap();
    if (mode == Mode::Template) return 0;
    return next() * 2 - 1;
  }
};

// A leaf organ's context.
struct LeafCtx {
  const Params* leafSettings = nullptr;
  double leafFloor = 0;
  Col abaxCol, baseLeafCol, varCol;
  int bladeLod = 0;
  Vec3 gravDir{0, -1, 0}, upAxis{0, 1, 0};
  DrawSource* leafRNG = nullptr;
  MeshBuf* leaves = nullptr;
  double peakPow = 1, gravityScale = 1, vFoldRad = 0, vernCoil = 0, waterY = 0, leafAgeNow = 1;
  // furl: still rolled up; wilt: dead and collapsing; coilRows: the curl a parametric
  // organ's row count is set by. 0: none.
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
  double occlusion;
};

// What a tendril reads of the scene.
struct TendrilScene {
  const std::optional<Support>* support = nullptr;
  double gravityScale = 1;
  Vec3 gravDir{0, -1, 0}, upAxis{0, 1, 0};
};

void PolyTube(MeshBuf& buf, const std::vector<Vec3>& pts, double startRadius, double endRadius, const Col& col, const Vec3& w, double ord,
              double occlusion, bool windFade = true);
void LeafTube(MeshBuf& leaves, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Col& col, const Vec3& w,
              double ord, double occlusion);
void FrondMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& outDir, const Vec3& sideHint, double frondLength, const Vec3& windW,
               double ord, double arch, double colTint);
void PeltateMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& startDir, double len, double radPad, const Vec3& windW,
                 double ord, double colTint = 1.0);
void SleeveMesh(MeshBuf& leaves, const Vec3& pos, const Vec3& dir, const Vec3& nrm, double startRadius, double endRadius, double len,
                double az, double arc, const Col& col, const Vec3& wind, double ord, double occlusion, double grad0 = 0.9,
                double grad1 = 1.08);
void SheathMesh(MeshBuf& leaves, const std::vector<NodeFrame>& stemNodes, double sheathLength, double girthScale, double az, const Col& col);
void BladeMesh(LeafCtx& leafContext, const Vec3& baseP, const Vec3& startDir, const Vec3& sideHint, double len, double maxHalfW,
               double archAmt, double camberAmt, double ruffleAmt, double petRatio, const Vec3& windW, double ord,
               double colTint = 1.0);
void TendrilMesh(MeshBuf& buf, const TendrilScene& sc, Vec3 start, const Vec3& rad, const Vec3& ndDir, double tendrilLength,
                 double coilsP, double nodeR, const Col& col, const Vec3& wind, double ord, double occlusion);
void BendMesh(MeshBuf& buf, uint32_t firstVertex, const std::vector<double>& nodeData, const Vec3& up);

} // namespace verdant
