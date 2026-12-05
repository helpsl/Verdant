// Grower's setup and PASS 1, the skeleton.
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

Grower::Grower(const PlantParams& pp, const GrowHooks* hooks, const ClusterCtx* clusterCtx)
    : plantParams(pp),
      cfg(pp.cfg),
      hooks(hooks),
      clusterCtx(clusterCtx),
      clusterRecord((clusterCtx != nullptr) && clusterCtx->record),
      rng(cfg.seed),
      leafRNG(js::ToUint32(js::ToInt32(cfg.seed) ^ 0x5A3C91)),
      reproRNG(js::ToUint32(js::ToInt32(cfg.seed) ^ 0x91E42B)),
      lightField(1, 24),
      foliage(1, 12) {
  // gravity in Earth gravities, so its effects vanish at 0 g
  gravityScale = Clamp(cfg.gravity / 9.81, 0, 2);
  const double gK = js::Max(0, js::OrElse(cfg.gravSenseHalfG, 0));
  sensedGravity = gK > 0 ? gravityScale * (1 + gK) / (gravityScale + gK) : gravityScale;
  // Gravimorphism
  const double gmK = js::Max(0, js::OrElse(cfg.gravimorphism, 0));
  const double gmS = js::Max(gravityScale, Clamp(IsNull(cfg.gravimorphFloorG) ? 0.25 : cfg.gravimorphFloorG, 0.01, 1));
  gmLen = gmK > 0 ? js::Pow(gmS, -0.12 * gmK) : 1;
  gmR = gmK > 0 ? js::Pow(gmS, 0.03 * gmK) : 1;
  gmE = gmK > 0 ? js::Pow(gmS, 0.2 * gmK) : 1;
  gmSag = 1 / (gmR * gmR * gmE);
  support = BuildSupport(cfg);
  const double az = Deg2rad(cfg.lightAz), el = Deg2rad(cfg.lightEl);
  lightDir = vector3::Norm({js::Cos(el) * js::Cos(az), js::Sin(el), js::Cos(el) * js::Sin(az)});
  windDir = vector3::Norm({1.0, 0.0, 0.25});
  skyF = Clamp(js::OrElse(cfg.skyLightFraction, 0), 0, 1);
  skyDirs.push_back({0, 1, 0});
  for (int k = 0; k < 6; k++) {
    const double a = (k / 6.0) * js::PI * 2, e = Deg2rad(40);
    skyDirs.push_back({js::Cos(e) * js::Cos(a), js::Sin(e), js::Cos(e) * js::Sin(a)});
  }
  waterY = js::Max(0, js::OrElse(cfg.waterLevel, 0));
  subTiltRad = Deg2rad(js::OrElse(cfg.substrateTilt, 0));
  upAxis = {js::Sin(subTiltRad), js::Cos(subTiltRad), 0};
  sideAxisX = {js::Cos(subTiltRad), -js::Sin(subTiltRad), 0};
  photoZeroBoost = 1.0 + 0.65 * (1.0 - Clamp(sensedGravity, 0, 1));
  age = Clamp(cfg.ontogenyAge, 0.08, 1.0);
  yearsToMaturity = js::Max(0.05, cfg.yearsToMaturity);
  ageYears = age * yearsToMaturity;
  leafMulA = Mix(0.38, 1.0, age);
  foliageYrs = js::Max(0.05, cfg.foliageSeasons);
  juvYrs = js::Max(foliageYrs, Clamp(cfg.juvenileFoliageFraction, 0, 1) * yearsToMaturity);

  meristem = cfg.meristemLayout;
  maxOrders = static_cast<int>(js::Max(1, js::Round(cfg.orders)));
  effMaxOrd = maxOrders;
  effProst = Clamp(cfg.prostrate, 0, 1) * Clamp(gravityScale, 0, 1);
  isGroundRosette = meristem == MeristemLayout::BasalRosette || meristem == MeristemLayout::CaespitoseTussock;
  fieldExtent = isGroundRosette ? js::Max(0.4, cfg.leafSize * 1.7 + cfg.crownRadius)
                                : js::Max({0.6, cfg.trunkHeight * 1.7, cfg.leafSize * 2.0});
  lightField = LightField3D(fieldExtent, 24);
  lightRes = static_cast<int>(Clamp(js::Round((2 * fieldExtent) / js::Max(1e-3, cfg.leafSize * 0.8)), 12, 64));
  foliage = FoliageLight(fieldExtent, lightRes);
  kExt = js::Max(0, cfg.lightExtinction);

  maxBranches = static_cast<int>(js::Max(1, js::Round(cfg.maxBranches)));

  // per-order parameters: AUTO gives a key that neither the preset nor perOrder sets
  for (int k = 0; k <= maxOrders + 1; k++) {
    Params c = OrderSettings(pp, k);
    c.leafyWhenYoung = c.bearsLeaves != 0;
    if (IsNull(c.segsPerM)) c.segsPerM = k == 0 ? 5.5 : 4.5;
    if (IsNull(c.nutationWavelength)) c.nutationWavelength = 0.6;
    if (IsNull(c.leafCluster)) {
      const double buds = c.phyllo == Phyllo::Whorled ? js::Max(2, js::Round(c.whorlCount)) : (c.phyllo == Phyllo::Decussate ? 2 : 1);
      c.leafCluster = js::Max(1, js::Round((c.crossSectionMode == CrossSectionMode::Ribbed ? 3 : 2) * c.leafDensity / buds));
    }
    if (IsNull(c.flexCompliance)) c.flexCompliance = 0.25 + k * 0.55;
    if (IsNull(c.nutationDegPerM)) c.nutationDegPerM = (0.14 + k * 0.06) * (1 - c.apical * 0.45) * 180 / js::PI;
    if (IsNull(c.bendLimit)) c.bendLimit = 0.22 + k * 0.06;
    if (IsNull(c.windFlagWeight)) c.windFlagWeight = 0.45 + k * 0.45;
    if (IsNull(c.spawnStart)) c.spawnStart = k == 0 ? Mix(0.08, 0.40, c.acrotony) : 0.16;
    if (IsNull(c.earlyShootStart)) {
      c.earlyShootStart = (k < js::Round(cfg.orders) - 2 && cfg.meristemLayout == MeristemLayout::BranchingAxes && cfg.yearsToMaturity >= 3 &&
                           c.crossSectionMode != CrossSectionMode::Ribbed && c.crossSectionMode != CrossSectionMode::CladodeFlat &&
                           !(c.stemChlorophyll > 0.5) && c.climbingMode == ClimbingMode::None && cfg.supportMode == SupportMode::None)
                              ? js::Min(c.spawnStart, 0.05)
                              : c.spawnStart;
    }
    if (IsNull(c.budBreakProb)) c.budBreakProb = c.crossSectionMode == CrossSectionMode::Ribbed ? 0.24 : (0.36 + (1 - c.apical) * 0.28);
    if (IsNull(c.lengthRatio)) c.lengthRatio = Mix(0.45, 0.72, 1 - c.apical);
    if (IsNull(c.forkAngle)) c.forkAngle = Clamp(c.insertionAngle * 0.62, 18, 52);
    if (c.bearsLeaves < 0) c.bearsLeaves = k >= ((c.acrotony < 0.35 || c.stemChlorophyll > 0.5) ? 0 : js::Max(0, effMaxOrd - 2)) ? 1 : 0;
    if (IsNull(c.foliageStart)) c.foliageStart = k == 0 && c.crossSectionMode != CrossSectionMode::Ribbed ? 0.25 : 0;
    orderCfgs.push_back(c);
  }

  effH = cfg.trunkHeight * gmLen;
  effR = cfg.trunkRadius * js::Pow(age, 0.72);
  trunkRadius = cfg.trunkRadius;
  effLeafSz = cfg.leafSize * Mix(0.38, 1.0, age);
}

