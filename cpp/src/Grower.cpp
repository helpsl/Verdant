// growPlant's setup and PASS 1 (src/verdant-core.js lines 1428-2106), line for line.
#include "Grower.hpp"
#include "Base.hpp"
#include "JsMath.hpp"
#include "Params.hpp"
#include "PlantParams.hpp"
#include "Support.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace verdant {

Grower::Grower(const PlantParams& pp_, const GrowHooks* hooks_, const ClusterCtx* clusterCtx_)
    : pp(pp_),
      cfg(pp_.cfg),
      hooks(hooks_),
      clusterCtx(clusterCtx_),
      clusterRecord(clusterCtx_ && clusterCtx_->record),
      rng(cfg.seed),
      leafRNG(js::toUint32(js::toInt32(cfg.seed) ^ 0x5A3C91)),
      reproRNG(js::toUint32(js::toInt32(cfg.seed) ^ 0x91E42B)),
      lightField(1, 24),
      foliage(1, 12) {
  // Environment vectors & normalized gravity scale (cleanly vanishes at 0g)
  s_g = clamp(cfg.gravity / 9.81, 0, 2);
  const double gK = js::max(0, js::orElse(cfg.gravSenseHalfG, 0));
  s_gSense = gK > 0 ? s_g * (1 + gK) / (s_g + gK) : s_g;
  // Gravimorphism
  const double gmK = js::max(0, js::orElse(cfg.gravimorphism, 0));
  const double gmS = js::max(s_g, clamp(isNull(cfg.gravimorphFloorG) ? 0.25 : cfg.gravimorphFloorG, 0.01, 1));
  gmLen = gmK > 0 ? js::pow(gmS, -0.12 * gmK) : 1;
  gmR = gmK > 0 ? js::pow(gmS, 0.03 * gmK) : 1;
  gmE = gmK > 0 ? js::pow(gmS, 0.2 * gmK) : 1;
  gmSag = 1 / (gmR * gmR * gmE);
  SUP = buildSupport(cfg);
  const double az = deg2rad(cfg.lightAz), el = deg2rad(cfg.lightEl);
  lightDir = V3::norm({js::cos(el) * js::cos(az), js::sin(el), js::cos(el) * js::sin(az)});
  windDir = V3::norm({1.0, 0.0, 0.25});
  skyF = clamp(js::orElse(cfg.skyLightFraction, 0), 0, 1);
  skyDirs.push_back({0, 1, 0});
  for (int k = 0; k < 6; k++) {
    const double a = (k / 6.0) * js::PI * 2, e = deg2rad(40);
    skyDirs.push_back({js::cos(e) * js::cos(a), js::sin(e), js::cos(e) * js::sin(a)});
  }
  waterY = js::max(0, js::orElse(cfg.waterLevel, 0));
  subTiltRad = deg2rad(js::orElse(cfg.substrateTilt, 0));
  upAxis = {js::sin(subTiltRad), js::cos(subTiltRad), 0};
  sideAxisX = {js::cos(subTiltRad), -js::sin(subTiltRad), 0};
  photoZeroBoost = 1.0 + 0.65 * (1.0 - clamp(s_gSense, 0, 1));
  age = clamp(cfg.ontogenyAge, 0.08, 1.0);
  Y = js::max(0.05, cfg.yearsToMaturity);
  A = age * Y;
  leafMulA = mix(0.38, 1.0, age);
  foliageYrs = js::max(0.05, cfg.foliageSeasons);
  juvYrs = js::max(foliageYrs, clamp(cfg.juvenileFoliageFraction, 0, 1) * Y);

  meristem = cfg.meristemLayout;
  maxOrders = static_cast<int>(js::max(1, js::round(cfg.orders)));
  effMaxOrd = maxOrders;
  effProst = clamp(cfg.prostrate, 0, 1) * clamp(s_g, 0, 1);
  isGroundRosette = meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock;
  fieldExtent = isGroundRosette ? js::max(0.4, cfg.leafSize * 1.7 + cfg.crownRadius)
                                : js::max({0.6, cfg.trunkHeight * 1.7, cfg.leafSize * 2.0});
  lightField = LightField3D(fieldExtent, 24);
  lightRes = static_cast<int>(clamp(js::round((2 * fieldExtent) / js::max(1e-3, cfg.leafSize * 0.8)), 12, 64));
  foliage = FoliageLight(fieldExtent, lightRes);
  kExt = js::max(0, cfg.lightExtinction);

  MAX_BRANCHES = static_cast<int>(js::max(1, js::round(cfg.maxBranches)));

  // ---- PER-ORDER PARAMETERS: AUTO gives what a key is when neither the preset nor
  // perOrder sets it (null) ----
  for (int k = 0; k <= maxOrders + 1; k++) {
    Params c = orderSettings(pp, k);
    c.leafyWhenYoung = c.bearsLeaves != 0;
    if (isNull(c.segsPerM)) c.segsPerM = k == 0 ? 5.5 : 4.5;
    if (isNull(c.nutationWavelength)) c.nutationWavelength = 0.6;
    if (isNull(c.leafCluster)) {
      const double buds = c.phyllo == Phyllo::Whorled ? js::max(2, js::round(c.whorlCount)) : (c.phyllo == Phyllo::Decussate ? 2 : 1);
      c.leafCluster = js::max(1, js::round((c.crossSectionMode == CrossSectionMode::Ribbed ? 3 : 2) * c.leafDensity / buds));
    }
    if (isNull(c.flexCompliance)) c.flexCompliance = 0.25 + k * 0.55;
    if (isNull(c.nutationDegPerM)) c.nutationDegPerM = (0.14 + k * 0.06) * (1 - c.apical * 0.45) * 180 / js::PI;
    if (isNull(c.bendLimit)) c.bendLimit = 0.22 + k * 0.06;
    if (isNull(c.windFlagWeight)) c.windFlagWeight = 0.45 + k * 0.45;
    if (isNull(c.spawnStart)) c.spawnStart = k == 0 ? mix(0.08, 0.40, c.acrotony) : 0.16;
    if (isNull(c.earlyShootStart)) {
      c.earlyShootStart = (k < js::round(cfg.orders) - 2 && cfg.meristemLayout == MeristemLayout::BranchingAxes && cfg.yearsToMaturity >= 3 &&
                           c.crossSectionMode != CrossSectionMode::Ribbed && c.crossSectionMode != CrossSectionMode::CladodeFlat &&
                           !(c.stemChlorophyll > 0.5) && c.climbingMode == ClimbingMode::None && cfg.supportMode == SupportMode::None)
                              ? js::min(c.spawnStart, 0.05)
                              : c.spawnStart;
    }
    if (isNull(c.budBreakProb)) c.budBreakProb = c.crossSectionMode == CrossSectionMode::Ribbed ? 0.24 : (0.36 + (1 - c.apical) * 0.28);
    if (isNull(c.lengthRatio)) c.lengthRatio = mix(0.45, 0.72, 1 - c.apical);
    if (isNull(c.forkAngle)) c.forkAngle = clamp(c.insertionAngle * 0.62, 18, 52);
    if (c.bearsLeaves < 0) c.bearsLeaves = k >= ((c.acrotony < 0.35 || c.stemChlorophyll > 0.5) ? 0 : js::max(0, effMaxOrd - 2)) ? 1 : 0;
    if (isNull(c.foliageStart)) c.foliageStart = k == 0 && c.crossSectionMode != CrossSectionMode::Ribbed ? 0.25 : 0;
    orderCfgs.push_back(c);
  }

  effH = cfg.trunkHeight * gmLen;
  effR = cfg.trunkRadius * js::pow(age, 0.72);
  R0 = cfg.trunkRadius;
  effLeafSz = cfg.leafSize * mix(0.38, 1.0, age);
}

