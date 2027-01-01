// Organ meshes. Free functions: the grower and the parametric organs' evaluator both run
// them, each with its own LeafContext.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

// Open: no closure, tears or holes. Flat: an open simple blade on a flat stalk, its outline
// one BladeShape draws (no swept or basal lobes, not rolled,
// notched, oblique, keeled or capillary).
inline bool BladeIsOpen(const Params& leafSettings) {
  return !(js::OrElse(leafSettings.laminaClosure, 0) > 0.12) && !(js::Round(js::OrElse(leafSettings.laminaTears, 0)) > 0) &&
         !(js::Round(js::OrElse(leafSettings.laminaHoles, 0)) > 0);
}
// A palmately lobed blade's lobes (leaf.lobing Palmate: 2 x marginLobes + 1, each with its
// own midrib, radiating from the petiole's top), or 0: a tubular lamina has none.
inline int PalmateLobeCount(const Params& leafSettings) {
  if (leafSettings.lobing != Lobing::Palmate || js::OrElse(leafSettings.laminaClosure, 0) > 0.12) return 0;
  const int perSide = static_cast<int>(js::Max(0, js::Round(js::OrElse(leafSettings.marginLobes, 0))));
  return perSide > 0 ? 2 * perSide + 1 : 0;
}
inline bool BladeIsFlat(const Params& leafSettings) {
  return leafSettings.leafComplexity == LeafComplexity::Simple && !(leafSettings.petioleInsertion > 0.32) && BladeIsOpen(leafSettings) &&
         PalmateLobeCount(leafSettings) == 0 &&
         !(leafSettings.petioleThickness > 0 && leafSettings.petioleRatio > 0.01) && !(leafSettings.midribRadius > 0) && leafSettings.marginLobeSweepDeg == 0 &&
         !(leafSettings.basalLobeLengthRatio > 0) && leafSettings.laminaRollDeg == 0 &&
         !(leafSettings.laminaApexNotch01 > 0) && !(leafSettings.laminaBaseOblique01 > 0) && !(leafSettings.laminaKeel01 > 0) && !(leafSettings.capillaryForks >= 0.5);
}

// The ruffle's waves along a blade when leaf.marginRuffleWaves is null: 22 rad, 3.5 waves.
inline constexpr double DEFAULT_RUFFLE_RAD = 22;
// a ruffle's phase from a blade's base to its tip (rad)
inline double RuffleRad(const Params& leafSettings) {
  return IsNull(leafSettings.marginRuffleCycles) ? DEFAULT_RUFFLE_RAD : js::Max(0, leafSettings.marginRuffleCycles) * 2 * js::PI;
}

// a blade's or rachis's bend toward gravity per metre: leaf.laminaSag, or its order's axis sag
inline double LaminaSag(const Params& leafSettings) {
  return IsNull(leafSettings.laminaSag) ? leafSettings.sag : leafSettings.laminaSag;
}

// Levels of detail for a blade: rows at each level (0: the full blade). The first two coarse
// levels keep a lobed margin whose lobes their rows can't hold: a row at each sinus and each
// crest (LOBED_LOD_LEVELS), the second with no midrib column. The coarse levels' inner rows
// are widened to the blade's area.
inline constexpr int BLADE_LOD_ROWS[6] = {0, 16, 8, 4, 2, 1};
inline constexpr int LOBED_LOD_LEVELS = 2;
// the rows a blade's lobes take at the full level: a plain lobe's, a swept one's
inline constexpr int LOBE_ROWS = 6, SWEPT_LOBE_ROWS = 12;
// a blister's height at leaf.bladeBullate01 1, × the blade's half-width
inline constexpr double BULLA_HEIGHT = 0.12;
// a frond's outline sin(π u^e): e from leaf.pinnaPeak01 (u^e = 0.5 at the peak)
inline double PinnaExponent(const Params& leafSettings) {
  return IsNull(leafSettings.pinnaPeak) ? 0.65 : js::Log(0.5) / js::Log(Clamp(leafSettings.pinnaPeak, 0.15, 0.8));
}
// a palmate leaf's petiole at each of its blades' levels
inline constexpr int PETIOLE_LOD_SEGMENTS[6] = {5, 4, 3, 2, 1, 1}, PETIOLE_LOD_SIDES[6] = {5, 4, 4, 3, 3, 3};
inline constexpr int BLADE_LOD_LEVELS = 6;
// Template.lodRows: a blade's rows at each level, then the levels past its kite, drawn where
// a kite's one row would be this share of the pixels a row is drawn at: a compound leaf as
// one blade, and a twig cluster keeping every 2nd then every 4th leaf, each grown to keep
// the area.
inline constexpr int TEMPLATE_LOD_LEVELS_MAX = 8;
inline constexpr double TEMPLATE_LOD_ROWS[TEMPLATE_LOD_LEVELS_MAX] = {0, 16, 8, 4, 2, 1, 0.5, 0.25};