double Grower::cladodeK(double u) const {
  return cfg.crossSectionMode == CrossSectionMode::CladodeFlat && cfg.cladodeProfile > 0
             ? Mix(1, 0.16 + 0.84 * js::Pow(js::Sin(js::PI * Clamp(u, 0, 1)), 0.5), Clamp(cfg.cladodeProfile, 0, 1))
             : 1;
}

std::array<double, 2> Grower::padAxes(double r) {
  if (!padR0) {
    padR0 = js::POSITIVE_INFINITY;
    for (const Branch* b : branches)
      if (!b->isAerial && b->children.empty() && !b->nodes.empty()) padR0 = js::Min(*padR0, b->nodes[0]->radius);
  }
  const double f = js::Min(r, *padR0), e = js::Max(0, r - *padR0);
  return {f * cfg.cladodeWidth + e, f * cfg.cladodeThickness + e};
}

int Grower::leafState(const Branch& br, const Node& nd, double yearTime) const {
  if (!(nd.formedAt <= yearTime) || yearTime >= br.bareFrom) return 0;
  if (nd.formedAt >= br.renewFrom) return 2;
  const double a = yearTime - nd.formedAt;
  return a < foliageYrs ? 2 : (IsUndef(nd.spurOff) || yearTime < nd.spurOff) ? 1
                                                                             : 0;
}