double Grower::cladodeK(double u) const {
  return cfg.crossSectionMode == CrossSectionMode::CladodeFlat && cfg.cladodeProfile > 0
             ? mix(1, 0.16 + 0.84 * js::pow(js::sin(js::PI * clamp(u, 0, 1)), 0.5), clamp(cfg.cladodeProfile, 0, 1))
             : 1;
}

std::array<double, 2> Grower::padAxes(double r) {
  if (!padR0) {
    padR0 = js::Infinity;
    for (const Branch* b : branches)
      if (!b->isAerial && b->children.empty() && !b->nodes.empty()) padR0 = js::min(*padR0, b->nodes[0]->radius);
  }
  const double f = js::min(r, *padR0), e = js::max(0, r - *padR0);
  return {f * cfg.cladodeWidth + e, f * cfg.cladodeThickness + e};
}

int Grower::leafState(const Branch& br, const Node& nd, double T) const {
  if (!(nd.t <= T) || T >= br.bareFrom) return 0;
  if (nd.t >= br.renewFrom) return 2;
  const double a = T - nd.t;
  return a < foliageYrs ? 2 : (isUndef(nd.spurOff) || T < nd.spurOff) ? 1
                                                                      : 0;
}

double Grower::lightIn(const FoliageLight& fl, const Vec3& p) const {
  const double sun = js::exp(-kExt * fl.depth(p, lightDir));
  if (skyF <= 0) return sun;
  double sky = 0;
  for (const Vec3& sd : skyDirs) sky += js::exp(-kExt * fl.depth(p, sd));
  return mix(sun, sky / static_cast<double>(skyDirs.size()), skyF);
}