// Rows along an organ (HostOptions.outlineToleranceM): a span split no finer than this share of
// it, nor past this many rows; its outline sampled this often in each span.
inline constexpr double OUTLINE_SPAN_MIN = 1.0 / 2048;
inline constexpr size_t OUTLINE_ROWS_MAX = 768;
inline constexpr int OUTLINE_SPAN_SAMPLES = 32;
// HostOptions.outlineToleranceM: the tolerances (m) of a template's full levels, finest first,
// each > 0 drawn within it, 0 as without the option; none for a lone 0 (the full level as always)
inline std::vector<double> OutlineTolerances(const Params& config) {
  std::vector<double> tolerances{js::Max(0, config.outlineToleranceM)};
  for (const double more : {config.outlineToleranceM1, config.outlineToleranceM2, config.outlineToleranceM3})
    if (!IsNull(more)) tolerances.push_back(js::Max(0, more));
  if (tolerances.size() == 1 && !(tolerances[0] > 0)) tolerances.clear();
  return tolerances;
}
// up to four lines of an outline at a row: each point (along the organ, across it)
using OutlinePoints = std::array<std::array<double, 2>, 4>;

// The greatest distance a line of an organ's outline (outline(u, points)) leaves its chord from
// u from to to, with the bow of its axis there (bend(u): its turn per length) from the chord:
// an organ length long.
template <typename Outline, typename Bend>
double OutlineSpanDeviation(double from, double to, double length, const Outline& outline, const Bend& bend) {
  OutlinePoints fromPoints{}, toPoints{}, midPoints{};
  outline(from, fromPoints);
  outline(to, toPoints);
  double worst = 0;
  for (int k = 1; k < OUTLINE_SPAN_SAMPLES; k++) {
    outline(from + (to - from) * k / OUTLINE_SPAN_SAMPLES, midPoints);
    for (size_t m = 0; m < midPoints.size(); m++) {
      // the sample's distance from the chord
      const double chordAlong = toPoints[m][0] - fromPoints[m][0], chordAcross = toPoints[m][1] - fromPoints[m][1];
      const double offAlong = midPoints[m][0] - fromPoints[m][0], offAcross = midPoints[m][1] - fromPoints[m][1];
      const double share = Clamp((offAlong * chordAlong + offAcross * chordAcross) / js::Max(1e-30, chordAlong * chordAlong + chordAcross * chordAcross), 0, 1);
      worst = js::Max(worst, js::Hypot(offAlong - share * chordAlong, offAcross - share * chordAcross));
    }
  }
  // (an arc turning κ per length bows from a chord h by κ h² / 8; κ the most at its ends or middle)
  const double spanLength = (to - from) * length, turn = js::Max({bend(from), bend((from + to) / 2), bend(to)});
  return worst + turn * spanLength * spanLength / 8;
}
// The greatest of those over rows (u 0 to 1, in order): how far the organ drawn through them
// lies from its outline and arch.
template <typename Outline, typename Bend>
double OutlineDeviation(const std::vector<double>& rows, double length, const Outline& outline, const Bend& bend) {
  double worst = 0;
  for (size_t k = 0; k + 1 < rows.size(); k++) worst = js::Max(worst, OutlineSpanDeviation(rows[k], rows[k + 1], length, outline, bend));
  return worst;
}
// rows even rows, u 0 to 1
inline std::vector<double> EvenRows(int rows) {
  std::vector<double> placed;
  for (int k = 0; k <= rows; k++) placed.push_back(static_cast<double>(k) / rows);
  return placed;
}