double Grower::lightIn(const FoliageLight& fl, const Vec3& p) const {
  const double sun = js::Exp(-kExt * fl.depth(p, lightDir));
  if (skyF <= 0) return sun;
  double sky = 0;
  for (const Vec3& sd : skyDirs) sky += js::Exp(-kExt * fl.depth(p, sd));
  return Mix(sun, sky / static_cast<double>(skyDirs.size()), skyF);
}

std::vector<double> Grower::nodeLeafAreas(const Branch& br, double yearTime, double mul, bool young) const {
  const Params& c = orderSettings(settingsOrder(br));
  const size_t nn = br.nodes.size();
  std::vector<double> areas(nn, 0.0);
  if (!(IsNull(yearTime) && !young ? c.bearsLeaves == 1 : c.leafyWhenYoung) || c.leafComplexity == LeafComplexity::SpineCluster) return areas;
  const double fs = js::Floor(br.nMature * c.foliageStart), sz = c.leafSize * mul;
  const double one = sz * sz * (c.leafComplexity == LeafComplexity::Simple ? 0.3 * js::Max(0.15, c.laminaAspect) * 2 : 0.35);
  const double ss = Clamp(c.shortShootFraction, 0, 1),
               perBud = c.leafCluster * (1 - ss) + ss * js::Max(1, js::Round(c.shortShootLeaves));
  for (auto i = static_cast<size_t>(js::Max(1, fs)); i < nn; i++) {
    const int ls = IsNull(yearTime) ? 2 : leafState(br, *br.nodes[i], yearTime);
    if (ls == 0 || (ls == 1 && !(ss > 0))) continue;
    if (c.leafComplexity == LeafComplexity::Needle) {
      if (ls < 2) continue;
      const double segL = vector3::Len(vector3::Sub(br.nodes[i]->pos, br.nodes[i - 1]->pos));
      areas[i] = c.needlesPerM * segL * sz * sz * js::Max(0.02, c.laminaAspect);
    } else if (br.nodes[i]->isNode) {
      areas[i] = one * (ls == 2 ? perBud : ss * js::Max(1, js::Round(c.shortShootLeaves))) *
                 (br.nodes[i]->hasBuds ? static_cast<double>(br.nodes[i]->buds.size()) : 1);
    }
  }
  return areas;
}