std::vector<double> Grower::nodeLeafAreas(const Branch& br, double T, double mul, bool young) const {
  const Params& c = OC(SO(br));
  const size_t nn = br.nodes.size();
  std::vector<double> A(nn, 0.0);
  if (!(isNull(T) && !young ? c.bearsLeaves == 1 : c.leafyWhenYoung) || c.leafComplexity == LeafComplexity::SpineCluster) return A;
  const double fs = js::floor(br.nMature * c.foliageStart), sz = c.leafSize * mul;
  const double one = sz * sz * (c.leafComplexity == LeafComplexity::Simple ? 0.3 * js::max(0.15, c.laminaAspect) * 2 : 0.35);
  const double ss = clamp(c.shortShootFraction, 0, 1),
               perBud = c.leafCluster * (1 - ss) + ss * js::max(1, js::round(c.shortShootLeaves));
  for (size_t i = static_cast<size_t>(js::max(1, fs)); i < nn; i++) {
    const int ls = isNull(T) ? 2 : leafState(br, *br.nodes[i], T);
    if (ls == 0 || (ls == 1 && !(ss > 0))) continue;
    if (c.leafComplexity == LeafComplexity::Needle) {
      if (ls < 2) continue;
      const double segL = V3::len(V3::sub(br.nodes[i]->pos, br.nodes[i - 1]->pos));
      A[i] = c.needlesPerM * segL * sz * sz * js::max(0.02, c.laminaAspect);
    } else if (br.nodes[i]->isNode) {
      A[i] = one * (ls == 2 ? perBud : ss * js::max(1, js::round(c.shortShootLeaves))) *
             (br.nodes[i]->hasBuds ? static_cast<double>(br.nodes[i]->buds.size()) : 1);
    }
  }
  return A;
}

// ---- PASS 1: SKELETON TOPOLOGY + TROPISMS + LIGHT-FIELD + THIGMOTROPISM ----
void Grower::queueEarly(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (earlyQueue.size() < MAX_BRANCHES * 0.5) earlyQueue.push_back({parent, nodeIdx, args});
}
void Grower::queueAxis(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (parent && parent->early) {
    queueEarly(parent, nodeIdx, args);
    return;
  }
  if (pendingAxes() < static_cast<size_t>(MAX_BRANCHES)) growQueue.push_back({parent, nodeIdx, args});
}
void Grower::growEarly() {
  growingEarly = true;
  for (size_t q = 0; q < earlyQueue.size(); q++) {
    const QueuedAxis t = earlyQueue[q]; // (a copy: growing it may queue more)
    Branch* ch = growBranch(t.args);
    if (ch) {
      earlyCount++;
      t.parent->children.push_back({ch, t.nodeIdx});
    }
  }
  growingEarly = false;
}
void Grower::growQueued() {
  while (growNext < growQueue.size()) {
    const QueuedAxis t = growQueue[growNext++];
    Branch* ch = growBranch(t.args);
    if (ch && t.parent) t.parent->children.push_back({ch, t.nodeIdx});
  }
}