// The rows, from u 0 to 1, of an organ length long whose outline lies within tolerance of each
// chord between two: evenRows even rows, each span halved while a line of the outline
// (outline(u, points)) leaves its chord by more, or the organ's bend (bend(u): its turn per
// length) bows its axis from the chord by more.
template <typename Outline, typename Bend>
std::vector<double> OutlineRows(int evenRows, double tolerance, double length, const Outline& outline, const Bend& bend) {
  auto deviation = [&](double from, double to) { return OutlineSpanDeviation(from, to, length, outline, bend); };
  std::vector<double> rows{0};
  const int even = evenRows > 1 ? evenRows : 1;
  // (spans split depth first, so the rows come in order)
  std::vector<std::array<double, 2>> pending;
  for (int span = even - 1; span >= 0; span--) pending.push_back({static_cast<double>(span) / even, static_cast<double>(span + 1) / even});
  while (!pending.empty()) {
    const std::array<double, 2> span = pending.back();
    pending.pop_back();
    if (span[1] - span[0] > 2 * OUTLINE_SPAN_MIN && rows.size() + pending.size() < OUTLINE_ROWS_MAX && deviation(span[0], span[1]) > tolerance) {
      const double middle = (span[0] + span[1]) / 2;
      pending.push_back({middle, span[1]});
      pending.push_back({span[0], middle});
      continue;
    }
    rows.push_back(span[1]);
  }
  return rows;
}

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
  PRNG* random = nullptr;
  const std::vector<double>* draws = nullptr;
  size_t drawIndex = 0;
  double fixedValue = 0;
  std::vector<double>* log = nullptr; // a live source's draws, kept (an organ's record)

  static DrawSource live(PRNG& stream) {
    DrawSource source;
    source.random = &stream;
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
  static DrawSource forTemplate(double phase) {
    DrawSource source;
    source.mode = Mode::Template;
    source.fixedValue = phase;
    return source;
  }
  double next() {
    if (mode == Mode::Live) {
      const double draw = random->next();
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
struct LeafContext {
  const Params* leafSettings = nullptr;
  double leafFloor = 0;
  Color abaxialColor, baseLeafColor, variegationColor;
  int bladeLod = 0;
  // the full level's greatest distance from the blade's outline (its units; 0: rows as always)
  double outlineTolerance = 0;
  // while a full level's distance from the shape is measured (HostOptions.outlineToleranceM):
  // the greatest of its blades' outlines' and arches' from their rows (its units)
  double* outlineDeviation = nullptr;
  Vec3 gravityDirection{0, -1, 0}, upAxis{0, 1, 0};
  DrawSource* leafRandom = nullptr;
  MeshBuffer* leaves = nullptr;
  double peakPow = 1, gravityScale = 1, vFoldAngle = 0, vernationCoil = 0, waterY = 0, leafAgeNow = 1;
  // furl: still rolled up; wilt: dead and collapsing; coilRows: the curl a parametric
  // organ's row count is set by. 0: none.
  double furl = 0, wilt = 0, coilRows = 0;
  double interjectedLeafletRatio = 0; // an axis's pinnate leaf: its interjected leaflets, of the envelope's length
  bool palmateLobe = false;           // the blade being made is one lobe of a palmately lobed leaf
  FnRef<double(const Vec3&)> heightOf;
  FnRef<double(const Vec3&)> lightAt;
  FnRef<Vec3(const Vec3&, double)> liftTo;
  FnRef<Vec3(const Vec3&, double)> alongSubstrate;
  FnRef<void(double, int, int)> onBlade;   // (ruffle phase, rows, columns): recording an organ
  FnRef<void(int, int, int, int)> onPinna; // (pair, side, sub-pinna, its side)
  FnRef<void()> counted;
  double* bladeLengthMax = nullptr; // while a leaf template is made: its longest blade
  // while the plant's own blades are built: the largest feature of a blade's outline its level
  // leaves out (m; PlantOutput.bladeFeatureDroppedM)
  double* featureDroppedMax = nullptr;
};

// A node of an axis, as a sheath runs down it.
struct NodeFrame {
  Vec3 position, direction, normal;
  double radius;
  Vec3 wind;
  double occlusion;
};

// What a tendril reads of the scene.
struct TendrilScene {
  const std::optional<Support>* support = nullptr;
  double gravityScale = 1;
  Vec3 gravityDirection{0, -1, 0}, upAxis{0, 1, 0};
};

void PolyTube(MeshBuffer& mesh, const std::vector<Vec3>& points, double startRadius, double endRadius, const Color& color, const Vec3& w, double order,
              double occlusion, bool windFade = true);
void LeafTube(MeshBuffer& leaves, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& color, const Vec3& w,
              double order, double occlusion, int segmentCount = 5, int sides = 5);
// A fruit's coarser levels, for one a few pixels long. The hull: FRUIT_HULL_RINGS rings of
// FRUIT_HULL_SIDES sides along +Z, each an ellipse fitted to the fruit's vertices in its
// slice and coloured as their mean, closed to a point at each end. The octahedron: the
// hull's two ends and the four ends of its widest ring's axes, grown about its middle to
// the hull's surface area. Each is empty where it has no fewer triangles than the level
// before. length: the fruit's along Z. A patterned skin's u offset (FRUIT_SKIN_U) is kept on both.
inline constexpr int FRUIT_HULL_RINGS = 4, FRUIT_HULL_SIDES = 6;
struct FruitLevels {
  MeshBuffer hull, octahedron;
  double length = 0;
};
FruitLevels CoarseFruit(const MeshBuffer& fruit);
void FrondMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double frondLength, const Vec3& wind,
               double order, double arch, double colorTint);
void PeltateMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& startDirection, double length, double padRadius, const Vec3& wind,
                 double order, double colorTint = 1.0);
void SleeveMesh(MeshBuffer& leaves, const Vec3& position, const Vec3& direction, const Vec3& normal, double startRadius, double endRadius, double length,
                double az, double arc, const Color& color, const Vec3& wind, double order, double occlusion, double shadeStart = 0.9,
                double shadeEnd = 1.08);
// leaf.petioleAlbedo, or the leaf's own colour × darken
Color PetioleColor(const Params& leafSettings, const Color& leafColor, double darken);
void SheathMesh(MeshBuffer& leaves, const std::vector<NodeFrame>& stemNodes, double sheathLength, double girthScale, double az, const Color& color);
void PalmateLeafMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& outDirection, const Vec3& sideHint, double size, const Vec3& wind, double order,
                     double arch, double colorTint);