// PASS 1: skeleton topology, tropisms, the light field, thigmotropism
void Grower::queueEarly(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (static_cast<double>(earlyQueue.size()) < maxBranches * 0.5) earlyQueue.push_back({parent, nodeIdx, args});
}
void Grower::queueAxis(Branch* parent, int nodeIdx, const AxisArgs& args) {
  if (parent && parent->early) {
    queueEarly(parent, nodeIdx, args);
    return;
  }
  if (pendingAxes() < static_cast<size_t>(maxBranches)) growQueue.push_back({parent, nodeIdx, args});
}
void Grower::growEarly() {
  growingEarly = true;
  for (size_t q = 0; q < earlyQueue.size(); q++) { // NOLINT(modernize-loop-convert): growing one queues more
    const QueuedAxis t = earlyQueue[q];            // a copy, for the same reason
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
  if ((!growingEarly && branches.size() >= static_cast<size_t>(maxBranches)) || length < 0.04) return nullptr;
  const int so = a.cfgOrder ? *a.cfgOrder : order;
  const Params &c = orderSettings(so), &cc = orderSettings(so + 1);
  PRNG rng(seed); // this axis's own stream
  Branch* br = newBranch();
  br->order = order;
  br->cfgOrder = so;
  br->parentBr = parentBr;
  br->parentIdx = parentIdx;
  br->baseR = baseR;
  br->seed = seed;
  br->length = length;
  br->early = growingEarly;
  branches.push_back(br);

  const double internode = c.internodeLength > 0 ? js::Max(0.005, c.internodeLength * gmLen)
                                                 : js::Max({0.01, length / 16, js::Min(order == 0 ? 0.18 : 0.22, length / js::Max(1, c.minNodesPerAxis))});
  const double stepsPerNode = js::Max(1, js::Round(internode * c.segsPerM));
  const double ds = internode / stepsPerNode;
  const double segsD = js::Max(2, js::Round(length / ds));
  const int segs = static_cast<int>(segsD);
  br->stepLength = ds;
  br->nMature = segs + 1;
  br->internode = internode;
  twigSp = js::Min(twigSp, internode);

  // Nutation: smooth noise in arc length
  PRNG nrng(Hash32(seed, 0x6e6f6973));
  PRNG dnrng(Hash32(seed, 0x64666c));
  std::vector<std::array<double, 2>> lattice;
  auto latAt = [&](size_t k) -> const std::array<double, 2>& {
    while (lattice.size() <= k) {
      const double x = nrng.nextSigned(), y = nrng.nextSigned();
      lattice.push_back({x, y});
    }
    return lattice[k];
  };
  const double lam = js::Max(0.05, c.nutationWavelength);
  auto noiseAt = [&](double sArc) -> std::array<double, 2> {
    const double x = sArc / lam, k = js::Floor(x), f = x - k, t = f * f * (3 - 2 * f);
    const std::array<double, 2> av = latAt(static_cast<size_t>(k)), bv = latAt(static_cast<size_t>(k) + 1);
    return {Mix(av[0], bv[0], t), Mix(av[1], bv[1], t)};
  };

  Vec3 p = a.startPos, d = vector3::Norm(a.startDir);
  Vec3 n = a.startNormal ? vector3::Norm(vector3::Perp(*a.startNormal, d)) : InitNormal(d);

  // Phyllotaxis: the bud azimuths at node j, about the node's normal
  const double az0 = rng.range(0, js::PI * 2), divRad = Deg2rad(c.divAngle);
  auto budsAt = [&](int j) -> std::vector<double> {
    if (c.phyllo == Phyllo::Distichous) {
      double a0 = az0;
      if (c.distichousPlane == DistichousPlane::Horizontal) {
        const Vec3 h = vector3::Cross(upAxis, d);
        if (vector3::Len(h) > 0.05) a0 = js::Atan2(vector3::Dot(h, vector3::Cross(d, n)), vector3::Dot(h, n));
      }
      return {a0 + j * js::PI + rng.nextSigned() * Deg2rad(c.rankJitter)};
    }
    if (c.phyllo == Phyllo::Decussate) {
      const double av = az0 + j * Deg2rad(c.pairTwist);
      return {av, av + js::PI};
    }
    if (c.phyllo == Phyllo::Whorled) {
      const double wc = js::Max(2, js::Round(c.whorlCount)), av = az0 + j * divRad;
      std::vector<double> out;
      out.reserve(static_cast<size_t>(wc));
      for (int w = 0; w < wc; w++) out.push_back(av + (w / wc) * js::PI * 2);
      return out;
    }
    return {az0 + j * divRad}; // spiral
  };
  int nodeJ = 0;
  const double flex = c.flexCompliance;
  const double torsionStep = Deg2rad(c.torsion) * ds;

  // Sway phase: an axis moves with its parent where it attaches
  const double phR = rng.range(0, 6.28);
  const double phase = parentBr ? parentBr->nodes[parentIdx]->wind[2] : phR, phLag = parentBr ? (phR - 3.14) * 0.06 : 0;
  {
    Node* nd = newNode();
    nd->pos = p;
    nd->dir = d;
    nd->normal = n;
    nd->radius = baseR;
    nd->axisFraction = 0;
    nd->wind = {baseWind, order * 0.18, phase};
    nd->occlusion = 1.0;
    br->nodes.push_back(nd);
  }

  int i = 0;
  double freeFrom = 0;
  for (; i < segs; i++) {
    const double u = (i + 1) / segsD;
    const double sArc = i * ds;

    // 1. Gravitropism & order-weighted self-weight sag
    const double onsetT = c.gravTropOnset > 0 ? Clamp(sArc / c.gravTropOnset, 0, 1) : 1;
    Vec3 gPerp = vector3::Perp(gravDir, d);
    if (c.gravTrop > 0 && vector3::Len(gPerp) < 0.2 && vector3::Dot(d, gravDir) < 0) gPerp = vector3::AddS(gPerp, n, 0.2);
    const Vec3 fGrav = vector3::Scale(gPerp, sensedGravity * c.gravTrop * 0.85 * ds * onsetT * onsetT * (3 - 2 * onsetT));
    const Vec3 fSag = vector3::Scale(vector3::Perp(gravDir, d), gravityScale * gmSag * c.sag * flex * (0.25 + u * 0.95) * ds);
    // 2. Phototropism
    const Vec3 fPhoto = vector3::Scale(vector3::Perp(lightDir, d), c.photo * photoZeroBoost * 0.85 * ds);
    // 3. Autotropism
    const Vec3 fAuto = vector3::Scale(vector3::Perp(a.refDir, d), c.autotropism * 1.15 * ds);
    // 4. 3D space competition
    const Vec3 fSpace = growingEarly ? Vec3{0, 0, 0} : vector3::Scale(vector3::Perp(lightField.avoidGrad(p), d), c.spaceComp * 0.55 * ds);
    // 5. Nutation's imprint
    const Vec3 bVec = vector3::Cross(d, n);
    const double nAmp = Deg2rad(c.nutationDegPerM) * ds;
    const std::array<double, 2> nz = noiseAt(sArc);
    const Vec3 fNoise = vector3::Add(vector3::Scale(n, nz[0] * nAmp), vector3::Scale(bVec, nz[1] * nAmp));

    Vec3 fTotal = vector3::Add(vector3::Add(fGrav, fSag), vector3::Add(vector3::Add(fPhoto, fAuto), vector3::Add(fSpace, fNoise)));

    // 5b. Aquatic buoyancy & fluid current
    if (waterY > 0.02 && p[1] < waterY) {
      const Vec3 fBuoy = vector3::Scale(vector3::Perp({0, 1, 0}, d), gravityScale * c.buoyancy * 1.65 * ds);
      const Vec3 fCurr = vector3::Scale(vector3::Perp(windDir, d), c.fluidCurrent * 1.45 * ds);
      fTotal = vector3::Add(fTotal, vector3::Add(fBuoy, fCurr));
    }
    // 5c. Prevailing wind flagging
    if (c.windFlagging > 0.01) fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(windDir, d), c.windFlagging * c.windFlagWeight * ds));
    // 6. Prostrate ground conformance
    if (effProst > 0.02) {
      const Vec3 hz = vector3::Norm(vector3::AddS(d, upAxis, -vector3::Dot(d, upAxis)));
      const double targetY = js::Max(0.03, baseR * 1.25);
      const Vec3 desired = vector3::Norm(vector3::AddS(hz, upAxis, Clamp((targetY - heightOf(p)) * 1.8, -1.2, 0.8)));
      fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(desired, d), effProst * 3.8 * ds));
    }
    // 6b. A climbing stem past its self-supporting length arches over
    const double selfSupportLength = c.selfSupportLength;
    const double flop = selfSupportLength > 0 && c.climbingMode != ClimbingMode::None && gravityScale > 0.05 ? Clamp((sArc - freeFrom - selfSupportLength) / selfSupportLength, 0, 1) : 0;
    if (flop > 0) {
      Vec3 gp = vector3::Perp(gravDir, d);
      if (vector3::Len(gp) < 0.2 && vector3::Dot(d, gravDir) < 0) gp = vector3::AddS(gp, n, 0.2);
      fTotal = vector3::Add(vector3::Scale(fTotal, 1 - flop), vector3::Scale(gp, flop * js::Min(1, gravityScale) * 5 * ds));
    }
    // 7. Thigmotropism & obstacle avoidance
    const std::optional<Surface> surf = QuerySurface(p, support);
    const double nutationRadius = c.circumnutationRadius;
    const double reach = nutationRadius > 0 ? js::Max(baseR + c.climbContactGap, nutationRadius * Clamp((sArc - freeFrom) / (3 * nutationRadius), 0.15, 1)) : 1.8;
    if (surf) {
      if (c.climbingMode != ClimbingMode::None && c.thigmoWeight > 0.01 && surf->dist < reach) {
        if (surf->dist > baseR + c.climbContactGap) {
          const Vec3 toSurf = vector3::Norm(vector3::Sub(surf->closest, p));
          fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(toSurf, d), c.thigmoWeight * 2.2 * ds));
        } else {
          const Vec3 pref = gravityScale > 0.05 ? Vec3{0, 1, 0} : lightDir;
          Vec3 tangUp;
          if (surf->axis) {
            const double pa = vector3::Dot(pref, *surf->axis);
            tangUp = vector3::Scale(*surf->axis, js::Abs(pa) > 0.5 ? js::Sign(pa) : js::OrElse(js::Sign(vector3::Dot(d, *surf->axis)), 1));
          } else
            tangUp = vector3::Norm(vector3::Perp(pref, surf->normal));
          const Vec3 tangSide = vector3::Norm(vector3::Cross(surf->normal, tangUp));
          Vec3 climbDir;
          if (c.climbingMode == ClimbingMode::Twining)
            climbDir = vector3::Norm(vector3::Add(vector3::Scale(tangUp, 0.58), vector3::Scale(tangSide, 0.82)));
          else if (c.climbingMode == ClimbingMode::Tied)
            climbDir = surf->axis && js::Abs(vector3::Dot(pref, *surf->axis)) < 0.5 && vector3::Dot(d, pref) > 0.7 ? d : tangUp;
          else {
            const Vec3 own = vector3::Perp(d, surf->normal);
            const double ol = vector3::Len(own);
            climbDir = vector3::Norm(vector3::AddS(vector3::Add(ol > 1e-3 ? vector3::Scale(own, 1 / ol) : tangUp, vector3::Scale(tangUp, 0.45)), surf->normal, -0.25));
          }
          fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(climbDir, d), c.thigmoWeight * 3.4 * ds));
        }
      } else if (surf->dist < 0.25 && !(nutationRadius > 0 && c.climbingMode != ClimbingMode::None)) {
        fTotal = vector3::Add(fTotal, vector3::Scale(vector3::Perp(surf->normal, d), (0.25 - surf->dist) * 8.0 * ds));
      }
    }

    const double fMag = vector3::Len(fTotal);
    if (fMag > 1e-5) {
      const double maxBend = js::Min(0.42, c.bendLimit * 2.5 * ds);
      const double ang = maxBend * js::Tanh(fMag / maxBend);
      const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ang)), vector3::Scale(vector3::Scale(fTotal, 1 / fMag), js::Sin(ang))));
      n = Transport(d, n, nextD);
      d = nextD;
    }
    if (js::Abs(torsionStep) > 1e-5) n = vector3::Norm(vector3::RotAxis(n, d, torsionStep));

    p = vector3::AddS(p, d, ds);

    // Ground clamp so weeping/prostrate limbs stay above floor
    const double floorY = effProst > 0.05 ? js::Max(0.025, baseR * 1.1) : 0.08;
    bool supported = false;
    std::optional<Vec3> supN;
    double supR = js::POSITIVE_INFINITY;
    if (heightOf(p) < floorY && (order > 0 || effProst > 0.05 || flop > 0)) {
      if (growingEarly && effProst <= 0.05 && i > 2) {
        break;
      }
      p = liftTo(p, floorY);
      supported = gravityScale > 0.05;
      if (vector3::Dot(d, upAxis) < 0) {
        const Vec3 nextD = alongSubstrate(d, 0.02);
        n = Transport(d, n, nextD);
        d = nextD;
      }
    }
    if (effProst > 0.2 && gravityScale > 0.05 && heightOf(p) < js::Max(0.03, baseR * 1.25) * 1.6 + 0.02) supported = true;
    const std::optional<Surface> sNow = surf ? QuerySurface(p, support) : std::nullopt;
    if (sNow && sNow->dist < baseR + js::Min(0.02, c.climbContactGap)) {
      p = vector3::AddS(sNow->closest, sNow->normal, baseR + js::Min(0.025, c.climbContactGap));
      supported = true;
      supN = sNow->normal;
      supR = js::OrElse(sNow->radius, js::POSITIVE_INFINITY);
      freeFrom = sArc;
      const double dn = vector3::Dot(d, sNow->normal);
      if (dn < 0) {
        const Vec3 nextD = vector3::Norm(vector3::AddS(d, sNow->normal, -dn));
        n = Transport(d, n, nextD);
        d = nextD;
      }
    }

    if (!growingEarly) lightField.add(p, (0.25 + (order > 0 ? 0.18 : 0.1)) * js::Min(1, ds / 0.22));
    const double stemA = 2 * baseR * (1 - 0.55 * u) * ds;
    if (!growingEarly) foliage.add(p, stemA);
    const double wSway = Clamp(baseWind + u * (0.24 + order * 0.22), 0, 1);
    const bool isNode = (i + 1) % static_cast<int>(stepsPerNode) == 0;
    {
      Node* nd = newNode();
      nd->pos = p;
      nd->dir = d;
      nd->normal = n;
      nd->radius = baseR * (1 - 0.55 * u);
      nd->axisFraction = u;
      nd->wind = {wSway, Clamp(order * 0.25 + u * 0.35, 0, 1), phase + phLag * u};
      nd->occlusion = 1;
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
      const double forks = c.forkCount > 0 ? js::Max(1, js::Round(c.forkCount)) : c.habit == Habit::Dichotomous ? 2
                                                                                                                : (rng.next() < 0.65 ? 2 : 3);
      const double forkAng = Deg2rad(c.forkAngle);
      const double baseAz = rng.range(0, js::PI * 2);
      const bool isPad = c.crossSectionMode == CrossSectionMode::CladodeFlat;
      for (int f = 0; f < forks; f++) {
        const double jit = rng.nextSigned() * 0.25;
        const double azf = isPad ? (f == 2 ? 0 : f * js::PI) + jit * 0.3 : baseAz + (f / forks) * js::PI * 2 + jit;
        const Vec3 rad = vector3::RotAxis(n, d, azf);
        const double fa = isPad && f == 2 ? forkAng * 0.15 : forkAng;
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(fa)), vector3::Scale(rad, js::Sin(fa))));
        std::optional<Vec3> chN;
        if (isPad) chN = vector3::RotAxis(Transport(d, n, chD), chD, (Hash32(seed, i + 1, 200 + f) / 4294967296.0 - 0.5) * 0.7);
        const double chLen = length * rng.range(c.forkLengthMin, c.forkLengthMax);
        const AxisArgs args{order + 1, p, chD, chD, chLen, baseR * 0.68, br, i + 1, wSway, static_cast<double>(Hash32(seed, i + 1, 100 + f)), chN,
                            c.forkContinuesAxis ? std::optional<int>(so) : std::nullopt};
        queueAxis(br, i + 1, args);
      }
      break; // the apex is spent
    }

    // Node deflection
    if (isNode && c.nodeDeflectionDeg > 0) {
      const std::vector<double>& bs = br->nodes.back()->buds;
      double bx = 0, by = 0;
      for (const double av : bs) {
        bx += js::Cos(av);
        by += js::Sin(av);
      }
      const double k = js::Hypot(bx, by) / static_cast<double>(bs.size());
      if (k > 1e-6) {
        const Vec3 away = vector3::RotAxis(n, d, js::Atan2(by, bx) + js::PI);
        const double ang = Deg2rad(c.nodeDeflectionDeg) * k * (1 + 0.25 * dnrng.nextSigned());
        const Vec3 nextD = vector3::Norm(vector3::Add(vector3::Scale(d, js::Cos(ang)), vector3::Scale(away, js::Sin(ang))));
        n = Transport(d, n, nextD);
        d = nextD;
      }
    }
  }

  // this axis's mature leaves now shade what grows after it
  br->leafAreas = nodeLeafAreas(*br);
  br->hasLA = true;
  const double om = Clamp(c.clumpingIndex, 0.05, 1);
  for (size_t k = 0; k < br->nodes.size(); k++)
    if (br->leafAreas[k] > 0) foliage.add(br->nodes[k]->pos, br->leafAreas[k] * om);

  if (order < effMaxOrd - 1 && pendingAxes() < static_cast<size_t>(maxBranches)) {
    for (size_t k = 1; k < br->nodes.size(); k++) {
      const Node& nd = *br->nodes[k];
      const int ki = static_cast<int>(k);
      if (!nd.isNode || nd.axisFraction < c.spawnStart) continue;
      if (!growingEarly && order > 0 && c.shadeTol < 1 && lightAt(nd.pos) < (1 - c.shadeTol) * 0.32) continue;
      if (rng.next() > c.budBreakProb) continue;
      for (size_t w = 0; w < nd.buds.size(); w++) {
        if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
        const double budAz = c.crossSectionMode == CrossSectionMode::CladodeFlat ? (js::Cos(nd.buds[w]) >= 0 ? 0 : js::PI) : nd.buds[w];
        const Vec3 rad = vector3::RotAxis(nd.normal, nd.dir, budAz + rng.nextSigned() * Deg2rad(c.azimuthJitter));
        const double insAng = Deg2rad(cc.insertionAngle + rng.nextSigned() * cc.insertionJitter);
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(nd.dir, js::Cos(insAng)), vector3::Scale(rad, js::Sin(insAng))));
        if (c.windFlagging > 0.05 && vector3::Dot(chD, windDir) < -0.15 && rng.next() < c.windFlagging * 0.85) continue;
        const double lenWeight = Mix(js::Max(0.03, 1.05 - nd.axisFraction * c.lateralLengthTaper), 0.45 + js::Sin(nd.axisFraction * js::PI) * 0.65, c.acrotony);
        const double chLen = length * cc.lengthRatio * lenWeight * rng.range(cc.lateralLengthMin, cc.lateralLengthMax);
        const double nComp = js::Max(1, js::Round(c.branchComplement));
        for (int j = 0; j < nComp; j++) {
          if (pendingAxes() >= static_cast<size_t>(maxBranches)) break;
          const double off = nComp > 1 ? (j - (nComp - 1) / 2) / ((nComp - 1) / 2) : 0;
          const Vec3 dj = nComp > 1 ? vector3::Norm(vector3::RotAxis(chD, nd.dir, off * Deg2rad(c.complementSpreadDeg) * 0.5)) : chD;
          const double lj = chLen * (1 - 0.35 * js::Abs(off));
          std::optional<Vec3> chN;
          if (c.crossSectionMode == CrossSectionMode::CladodeFlat)
            chN = vector3::RotAxis(Transport(nd.dir, nd.normal, dj), dj, (Hash32(seed, ki, 300 + static_cast<double>(w)) / 4294967296.0 - 0.5) * 0.7);
          const double s = j == 0 ? Hash32(seed, ki, static_cast<double>(w)) : Hash32(seed, ki, static_cast<double>(w) * 31 + j);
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
      if (!nd.isNode || nd.axisFraction < c.earlyShootStart || nd.axisFraction >= c.spawnStart) continue;
      auto hq = [&](double w, double salt) { return Hash32(seed, ki * 64 + w, salt) / 4294967296.0; };
      if (hq(0, 0x657262) > c.budBreakProb) continue;
      for (size_t w = 0; w < nd.buds.size(); w++) {
        const auto wd = static_cast<double>(w);
        const Vec3 rad = vector3::RotAxis(nd.normal, nd.dir, nd.buds[w] + (hq(wd, 0x65617a) * 2 - 1) * Deg2rad(c.azimuthJitter));
        const double insAng = Deg2rad(cc.insertionAngle + (hq(wd, 0x65696e) * 2 - 1) * cc.insertionJitter);
        const Vec3 chD = vector3::Norm(vector3::Add(vector3::Scale(nd.dir, js::Cos(insAng)), vector3::Scale(rad, js::Sin(insAng))));
        const double lenWeight = Mix(js::Max(0.03, 1.05 - nd.axisFraction * c.lateralLengthTaper), 0.45 + js::Sin(nd.axisFraction * js::PI) * 0.65, c.acrotony);
        const double chLen = js::Min(length * cc.lengthRatio * lenWeight * Mix(cc.lateralLengthMin, cc.lateralLengthMax, hq(wd, 0x656c6e)),
                                     js::Max(0.3, 1.2 * heightOf(nd.pos)));
        queueEarly(br, ki, {order + 1, nd.pos, chD, chD, chLen, nd.radius * 0.65, br, ki, nd.wind[0], static_cast<double>(Hash32(seed, ki, wd, 0x656172)), std::nullopt, std::nullopt});
      }
    }
  }
  return br;
}

