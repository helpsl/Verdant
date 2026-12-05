// PASS 3: the stem tube sweep with fluted normals, buttresses, nodal rings and dome caps;
// setCar.
#include "Base.hpp"
#include "Grower.hpp"
#include "JsMath.hpp"
#include "Mesh.hpp"
#include "Params.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace verdant {

int32_t Grower::carOf(const Node* nd) {
  auto it = carIds.find(nd);
  if (it != carIds.end()) return it->second;
  cars.push_back({nd, nullptr, false, {}});
  return carIds[nd] = static_cast<int32_t>(cars.size() - 1);
}
int32_t Grower::carOf(const Branch* br) {
  auto it = carIds.find(br);
  if (it != carIds.end()) return it->second;
  cars.push_back({nullptr, br, false, {}});
  return carIds[br] = static_cast<int32_t>(cars.size() - 1);
}
void Grower::setCar(int32_t car) {
  if (carNow == car) return;
  carNow = car;
  for (MeshBuf* b : {&wood, leaves, repro}) {
    b->hasCarRuns = true;
    auto& r = b->carRuns;
    if (!r.empty() && r.back().firstVertex == b->count)
      r.back().car = car;
    else
      r.push_back({b->count, car});
  }
}

void Grower::woodMesh() {
  pass("wood mesh", 0.66);
  const Vec3 barkCol = HexRgb(cfg.barkColor.view());
  const Vec3 deadBarkCol = HexRgb(cfg.deadBarkColor.view());
  const Vec3 greenStemCol = HexRgb(cfg.stemGreenColor.view());
  const Vec3 velamenCol = HexRgb(cfg.velamenColor.view());
  const bool isRibbed = cfg.crossSectionMode == CrossSectionMode::Ribbed;
  const bool isCladode = cfg.crossSectionMode == CrossSectionMode::CladodeFlat;
  std::vector<Branch*> allStems = branches;
  allStems.insert(allStems.end(), aerialRoots.begin(), aerialRoots.end());

  struct Ring {
    Vec3 pos, dir, norm;
    double r, u;
    Vec3 wind;
    double ao, capTilt;
    const Node* nd;
  };
  for (Branch* brp : allStems) {
    Branch& br = *brp;
    record(recWoodR, &br);
    if (skipCluster(br)) continue;
    const bool hasButtress = !br.isAerial && br.order == 0 && cfg.buttressCount > 0 && cfg.buttressReach > 0.02;
    const double baseSides = br.isAerial ? 6 : (isRibbed ? Clamp(js::Round(cfg.ribCount) * 4, 16, 48) : (br.order == 0 ? 12 : (br.order == 1 ? 8 : 6)));
    const int sides = static_cast<int>(hasButtress ? js::Max(baseSides, js::Round(cfg.buttressCount) * 6) : baseSides);
    const auto stride = static_cast<uint32_t>(sides + 1);
    const uint32_t baseV = wood.count;
    const size_t nCount = br.nodes.size();
    const bool hasNodalMod = !br.isAerial && (cfg.nodalRingBulge > 0.01 || cfg.internodeConstriction > 0.01);

    std::vector<Ring> rings;
    std::vector<double> sNode{0};
    for (size_t i = 1; i < nCount; i++) sNode.push_back(sNode[i - 1] + vector3::Len(vector3::Sub(br.nodes[i]->pos, br.nodes[i - 1]->pos)));
    struct Weld {
      Vec3 pos, dir, norm;
      double r, ao;
      Vec3 col;
      double width;
    };
    std::optional<Weld> weld;
    if (br.parentBr && !br.isAerial && cfg.junctionBlend > 0) {
      const Branch& pb = *br.parentBr;
      const Node& pn = *pb.nodes[br.parentIdx];
      const double pu = pn.axisFraction, pChl = cfg.stemChlorophyll * Clamp(0.35 + pu * 0.65 + pb.order * 0.25, 0, 1);
      weld = Weld{pn.pos, pn.dir, pn.normal, pn.radius, pn.occlusion, vector3::Lerp(barkCol, greenStemCol, pChl),
                  js::Max(1e-4, cfg.junctionBlend * 0.6 * br.nodes[0]->radius)};
    }
    for (size_t i = 0; i < nCount; i++) {
      const Node& nd = *br.nodes[i];
      double rScale = 1.0;
      if ((isRibbed || isCladode) && !br.isAerial && br.order > 0 && i == 0) rScale = 1 - cfg.jointConstriction;
      if (isCladode && !br.isAerial) rScale *= cladodeK(nd.axisFraction / js::Max(1e-6, br.nodes[nCount - 1]->axisFraction));
      if (br.parentBr && !br.isAerial && cfg.branchCollar > 0) {
        const double t = Clamp(sNode[i] / js::Max(1e-4, 1.5 * br.nodes[0]->radius), 0, 1);
        rScale *= 1 + cfg.branchCollar * (1 - t) * (1 - t);
      }
      if (hasNodalMod && i > 0 && i < nCount - 1) {
        const Node &prev = *br.nodes[i - 1], &next = *br.nodes[i + 1];
        const double pinchR = nd.radius * js::Max(0.12, 1.0 - cfg.internodeConstriction);
        const double bulgeR = nd.radius * (1.0 + cfg.nodalRingBulge);
        rings.push_back({vector3::Lerp(prev.pos, nd.pos, 0.88), nd.dir, nd.normal, nd.radius * rScale, Mix(prev.axisFraction, nd.axisFraction, 0.88), nd.wind, nd.occlusion, 0, &prev});
        rings.push_back({nd.pos, nd.dir, nd.normal, (cfg.internodeConstriction > cfg.nodalRingBulge ? pinchR : bulgeR) * rScale, nd.axisFraction, nd.wind, nd.occlusion, 0, &nd});
        rings.push_back({vector3::Lerp(nd.pos, next.pos, 0.12), nd.dir, nd.normal, nd.radius * rScale, Mix(nd.axisFraction, next.axisFraction, 0.12), nd.wind, nd.occlusion, 0, &nd});
      } else {
        rings.push_back({nd.pos, nd.dir, nd.normal, nd.radius * rScale, nd.axisFraction, nd.wind, nd.occlusion, 0, &nd});
      }
    }
    const Node& tip = *br.nodes[nCount - 1];
    const double tipR = tip.radius * (isCladode && !br.isAerial ? cladodeK(1) : 1);
    const double capLen = tipR * (isRibbed ? 0.95 : 0.65);
    for (int c = 1; c <= 3; c++) {
      const double phi = (c / 3.0) * (js::PI * 0.5);
      rings.push_back({vector3::AddS(tip.pos, tip.dir, js::Sin(phi) * capLen), tip.dir, tip.normal, js::Max(1e-4, tipR * js::Cos(phi)), 1 + c * 0.02,
                       tip.wind, tip.occlusion, phi, &tip});
    }

    const double buttK = js::Round(cfg.buttressCount);
    for (const Ring& rg : rings) {
      const Vec3 bVec = vector3::Cross(rg.dir, rg.norm);
      const double chloro = br.isAerial ? 0 : orderSettings(settingsOrder(br)).stemChlorophyll * Clamp(0.35 + rg.u * 0.65 + br.order * 0.25, 0, 1);
      const bool isDeadTip = !br.isAerial && cfg.dieback > 0.02 && br.order >= effMaxOrd - 1 && rg.u > (1 - cfg.dieback * 0.85);
      const Vec3 stemBaseCol = br.isEpiphyte ? velamenCol : (isDeadTip ? deadBarkCol : vector3::Lerp(barkCol, greenStemCol, chloro));
      const double ribFade = js::Cos(rg.capTilt);
      setCar(carOf(rg.nd));
      const double buttFade = hasButtress ? js::Pow(js::Max(0, 1 - rg.u / 0.45), 1.8) * ribFade : 0;
      for (int j = 0; j <= sides; j++) {
        const double frac = static_cast<double>(j) / sides;
        const double theta = frac * js::PI * 2;
        const double ct = js::Cos(theta), st = js::Sin(theta);
        double rx = rg.r, ry = rg.r, dr = 0;
        if (!br.isAerial && isRibbed && cfg.ribDepth > 0.005) {
          const double wave = js::Cos(theta * cfg.ribCount);
          rx = ry = rg.r * (1 + cfg.ribDepth * ribFade * wave);
          dr = -rg.r * cfg.ribDepth * ribFade * cfg.ribCount * js::Sin(theta * cfg.ribCount);
        } else if (!br.isAerial && isCladode) {
          const std::array<double, 2> ax = padAxes(rg.r);
          rx = ax[0];
          ry = ax[1];
        }
        if (buttFade > 0.002) {
          const double cB = js::Cos(theta * buttK);
          if (cB > 0) {
            const double fl = js::Pow(cB, 5.0);
            const double addR = rg.r * cfg.buttressReach * buttFade * fl;
            rx += addR;
            ry += addR;
            dr += -rg.r * cfg.buttressReach * buttFade * 5.0 * js::Pow(cB, 4.0) * buttK * js::Sin(theta * buttK);
          }
        }
        Vec3 vp = vector3::Add(rg.pos, vector3::Add(vector3::Scale(rg.norm, ct * rx), vector3::Scale(bVec, st * ry)));
        if (!br.isAerial && br.order == 0 && rg.u < 0.1 && heightOf(vp) < 0) vp = liftTo(vp, 0);
        Vec3 vn;
        if (rg.capTilt > 1.45) {
          vn = rg.dir;
        } else if (js::Abs(dr) > 1e-6) {
          const Vec3 dTh = vector3::Add(vector3::Scale(rg.norm, -st * rx + ct * dr), vector3::Scale(bVec, ct * rx + st * dr));
          const Vec3 radN = vector3::Norm(vector3::Cross(dTh, rg.dir));
          vn = vector3::Norm(vector3::Add(vector3::Scale(radN, js::Cos(rg.capTilt)), vector3::Scale(rg.dir, js::Sin(rg.capTilt))));
        } else {
          const Vec3 radN = vector3::Norm(vector3::Add(vector3::Scale(rg.norm, ct / js::Max(1e-4, rx)), vector3::Scale(bVec, st / js::Max(1e-4, ry))));
          vn = vector3::Norm(vector3::Add(vector3::Scale(radN, js::Cos(rg.capTilt)), vector3::Scale(rg.dir, js::Sin(rg.capTilt))));
        }
        const double ribShade = isRibbed && !br.isAerial ? (0.86 + 0.14 * js::Cos(theta * cfg.ribCount) * ribFade) : 1.0;
        Vec3 vCol = vector3::Scale(stemBaseCol, ribShade);
        double vAO = rg.ao;
        if (weld && rg.u < 0.5) {
          const Vec3 rel = vector3::Sub(vp, weld->pos), radial = vector3::Sub(rel, vector3::Scale(weld->dir, vector3::Dot(rel, weld->dir)));
          const double dPar = vector3::Len(radial);
          const double e = (dPar - weld->r * (isRibbed ? 1 + cfg.ribDepth * 0.5 : 1)) / weld->width;
          const double w = e <= 0 ? 1 : (e >= 1 ? 0 : 1 - e * e * (3 - 2 * e));
          if (w > 0 && dPar > 1e-6) {
            const Vec3 pN = vector3::Scale(radial, 1 / dPar);
            vn = vector3::Norm(vector3::Lerp(vn, pN, w));
            const double pTh = js::Atan2(vector3::Dot(pN, vector3::Cross(weld->dir, weld->norm)), vector3::Dot(pN, weld->norm));
            const double pShade = isRibbed ? 0.86 + 0.14 * js::Cos(pTh * cfg.ribCount) : 1.0;
            vCol = vector3::Lerp(vCol, vector3::Scale(weld->col, pShade), w);
            vAO = Mix(vAO, weld->ao, w);
          }
        }
        wood.vert(vp, vn, frac, rg.u * 4, vCol, rg.wind, br.order, vAO);
      }
    }
    for (uint32_t i = 0; i + 1 < rings.size(); i++)
      for (uint32_t j = 0; j < static_cast<uint32_t>(sides); j++) {
        const uint32_t a = baseV + i * stride + j, b = a + stride;
        wood.quad(a, a + 1, b, b + 1);
      }
  }
  record(recWoodR, nullptr);
  setCar(-1);
}

} // namespace verdant