Branch* Grower::growBranch(const AxisArgs& a) {
  const int order = a.order;
  const double length = a.length, baseR = a.baseR, baseWind = a.baseWind, seed = a.seed;
  Branch* const parentBr = a.parentBr;
  const int parentIdx = a.parentIdx;
  if ((!growingEarly && branches.size() >= static_cast<size_t>(MAX_BRANCHES)) || length < 0.04) return nullptr;
  const int so = a.cfgOrder ? *a.cfgOrder : order;
  const Params &c = OC(so), &cc = OC(so + 1);
  PRNG rng(seed); // this axis's own stream
  Branch* br = newBranch();
  br->order = order;
  br->cfgOrder = so;
  br->parentBr = parentBr;
  br->parentIdx = parentIdx;
  br->baseR = baseR;
  br->seed = seed;
  br->L = length;
  br->early = growingEarly;
  branches.push_back(br);

  const double internode = c.internodeLength > 0 ? js::max(0.005, c.internodeLength * gmLen)
                                                 : js::max({0.01, length / 16, js::min(order == 0 ? 0.18 : 0.22, length / js::max(1, c.minNodesPerAxis))});
  const double stepsPerNode = js::max(1, js::round(internode * c.segsPerM));
  const double ds = internode / stepsPerNode;
  const double segsD = js::max(2, js::round(length / ds));
  const int segs = static_cast<int>(segsD);
  br->ds = ds;
  br->nMature = segs + 1;
  br->internode = internode;
  twigSp = js::min(twigSp, internode);

  // Nutation: smooth noise in arc length
  PRNG nrng(hash32(seed, 0x6e6f6973));
  PRNG dnrng(hash32(seed, 0x64666c));
  std::vector<std::array<double, 2>> lattice;
  auto latAt = [&](size_t k) -> const std::array<double, 2>& {
    while (lattice.size() <= k) {
      const double x = nrng.nextSigned(), y = nrng.nextSigned();
      lattice.push_back({x, y});
    }
    return lattice[k];
  };
  const double lam = js::max(0.05, c.nutationWavelength);
  auto noiseAt = [&](double sArc) -> std::array<double, 2> {
    const double x = sArc / lam, k = js::floor(x), f = x - k, t = f * f * (3 - 2 * f);
    const std::array<double, 2> av = latAt(static_cast<size_t>(k)), bv = latAt(static_cast<size_t>(k) + 1);
    return {mix(av[0], bv[0], t), mix(av[1], bv[1], t)};
  };

  Vec3 p = a.startPos, d = V3::norm(a.startDir);
  Vec3 n = a.startNormal ? V3::norm(V3::perp(*a.startNormal, d)) : initNormal(d);

  // Phyllotaxis: the bud azimuths at node j, about the node's normal
  const double az0 = rng.range(0, js::PI * 2), divRad = deg2rad(c.divAngle);
  auto budsAt = [&](int j) -> std::vector<double> {
    if (c.phyllo == Phyllo::Distichous) {
      double a0 = az0;
      if (c.distichousPlane == DistichousPlane::Horizontal) {
        const Vec3 h = V3::cross(upAxis, d);
        if (V3::len(h) > 0.05) a0 = js::atan2(V3::dot(h, V3::cross(d, n)), V3::dot(h, n));
      }
      return {a0 + j * js::PI + rng.nextSigned() * deg2rad(c.rankJitter)};
    }
    if (c.phyllo == Phyllo::Decussate) {
      const double av = az0 + j * deg2rad(c.pairTwist);
      return {av, av + js::PI};
    }
    if (c.phyllo == Phyllo::Whorled) {
      const double wc = js::max(2, js::round(c.whorlCount)), av = az0 + j * divRad;
      std::vector<double> out;
      for (int w = 0; w < wc; w++) out.push_back(av + (w / wc) * js::PI * 2);
      return out;
    }
    return {az0 + j * divRad}; // spiral
  };
  int nodeJ = 0;
  const double flex = c.flexCompliance;
  const double torsionStep = deg2rad(c.torsion) * ds;

  // Sway phase: an axis moves with its parent where it attaches
  const double phR = rng.range(0, 6.28);
  const double phase = parentBr ? parentBr->nodes[parentIdx]->wind[2] : phR, phLag = parentBr ? (phR - 3.14) * 0.06 : 0;
  {
    Node* nd = newNode();
    nd->pos = p;
    nd->dir = d;
    nd->normal = n;
    nd->radius = baseR;
    nd->u = 0;
    nd->wind = {baseWind, order * 0.18, phase};
    nd->ao = 1.0;
    br->nodes.push_back(nd);
  }

  // extend(Infinity)
  int i = 0;
  bool stopped = false;
  double freeFrom = 0;
  for (; i < segs && !stopped; i++) {
    const double u = (i + 1) / segsD;
    const double sArc = i * ds;

    // 1. Gravitropism & order-weighted self-weight sag
    const double onsetT = c.gravTropOnset > 0 ? clamp(sArc / c.gravTropOnset, 0, 1) : 1;
    Vec3 gPerp = V3::perp(gravDir, d);
    if (c.gravTrop > 0 && V3::len(gPerp) < 0.2 && V3::dot(d, gravDir) < 0) gPerp = V3::addS(gPerp, n, 0.2);
    const Vec3 fGrav = V3::scale(gPerp, s_gSense * c.gravTrop * 0.85 * ds * onsetT * onsetT * (3 - 2 * onsetT));
    const Vec3 fSag = V3::scale(V3::perp(gravDir, d), s_g * gmSag * c.sag * flex * (0.25 + u * 0.95) * ds);
    // 2. Phototropism
    const Vec3 fPhoto = V3::scale(V3::perp(lightDir, d), c.photo * photoZeroBoost * 0.85 * ds);
    // 3. Autotropism
    const Vec3 fAuto = V3::scale(V3::perp(a.refDir, d), c.autotropism * 1.15 * ds);
    // 4. 3D space competition
    const Vec3 fSpace = growingEarly ? Vec3{0, 0, 0} : V3::scale(V3::perp(lightField.avoidGrad(p), d), c.spaceComp * 0.55 * ds);
    // 5. Nutation's imprint
    const Vec3 bVec = V3::cross(d, n);
    const double nAmp = deg2rad(c.nutationDegPerM) * ds;
    const std::array<double, 2> nz = noiseAt(sArc);
    const Vec3 fNoise = V3::add(V3::scale(n, nz[0] * nAmp), V3::scale(bVec, nz[1] * nAmp));

    Vec3 fTotal = V3::add(V3::add(fGrav, fSag), V3::add(V3::add(fPhoto, fAuto), V3::add(fSpace, fNoise)));

    // 5b. Aquatic buoyancy & fluid current
    if (waterY > 0.02 && p[1] < waterY) {
      const Vec3 fBuoy = V3::scale(V3::perp({0, 1, 0}, d), s_g * c.buoyancy * 1.65 * ds);
      const Vec3 fCurr = V3::scale(V3::perp(windDir, d), c.fluidCurrent * 1.45 * ds);
      fTotal = V3::add(fTotal, V3::add(fBuoy, fCurr));
    }
    // 5c. Prevailing wind flagging
    if (c.windFlagging > 0.01) fTotal = V3::add(fTotal, V3::scale(V3::perp(windDir, d), c.windFlagging * c.windFlagWeight * ds));
    // 6. Prostrate ground conformance
    if (effProst > 0.02) {
      const Vec3 hz = V3::norm(V3::addS(d, upAxis, -V3::dot(d, upAxis)));
      const double targetY = js::max(0.03, baseR * 1.25);
      const Vec3 desired = V3::norm(V3::addS(hz, upAxis, clamp((targetY - heightOf(p)) * 1.8, -1.2, 0.8)));
      fTotal = V3::add(fTotal, V3::scale(V3::perp(desired, d), effProst * 3.8 * ds));
    }
    // 6b. A climbing stem past its self-supporting length arches over
    const double SSL = c.selfSupportLength;
    const double flop = SSL > 0 && c.climbingMode != ClimbingMode::None && s_g > 0.05 ? clamp((sArc - freeFrom - SSL) / SSL, 0, 1) : 0;
    if (flop > 0) {
      Vec3 gp = V3::perp(gravDir, d);
      if (V3::len(gp) < 0.2 && V3::dot(d, gravDir) < 0) gp = V3::addS(gp, n, 0.2);
      fTotal = V3::add(V3::scale(fTotal, 1 - flop), V3::scale(gp, flop * js::min(1, s_g) * 5 * ds));
    }
    // 7. Thigmotropism & obstacle avoidance
    const std::optional<Surface> surf = querySurface(p, SUP);
    const double CN = c.circumnutationRadius;
    const double reach = CN > 0 ? js::max(baseR + c.climbContactGap, CN * clamp((sArc - freeFrom) / (3 * CN), 0.15, 1)) : 1.8;
    if (surf) {
      if (c.climbingMode != ClimbingMode::None && c.thigmoWeight > 0.01 && surf->dist < reach) {
        if (surf->dist > baseR + c.climbContactGap) {
          const Vec3 toSurf = V3::norm(V3::sub(surf->closest, p));
          fTotal = V3::add(fTotal, V3::scale(V3::perp(toSurf, d), c.thigmoWeight * 2.2 * ds));
        } else {
          const Vec3 pref = s_g > 0.05 ? Vec3{0, 1, 0} : lightDir;
          Vec3 tangUp;
          if (surf->axis) {
            const double pa = V3::dot(pref, *surf->axis);
            tangUp = V3::scale(*surf->axis, js::abs(pa) > 0.5 ? js::sign(pa) : js::orElse(js::sign(V3::dot(d, *surf->axis)), 1));
          } else
            tangUp = V3::norm(V3::perp(pref, surf->normal));
          const Vec3 tangSide = V3::norm(V3::cross(surf->normal, tangUp));
          Vec3 climbDir;
          if (c.climbingMode == ClimbingMode::Twining)
            climbDir = V3::norm(V3::add(V3::scale(tangUp, 0.58), V3::scale(tangSide, 0.82)));
          else if (c.climbingMode == ClimbingMode::Tied)
            climbDir = surf->axis && js::abs(V3::dot(pref, *surf->axis)) < 0.5 && V3::dot(d, pref) > 0.7 ? d : tangUp;
          else {
            const Vec3 own = V3::perp(d, surf->normal);
            const double ol = V3::len(own);
            climbDir = V3::norm(V3::addS(V3::add(ol > 1e-3 ? V3::scale(own, 1 / ol) : tangUp, V3::scale(tangUp, 0.45)), surf->normal, -0.25));
          }
          fTotal = V3::add(fTotal, V3::scale(V3::perp(climbDir, d), c.thigmoWeight * 3.4 * ds));
        }
      } else if (surf->dist < 0.25 && !(CN > 0 && c.climbingMode != ClimbingMode::None)) {
        fTotal = V3::add(fTotal, V3::scale(V3::perp(surf->normal, d), (0.25 - surf->dist) * 8.0 * ds));
      }
    }

    const double fMag = V3::len(fTotal);
    if (fMag > 1e-5) {
      const double maxBend = js::min(0.42, c.bendLimit * 2.5 * ds);
      const double ang = maxBend * js::tanh(fMag / maxBend);
      const Vec3 nextD = V3::norm(V3::add(V3::scale(d, js::cos(ang)), V3::scale(V3::scale(fTotal, 1 / fMag), js::sin(ang))));
      n = transport(d, n, nextD);
      d = nextD;
    }
    if (js::abs(torsionStep) > 1e-5) n = V3::norm(V3::rotAxis(n, d, torsionStep));

    p = V3::addS(p, d, ds);

    // Ground clamp so weeping/prostrate limbs stay above floor
    const double floorY = effProst > 0.05 ? js::max(0.025, baseR * 1.1) : 0.08;
    bool supported = false;
    std::optional<Vec3> supN;
    double supR = js::Infinity;
    if (heightOf(p) < floorY && (order > 0 || effProst > 0.05 || flop > 0)) {
      if (growingEarly && effProst <= 0.05 && i > 2) {
        stopped = true;
        break;
      }
      p = liftTo(p, floorY);
      supported = s_g > 0.05;
      if (V3::dot(d, upAxis) < 0) {
        const Vec3 nextD = alongSubstrate(d, 0.02);
        n = transport(d, n, nextD);
        d = nextD;
      }
    }
    if (effProst > 0.2 && s_g > 0.05 && heightOf(p) < js::max(0.03, baseR * 1.25) * 1.6 + 0.02) supported = true;
    const std::optional<Surface> sNow = surf ? querySurface(p, SUP) : std::nullopt;
    if (sNow && sNow->dist < baseR + js::min(0.02, c.climbContactGap)) {
      p = V3::addS(sNow->closest, sNow->normal, baseR + js::min(0.025, c.climbContactGap));
      supported = true;
      supN = sNow->normal;
      supR = js::orElse(sNow->r, js::Infinity);
      freeFrom = sArc;
      const double dn = V3::dot(d, sNow->normal);
      if (dn < 0) {
        const Vec3 nextD = V3::norm(V3::addS(d, sNow->normal, -dn));
        n = transport(d, n, nextD);
        d = nextD;
      }
    }

    if (!growingEarly) lightField.add(p, (0.25 + (order > 0 ? 0.18 : 0.1)) * js::min(1, ds / 0.22));
    const double stemA = 2 * baseR * (1 - 0.55 * u) * ds;
    if (!growingEarly) foliage.add(p, stemA);
    const double wSway = clamp(baseWind + u * (0.24 + order * 0.22), 0, 1);
    const bool isNode = (i + 1) % static_cast<int>(stepsPerNode) == 0;
    {
      Node* nd = newNode();
      nd->pos = p;
      nd->dir = d;
      nd->normal = n;
      nd->radius = baseR * (1 - 0.55 * u);
      nd->u = u;
      nd->wind = {wSway, clamp(order * 0.25 + u * 0.35, 0, 1), phase + phLag * u};
      nd->ao = 1;
      nd->stemA = stemA;
      nd->isNode = isNode;
      if (isNode) {
        nd->hasBuds = true;
        nd->buds = budsAt(nodeJ++);
      }
      nd->supported = supported;
      nd->supN = supN;
      nd->supR = supR;
      br->nodes.push_back(nd);
    }

    // Sympodial / dichotomous early apical termination: the apex of this axis forks at a node
    if (isNode && order < effMaxOrd - 1 && c.habit != Habit::Monopodial && u > 0.55 && rng.next() < c.forkProb * 0.38) {
      const double forks = c.forkCount > 0 ? js::max(1, js::round(c.forkCount)) : c.habit == Habit::Dichotomous ? 2
                                                                                                                : (rng.next() < 0.65 ? 2 : 3);
      const double forkAng = deg2rad(c.forkAngle);
      const double baseAz = rng.range(0, js::PI * 2);
      const bool isPad = c.crossSectionMode == CrossSectionMode::CladodeFlat;
      for (int f = 0; f < forks; f++) {
        const double jit = rng.nextSigned() * 0.25;
        const double azf = isPad ? (f == 2 ? 0 : f * js::PI) + jit * 0.3 : baseAz + (f / forks) * js::PI * 2 + jit;
        const Vec3 rad = V3::rotAxis(n, d, azf);
        const double fa = isPad && f == 2 ? forkAng * 0.15 : forkAng;
        const Vec3 chD = V3::norm(V3::add(V3::scale(d, js::cos(fa)), V3::scale(rad, js::sin(fa))));
        std::optional<Vec3> chN;
        if (isPad) chN = V3::rotAxis(transport(d, n, chD), chD, (hash32(seed, i + 1, 200 + f) / 4294967296.0 - 0.5) * 0.7);
        const double chLen = length * rng.range(c.forkLengthMin, c.forkLengthMax);
        AxisArgs args{order + 1, p, chD, chD, chLen, baseR * 0.68, br, i + 1, wSway, static_cast<double>(hash32(seed, i + 1, 100 + f)), chN,
                      c.forkContinuesAxis ? std::optional<int>(so) : std::nullopt};
        queueAxis(br, i + 1, args);
      }
      stopped = true; // the apex is spent
      break;
    }

    // Node deflection
    if (isNode && c.nodeDeflectionDeg > 0) {
      const std::vector<double>& bs = br->nodes.back()->buds;
      double bx = 0, by = 0;
      for (const double av : bs) {
        bx += js::cos(av);
        by += js::sin(av);
      }
      const double k = js::hypot(bx, by) / static_cast<double>(bs.size());
      if (k > 1e-6) {
        const Vec3 away = V3::rotAxis(n, d, js::atan2(by, bx) + js::PI);
        const double ang = deg2rad(c.nodeDeflectionDeg) * k * (1 + 0.25 * dnrng.nextSigned());
        const Vec3 nextD = V3::norm(V3::add(V3::scale(d, js::cos(ang)), V3::scale(away, js::sin(ang))));
        n = transport(d, n, nextD);
        d = nextD;
      }
    }
  }

  // finish(): this axis's mature leaves now shade what grows after it
  br->LA = nodeLeafAreas(*br);
  br->hasLA = true;
  const double om = clamp(c.clumpingIndex, 0.05, 1);
  for (size_t k = 0; k < br->nodes.size(); k++)
    if (br->LA[k] > 0) foliage.add(br->nodes[k]->pos, br->LA[k] * om);

  if (order < effMaxOrd - 1 && pendingAxes() < static_cast<size_t>(MAX_BRANCHES)) {
    for (size_t k = 1; k < br->nodes.size(); k++) {
      const Node& nd = *br->nodes[k];
      const int ki = static_cast<int>(k);
      if (!nd.isNode || nd.u < c.spawnStart) continue;
      if (!growingEarly && order > 0 && c.shadeTol < 1 && lightAt(nd.pos) < (1 - c.shadeTol) * 0.32) continue;
      if (rng.next() > c.budBreakProb) continue;
      for (size_t w = 0; w < nd.buds.size(); w++) {
        if (pendingAxes() >= static_cast<size_t>(MAX_BRANCHES)) break;
        const double budAz = c.crossSectionMode == CrossSectionMode::CladodeFlat ? (js::cos(nd.buds[w]) >= 0 ? 0 : js::PI) : nd.buds[w];
        const Vec3 rad = V3::rotAxis(nd.normal, nd.dir, budAz + rng.nextSigned() * deg2rad(c.azimuthJitter));
        const double insAng = deg2rad(cc.insertionAngle + rng.nextSigned() * cc.insertionJitter);
        const Vec3 chD = V3::norm(V3::add(V3::scale(nd.dir, js::cos(insAng)), V3::scale(rad, js::sin(insAng))));
        if (c.windFlagging > 0.05 && V3::dot(chD, windDir) < -0.15 && rng.next() < c.windFlagging * 0.85) continue;
        const double lenWeight = mix(js::max(0.03, 1.05 - nd.u * c.lateralLengthTaper), 0.45 + js::sin(nd.u * js::PI) * 0.65, c.acrotony);
        const double chLen = length * cc.lengthRatio * lenWeight * rng.range(cc.lateralLengthMin, cc.lateralLengthMax);
        const double nComp = js::max(1, js::round(c.branchComplement));
        for (int j = 0; j < nComp; j++) {
          if (pendingAxes() >= static_cast<size_t>(MAX_BRANCHES)) break;
          const double off = nComp > 1 ? (j - (nComp - 1) / 2) / ((nComp - 1) / 2) : 0;
          const Vec3 dj = nComp > 1 ? V3::norm(V3::rotAxis(chD, nd.dir, off * deg2rad(c.complementSpreadDeg) * 0.5)) : chD;
          const double lj = chLen * (1 - 0.35 * js::abs(off));
          std::optional<Vec3> chN;
          if (c.crossSectionMode == CrossSectionMode::CladodeFlat)
            chN = V3::rotAxis(transport(nd.dir, nd.normal, dj), dj, (hash32(seed, ki, 300 + static_cast<double>(w)) / 4294967296.0 - 0.5) * 0.7);
          const double s = j == 0 ? hash32(seed, ki, static_cast<double>(w)) : hash32(seed, ki, static_cast<double>(w) * 31 + j);
          queueAxis(br, ki, {order + 1, nd.pos, dj, dj, lj, nd.radius * (nComp > 1 ? 0.5 : 0.65), br, ki, nd.wind[0], s, chN, std::nullopt});
        }
      }
    }
  }
  // Early shoots below spawnStart (earlyShootStart)
  if (order < effMaxOrd - 1 && c.earlyShootStart < c.spawnStart) {
    for (size_t k = 1; k < br->nodes.size(); k++) {
      const Node& nd = *br->nodes[k];
      const int ki = static_cast<int>(k);
      if (!nd.isNode || nd.u < c.earlyShootStart || nd.u >= c.spawnStart) continue;
      auto hq = [&](double w, double salt) { return hash32(seed, ki * 64 + w, salt) / 4294967296.0; };
      if (hq(0, 0x657262) > c.budBreakProb) continue;
      for (size_t w = 0; w < nd.buds.size(); w++) {
        const double wd = static_cast<double>(w);
        const Vec3 rad = V3::rotAxis(nd.normal, nd.dir, nd.buds[w] + (hq(wd, 0x65617a) * 2 - 1) * deg2rad(c.azimuthJitter));
        const double insAng = deg2rad(cc.insertionAngle + (hq(wd, 0x65696e) * 2 - 1) * cc.insertionJitter);
        const Vec3 chD = V3::norm(V3::add(V3::scale(nd.dir, js::cos(insAng)), V3::scale(rad, js::sin(insAng))));
        const double lenWeight = mix(js::max(0.03, 1.05 - nd.u * c.lateralLengthTaper), 0.45 + js::sin(nd.u * js::PI) * 0.65, c.acrotony);
        const double chLen = js::min(length * cc.lengthRatio * lenWeight * mix(cc.lateralLengthMin, cc.lateralLengthMax, hq(wd, 0x656c6e)),
                                     js::max(0.3, 1.2 * heightOf(nd.pos)));
        queueEarly(br, ki, {order + 1, nd.pos, chD, chD, chLen, nd.radius * 0.65, br, ki, nd.wind[0], static_cast<double>(hash32(seed, ki, wd, 0x656172)), std::nullopt, std::nullopt});
      }
    }
  }
  return br;
}

