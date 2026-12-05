// Parametric organs (src/verdant-core.js: crownTip ... expandOrgans; docs/parametric-organs.md).
// An organ set holds each organ's inputs as a + b x in the age fraction x; evaluated at
// any x it is the mesh a build at that age makes (the same organ mesh code).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Base.hpp"
#include "FnRef.hpp"
#include "JsMath.hpp"
#include "LightField.hpp"
#include "Mesh.hpp"
#include "OrganMesh.hpp"
#include "Params.hpp"
#include "Support.hpp"

namespace verdant {

// A set's light field over the plant's growth: snapshots of the foliage's cells, and the
// intervals between them (a and b: snapshot indices), linearly between.
struct LightKeys {
  double ext = 1;
  int res = 1;
  double k = 0;          // extinction
  Vec3 dir{0, 1, 0};     // to the sun
  std::vector<Vec3> sky; // the sky's directions
  double skyF = 0, end = 1;
  std::vector<std::vector<float>> snaps;
  int last = 0; // the snapshot at the age
  struct Interval {
    double t0, t1;
    int a, b;
  };
  std::vector<Interval> iv;
};

// A crown's trunk, every node it will grow (time, frame, radius, ao), its tip's radius and
// the age it is built to.
struct CrownAnchor {
  std::vector<double> t, radius, ao;
  std::vector<Vec3> pos, dir, normal, wind;
  double r = 0, upTo = 1;
};

using Lin = std::array<double, 2>; // a + b x

// Where an instance or organ came from (the JavaScript's instTag: 'N' seed ':' m, 'J' seed
// ':' i ':' k, 'L' seed ':' i, 'L' seed ':' i 's'): an organ's identity across builds of
// one plant at different ages (its key: the tag '@' the placements under it before it).
struct InstTag {
  char kind = 0;
  uint8_t n = 0; // numbers in v
  bool spur = false;
  std::array<double, 3> v{};
};
struct OrganKey {
  InstTag tag;
  int seq = 0;
}; // (seq -1: no '@': a tendril's, 'T' seed ':' i)

struct Organ {
  // a blade (or frond)
  std::array<Vec3, 2> base{};
  Vec3 dir{}, side{};
  Lin len{};
  double aspect = 0, arch = 0, camber = 0, ruffle = 0, pet = 0;
  Vec3 wind{};
  double ord = 0, tint = 1;
  Col col;
  double light = 1, phase = 0;
  std::optional<Timeline> tl;
  bool hasDraws = false;
  std::vector<double> draws;
  struct Crown {
    double az, pitch;
  };
  std::optional<Crown> crown;
  struct Sheath {
    Lin sl;
    double f;
    Col col;
  };
  std::optional<Sheath> sheath;
  std::optional<Lin> life;
  Vec3 rv{};
  bool hasRk = false, hasLk = false, hasBend = false;
  std::vector<double> rk, lk, bend;
  double furl = 0, wilt = 0, ageF = 0;
  // a tendril (dir, len, col, wind, ord too)
  Vec3 pos{}, rad{};
  double coils = 0, r = 0, ao = 1;
  // a crown frond's layout (each pinna's blade grid: pair, side, sub-pinna, its side, rows, cols)
  std::vector<std::array<int, 6>> layout;
  int32_t car = -1;            // its carrier (the build's organCar), -1: none
  std::optional<OrganKey> key; // (an axis leaf's)
};

enum class OrganKind : uint8_t { Blade,
                                 Frond,
                                 Linear,
                                 Tendril };

struct OrganSet {
  OrganKind kind = OrganKind::Blade;
  double years = 1, x = 1;
  bool gpu = false, axis = false;
  int rows = 0, cols = 0;
  Params blade; // the leaf settings (the organ meshes read those of BLADE_KEYS, FROND_KEYS)
  struct Derived {
    double peakPow = 1, vFoldRad = 0;
    Col varCol, abaxCol, stipeCol;
  };
  Derived derived;
  double coilK = 0, coilRows = 0;
  struct Scene {
    double gravityScale = 1;
    Vec3 gravDir{0, -1, 0}, upAxis{0, 1, 0};
    double waterY = 0, floor = 0;
    std::optional<Support> support; // a tendril set's
  };
  Scene scene;
  std::optional<CrownAnchor> anchor;
  const LightKeys* light = nullptr; // owned by the plant (crowns share one)
  bool hasLightK = false;
  std::vector<double> lightK;
  std::vector<Organ> organs;
  // a linear set: its mesh at x = 1 and each vertex's rate
  MeshBuf mesh;
  std::vector<double> rate;
  // a rosette frond set's layout (as Organ::layout)
  std::vector<std::array<int, 6>> layout;

  // the light field at the last x asked (crownField)
  mutable double fieldX = js::NOT_A_NUMBER;
  mutable std::optional<FoliageLight> field;
};

// A frond's hooks (the layout's record)
struct OrganHooks {
  FnRef<void(int, int, int, int)> onPinna;
  FnRef<void(double, int, int)> onBlade;
};

struct TipFrame {
  Vec3 pos, dir, normal, wind;
};
TipFrame CrownTip(const CrownAnchor& an, double x);
const FoliageLight& CrownField(const OrganSet& os, double x);
double LightThrough(const LightKeys& lf, const FoliageLight& fl, const Vec3& p);
std::vector<NodeFrame> CrownTrunk(const CrownAnchor& an, double x);
double KeyedLight(const OrganSet& os, const std::vector<double>& lk, double x);
Vec3 OrganBase(const OrganSet& os, const Organ& o, double x);
double OrganLight(const OrganSet& os, const Organ& o, double x);
struct CrownPlace {
  Vec3 base, dir, side, wind;
};
CrownPlace PlaceInCrown(const OrganSet& os, const Organ& o, double x);

Col ColAt(const MeshBuf& m, uint32_t v);
void EvalOrgan(const OrganSet& os, const Organ& o, double x, MeshBuf& buf, const OrganHooks* hooks = nullptr, int lod = 0);
void EvalTendril(const OrganSet& os, const Organ& o, double x, MeshBuf& buf);
void EvalOrganSet(const OrganSet& os, double x, MeshBuf& buf);
void EvalOrganSetBody(const OrganSet& os, double x, MeshBuf& buf, int lod = 0);
inline constexpr double ORGAN_BOUNDS_PAD = 0.03;
void OrganSetBounds(const OrganSet& os, double x, Vec3& lo, Vec3& hi);
void ExpandOrgans(const std::vector<OrganSet>& sets, double t, MeshBuf& buf);

} // namespace verdant