void Grower::skeleton() {
  pass("skeleton", 0);
  if (meristem == MeristemLayout::BranchingAxes || meristem == MeristemLayout::ApicalRosette) {
    const double stems = meristem == MeristemLayout::ApicalRosette ? 1 : js::Max(1, js::Round(cfg.stemCount));
    const double spreadRad = Deg2rad(cfg.basalSpread);
    for (int s = 0; s < stems; s++) {
      const double a = (s / stems) * js::PI * 2 + rng.nextSigned() * 0.22;
      const double ro = stems > 1 ? cfg.crownRadius * js::Sqrt(rng.range(0.15, 1.0)) : 0;
      const Vec3 radSub = vector3::Add(vector3::Scale(sideAxisX, js::Cos(a)), vector3::Scale(sideAxisZ, js::Sin(a)));
      const Vec3 sp = vector3::AddS(vector3::Scale(radSub, ro), upAxis, effProst > 0.1 ? trunkRadius * 1.15 : 0);
      const double tilt = Mix(stems > 1 ? spreadRad * rng.range(0.45, 1.05) : spreadRad, js::PI * 0.48, effProst);
      const Vec3 sd = vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(tilt)), vector3::Scale(radSub, js::Sin(tilt))));
      const double len = effH * (stems > 1 ? rng.range(0.75, 1.15) : 1.0);
      queueAxis(nullptr, -1, {0, sp, sd, sd, len, trunkRadius, nullptr, -1, 0, static_cast<double>(Hash32(cfg.seed, 0x73746d, s)), std::nullopt, std::nullopt});
    }
    if (meristem == MeristemLayout::ApicalRosette) {
      auto gfwd = [](double x) { return js::Pow((1 - js::Exp(-GROWTH_CURVE_RATE * x)) / (1 - js::Exp(-GROWTH_CURVE_RATE)), GROWTH_CURVE_POWER); };
      const double nS = Clamp(js::Round(js::OrElse(cfg.suckerCount, 0)), 0, 6);
      PRNG srng(js::OrElse(Hash32(cfg.seed, 0x73636b), 1));
      const double a0 = srng.range(0, js::PI * 2);
      for (int k = 0; k < nS; k++) {
        const double e = js::Max(0, cfg.suckerEmergence + k * js::Max(0, cfg.suckerInterval));
        if (e > 0.92) break;
        const double f = gfwd(1 - e), r = trunkRadius * js::Pow(f, 0.75), a = a0 + k * 2.39996 + srng.nextSigned() * 0.3;
        const Vec3 radSub = vector3::Add(vector3::Scale(sideAxisX, js::Cos(a)), vector3::Scale(sideAxisZ, js::Sin(a)));
        const double lean = Deg2rad(Clamp(cfg.suckerLeanDeg, 0, 45));
        const Vec3 sd = vector3::Norm(vector3::Add(vector3::Scale(upAxis, js::Cos(lean)), vector3::Scale(radSub, js::Sin(lean))));
        const double seed = Hash32(cfg.seed, 0x73636b, k + 1);
        suckerOf[seed] = {e, f};
        queueAxis(nullptr, -1, {0, vector3::Scale(radSub, trunkRadius * (1 + js::Max(0, cfg.suckerSpacing)) + r), sd, sd, effH * f, r, nullptr, -1, 0, seed, std::nullopt, std::nullopt});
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