void BladeMesh(LeafContext& leafContext, const Vec3& basePoint, const Vec3& startDirection, const Vec3& sideHint, double length, double maxHalfWidth,
               double archAmount, double camberAmount, double ruffleAmount, double petioleRatio, const Vec3& wind, double order,
               double colorTint = 1.0);
void TendrilMesh(MeshBuffer& mesh, const TendrilScene& sc, Vec3 start, const Vec3& radial, const Vec3& nodeDirection, double tendrilLength,
                 double coilCount, double nodeRadius, const Color& color, const Vec3& wind, double order, double occlusion);
// a stolon: its rise off the crown (share of its run, and height per run), its veer to the side
// (per run, at its tip), its segments
inline constexpr double STOLON_ARCH_SHARE = 0.3, STOLON_ARCH_RISE = 0.06, STOLON_VEER = 0.1;
inline constexpr int STOLON_STEPS = 16;
void StolonMesh(MeshBuffer& mesh, const Vec3& start, const Vec3& radial, const Vec3& side, const Vec3& upAxis, double run, double fullRun, double radius,
                const Color& color, const Vec3& wind, double occlusion);
void StalkMesh(MeshBuffer& mesh, const Vec3& start, const Vec3& end, double startRadius, double endRadius, const Color& color, const Vec3& wind, double order,
               double occlusion, double archY, const std::optional<Vec3>& controlPoint, int maxSegments, double from = 0, double to = 1, bool closedEnd = false);
void StalkPathMesh(MeshBuffer& mesh, const std::vector<Vec3>& points, const std::vector<double>& radii, const Color& color, const Vec3& wind, double order, double occlusion);
void BendMesh(MeshBuffer& mesh, uint32_t firstVertex, const std::vector<double>& nodeData, const Vec3& up);

} // namespace verdant