void Grower::skeleton() {
  pass("skeleton", 0);
  if (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) {
    const double stems = meristem == MeristemLayout::ApicalRosette ? 1 : js::max(1, js::round(cfg.stemCount));
    const double spreadRad = deg2rad(cfg.basalSpread);
    for (int s = 0; s < stems; s++) {
      const double a = (s / stems) * js::PI * 2 + rng.nextSigned() * 0.22;
      const double ro = stems > 1 ? cfg.crownRadius * js::sqrt(rng.range(0.15, 1.0)) : 0;
      const Vec3 radSub = V3::add(V3::scale(sideAxisX, js::cos(a)), V3::scale(sideAxisZ, js::sin(a)));
      const Vec3 sp = V3::addS(V3::scale(radSub, ro), upAxis, effProst > 0.1 ? R0 * 1.15 : 0);
      const double tilt = mix(stems > 1 ? spreadRad * rng.range(0.45, 1.05) : spreadRad, js::PI * 0.48, effProst);
      const Vec3 sd = V3::norm(V3::add(V3::scale(upAxis, js::cos(tilt)), V3::scale(radSub, js::sin(tilt))));
      const double len = effH * (stems > 1 ? rng.range(0.75, 1.15) : 1.0);
      queueAxis(nullptr, -1, {0, sp, sd, sd, len, R0, nullptr, -1, 0, static_cast<double>(hash32(cfg.seed, 0x73746d, s)), std::nullopt, std::nullopt});
    }
    if (meristem == MeristemLayout::ApicalRosette) {
      auto gfwd = [](double x) { return js::pow((1 - js::exp(-GROWTH_CURVE_RATE * x)) / (1 - js::exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
      const double nS = clamp(js::round(js::orElse(cfg.suckerCount, 0)), 0, 6);
      PRNG srng(js::orElse(hash32(cfg.seed, 0x73636b), 1));
      const double a0 = srng.range(0, js::PI * 2);
      for (int k = 0; k < nS; k++) {
        const double e = js::max(0, cfg.suckerEmergence + k * js::max(0, cfg.suckerInterval));
        if (e > 0.92) break;
        const double f = gfwd(1 - e), r = R0 * js::pow(f, 0.75), a = a0 + k * 2.39996 + srng.nextSigned() * 0.3;
        const Vec3 radSub = V3::add(V3::scale(sideAxisX, js::cos(a)), V3::scale(sideAxisZ, js::sin(a)));
        const double lean = deg2rad(clamp(cfg.suckerLeanDeg, 0, 45));
        const Vec3 sd = V3::norm(V3::add(V3::scale(upAxis, js::cos(lean)), V3::scale(radSub, js::sin(lean))));
        const double seed = hash32(cfg.seed, 0x73636b, k + 1);
        suckerOf[seed] = {e, f};
        queueAxis(nullptr, -1, {0, V3::scale(radSub, R0 * (1 + js::max(0, cfg.suckerSpacing)) + r), sd, sd, effH * f, r, nullptr, -1, 0, seed, std::nullopt, std::nullopt});
      }
    }
    growQueued();
    for (Branch* br : branches)
      if (!br->parentBr) {
        auto it = suckerOf.find(br->seed);
        if (it != suckerOf.end()) br->sucker = it->second;
      }
    growEarly();
  }
}

} // namespace verdant
