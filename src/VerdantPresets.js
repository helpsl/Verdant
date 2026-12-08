// Example presets as struct paths (api/PlantParams.d.ts), each holding only what differs from
// DEFAULT_PARAMS; orders[k] values hold for order k and above. Colours are written as sRGB
// '#rrggbb', as a colour picker shows them.
'use strict';

const rgb = (hex) => globalThis.VerdantParams.hexToRgb(hex);

// {'environment.gravityMps2': 0, 'orders[1].leaf.sizeM': 0.2, ...} -> nested structs
function fromPaths(paths) {
  const p = {};
  for (const [key, v] of Object.entries(paths)) {
    const parts = key.split('.');
    let o = p;
    for (let i = 0; i < parts.length - 1; i++) {
      const m = /^orders\[(\d+)\]$/.exec(parts[i]);
      if (m) {
        const arr = o.orders || (o.orders = []), n = +m[1];
        while (arr.length <= n) arr.push(null);
        o = arr[n] || (arr[n] = {});
      } else o = o[parts[i]] || (o[parts[i]] = {});
    }
    o[parts[parts.length - 1]] = v;
  }
  return p;
}

const PRESET_PARAMS = {
  oak: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.1,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.5,
    'wood.woodAreaPerLeafArea': 0.00012,   // a 100-year open-grown oak: 18 m, crown 24 m, trunk 83 cm
    'material.woodRoughness01': 0.9, 'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.35,   // leathery leaves
    'growth.leafOutTimeYears': 0.16,   // oak leafs out late
    'wood.disusedPipesPerYear': 0.04,   // a 1.3 m trunk at 100 years under the fuller crown
    'seed': 40921, 'growth.yearsToMaturity': 100, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.32, 'orderCount': 6, 'maxAxes': 12000, 'orders[0].lengthM': 11, 'orders[0].radiusScaleM': 0.40,
    // Real leaf size (0.11 m) and count (~150k): six orders with internodes shortening
    // to 2.5 cm on the twigs, and 60% of the buds growing spurs of seven leaves; leaves
    // clumped on their shoots (clumpingIndex) so inner spurs keep their light. Lobed,
    // obovate leaves with a blunt tip on a very short petiole.
    'orders[0].leaf.sizeM': 0.11, 'orders[0].leaf.leafDensity': 1.2, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.6, 'orders[0].shortShoots.leafCount': 7, 'orders[0].leaf.clumpingIndex01': 0.6,
    'orders[0].leaf.marginLobeCount': 5, 'orders[0].leaf.marginLobeDepth01': 0.55, 'orders[0].leaf.laminaPeakPos01': 0.62, 'orders[0].leaf.laminaApexRoundness01': 0.6, 'orders[0].leaf.laminaAspect': 0.55, 'orders[0].leaf.petioleLengthRatio': 0.05,
    // Open-grown habit: heavy limbs spreading wide and crooked, a crown wider than tall
    'orders[0].insertionAngleDeg': 64, 'orders[0].tropism.gravitropism': -0.2,
    // enough bud break to fill the crown between the limbs (it was see-through)
    'orders[1].budBreakProb01': 0.35, 'orders[1].lengthRatio': 0.7, 'orders[1].nodeDeflectionDeg': 14,
    'orders[2].internodeLengthM': 0.1, 'orders[2].nodeDeflectionDeg': 12, 'orders[2].budBreakProb01': 0.3,
    'orders[3].internodeLengthM': 0.06, 'orders[3].lengthRatio': 0.5, 'orders[3].budBreakProb01': 0.5,
    'orders[4].internodeLengthM': 0.04, 'orders[4].lengthRatio': 0.45,
    'orders[5].internodeLengthM': 0.025, 'orders[5].lengthRatio': 0.4,
    'view.distanceM': 18.2, 'view.targetHeightM': 5.4,
  }),
  spruce: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.06,   // twig clusters where they pay
    'fruit.variantCount': 3, 'fruit.asymmetry01': 0.25,
    // a 25-year Norway spruce: 10.5 m, crown 5.6 m, trunk 19 cm
    'inflorescence.maxCount': 150,   // a cone crop in the top of the crown
    'flower.petalLengthM': 0.038,
    'material.woodRoughness01': 0.9, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.1, 'material.leafTwoSided': false, 'material.reproductiveRoughness01': 0.85, 'material.reproductiveTranslucency01': 0,   // needles are closed solids; woody cones
    'fruit.densityKgPerM3': 450,   // ripe cones, dry and open
    'seed': 71302, 'growth.yearsToMaturity': 25, 'growth.foliageSeasons': 7, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Whorled', 'orders[0].apicalDominance01': 0.92, 'orderCount': 5, 'orders[0].acrotony01': 0,
    'orders[0].tropism.gravitropism': -0.55, 'orders[0].tropism.selfWeightSag': 0.45, 'orders[0].tropism.phototropism': 0.25, 'orders[0].leaf.leafDensity': 1.65,
    'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.5, 'orders[0].lengthM': 10.5, 'orders[0].radiusScaleM': 0.30, 'orders[0].insertionAngleDeg': 78, 'orders[0].bifurcationProb01': 0.0304,
    // Tiered excurrent conifer: annual whorls of 5 limbs on the leader, lower limbs
    // longest (conical crown), flat sprays (distichous ranks in the horizontal
    // plane) of fine shoots (five orders, about 3M needles) bearing real needles
    // (1.8 cm, ~900/m of shoot).
    'orders[0].leaf.springColor': rgb('#2f5a3c'), 'orders[0].leaf.summerColor': rgb('#1f4430'),   // dark blue-green
    'orders[0].leaf.complexity': 'Needle', 'orders[0].leaf.sizeM': 0.018, 'orders[0].leaf.laminaAspect': 0.07, 'orders[0].needles.perM': 900, 'orders[0].needles.angleDeg': 55,
    // shaded inner shoots shed (stems shade only by the foliage they carry); needles
    // packed round their shoots shade at half their area
    'orders[0].shadeTolerance01': 0.6, 'orders[0].leaf.clumpingIndex01': 0.5, 'maxAxes': 30000, 'orders[0].lateralLengthTaper': 1.0, 'orders[0].branchingStart01': 0.04,
    'wood.disusedPipesPerYear': 0.05, 'orders[0].tipRadiusRatio': 0.0022,   // 1.3 mm end shoots: 20k tips keep a ~22 cm trunk
    'orders[0].internodeLengthM': 0.4, 'orders[0].whorlCount': 5, 'orders[0].budBreakProb01': 1.0, 'orders[0].lengthRatio': 0.42, 'orders[0].spaceCompetition': 0.2,
    // limbs leave the trunk sloping down (insertion 100 deg) and turn their tips up
    // (gravTrop -0.3), as spruce limbs do; no space
    // competition (the trunk's 0.2 lifted them 1 m, leaving a bare band above the skirt)
    // limbs bare on their inner third when mature; there the young tree's early
    // shoots grow and are shed (a dense young cone)
    'orders[1].branchingStart01': 0.35, 'orders[1].phyllotaxis': 'Distichous', 'orders[1].distichousPlane': 'Horizontal', 'orders[1].internodeLengthM': 0.06, 'orders[1].budBreakProb01': 1.0, 'orders[1].spaceCompetition': 0, 'orders[1].insertionAngleDeg': 100, 'orders[1].tropism.gravitropism': -0.3, 'orders[1].tropism.selfWeightSag': 0.4, 'orders[1].lengthRatio': 0.27, 'orders[1].lateralLengthTaper': 0.8, 'orders[1].leaf.bearsLeaves': 'Yes', 'orders[1].leaf.foliageStart01': 0.3,
    'orders[2].internodeLengthM': 0.035, 'orders[2].budBreakProb01': 0.8, 'orders[2].lengthRatio': 0.45, 'orders[2].leaf.bearsLeaves': 'Yes', 'orders[2].leaf.foliageStart01': 0,
    'orders[3].internodeLengthM': 0.02, 'orders[3].budBreakProb01': 0.6, 'orders[3].lengthRatio': 0.6, 'orders[3].leaf.bearsLeaves': 'Yes', 'orders[3].leaf.foliageStart01': 0,
    'orders[4].internodeLengthM': 0.015, 'orders[4].lengthRatio': 0.55, 'orders[4].leaf.bearsLeaves': 'Yes', 'orders[4].leaf.foliageStart01': 0,
    'inflorescence.layout': 'Strobilus', 'inflorescence.heightBias': 1, 'inflorescence.minHeight01': 0.6, 'growth.bloomTimeYears': 0.2, 'growth.ripeTimeYears': 0.55, 'fruit.aggregation': 'PackedDrupelets',
    'fruit.radiusM': 0.018, 'fruit.elongation': 3.6, 'fruit.distalTaper01': 0.35, 'fruit.endBluntness01': 0.7, 'fruit.gravitropism': 0.85,   // blunt cylindrical cones, 13 x 3.6 cm
    'fruit.immatureColor': rgb('#4c6632'), 'fruit.matureColor': rgb('#694022'), 'view.distanceM': 17.3, 'view.targetHeightM': 5.5,
  }),
  willow: fromPaths({
    'orders[0].leaf.outlineJitter01': 0.25,
    // a 12-year weeping willow: 11 m, trunk 38 cm
    'material.leafTranslucency01': 0.45,   // thin leaves
    'growth.leafOutTimeYears': 0.07,   // willow early
    'wood.disusedPipesPerYear': 0.35,   // about a 42 cm trunk at 12 years
    'seed': 19408, 'growth.yearsToMaturity': 12, 'growth.foliageSeasons': 1, 'orders[0].shortShoots.share01': 0.22, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.26, 'orderCount': 4, 'orders[0].acrotony01': 0.78, 'orders[0].shadeTolerance01': 0.9,
    'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.8, 'orders[0].tropism.phototropism': 0.22, 'orders[0].tropism.autotropism01': 0.14, 'orders[0].leaf.laminaAspect': 0.16, 'orders[0].leaf.bladeArch': 0.85,
    'orders[0].leaf.leafDensity': 1.55, 'orders[0].lengthM': 8, 'orders[0].radiusScaleM': 0.42, 'orders[0].insertionAngleDeg': 48, 'orders[0].bifurcationProb01': 0.1824,
    // Real leaves (11 cm, ~28k) on pendulous whips: the last order turns toward gravity
    // (gravTrop > 0) with no autotropism, phototropism or space competition to hold it up
    'orders[0].leaf.sizeM': 0.11, 'orders[0].leaf.leavesPerCluster': 1, 'maxAxes': 8000,
    // yellow-green, a veil of fine whips (2 mm) to near the ground, leaves hanging along them
    'orders[0].leaf.springColor': rgb('#9cbc4a'), 'orders[0].leaf.summerColor': rgb('#7ea23e'),
    'orders[1].internodeLengthM': 0.12, 'orders[1].budBreakProb01': 0.4,
    'orders[2].internodeLengthM': 0.035, 'orders[2].budBreakProb01': 0.45, 'orders[2].branchingStart01': 0.05,
    'orders[3].internodeLengthM': 0.02, 'orders[3].tropism.gravitropism': 10, 'orders[3].tropism.gravitropismOnset': 0.06, 'orders[3].tropism.autotropism01': 0, 'orders[3].tropism.phototropism': 0, 'orders[3].spaceCompetition': 0, 'orders[3].tropism.bendLimit': 4, 'orders[3].lengthRatio': 1.25, 'orders[3].nutationDegPerM': 3, 'orders[3].tipRadiusRatio': 0.004, 'orders[3].leaf.droopDeg': 35, 'orders[3].stemChlorophyll01': 0.7,
    'view.distanceM': 18.3, 'view.targetHeightM': 5.1,
  }),
  bush: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.15,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'flower.petalJitter01': 0.35, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'inflorescence.maxCount': 600, 'fruit.setFraction01': 0.6,   // hundreds of flowers, most set berries
    'flower.petalLengthM': 0.009,   // flowers about 1.5 cm
    'fruit.densityKgPerM3': 1000,   // berries
    'wood.disusedPipesPerYear': 0.04, 'orders[0].tipRadiusRatio': 0.012, 'wood.woodAreaPerLeafArea': 0.0001,   // canes about 3 cm at the base
    'seed': 51204, 'growth.yearsToMaturity': 8, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.16, 'habit.basalStemCount': 8, 'habit.basalCrownRadiusM': 0.24,
    'habit.basalSpreadAngleDeg': 44, 'orders[0].acrotony01': 0.12, 'orders[0].shadeTolerance01': 0.55, 'orders[0].tropism.gravitropism': -0.15, 'orders[0].tropism.selfWeightSag': 0.55, 'orders[0].tropism.phototropism': 0.45,
    'orders[0].leaf.petioleLengthRatio': 0.14, 'orders[0].leaf.leafDensity': 1.55, 'orders[0].leaf.abscission01': 0.2, 'orders[0].lengthM': 1.65, 'orders[0].radiusScaleM': 0.06,
    // Real leaf size (7 cm) and count (~14k): a fourth order, short internodes, spurs
    'orders[0].leaf.sizeM': 0.07, 'orderCount': 4, 'maxAxes': 5000, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.4, 'orders[0].shortShoots.leafCount': 4,
    'orders[1].internodeLengthM': 0.06, 'orders[1].budBreakProb01': 0.3,
    'orders[2].internodeLengthM': 0.035,
    'orders[3].internodeLengthM': 0.025, 'orders[3].lengthRatio': 0.45,
    'inflorescence.layout': 'Solitary', 'environment.season01': 0.25, 'growth.bloomTimeYears': 0.2, 'growth.ripeTimeYears': 0.5, 'fruit.radiusM': 0.006,
    'view.distanceM': 4.5, 'view.targetHeightM': 0.95,
  }),
  fern: fromPaths({
    'material.leafRoughness01': 0.6, 'material.leafTranslucency01': 0.5,   // thin fronds
    'seed': 22911, 'habit.meristemLayout': 'BasalRosette', 'habit.basalStemCount': 1, 'habit.basalCrownRadiusM': 0.10, 'orders[0].tropism.gravitropism': -0.1,
    'orders[0].tropism.selfWeightSag': 0.25, 'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.leafDensity': 1.25, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.22,
    'orders[0].leaf.bladeVFoldDeg': 18, 'orders[0].leaf.sizeM': 1.2, 'view.distanceM': 3.6, 'view.targetHeightM': 0.68,
    // Fronds: a bare stipe for the lowest quarter, ~26 pairs of narrow lobed pinnae
    // swept toward the tip, arching outward
    'orders[0].leaf.petioleLengthRatio': 0.26, 'orders[0].leaf.pinnaPairCount': 26, 'orders[0].leaf.pinnaLengthRatio': 0.17, 'orders[0].leaf.laminaAspect': 0.17,
    'orders[0].leaf.marginSerration01': 0.45, 'orders[0].leaf.pinnaAngleDeg': 78, 'orders[0].leaf.pinnaApexSweepDeg': 30, 'orders[0].leaf.pinnaDroopDeg': 8,
    'orders[0].leaf.bladeArch': 0.55, 'orders[0].leaf.rachisRadiusRatio': 0.0035,
    // A crown of mixed ages: croziers in the centre, a few dead fronds outside
    'rosette.emergingLeaves01': 0.14, 'orders[0].leaf.circinateCoil': 7, 'rosette.deadLeaves01': 0.1,
  }),
  palm: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'flower.variantCount': 3, 'flower.petalJitter01': 0.2, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'flower.petalLengthM': 0.009,   // small flowers, about 1.5 cm
    'material.leafCuticleGloss01': 0.3, 'material.woodRoughness01': 0.8, 'material.leafRoughness01': 0.4, 'material.leafTranslucency01': 0.3, 'material.reproductiveRoughness01': 0.6, 'material.reproductiveTranslucency01': 0,   // waxy fronds
    'fruit.densityKgPerM3': 400,   // husked coconuts float
    'seed': 88412, 'habit.meristemLayout': 'ApicalRosette', 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 1.0, 'orderCount': 1, 'wood.pipeModel': 'Tips',
    'orders[0].tropism.gravitropism': -0.45, 'orders[0].tropism.selfWeightSag': 0.32, 'orders[0].tropism.phototropism': 0.4, 'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.laminaAspect': 0.1,
    'orders[0].leaf.pinnaPairCount': 46, 'orders[0].leaf.bladeArch': 1.15, 'orders[0].leaf.bladeVFoldDeg': 28, 'orders[0].leaf.leafDensity': 2.0, 'orders[0].leaf.abscission01': 0.0,
    // Fronds: a short petiole, many narrow pinnae drooping from the rachis
    'orders[0].leaf.petioleLengthRatio': 0.16, 'orders[0].leaf.pinnaLengthRatio': 0.2, 'orders[0].leaf.pinnaAngleDeg': 72, 'orders[0].leaf.pinnaApexSweepDeg': 25, 'orders[0].leaf.pinnaDroopDeg': 62,
    'orders[0].leaf.rachisRadiusRatio': 0.006,
    // a full crown: the spear leaf upright, old fronds hanging below the horizontal,
    // the oldest dead; a grey-brown trunk on a swollen bole
    'rosette.crownDroopDeg': 108, 'rosette.deadLeaves01': 0.1, 'wood.barkColor': rgb('#6f6455'), 'wood.rootFlareRatio': 1.7,
    'orders[0].lengthM': 5.8, 'orders[0].radiusScaleM': 0.24, 'orders[0].leaf.sizeM': 4.6, 'view.distanceM': 13.5, 'view.targetHeightM': 3.8,
    // Coconuts: clusters in the axils of the crown's leaves, hanging under the crown
    'inflorescence.layout': 'Panicle', 'inflorescence.position': 'Axillary', 'inflorescence.maxCount': 4, 'inflorescence.peduncleLengthM': 0.25, 'inflorescence.peduncleGravitropism': 0.3,
    'inflorescence.tierCount': 2, 'inflorescence.unitsPerTier': 4, 'fruit.radiusM': 0.11, 'fruit.elongation': 1.15, 'fruit.peakPos01': 0.5, 'fruit.distalTaper01': 0.05, 'fruit.gravitropism': 0.6,   // tight bunches
    'fruit.immatureColor': rgb('#6b8a2c'), 'fruit.matureColor': rgb('#8a6a34'), 'environment.season01': 0.7, 'growth.bloomTimeYears': 0.3, 'growth.floweringTimeYears': 0.1, 'growth.ripeTimeYears': 1.3,
  }),
  cactus: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.9,   // a succulent: rots at the foot in standing water, lasts long dry
    'flower.variantCount': 3, 'flower.petalJitter01': 0.25, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'fruit.setFraction01': 0.6,   // about 60% of the flowers set fruit
    'flower.petalLengthM': 0.032,   // flowers about 7 cm across
    'material.woodRoughness01': 0.5, 'material.leafRoughness01': 0.6, 'material.leafTranslucency01': 0.05, 'material.reproductiveTranslucency01': 0.4,   // a waxy green stem
    'fruit.densityKgPerM3': 950,   // fleshy fruit
    'seed': 99, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 0.72, 'orderCount': 2, 'orders[0].acrotony01': 0.42, 'wood.pipeModelExponent': 3.0, 'wood.pipeModel': 'Tips',
    'orders[0].crossSection': 'Ribbed', 'wood.ribCount': 10, 'wood.ribDepthRatio': 0.22, 'orders[0].stemChlorophyll01': 0.92,
    'orders[0].tropism.gravitropism': -0.95, 'orders[0].tropism.selfWeightSag': 0.02, 'orders[0].tropism.phototropism': 0.12, 'orders[0].tropism.autotropism01': 0.12, 'orders[0].leaf.complexity': 'SpineCluster',
    'orders[0].leaf.leafDensity': 1.1, 'orders[0].leaf.abscission01': 0.0, 'orders[0].lengthM': 3.6, 'orders[0].radiusScaleM': 0.16, 'orders[0].insertionAngleDeg': 88,
    'orders[0].bifurcationProb01': 0, 'orders[0].leaf.sizeM': 0.035, 'view.distanceM': 7.4, 'view.targetHeightM': 1.9,
    'roots.lateralRootDipDeg': 10,   // shallow roots, spreading wide just under the surface
    // Areoles: felt pad, ~14 radial spines near the surface, 4 longer dark central ones
    'orders[0].spines.radialCount': 14, 'orders[0].spines.radialSpreadDeg': 68, 'orders[0].spines.centralCount': 4, 'orders[0].spines.centralSpreadDeg': 22,
    'orders[0].spines.centralLengthRatio': 1.7, 'orders[0].spines.lengthJitter01': 0.45, 'orders[0].spines.baseWidthRatio': 0.05, 'orders[0].spines.areoleRatio': 0.16,
    'orders[0].spines.radialColor': rgb('#8f8778'), 'orders[0].spines.centralColor': rgb('#4a3c30'), 'orders[0].spines.areoleColor': rgb('#857d6e'),
    // Areoles: a node every 5 cm, one areole per rib at each (divAngle x leafCluster = 360)
    'orders[0].phyllotaxis': 'Spiral', 'orders[0].divergenceAngleDeg': 36, 'orders[0].leaf.leavesPerCluster': 10, 'orders[0].internodeLengthM': 0.05,
    'orders[0].budBreakProb01': 0.07, 'orders[0].branchingStart01': 0.3, 'orders[0].tipRadiusRatio': 0.9,
    // Saguaro arms are not jointed: no constriction; the base swells into the trunk
    'wood.jointConstriction01': 0, 'wood.branchCollar01': 0.35, 'wood.junctionWeld': 2,
    // Arms: out from the trunk, then an elbow up (strong, delayed gravitropism)
    'orders[1].tropism.gravitropism': -3, 'orders[1].tropism.gravitropismOnset': 0.6, 'orders[1].tropism.bendLimit': 1.6, 'orders[1].tropism.autotropism01': 0, 'orders[1].tipRadiusRatio': 0.62,
    // A ring of sessile flowers round each apex; red fruit later in the season
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Terminal', 'inflorescence.flowersPerApex': 8, 'inflorescence.apexFlowerProb01': 0.9,
    'inflorescence.maxCount': 64, 'flower.petalCount': 20, 'flower.corollaWhorlCount': 2, 'flower.corollaFusion01': 0.5,
    'flower.petalColor': rgb('#f8f4e6'), 'flower.centerColor': rgb('#f2d64b'), 'fruit.radiusM': 0.025,
    'inflorescence.peduncleLengthM': 0, 'inflorescence.peduncleGravitropism': -0.2, 'fruit.gravitropism': 0,
    // Flowers open over weeks, so an apex carries buds, flowers and red fruit at once
    'environment.season01': 0.23, 'growth.bloomTimeYears': 0.22, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.35, 'growth.phenologySpread01': 0.26, 'fruit.elongation': 1.5, 'fruit.immatureColor': rgb('#5f8a3a'), 'fruit.matureColor': rgb('#c2272d'),
  }),
  grass: fromPaths({
    'fruit.setFraction01': 0.8,   // most florets set grain
    'flower.petalLengthM': 0.005,   // florets under 1 cm
    'material.leafRoughness01': 0.6, 'material.leafTranslucency01': 0.45,
    'fruit.densityKgPerM3': 600,   // spikelets, husks and grain
    // Hundreds of fine blades (1.5 cm wide on 1.25 m)
    'seed': 31044, 'habit.meristemLayout': 'CaespitoseTussock', 'habit.basalCrownRadiusM': 0.20, 'orders[0].tropism.selfWeightSag': 0.55,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.012, 'orders[0].leaf.bladeArch': 0.78, 'orders[0].leaf.bladeVFoldDeg': 42,
    'orders[0].leaf.leafDensity': 7, 'orders[0].leaf.abscission01': 0.15, 'environment.season01': 0.35, 'orders[0].leaf.sizeM': 1.25,
    'inflorescence.layout': 'Panicle', 'growth.bloomTimeYears': 0.27, 'growth.floweringTimeYears': 0.05, 'growth.ripeTimeYears': 0.4, 'inflorescence.peduncleGravitropism': -0.2, 'fruit.radiusM': 0.003, 'fruit.elongation': 2.6, 'fruit.immatureColor': rgb('#9aa865'), 'fruit.matureColor': rgb('#c9b47a'),
    'view.distanceM': 3.2, 'view.targetHeightM': 0.65,
  }),
  orbital: fromPaths({
    'flower.variantCount': 3, 'flower.petalJitter01': 0.3,
    'flower.petalLengthM': 0.07425,
    'wood.disusedPipesPerYear': 0.05,
    'seed': 90909, 'growth.yearsToMaturity': 3, 'growth.foliageSeasons': 2, 'environment.gravityMps2': 0.0, 'environment.lightAzimuthDeg': 25, 'environment.lightElevationDeg': 50, 'environment.windStrength01': 0.05,
    'environment.support.kind': 'Pillar', 'orders[0].climbing.mode': 'Twining', 'orders[0].climbing.thigmotropism': 1.35,
    'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.35, 'orderCount': 4, 'orders[0].acrotony01': 0.25, 'orders[0].stemChlorophyll01': 0.68,
    'orders[0].tropism.gravitropism': -0.25, 'orders[0].tropism.selfWeightSag': 0.20, 'orders[0].tropism.phototropism': 0.95, 'orders[0].tropism.autotropism01': 0.26, 'orders[0].torsionDegPerM': 18,
    'orders[0].leaf.petioleLengthRatio': 0.22, 'orders[0].leaf.leafDensity': 1.15, 'orders[0].leaf.abscission01': 0.0, 'orders[0].lengthM': 3.8, 'orders[0].radiusScaleM': 0.065,
    'orders[0].leaf.sizeM': 0.12, 'maxAxes': 3000, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].internodeLengthM': 0.06,
    'orders[1].budBreakProb01': 0.25,
    'inflorescence.layout': 'Capitulum', 'environment.season01': 0.35, 'growth.bloomTimeYears': 0.3, 'growth.ripeTimeYears': 0.55,
    'view.distanceM': 6.2, 'view.targetHeightM': 2.0,
  }),
  lettuce: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'flower.variantCount': 3, 'flower.petalJitter01': 0.35,
    'fruit.setFraction01': 0.9,   // nearly all set seed
    'fruit.radiusM': 0.004, 'fruit.elongation': 1.5,   // real fruit size
    'flower.petalLengthM': 0.008,   // flower heads about 1.3 cm
    'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.5,   // thin, watery leaves
    'fruit.densityKgPerM3': 150,   // dry seed heads
    'seed': 44128, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.03, 'orders[0].tropism.gravitropism': -0.2, 'orders[0].tropism.selfWeightSag': 0.08,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.98, 'orders[0].leaf.laminaPeakPos01': 0.78, 'orders[0].leaf.petioleLengthRatio': 0.03,
    'orders[0].leaf.bladeArch': 0.35, 'orders[0].leaf.bladeVFoldDeg': 8, 'orders[0].leaf.laminaCamber': 0.85, 'orders[0].leaf.marginRuffle01': 0.5, 'orders[0].leaf.marginRuffleWaves': 5, 'orders[0].leaf.laminaApexRoundness01': 0.7, 'orders[0].leaf.laminaBaseRoundness01': 0.8, 'rosette.heading01': 0.90,
    'orders[0].leaf.leafDensity': 1.65, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.15, 'orders[0].leaf.normalUpBias01': 0.45, 'orders[0].leaf.sizeM': 0.17,
    'inflorescence.layout': 'Raceme', 'growth.bloomTimeYears': 0.4, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.5, 'view.distanceM': 0.75, 'view.targetHeightM': 0.1,
  }),
  strawberry: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.35, 'flower.variantCount': 3, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.25,
    // Garden strawberry: a low crown of long-stalked trifoliate leaves of toothed leaflets; reddish
    // runners creep out over the ground, each rooting a daughter plant at its tip
    'seed': 61207, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.03, 'growth.yearsToMaturity': 1,
    'orders[0].tropism.gravitropism': -0.2, 'orders[0].tropism.selfWeightSag': 0.1,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 1, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.3,
    'orders[0].leaf.sizeM': 0.2, 'orders[0].leaf.laminaAspect': 1.6, 'orders[0].leaf.marginSerration01': 0.15, 'orders[0].leaf.petioleLengthRatio': 0.6, 'orders[0].leaf.bladeArch': 0.3,   // leaflets broader than life, for a full leaf
    'orders[0].leaf.leafDensity': 0.6, 'orders[0].leaf.abscission01': 0.0, 'orders[0].leaf.summerColor': rgb('#3f7a2c'),
    'rosette.innerLeafAngleDeg': 25, 'rosette.outerLeafAngleDeg': 62,
    'rosette.stolonCount': 5, 'rosette.stolonLengthM': 0.35, 'rosette.stolonEmergence01': 0.35, 'rosette.stolonInterval01': 0.07, 'rosette.stolonRadiusM': 0.0018, 'rosette.stolonColor': rgb('#9a4a3c'),
    'inflorescence.scapeHeightRatio': 0.55, 'inflorescence.scapeRadiusM': 0.0022, 'inflorescence.peduncleLengthM': 0.05, 'inflorescence.peduncleGravitropism': 0.8,   // fruit hangs among the leaves
    'inflorescence.layout': 'Raceme', 'environment.season01': 0.55, 'growth.bloomTimeYears': 0.3, 'growth.floweringTimeYears': 0.06, 'growth.ripeTimeYears': 0.45,
    'flower.petalCount': 5, 'flower.petalLengthM': 0.01, 'flower.petalColor': rgb('#f7f5ee'), 'flower.centerColor': rgb('#e8c740'),
    'fruit.radiusM': 0.012, 'fruit.elongation': 1.25, 'fruit.immatureColor': rgb('#cfe0a0'), 'fruit.matureColor': rgb('#d4232a'),
    'view.distanceM': 1.4, 'view.targetHeightM': 0.06,
  }),
  cabbage: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'material.leafGlaucousness01': 0.25, 'material.leafRoughness01': 0.6, 'material.leafTranslucency01': 0.1,   // waxy leaves, thick
    // A closed head of overlapping leaves inside a ring of broad, waxy, blue-green
    // wrapper leaves cupped upward (Brassica oleracea var. capitata)
    'seed': 52719, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.03, 'orders[0].tropism.gravitropism': -0.2, 'orders[0].tropism.selfWeightSag': 0.05,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 1.0, 'orders[0].leaf.laminaPeakPos01': 0.6, 'orders[0].leaf.petioleLengthRatio': 0.04, 'orders[0].leaf.laminaBaseRoundness01': 0.6,
    'orders[0].leaf.bladeArch': 0.3, 'orders[0].leaf.bladeVFoldDeg': 4, 'orders[0].leaf.laminaCamber': 0.5, 'orders[0].leaf.marginRuffle01': 0.18, 'orders[0].leaf.marginRuffleWaves': 7, 'orders[0].leaf.laminaApexRoundness01': 0.85,
    'orders[0].leaf.springColor': rgb('#4f8268'), 'orders[0].leaf.summerColor': rgb('#47785f'), 'orders[0].leaf.abaxialColor': rgb('#8fb09c'),
    'orders[0].leaf.leafDensity': 1.3, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.3, 'orders[0].leaf.normalUpBias01': 0.5, 'orders[0].leaf.sizeM': 0.34,
    'rosette.headLeaves01': 0.7, 'rosette.headElongation': 0.85, 'rosette.headWrapDeg': 160, 'rosette.headPeel': 0.4, 'rosette.headBlanch01': 0.5,
    'rosette.innerLeafAngleDeg': 40, 'rosette.outerLeafAngleDeg': 74,   // wrappers cupped round a round head
    'inflorescence.layout': 'None', 'view.distanceM': 1.1, 'view.targetHeightM': 0.14,
  }),
  chilli: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'orders[0].leaf.outlineJitter01': 0.25, 'flower.variantCount': 3, 'flower.petalJitter01': 0.35, 'fruit.variantCount': 4, 'fruit.asymmetry01': 0.6,
    'fruit.setFraction01': 0.8,   // most flowers set
    'flower.petalLengthM': 0.008,   // flowers about 1.3 cm
    'material.reproductiveCuticleGloss01': 0.8, 'material.leafRoughness01': 0.45, 'material.reproductiveRoughness01': 0.2, 'material.reproductiveTranslucency01': 0.2,   // glossy pods
    'fruit.densityKgPerM3': 550,   // hollow pods
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.0001, 'orders[0].tipRadiusRatio': 0.08,   // one season, about a 2 cm stem
    'seed': 77219, 'orders[0].branchingHabit': 'Dichotomous', 'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 0.28, 'orderCount': 3, 'orders[0].nodeDeflectionDeg': 12,
    'orders[0].acrotony01': 0.38, 'orders[0].shadeTolerance01': 0.52, 'orders[0].stemChlorophyll01': 0.78, 'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.24,
    'orders[0].tropism.phototropism': 0.48, 'orders[0].tropism.autotropism01': 0.28, 'orders[0].leaf.laminaAspect': 0.48, 'orders[0].leaf.laminaPeakPos01': 0.38, 'orders[0].leaf.petioleLengthRatio': 0.28,
    'orders[0].leaf.bladeArch': 0.24, 'orders[0].leaf.leafDensity': 1.25, 'orders[0].leaf.abscission01': 0.1, 'environment.season01': 0.48,
    'orders[0].lengthM': 0.55, 'orders[0].radiusScaleM': 0.016, 'orders[0].insertionAngleDeg': 44, 'orders[0].bifurcationProb01': 0.2964,
    // Real leaf size (10 cm), ~1.9k leaves: paired leaves on 3 cm internodes, short leafy spurs
    'orders[0].leaf.sizeM': 0.10, 'maxAxes': 2000, 'orders[0].leaf.leavesPerCluster': 2, 'orders[0].internodeLengthM': 0.03,
    'orders[1].budBreakProb01': 0.3,
    'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 4, 'orders[0].shortShoots.lengthRatio': 0.1,
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Axillary', 'growth.bloomTimeYears': 0.3, 'growth.floweringTimeYears': 0.05, 'growth.ripeTimeYears': 0.52, 'inflorescence.peduncleLengthM': 0.055,
    'inflorescence.peduncleGravitropism': 0.75, 'fruit.radiusM': 0.009, 'fruit.elongation': 4.2, 'fruit.peakPos01': 0.28, 'fruit.distalTaper01': 0.85,
    'fruit.gravitropism': 0.85, 'fruit.curvature01': 0.38, 'fruit.immatureColor': rgb('#2f7a24'), 'fruit.matureColor': rgb('#dc1b17'),
    'view.distanceM': 1.5, 'view.targetHeightM': 0.38,
  }),
  banana: fromPaths({
    'flower.variantCount': 3, 'flower.petalJitter01': 0.2, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.35,
    'flower.petalLengthM': 0.0528,
    'material.woodRoughness01': 0.6, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.45, 'material.reproductiveTranslucency01': 0.1,
    'fruit.densityKgPerM3': 950,
    'seed': 33814, 'habit.meristemLayout': 'ApicalRosette', 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 1.0, 'orderCount': 1, 'wood.pipeModel': 'Tips',
    'orders[0].stemChlorophyll01': 0.76, 'orders[0].tropism.gravitropism': -0.45, 'orders[0].tropism.selfWeightSag': 0.14, 'orders[0].tropism.phototropism': 0.35, 'orders[0].leaf.complexity': 'Simple',
    'orders[0].leaf.laminaAspect': 0.36, 'orders[0].leaf.laminaPeakPos01': 0.48, 'orders[0].leaf.petioleLengthRatio': 0.20, 'orders[0].leaf.bladeArch': 0.76, 'orders[0].leaf.bladeVFoldDeg': 24,
    'orders[0].leaf.laminaCamber': 0.14, 'orders[0].leaf.marginRuffle01': 0.12, 'orders[0].leaf.leafDensity': 0.78, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.5,
    // Blunt oblong blades torn along the veins between the laterals
    'orders[0].leaf.laminaApexRoundness01': 0.85, 'orders[0].leaf.laminaBaseRoundness01': 0.5, 'orders[0].leaf.tearCount': 7, 'orders[0].leaf.tearDepth01': 0.85, 'orders[0].leaf.tearDroop01': 0.35,
    'rosette.leafSheathRatio': 1.5, 'orders[0].leaf.sheathColor': rgb('#8a9a52'), 'wood.rootFlareRatio': 1,   // a pseudostem of overlapping leaf sheaths
    'rosette.deadLeaves01': 0.2, 'rosette.deadLeafCollapse01': 0.85,   // old leaves collapse, folded, and hang dead against the pseudostem
    'rosette.furledLeaves': 1,   // the newest leaf emerges rolled (the cigar leaf)
    'orders[0].leaf.midribRadiusRatio': 0.008, 'orders[0].leaf.midribColor': rgb('#b9c98a'),   // a stout pale midrib, ~3.5 cm wide at the base
    // a mat: a maiden follower from the corm halfway through, a sword sucker later
    'rosette.suckerCount': 2, 'rosette.suckerEmergence01': 0.5, 'rosette.suckerInterval01': 0.25, 'rosette.suckerSpacingRatio': 1.1, 'rosette.suckerLeanDeg': 6,
    'orders[0].lengthM': 3.4, 'orders[0].radiusScaleM': 0.22, 'orders[0].leaf.sizeM': 2.25,
    'inflorescence.layout': 'TieredWhorl', 'inflorescence.terminalOrgan': 'BractBud', 'growth.bloomTimeYears': 0.3, 'growth.floweringTimeYears': 0.15, 'growth.ripeTimeYears': 0.55,
    // hands: half rings of blunt fingers leaving the stalk angled up and out, curving up
    'inflorescence.peduncleLengthM': 1.48, 'inflorescence.peduncleGravitropism': 0.96, 'inflorescence.tierCount': 9, 'inflorescence.unitsPerTier': 16, 'inflorescence.unitArcDeg': 200, 'inflorescence.unitSplay01': 0.75, 'inflorescence.unitAlong': -0.55,
    'fruit.radiusM': 0.02, 'fruit.elongation': 5.3, 'fruit.distalTaper01': 0.12, 'fruit.ribCount': 5, 'fruit.ribDepth01': 0.08,
    'fruit.gravitropism': -0.45, 'fruit.curvature01': 0.22, 'fruit.immatureColor': rgb('#488824'), 'fruit.matureColor': rgb('#f2ce26'),
    'view.distanceM': 7.4, 'view.targetHeightM': 2.35,
  }),
  pumpkin: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'orders[0].leaf.outlineJitter01': 0.35, 'flower.variantCount': 3, 'flower.petalJitter01': 0.4, 'fruit.variantCount': 4, 'fruit.asymmetry01': 0.6,
    'fruit.setFraction01': 0.5,   // more flowers than fruit
    'flower.petalLengthM': 0.06,   // flowers about 10 cm
    'material.leafPubescence01': 0.5, 'material.leafRoughness01': 0.8, 'material.leafTranslucency01': 0.3, 'material.reproductiveRoughness01': 0.45, 'material.reproductiveTranslucency01': 0.1,   // hairy leaves
    'fruit.densityKgPerM3': 600,   // a hollow fruit
    'seed': 61803, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 0.42, 'orderCount': 2,
    'habit.basalStemCount': 3, 'habit.basalCrownRadiusM': 0.02, 'habit.basalSpreadAngleDeg': 76, 'orders[0].acrotony01': 0.18, 'orders[0].shadeTolerance01': 0.72,   // vines from one root crown
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.00005,   // herbaceous: no old wood, about 3 cm vines
    'orders[0].stemChlorophyll01': 0.86, 'orders[0].tropism.gravitropism': 0.15, 'orders[0].tropism.selfWeightSag': 0.35, 'orders[0].tropism.phototropism': 0.22, 'habit.prostrate01': 0.96,
    'orders[0].climbing.tendrilProb01': 0.7, 'orders[0].climbing.tendrilLengthRatio': 0.45, 'orders[0].climbing.tendrilCoilTurns': 6,   // coiled spring tendrils
    // Simple leaves with shallow rounded lobes, a heart-shaped base, on long petioles
    // that hold the blade up facing the sky
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.marginLobeCount': 2, 'orders[0].leaf.marginLobeDepth01': 0.5, 'orders[0].leaf.laminaAspect': 1.0, 'orders[0].leaf.laminaPeakPos01': 0.4, 'orders[0].leaf.leavesPerCluster': 1,   // alternate
    'orders[0].leaf.laminaBaseRoundness01': 0.8, 'orders[0].leaf.laminaApexRoundness01': 0.3, 'orders[0].leaf.petioleLengthRatio': 0.6, 'orders[0].leaf.normalUpBias01': 0.85,
    'orders[0].leaf.bladeArch': 0.15, 'orders[0].leaf.leafDensity': 0.90, 'orders[0].leaf.abscission01': 0.1, 'environment.season01': 0.58, 'orders[0].leaf.droopDeg': 35,   // stalks lean out, blades open over the vines
    'orders[0].lengthM': 2.9, 'orders[0].radiusScaleM': 0.032, 'orders[0].insertionAngleDeg': 52, 'orders[0].bifurcationProb01': 0.114, 'orders[0].leaf.sizeM': 0.55,
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Axillary', 'growth.bloomTimeYears': 0.35, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.62, 'inflorescence.peduncleLengthM': 0.16,
    'inflorescence.peduncleGravitropism': 0.65, 'fruit.radiusM': 0.15, 'inflorescence.maxCount': 30, 'fruit.elongation': 1.0, 'fruit.distalTaper01': 0.0,   // a few large fruit
    'fruit.polarIndent01': 0.2, 'fruit.ribCount': 12, 'fruit.ribDepth01': 0.14, 'fruit.gravitropism': 0.85,
    'fruit.immatureColor': rgb('#2e6620'), 'fruit.matureColor': rgb('#e86a12'), 'view.distanceM': 5.2, 'view.targetHeightM': 0.65,
  }),
  grape: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'orders[0].leaf.outlineJitter01': 0.35, 'flower.variantCount': 3, 'flower.petalJitter01': 0.2, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.25,
    'inflorescence.maxCount': 10, 'fruit.setFraction01': 0.4,   // ten bunches, about 40% of the flowers set berries
    'flower.petalLengthM': 0.005,   // tiny flowers, under 1 cm
    'material.reproductiveBloom01': 0.7, 'material.leafRoughness01': 0.6, 'material.reproductiveRoughness01': 0.45, 'material.reproductiveTranslucency01': 0.35,   // grapes let light through
    'fruit.densityKgPerM3': 1080,   // grapes sink
    'growth.leafOutTimeYears': 0.15, 'growth.leafAutumnTimeYears': 0.6,   // vines break bud late, still green at vintage
    'wood.disusedPipesPerYear': 0.1, 'wood.woodAreaPerLeafArea': 0.00005, 'orders[0].tipRadiusRatio': 0.02,   // a liana: little wood per leaf, about a 5 cm trunk
    'seed': 81409, 'growth.yearsToMaturity': 6, 'growth.foliageSeasons': 1, 'orders[0].shortShoots.share01': 0, 'orders[0].climbing.mode': 'Tied', 'orders[0].climbing.thigmotropism': 1.35,
    // trained on a wire trellis: two posts 3 m apart, wires from 0.8 m to 1.9 m
    'environment.support.kind': 'Trellis', 'environment.support.offsetM': 0.04, 'environment.support.spanM': 3.0, 'environment.support.heightM': 1.9, 'environment.support.lowestWireM': 0.8, 'environment.support.wireSpacingM': 0.35, 'environment.support.postRadiusM': 0.04,
    'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 0.38, 'orderCount': 4, 'habit.basalSpreadAngleDeg': 14,
    // a trunk to the wires, arms (cordons) bending onto them and running along to the
    // posts (bendLimit 2: the default 0.28 is too stiff to turn onto a wire), shoots
    // rising from the arms through the wires; sympodial shoots zig-zag at each node
    // the trunk is headed at the cordon wire: its apex forks there into two level arms
    'orders[0].branchingStart01': 0.75, 'orders[0].tropism.gravitropism': -0.5, 'orders[0].branchingHabit': 'Dichotomous', 'orders[0].bifurcationProb01': 1, 'orders[0].forkAngleDeg': 88,
    'orders[1].branchingHabit': 'Monopodial', 'orders[1].bifurcationProb01': 0.228, 'orders[1].forkAngleDeg': null, 'orders[1].branchingStart01': 0.08, 'orders[1].nodeDeflectionDeg': 6, 'orders[1].insertionAngleDeg': 85, 'orders[1].lengthRatio': 1.1, 'orders[1].tropism.gravitropism': 0, 'orders[1].tropism.phototropism': 0.05, 'orders[1].climbing.thigmotropism': 4, 'orders[1].tropism.bendLimit': 2, 'orders[1].budBreakProb01': 0.9, 'orders[1].internodeLengthM': 0.1, 'orders[1].spaceCompetition': 0,
    // shoots rise from the arms (strongly upright while young) and are tied in to the
    // wires above as they cross them
    'orders[2].nodeDeflectionDeg': 14, 'orders[2].lengthRatio': 0.5, 'orders[2].insertionAngleDeg': 70, 'orders[2].tropism.gravitropism': -4, 'orders[2].climbing.thigmotropism': 0.3, 'orders[2].tropism.bendLimit': 3, 'orders[2].internodeLengthM': 0.08, 'orders[2].budBreakProb01': 0.4,
    'orders[3].insertionAngleDeg': 40, 'orders[3].tropism.gravitropism': -0.5, 'orders[3].tropism.bendLimit': 0.6,
    'orders[0].climbing.tendrilProb01': 0.6, 'orders[0].climbing.tendrilLengthRatio': 0.5, 'orders[0].climbing.tendrilCoilTurns': 3,   // leaf-opposed tendrils
    'orders[0].acrotony01': 0.28, 'orders[0].shadeTolerance01': 0.60, 'orders[0].stemChlorophyll01': 0.24, 'orders[0].tropism.selfWeightSag': 0.42,
    // Simple leaves, palmately lobed with a heart-shaped base and toothed margin
    'orders[0].tropism.phototropism': 0.45, 'orders[0].torsionDegPerM': 14, 'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.marginLobeCount': 2, 'orders[0].leaf.marginLobeDepth01': 0.45, 'orders[0].leaf.laminaAspect': 1.0,
    'orders[0].leaf.laminaPeakPos01': 0.45, 'orders[0].leaf.laminaBaseRoundness01': 0.8, 'orders[0].leaf.marginSerration01': 0.15, 'orders[0].leaf.marginToothCount': 14,
    // one leaf a node (no spur rosettes), 12 cm internodes
    'orders[0].leaf.petioleLengthRatio': 0.3, 'orders[0].leaf.leafDensity': 1.8, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].internodeLengthM': 0.12, 'orders[0].leaf.abscission01': 1.0, 'environment.season01': 0.52,
    'orders[0].lengthM': 2.0, 'orders[0].radiusScaleM': 0.062, 'orders[0].insertionAngleDeg': 50, 'orders[0].leaf.sizeM': 0.26, 'orders[0].forkLengthRatioMin': 0.62, 'orders[0].forkLengthRatioMax': 0.66,
    // Bunches: a dense cone of berries about 20 cm long
    'inflorescence.layout': 'Panicle', 'inflorescence.position': 'Axillary', 'growth.bloomTimeYears': 0.25, 'growth.floweringTimeYears': 0.05, 'growth.ripeTimeYears': 0.57, 'inflorescence.peduncleLengthM': 0.22,
    'inflorescence.peduncleGravitropism': 0.95, 'inflorescence.tierCount': 12, 'inflorescence.unitsPerTier': 14, 'fruit.radiusM': 0.009, 'fruit.elongation': 1.18,
    'fruit.distalTaper01': 0.05, 'fruit.gravitropism': 0.85, 'fruit.immatureColor': rgb('#78b836'), 'fruit.matureColor': rgb('#481b68'),
    'view.distanceM': 5.0, 'view.targetHeightM': 1.2,
  }),
  aloe: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.9,   // a succulent: rots at the foot in standing water, lasts long dry
    'flower.variantCount': 3, 'flower.petalJitter01': 0.25, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'fruit.setFraction01': 0.3,   // few flowers set capsules
    'material.leafGlaucousness01': 0.3, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.15,   // succulent leaves
    'fruit.densityKgPerM3': 300,   // dry capsules
    'seed': 55213, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.05, 'orders[0].tropism.gravitropism': -0.7, 'orders[0].tropism.selfWeightSag': 0.08,   // leaves held up
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.24, 'orders[0].leaf.laminaPeakPos01': 0.22, 'orders[0].leaf.petioleLengthRatio': 0.0,
    'orders[0].leaf.laminaThicknessM': 0.06, 'orders[0].leaf.laminaCamber': 0.26, 'orders[0].leaf.marginSerration01': 0.1, 'orders[0].leaf.marginToothCount': 22, 'orders[0].leaf.bladeArch': 0.12, 'orders[0].leaf.variegation01': 0.25,   // fleshy, pale-flecked
    'orders[0].leaf.bladeVFoldDeg': 14, 'orders[0].leaf.leafDensity': 0.95, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.85, 'orders[0].leaf.normalUpBias01': 0.35,
    'orders[0].leaf.abaxialColor': rgb('#5f8c63'), 'orders[0].leaf.sizeM': 0.5,
    'inflorescence.layout': 'Raceme', 'growth.bloomTimeYears': 0.85, 'growth.floweringTimeYears': 0.1, 'growth.ripeTimeYears': 1, 'inflorescence.peduncleLengthM': 0.3, 'inflorescence.scapeRadiusM': 0.007, 'inflorescence.peduncleGravitropism': -0.92,
    'flower.corollaFusion01': 1, 'flower.corollaTubeWidthRatio': 0.4, 'flower.corollaCup': 1.5, 'flower.petalCount': 6, 'flower.petalColor': rgb('#f97316'),   // narrow tubes, lobes barely open
    'fruit.radiusM': 0.006, 'fruit.elongation': 2,   // capsules 2.4 x 1.2 cm
    'flower.petalLengthM': 0.025,   // tubular flowers about 2.5 cm
    'inflorescence.tierCount': 15, 'fruit.gravitropism': 0.95,   // a dense raceme of hanging tubular flowers
    'view.distanceM': 1.9, 'view.targetHeightM': 0.38,
  }),
  agave: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.9,   // a succulent: rots at the foot in standing water, lasts long dry
    'flower.variantCount': 3, 'flower.petalJitter01': 0.2, 'fruit.variantCount': 3, 'fruit.setFraction01': 0.4, 'fruit.densityKgPerM3': 300,
    'material.leafGlaucousness01': 0.8, 'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.08,   // thick, waxy blue-grey leaves
    // Century plant (Agave americana): a huge rosette of stiff, toothed, spine-tipped leaves that after
    // decades sends up a single mast many metres tall, branching at the top into flat clusters of
    // yellow flowers
    'seed': 37741, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.15, 'orders[0].tropism.gravitropism': -0.6, 'orders[0].tropism.selfWeightSag': 0.12,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.16, 'orders[0].leaf.laminaPeakPos01': 0.3, 'orders[0].leaf.petioleLengthRatio': 0.0,
    'orders[0].leaf.laminaThicknessM': 0.07, 'orders[0].leaf.laminaCamber': 0.35, 'orders[0].leaf.marginSerration01': 0.12, 'orders[0].leaf.marginToothCount': 18, 'orders[0].leaf.bladeArch': 0.25,
    'orders[0].leaf.bladeVFoldDeg': 18, 'orders[0].leaf.leafDensity': 1.2, 'orders[0].leaf.abscission01': 0.0, 'orders[0].leaf.sizeM': 1.5,
    'orders[0].leaf.springColor': rgb('#7f9e98'), 'orders[0].leaf.summerColor': rgb('#7a9a95'), 'orders[0].leaf.abaxialColor': rgb('#8eaaa4'),
    'rosette.innerLeafAngleDeg': 12, 'rosette.outerLeafAngleDeg': 70, 'rosette.deadLeaves01': 0.08,
    'inflorescence.scapeHeightRatio': 4.5, 'inflorescence.scapeRadiusM': 0.07,   // the mast
    'inflorescence.layout': 'Panicle', 'inflorescence.tierCount': 14, 'inflorescence.unitsPerTier': 7, 'inflorescence.flowersPerCluster': 18,   // candelabra of side branches, each tipped by a dense flower cluster
    'inflorescence.peduncleLengthM': 2.2, 'inflorescence.peduncleGravitropism': -0.6, 'fruit.gravitropism': -0.3,
    'growth.yearsToMaturity': 25, 'environment.season01': 0.4, 'growth.bloomTimeYears': 0.4, 'growth.floweringTimeYears': 0.15, 'growth.ripeTimeYears': 0.8,
    'flower.petalCount': 6, 'flower.petalLengthM': 0.045, 'flower.corollaFusion01': 0.5, 'flower.petalColor': rgb('#e8c43a'), 'flower.centerColor': rgb('#c9a028'),
    'fruit.radiusM': 0.015, 'fruit.elongation': 1.8,
    'view.distanceM': 15, 'view.targetHeightM': 4,
  }),
  pitcher: fromPaths({
    'material.leafRoughness01': 0.35, 'material.leafTranslucency01': 0.3,
    'seed': 29481, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.04, 'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.12,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.56, 'orders[0].leaf.laminaPeakPos01': 0.72, 'orders[0].leaf.petioleLengthRatio': 0.12,
    'orders[0].leaf.laminaThicknessM': 0.008, 'orders[0].leaf.laminaClosure01': 0.98, 'orders[0].leaf.bladeArch': -0.55, 'orders[0].leaf.bladeVFoldDeg': 0,
    'orders[0].leaf.pitcherHoodRatio': 0.9, 'orders[0].leaf.pitcherWingRatio': 0.8, 'orders[0].leaf.pitcherLipRatio': 0.12, 'orders[0].leaf.pitcherMouthSlopeRatio': 0.7,   // hood, wing (ala), peristome
    'orders[0].leaf.variegation01': 0.42, 'orders[0].leaf.abaxialColor': rgb('#7a2538'), 'orders[0].leaf.leafDensity': 0.52, 'orders[0].leaf.abscission01': 0.0,
    'environment.season01': 0.28, 'orders[0].leaf.normalUpBias01': 0.22, 'orders[0].leaf.sizeM': 0.4, 'view.distanceM': 1.15, 'view.targetHeightM': 0.24,
  }),
  baobab: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.6,   // a succulent: rots at the foot in standing water, lasts long dry
    'habit.clusterMaxSizeRatio': 0.15,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.3,
    // a 60-year baobab (Adansonia digitata): 13 m, a bottle trunk 2.6 m through that narrows
    // to its top at 6.5 m, stout limbs rising off its shoulder, crown 12 m
    'material.woodRoughness01': 0.6,   // smooth bark
    'seed': 48201, 'growth.yearsToMaturity': 60, 'growth.foliageSeasons': 1, 'orders[0].shortShoots.share01': 0.2, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.18, 'orderCount': 4, 'maxAxes': 6000, 'orders[0].acrotony01': 0.88,
    // the bottle: wood for its leaves (woodAreaPerLeafArea, pipe exponent 2) with little
    // of it disused (the old trunk would outgrow its limbs, ending in a stump), a swelling
    // low on it (little smoothing, which would level it), a flared, fluted foot; smooth
    // bark, the limbs leaving it without a collar
    'wood.woodAreaPerLeafArea': 0.0013, 'wood.pipeModelExponent': 2.0, 'wood.disusedPipesPerYear': 0.12, 'wood.junctionRadiusSmoothing': 0.8, 'wood.junctionWeld': 0.25,
    'wood.caudexSwelling': 0.9, 'wood.caudexPeakHeight01': 0.3, 'wood.rootFlareRatio': 1.25, 'wood.buttressFlangeCount': 6, 'wood.buttressReachRatio': 0.18,
    // the trunk stands straight (no lean to the light or the wind), bears limbs over its
    // upper half and forks at its top into three, wide apart
    'orders[0].dieback01': 0.16, 'orders[0].tropism.gravitropism': -0.6, 'orders[0].tropism.autotropism01': 0.6, 'orders[0].tropism.selfWeightSag': 0.18, 'orders[0].tropism.phototropism': 0.05,
    'orders[0].lengthM': 8, 'orders[0].radiusScaleM': 0.68, 'orders[0].insertionAngleDeg': 58,
    'orders[0].bifurcationProb01': 0.38, 'orders[0].forkShootCount': 3, 'orders[0].forkAngleDeg': 62, 'orders[0].forkLengthRatioMin': 0.6, 'orders[0].forkLengthRatioMax': 0.75,
    // digitate leaves: seven narrow leaflets, a sparse wet-season crown
    'orders[0].leaf.complexity': 'Palmate', 'orders[0].leaf.pinnaPairCount': 7, 'orders[0].leaf.laminaAspect': 0.38, 'orders[0].leaf.palmateHalfSpreadDeg': 80,
    'orders[0].leaf.sizeM': 0.26, 'orders[0].leaf.leafDensity': 1.1,
    // in leaf for the wet season only: the leaves yellow and are shed as it ends
    'orders[0].leaf.autumnColor': rgb('#b9a640'), 'growth.leafAutumnTimeYears': 0.48, 'growth.leafFallTimeYears': 0.54,
    'environment.season01': 0.44,
    'orders[0].branchingStart01': 0.55, 'orders[0].earlyShootStart01': 0.55, 'orders[0].budBreakProb01': 0.5,
    // limbs: short, rising, crooked, wind-flagged; few orders of stubby twigs
    'orders[1].branchingStart01': 0.1, 'orders[1].lengthRatio': 0.45, 'orders[1].insertionAngleDeg': 62, 'orders[1].budBreakProb01': 0.6, 'orders[1].nodeDeflectionDeg': 16,
    'orders[1].tropism.gravitropism': -0.12, 'orders[1].tropism.selfWeightSag': 0.12, 'orders[1].tropism.phototropism': 0.25, 'orders[1].tropism.autotropism01': 0.15, 'orders[1].windFlagging01': 0.22,
    'orders[1].bifurcationProb01': 0.209, 'orders[1].forkShootCount': null, 'orders[1].forkAngleDeg': null,
    'orders[2].lengthRatio': 0.5, 'orders[2].internodeLengthM': 0.1, 'orders[2].budBreakProb01': 0.5, 'orders[2].insertionAngleDeg': 60, 'orders[2].tropism.gravitropism': -0.1,
    'orders[3].lengthRatio': 0.45, 'orders[3].internodeLengthM': 0.06, 'orders[3].budBreakProb01': 0.5,
    'orders[4].lengthRatio': 0.4, 'orders[4].internodeLengthM': 0.04,
    'view.distanceM': 21, 'view.targetHeightM': 6.2,
  }),
  banyan: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.15,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.25,
    // a 30-year banyan: 15 m, crown 23 m
    'material.leafCuticleGloss01': 0.35, 'material.woodRoughness01': 0.7, 'material.leafRoughness01': 0.35, 'material.leafTranslucency01': 0.25,   // glossy fig leaves
    'wood.disusedPipesPerYear': 0.22,
    'seed': 67329, 'growth.yearsToMaturity': 30, 'growth.foliageSeasons': 2, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.18, 'orderCount': 5, 'orders[0].acrotony01': 0.56, 'wood.pipeModelExponent': 2.25,
    'wood.buttressFlangeCount': 7, 'wood.buttressReachRatio': 0.65, 'roots.aerialRootDensity': 0.88, 'orders[0].shadeTolerance01': 0.52,
    'orders[0].tropism.gravitropism': -0.16, 'orders[0].tropism.selfWeightSag': 0.34, 'orders[0].tropism.phototropism': 0.45, 'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.62,
    'orders[0].leaf.leafDensity': 1.15, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.28, 'orders[0].lengthM': 9.5, 'orders[0].radiusScaleM': 0.46,
    'orders[0].insertionAngleDeg': 64, 'orders[0].bifurcationProb01': 0.1976,
    // Real leaf size (16 cm), ~10k leaves: five orders, short twig internodes, spurs
    'orders[0].leaf.sizeM': 0.16, 'maxAxes': 6000, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.35, 'orders[0].shortShoots.leafCount': 5,
    // Near-horizontal limbs spreading far, prop roots dropping from far out along them
    'roots.aerialRootSpread01': 1,
    'orders[1].budBreakProb01': 0.3, 'orders[1].lengthRatio': 0.95, 'orders[1].tropism.gravitropism': -0.04, 'orders[1].insertionAngleDeg': 78,
    'orders[2].internodeLengthM': 0.1,
    'orders[3].internodeLengthM': 0.06, 'orders[3].lengthRatio': 0.5,
    'orders[4].internodeLengthM': 0.04, 'orders[4].lengthRatio': 0.45,
    'view.distanceM': 23.5, 'view.targetHeightM': 6.0,
  }),
  bamboo: fromPaths({
    'habit.clusterMaxSizeRatio': 0.06,   // twig clusters where they pay
    'material.woodRoughness01': 0.35, 'material.leafTranslucency01': 0.45,   // glossy culms
    'seed': 11842, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 0.94, 'orderCount': 3, 'wood.pipeModel': 'Tips',
    'habit.basalStemCount': 9, 'habit.basalCrownRadiusM': 0.6, 'habit.basalSpreadAngleDeg': 14, 'orders[0].acrotony01': 0.52, 'wood.pipeModelExponent': 2.15,   // culms lean out from the clump
    'orders[0].stemChlorophyll01': 0.75, 'wood.greenStemColor': rgb('#8c9e3a'), 'wood.barkColor': rgb('#b39a52'),   // yellow-green culms, golden with age
    'orders[0].tropism.gravitropism': -0.78, 'orders[0].tropism.selfWeightSag': 0.30, 'orders[0].tropism.phototropism': 0.30, 'orders[0].leaf.laminaAspect': 0.15, 'orders[0].leaf.bladeArch': 0.45,
    'orders[0].leaf.leafDensity': 1.20, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.22, 'orders[0].lengthM': 5.6, 'orders[0].radiusScaleM': 0.056,
    'orders[0].insertionAngleDeg': 44, 'orders[0].bifurcationProb01': 0.019,
    // Culms stand straight (no space competition) and bare below 25%; each node above
    // breaks into a fan of five branches (branchComplement), whose fine branchlets carry
    // pairs of real-size leaves (13 cm, ~6k) toward their tips
    'orders[0].leaf.sizeM': 0.13, 'maxAxes': 6000,
    'orders[0].leaf.sheathColor': rgb('#c2ad78'),   // culm sheaths on the lower nodes
    'orders[0].internodeLengthM': 0.3, 'orders[0].shootsPerBud': 5, 'orders[0].shootsPerBudSpreadDeg': 80, 'orders[0].budBreakProb01': 0.95, 'orders[0].branchingStart01': 0.25, 'orders[0].spaceCompetition': 0, 'orders[0].leaf.nodeSheathRatio': 0.35, 'orders[0].leaf.nodeSheathExtent01': 0.45,
    'orders[1].internodeLengthM': 0.06, 'orders[1].lengthRatio': 0.2, 'orders[1].leaf.leavesPerCluster': 1, 'orders[1].tipRadiusRatio': 0.06, 'orders[1].budBreakProb01': 0.5, 'orders[1].tropism.gravitropism': -0.2, 'orders[1].spaceCompetition': 0.75,
    // leaves in two ranks along the branchlet, hanging from their stalks (no tufts)
    'orders[2].internodeLengthM': 0.035, 'orders[2].lengthRatio': 0.6, 'orders[2].leaf.foliageStart01': 0.3, 'orders[2].leaf.leavesPerCluster': 1, 'orders[2].leaf.droopDeg': 55, 'orders[2].tipRadiusRatio': 0.03,
    'view.distanceM': 9.8, 'view.targetHeightM': 2.9,
  }),
  lotus: fromPaths({
    'roots.vigorInWaterCulture01': 1,   // an aquatic
    'flower.variantCount': 3, 'flower.petalJitter01': 0.2,
    'flower.petalLengthM': 0.1452,
    'material.leafGlaucousness01': 0.5, 'material.leafRoughness01': 0.7, 'material.leafTranslucency01': 0.2, 'material.reproductiveRoughness01': 0.6, 'material.reproductiveTranslucency01': 0.4,   // water-repellent leaves look matte
    'fruit.densityKgPerM3': 250,   // a spongy seed head
    // Emergent (buoyancy 0): round peltate blades, shallow bowls held above the water
    'seed': 93215, 'habit.meristemLayout': 'BasalRosette', 'environment.waterSurfaceHeightM': 1.05, 'orders[0].buoyancy': 0.0,
    'environment.fluidCurrent01': 0.12, 'habit.basalCrownRadiusM': 0.26, 'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.petioleInsertion01': 0.50,
    'orders[0].leaf.petioleLengthRatio': 0.6, 'orders[0].leaf.laminaAspect': 1.0, 'orders[0].leaf.laminaCamber': 0.5, 'orders[0].leaf.marginRuffle01': 0.16, 'orders[0].leaf.padSinusDeg': 0,   // entire, bowl-shaped pads
    'orders[0].leaf.leafDensity': 0.50, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.38, 'orders[0].leaf.normalUpBias01': 0.55, 'orders[0].leaf.sizeM': 1.48,
    'inflorescence.layout': 'Solitary', 'growth.bloomTimeYears': 0.38, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.5, 'inflorescence.peduncleGravitropism': -0.95,
    'flower.petalCount': 8, 'flower.corollaWhorlCount': 3, 'flower.petalColor': rgb('#f9a8d4'), 'fruit.radiusM': 0.045,
    'flower.corollaCup': 0.8, 'fruit.gravitropism': -0.6, 'flower.petalApexRoundness01': 0.6, 'rosette.floatingLeaves01': 0.3,   // a cupped bloom facing up; some pads float
    'view.distanceM': 3.5, 'view.targetHeightM': 0.95,
  }),
  orchid: fromPaths({
    // an epiphyte, shown as it grows: its roots in humid air; potting soil smothers them
    'environment.rootMedium': 'Mist', 'roots.vigorInSoil01': 0.4, 'roots.vigorInMist01': 1, 'roots.vigorInWaterCulture01': 0.3, 'roots.vigorBareRooted01': 0.7,
    'flower.variantCount': 2, 'flower.petalJitter01': 0.12, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'fruit.setFraction01': 0.1,   // rarely pollinated: a capsule now and then
    'material.leafCuticleGloss01': 0.35, 'material.leafRoughness01': 0.35, 'material.leafTranslucency01': 0.15, 'material.reproductiveRoughness01': 0.55, 'material.reproductiveTranslucency01': 0.45,   // thick waxy leaves
    'fruit.densityKgPerM3': 500,   // capsules
    'seed': 70419, 'habit.meristemLayout': 'BasalRosette', 'environment.substrateTiltDeg': 42, 'habit.basalCrownRadiusM': 0.03,
    'roots.aerialRootDensity': 0.72, 'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.20, 'orders[0].leaf.complexity': 'Simple',
    'orders[0].leaf.laminaAspect': 0.5, 'orders[0].leaf.laminaPeakPos01': 0.52, 'orders[0].leaf.laminaThicknessM': 0.014, 'orders[0].leaf.bladeArch': 0.35, 'orders[0].divergenceAngleDeg': 180,   // broad leaves in two ranks
    'orders[0].leaf.variegation01': 0.26, 'orders[0].leaf.abaxialColor': rgb('#5d8a5a'), 'orders[0].leaf.leafDensity': 0.34, 'orders[0].leaf.abscission01': 0.0,
    'environment.season01': 0.95, 'orders[0].leaf.sizeM': 0.28, 'inflorescence.layout': 'Raceme', 'growth.bloomTimeYears': 0.92, 'growth.floweringTimeYears': 0.25, 'growth.ripeTimeYears': 1.3,
    'inflorescence.peduncleLengthM': 0.68, 'inflorescence.peduncleGravitropism': 0.55, 'inflorescence.tierCount': 3, 'flower.symmetry': 'Zygomorphic', 'fruit.gravitropism': 0.1,   // an arching spike, flowers facing out
    'flower.petalCount': 5, 'flower.corollaFusion01': 0, 'flower.petalApexRoundness01': 1, 'inflorescence.spatheWrap01': 0.25, 'flower.petalColor': rgb('#e879f9'),
    'flower.labellumRatio': 0.6, 'flower.labellumColor': rgb('#b0185e'),   // a small cupped lip, darker than the petals
    'fruit.radiusM': 0.009, 'fruit.elongation': 3.5, 'view.distanceM': 1.5, 'view.targetHeightM': 0.36,   // capsules 6 x 1.8 cm
    'flower.petalLengthM': 0.055,   // flowers about 6 x 9 cm
  }),
  monstera: fromPaths({
    'roots.vigorInMist01': 1, 'roots.vigorInWaterCulture01': 0.9, 'roots.vigorBareRooted01': 0.2,   // a hemiepiphyte: its aerial roots take to water and humid air
    'material.leafCuticleGloss01': 0.45, 'material.leafRoughness01': 0.35, 'material.leafTranslucency01': 0.25,   // glossy leaves
    // Hemiepiphytic climber on a moss pole: one thick stem clinging by aerial roots,
    // huge heart-shaped leaves on long petioles, split from the margin and holed
    'seed': 31207, 'growth.yearsToMaturity': 4, 'growth.foliageSeasons': 3, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 0.95, 'orderCount': 1,
    'environment.support.kind': 'Stake', 'environment.support.offsetM': 0.06, 'environment.support.heightM': 1.8, 'environment.support.postRadiusM': 0.03, 'environment.support.color': rgb('#5e5434'), 'orders[0].climbing.contactGapM': 0.005,   // a moss pole
    'orders[0].climbing.mode': 'AdventitiousCling', 'orders[0].climbing.thigmotropism': 2.0, 'orders[0].tropism.gravitropism': -0.6, 'orders[0].tropism.selfWeightSag': 0.1, 'orders[0].tropism.phototropism': 0.4,
    'orders[0].lengthM': 1.7, 'orders[0].radiusScaleM': 0.025, 'orders[0].stemChlorophyll01': 0.9, 'orders[0].internodeLengthM': 0.16, 'orders[0].phyllotaxis': 'Distichous',
    'roots.aerialRootDensity': 2.5, 'wood.disusedPipesPerYear': 0, 'orders[0].tipRadiusRatio': 0.6,   // a root from most nodes (x 0.28 a node)
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 0.7, 'orders[0].leaf.laminaAspect': 0.85, 'orders[0].leaf.laminaPeakPos01': 0.42, 'orders[0].leaf.laminaBaseRoundness01': 0.9, 'orders[0].leaf.laminaApexRoundness01': 0.4,
    'orders[0].leaf.petioleLengthRatio': 0.45, 'orders[0].leaf.tearCount': 7, 'orders[0].leaf.tearDepth01': 0.6, 'orders[0].leaf.tearDroop01': 0.12, 'orders[0].leaf.holeCount': 5, 'orders[0].leaf.holeSize01': 0.7, 'orders[0].leaf.holePos01': 0.25,
    'orders[0].leaf.tearGap01': 0.2, 'orders[0].leaf.laminaBendDeg': 65, 'orders[0].leaf.petioleThicknessRatio': 0.025, 'orders[0].leaf.angleJitterDeg': 15, 'orders[0].leaf.sizeAtTipRatio': 1.6,   // stalks rise, blades hang from them; splits open
    'orders[0].leaf.bladeArch': 0.3, 'orders[0].leaf.droopDeg': 0, 'orders[0].leaf.leafDensity': 0.9, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.abscission01': 0.05, 'environment.season01': 0.4,
    'orders[0].leaf.springColor': rgb('#3f8a3a'), 'orders[0].leaf.summerColor': rgb('#1f5a26'), 'inflorescence.layout': 'None',
    'view.distanceM': 3.2, 'view.targetHeightM': 0.95,
  }),
  birch: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.1,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.35,
    'wood.woodAreaPerLeafArea': 0.00009, 'wood.pipeModelExponent': 2.4,   // a 40-year silver birch: 20 m, narrow crown 12 m, trunk 34 cm
    'material.woodRoughness01': 0.6, 'material.leafTranslucency01': 0.45,   // smooth papery bark
    // Silver birch: a slender white trunk, a narrow open crown, fine twigs hanging
    // from the outer limbs; small toothed triangular leaves
    'growth.leafOutTimeYears': 0.09,   // birch early
    'wood.disusedPipesPerYear': 0.01, 'growth.juvenileFoliage01': 0.4,
    'seed': 52811, 'growth.yearsToMaturity': 40, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 0.7, 'orderCount': 5, 'maxAxes': 8000,
    'orders[0].acrotony01': 0.5, 'orders[0].shadeTolerance01': 0.4, 'orders[0].tropism.gravitropism': -0.3, 'orders[0].tropism.selfWeightSag': 0.4, 'orders[0].tropism.phototropism': 0.35, 'orders[0].lengthM': 17.5, 'orders[0].radiusScaleM': 0.2, 'orders[0].insertionAngleDeg': 50,
    'wood.barkColor': rgb('#ddd8cf'), 'orders[0].leaf.sizeM': 0.05, 'orders[0].leaf.laminaAspect': 0.75, 'orders[0].leaf.laminaPeakPos01': 0.3, 'orders[0].leaf.laminaApexRoundness01': 0, 'orders[0].leaf.marginSerration01': 0.25, 'orders[0].leaf.marginToothCount': 16,
    'orders[0].leaf.petioleLengthRatio': 0.25, 'orders[0].leaf.leafDensity': 1.3, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.4, 'orders[0].shortShoots.leafCount': 2,
    'orders[0].leaf.springColor': rgb('#7cae3c'), 'orders[0].leaf.summerColor': rgb('#4f8a2e'), 'inflorescence.layout': 'None',
    'orders[0].branchingStart01': 0.35, 'orders[0].budBreakProb01': 0.75, 'orders[0].internodeLengthM': 0.3,
    'orders[1].internodeLengthM': 0.13, 'orders[1].budBreakProb01': 0.45, 'orders[1].lengthRatio': 0.24, 'orders[1].insertionAngleDeg': 40, 'orders[1].tropism.gravitropism': -0.8, 'orders[1].tropism.selfWeightSag': 0.25,
    // limbs short and ascending: a narrow crown
    'orders[2].internodeLengthM': 0.07, 'orders[2].budBreakProb01': 0.35, 'orders[2].lengthRatio': 0.75,
    'orders[3].internodeLengthM': 0.04, 'orders[3].budBreakProb01': 0.4, 'orders[3].tropism.gravitropism': 1.5, 'orders[3].tropism.autotropism01': 0, 'orders[3].lengthRatio': 0.9,
    // twigs hang
    'orders[4].internodeLengthM': 0.025, 'orders[4].tropism.gravitropism': 2, 'orders[4].tropism.autotropism01': 0, 'orders[4].tropism.phototropism': 0,
    'view.distanceM': 22.6, 'view.targetHeightM': 8.7,
  }),
  pine: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.06,   // twig clusters where they pay
    'fruit.variantCount': 3, 'fruit.asymmetry01': 0.25,
    'wood.woodAreaPerLeafArea': 0.00009,   // a 60-year Scots pine: 20 m, trunk 35 cm
    'flower.petalLengthM': 0.0495,
    'material.woodRoughness01': 0.9, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.1, 'material.leafTwoSided': false, 'material.reproductiveRoughness01': 0.85, 'material.reproductiveTranslucency01': 0,   // needles are closed solids; woody cones
    'fruit.densityKgPerM3': 800,   // green cones, two years ripening
    // Scots pine: an open, irregular, rounded crown high on a long bare trunk (lower
    // limbs shed in shade); needles in pairs, in tufts on the last years' shoots, which turn up
    'orders[0].leaf.abscission01': 0.0,   // evergreen: needles kept
    'wood.disusedPipesPerYear': 0.02, 'orders[0].tipRadiusRatio': 0.005, 'growth.juvenileFoliage01': 0.4,
    // (needles from a shoot's base: foliageSeasons already bares the older wood, and a
    // young pine's short shoots never reached a mature-length foliageStart)
    'seed': 64093, 'growth.yearsToMaturity': 60, 'growth.foliageSeasons': 4, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Whorled', 'orders[0].apicalDominance01': 0.6, 'orderCount': 4,
    'orders[0].acrotony01': 0.8, 'orders[0].shadeTolerance01': 0.25, 'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.3, 'orders[0].tropism.phototropism': 0.5, 'orders[0].lengthM': 16.5, 'orders[0].radiusScaleM': 0.3, 'orders[0].insertionAngleDeg': 70,
    'wood.barkColor': rgb('#8a5a3a'), 'orders[0].leaf.complexity': 'Needle', 'orders[0].leaf.sizeM': 0.07, 'orders[0].leaf.laminaAspect': 0.04, 'orders[0].needles.perM': 3000, 'orders[0].needles.angleDeg': 40, 'orders[0].needles.perFascicle': 2,
    'orders[0].leaf.leafDensity': 1.6, 'orders[0].leaf.springColor': rgb('#4a7a4a'), 'orders[0].leaf.summerColor': rgb('#36603e'), 'orders[0].leaf.clumpingIndex01': 0.5, 'maxAxes': 20000, 'orders[0].branchingStart01': 0.55,
    'orders[0].internodeLengthM': 0.6, 'orders[0].whorlCount': 4, 'orders[0].budBreakProb01': 0.8, 'orders[0].lengthRatio': 0.32,
    // stiff, short shoots: the long thin ones looped round under gravitropism and sag
    'orders[1].internodeLengthM': 0.25, 'orders[1].budBreakProb01': 0.6, 'orders[1].nodeDeflectionDeg': 12, 'orders[1].lengthRatio': 0.5, 'orders[1].tropism.gravitropism': -0.15, 'orders[1].tropism.bendLimit': 0.18, 'orders[1].leaf.bearsLeaves': 'Yes', 'orders[1].leaf.foliageStart01': 0,
    'orders[2].internodeLengthM': 0.1, 'orders[2].budBreakProb01': 0.55, 'orders[2].lengthRatio': 0.3, 'orders[2].tropism.gravitropism': -0.25, 'orders[2].tropism.selfWeightSag': 0.05, 'orders[2].tropism.bendLimit': 0.15, 'orders[2].leaf.bearsLeaves': 'Yes', 'orders[2].leaf.foliageStart01': 0,
    'orders[3].internodeLengthM': 0.05, 'orders[3].lengthRatio': 0.45, 'orders[3].tropism.gravitropism': -0.3, 'orders[3].tropism.selfWeightSag': 0.05, 'orders[3].tropism.bendLimit': 0.15, 'orders[3].leaf.bearsLeaves': 'Yes', 'orders[3].leaf.foliageStart01': 0,
    'inflorescence.layout': 'Strobilus', 'inflorescence.maxCount': 200, 'inflorescence.heightBias': 1, 'environment.season01': 0.5, 'growth.bloomTimeYears': 0.2, 'growth.ripeTimeYears': 1.55, 'fruit.aggregation': 'PackedDrupelets',
    'fruit.radiusM': 0.014, 'fruit.elongation': 1.8, 'fruit.distalTaper01': 0.4, 'fruit.gravitropism': 0.7, 'fruit.immatureColor': rgb('#5a6a3a'), 'fruit.matureColor': rgb('#7a5a3a'),
    'view.distanceM': 25.8, 'view.targetHeightM': 10.3,
  }),
  apple: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'flower.petalJitter01': 0.3, 'fruit.variantCount': 4, 'fruit.asymmetry01': 0.45,
    'inflorescence.flowersPerApex': 5, 'fruit.setFraction01': 0.15,   // clusters of five blossoms, about one in seven sets fruit
    'flower.petalLengthM': 0.022,   // blossom about 3.5 cm
    'material.reproductiveCuticleGloss01': 0.6, 'material.leafRoughness01': 0.6, 'material.leafTranslucency01': 0.35, 'material.reproductiveRoughness01': 0.35, 'material.reproductiveTranslucency01': 0.15,   // waxy apples
    'fruit.densityKgPerM3': 800,   // apples float
    // Apple: a short clear trunk under a rounded spreading crown (branching as the oak's,
    // sagging more), round red pomes at the ends of the outer shoots
    'growth.leafOutTimeYears': 0.1,   // apple: flowers as its leaves unfold
    'growth.leafAutumnTimeYears': 0.6,   // still green at harvest
    'wood.disusedPipesPerYear': 0.1,
    'seed': 27719, 'growth.yearsToMaturity': 20, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.3, 'orderCount': 5, 'maxAxes': 6000,
    'orders[0].acrotony01': 0.35, 'orders[0].shadeTolerance01': 0.6, 'orders[0].tropism.gravitropism': -0.15, 'orders[0].tropism.selfWeightSag': 0.6, 'orders[0].tropism.phototropism': 0.4, 'orders[0].lengthM': 2.6, 'orders[0].radiusScaleM': 0.15, 'orders[0].insertionAngleDeg': 68,
    'wood.barkColor': rgb('#6a5848'), 'orders[0].leaf.sizeM': 0.08, 'orders[0].leaf.laminaAspect': 0.6, 'orders[0].leaf.laminaPeakPos01': 0.45, 'orders[0].leaf.marginSerration01': 0.12, 'orders[0].leaf.marginToothCount': 18,
    'orders[0].leaf.petioleLengthRatio': 0.25, 'orders[0].leaf.leafDensity': 1.3, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.6, 'orders[0].shortShoots.leafCount': 6, 'orders[0].leaf.clumpingIndex01': 0.7,
    'orders[0].branchingStart01': 0.3,
    'orders[1].budBreakProb01': 0.4, 'orders[1].lengthRatio': 0.85, 'orders[1].nodeDeflectionDeg': 14, 'orders[1].branchingStart01': 0.1,
    'orders[2].internodeLengthM': 0.08, 'orders[2].nodeDeflectionDeg': 12, 'orders[2].budBreakProb01': 0.35,
    'orders[3].internodeLengthM': 0.04, 'orders[3].lengthRatio': 0.5, 'orders[3].budBreakProb01': 0.5,
    'orders[4].internodeLengthM': 0.025, 'orders[4].lengthRatio': 0.45,
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Terminal', 'inflorescence.apexFlowerProb01': 0.5, 'inflorescence.maxCount': 3000, 'environment.season01': 0.5, 'growth.bloomTimeYears': 0.13, 'growth.floweringTimeYears': 0.05, 'growth.ripeTimeYears': 0.55, 'inflorescence.peduncleLengthM': 0.04, 'inflorescence.peduncleGravitropism': 0.9,
    'fruit.radiusM': 0.037, 'fruit.elongation': 1.0, 'fruit.polarIndent01': 0.12, 'fruit.gravitropism': 0.9, 'fruit.immatureColor': rgb('#8fb33a'), 'fruit.matureColor': rgb('#c8282a'),
    'view.distanceM': 8, 'view.targetHeightM': 2.4,
  }),
  rose: fromPaths({
    'habit.clusterMaxSizeRatio': 0.15,   // twig clusters where they pay
    'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'flower.petalJitter01': 0.25, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'fruit.setFraction01': 0.7,   // most flowers set hips
    'material.leafRoughness01': 0.4, 'material.leafTranslucency01': 0.35, 'material.reproductiveTranslucency01': 0.35,
    'fruit.densityKgPerM3': 900,   // hips
    // Dog rose: many thin canes arching out from the base, pinnate leaves of toothed
    // leaflets, single pink five-petalled flowers, red hips later
    'growth.leafOutTimeYears': 0.08,
    'wood.disusedPipesPerYear': 0.1, 'orders[0].tipRadiusRatio': 0.08,
    'seed': 41532, 'growth.yearsToMaturity': 5, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.35, 'habit.basalStemCount': 14, 'habit.basalCrownRadiusM': 0.2,
    'habit.basalSpreadAngleDeg': 30, 'orders[0].acrotony01': 0.3, 'orders[0].shadeTolerance01': 0.6, 'orders[0].tropism.gravitropism': 0.3, 'orders[0].tropism.selfWeightSag': 0.9, 'orders[0].tropism.phototropism': 0.3, 'orders[0].lengthM': 2.0, 'orders[0].radiusScaleM': 0.012,
    'orderCount': 3, 'maxAxes': 3000, 'orders[0].insertionAngleDeg': 50, 'orders[0].stemChlorophyll01': 0.5,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 2, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.3, 'orders[0].leaf.sizeM': 0.12, 'orders[0].leaf.laminaAspect': 1.2, 'orders[0].leaf.marginSerration01': 0.2, 'orders[0].leaf.petioleLengthRatio': 0.15,   // leaflets broader than life, for a full leaf
    'orders[0].leaf.leafDensity': 1.6, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 4,   // old canes leaf from short shoots
    'orders[1].internodeLengthM': 0.06, 'orders[1].budBreakProb01': 0.7, 'orders[1].lengthRatio': 0.35, 'orders[1].tropism.gravitropism': -0.2,
    'orders[2].internodeLengthM': 0.04, 'orders[2].lengthRatio': 0.5,
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Terminal', 'inflorescence.apexFlowerProb01': 0.8, 'inflorescence.maxCount': 320, 'environment.season01': 0.3, 'growth.bloomTimeYears': 0.27, 'growth.floweringTimeYears': 0.06, 'growth.ripeTimeYears': 0.6,
    'flower.petalCount': 5, 'flower.petalLengthM': 0.03, 'flower.corollaWhorlCount': 1, 'flower.corollaFusion01': 0.05, 'flower.petalColor': rgb('#f6a8c4'), 'flower.centerColor': rgb('#f2d04b'),
    'fruit.radiusM': 0.012, 'fruit.immatureColor': rgb('#4f8a2e'), 'fruit.matureColor': rgb('#d1301f'),
    'orders[0].armature.pricklesPerM': 30, 'orders[0].armature.prickleLengthM': 0.007, 'orders[0].armature.prickleAngleDeg': 120, 'orders[0].armature.color': rgb('#a5523a'),   // hooked prickles on the canes
    'view.distanceM': 5, 'view.targetHeightM': 0.9,
  }),
  tomato: fromPaths({
    'growth.shootDieDownTimeYears': 0.7,   // herbaceous: the shoots die with the season
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'flower.petalJitter01': 0.4, 'fruit.variantCount': 4, 'fruit.asymmetry01': 0.5,
    'fruit.setFraction01': 0.7,   // trusses of 8 flowers, most set
    'flower.petalLengthM': 0.012,   // flowers about 2 cm
    'material.leafPubescence01': 0.45, 'material.reproductiveCuticleGloss01': 0.7, 'material.leafRoughness01': 0.75, 'material.reproductiveRoughness01': 0.25, 'material.reproductiveTranslucency01': 0.15,   // hairy leaves, glossy fruit
    'fruit.densityKgPerM3': 1000,
    // Tomato: a sprawling herb tied to a stake, compound leaves, trusses of yellow
    // flowers and red round fruit
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.0001, 'orders[0].tipRadiusRatio': 0.15,
    'seed': 66120, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.7, 'orderCount': 3, 'maxAxes': 1500, 'orders[0].stemChlorophyll01': 0.9,
    'orders[0].forkShootCount': 1, 'orders[0].forkContinuesAxis': true, 'orders[0].bifurcationProb01': 1, 'orders[0].forkAngleDeg': 5,   // one bud carries the stem on past each truss, tied like it
    'environment.support.kind': 'Stake', 'environment.support.offsetM': 0.05, 'environment.support.heightM': 1.9, 'environment.support.postRadiusM': 0.012, 'orders[0].climbing.mode': 'Tied', 'orders[0].climbing.thigmotropism': 1.2, 'orders[0].climbing.contactGapM': 0.01,
    'orders[0].tropism.gravitropism': -0.3, 'orders[0].tropism.selfWeightSag': 0.5, 'orders[0].tropism.phototropism': 0.4, 'orders[0].lengthM': 1.4, 'orders[0].radiusScaleM': 0.012, 'orders[0].insertionAngleDeg': 55, 'orders[0].internodeLengthM': 0.08,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 3, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.sizeM': 0.28, 'orders[0].leaf.laminaAspect': 1.0, 'orders[0].leaf.marginLobeCount': 2, 'orders[0].leaf.marginLobeDepth01': 0.3,   // leaflets broader than life, for a full leaf
    'orders[0].leaf.petioleLengthRatio': 0.15, 'orders[0].leaf.leafDensity': 1.0, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.droopDeg': 30,
    'orders[1].budBreakProb01': 0.3, 'orders[1].lengthRatio': 0.32, 'orders[1].climbing.thigmotropism': 0,
    'inflorescence.layout': 'Raceme', 'inflorescence.position': 'Axillary', 'inflorescence.maxCount': 8, 'inflorescence.tierCount': 4, 'environment.season01': 0.42, 'growth.bloomTimeYears': 0.27, 'growth.floweringTimeYears': 0.05, 'growth.ripeTimeYears': 0.45, 'inflorescence.peduncleLengthM': 0.08, 'inflorescence.peduncleGravitropism': 0.6,
    'flower.petalColor': rgb('#f2d23a'), 'fruit.radiusM': 0.028, 'fruit.elongation': 1.0, 'fruit.peakPos01': 0.5, 'fruit.distalTaper01': 0, 'fruit.polarIndent01': 0.03, 'fruit.gravitropism': 0.9,
    'fruit.immatureColor': rgb('#5f9a3a'), 'fruit.matureColor': rgb('#d8261e'),
    'view.distanceM': 3, 'view.targetHeightM': 0.8,
  }),
  potato: fromPaths({
    'growth.shootDieDownTimeYears': 0.7,   // herbaceous: the shoots die with the season
    'roots.vigorInWaterCulture01': 0.6, 'roots.vigorInMist01': 1, 'roots.vigorBareRooted01': 0.15,   // grown in aeroponics; its tubers do poorly under water; bare, it sprouts on the seed tuber's reserves, then withers
    'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'flower.petalJitter01': 0.2, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.2,
    'fruit.setFraction01': 0.25,   // cymes of nine flowers, few set berries
    'flower.petalLengthM': 0.017,   // a rotate corolla about 3 cm across (drawn 0.82 x in a cyme)
    'material.leafPubescence01': 0.3, 'material.leafRoughness01': 0.7, 'material.leafTranslucency01': 0.35,   // dull, sparsely hairy leaves
    'fruit.densityKgPerM3': 1000,
    // Potato (Solanum tuberosum): a clump of leafy herbaceous stems about 75 cm tall from one seed
    // tuber, each ending in a cyme of white flowers and carried on by the bud below it;
    // odd-pinnate leaves of four pairs of ovate leaflets; green berries; fibrous roots
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.0001, 'orders[0].tipRadiusRatio': 0.14, 'wood.rootFlareRatio': 1,   // one season, stems about 1.3 cm at the base, no flare
    'wood.barkColor': rgb('#b3ab7c'),   // pale stem bases and roots
    'seed': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.55, 'orderCount': 3, 'maxAxes': 600, 'orders[0].stemChlorophyll01': 0.9,
    'habit.basalStemCount': 5, 'habit.basalCrownRadiusM': 0.05, 'habit.basalSpreadAngleDeg': 24,   // the main stems, one from each sprouted eye
    'orders[0].acrotony01': 0.3, 'orders[0].shadeTolerance01': 0.6, 'orders[0].tropism.gravitropism': -0.45, 'orders[0].tropism.selfWeightSag': 0.45, 'orders[0].tropism.phototropism': 0.4,
    'orders[0].lengthM': 0.45, 'orders[0].radiusScaleM': 0.012, 'orders[0].insertionAngleDeg': 42, 'orders[0].internodeLengthM': 0.04, 'orders[0].nodeDeflectionDeg': 6, 'orders[0].bifurcationProb01': 0.15, 'orders[0].forkLengthRatioMin': 0.4, 'orders[0].forkLengthRatioMax': 0.55,
    'wood.nodalRingBulgeRatio': 0.06,   // nodes a little swollen
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 4, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.3, 'orders[0].leaf.sizeM': 0.19, 'orders[0].leaf.laminaAspect': 0.62, 'orders[0].leaf.interjectedLeafletRatio': 0.25,   // a 25 cm leaf, small interjected leaflets between the pairs
    'orders[0].leaf.laminaPeakPos01': 0.38, 'orders[0].leaf.laminaBaseRoundness01': 0.7, 'orders[0].leaf.laminaApexRoundness01': 0.15, 'orders[0].leaf.marginRuffle01': 0.08, 'orders[0].leaf.pinnaAngleDeg': 66, 'orders[0].leaf.pinnaApexSweepDeg': 12,
    'orders[0].leaf.petioleLengthRatio': 0.2, 'orders[0].leaf.rachisRadiusRatio': 0.006, 'orders[0].leaf.leafDensity': 1.4, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.droopDeg': 15, 'orders[0].leaf.sizeAtTipRatio': 0.7,
    'orders[0].leaf.springColor': rgb('#4f9a3a'), 'orders[0].leaf.summerColor': rgb('#2f6e2c'), 'orders[0].leaf.autumnColor': rgb('#b89a3a'), 'orders[0].leaf.abaxialColor': rgb('#5f8a54'),   // the haulm yellows as it dies down
    'orders[1].budBreakProb01': 0.45, 'orders[1].lengthRatio': 0.4, 'orders[1].internodeLengthM': 0.04,
    'orders[2].lengthRatio': 0.5, 'orders[2].internodeLengthM': 0.035,
    'roots.lateralRootCount': 10, 'roots.lateralRootLengthM': 0.4, 'roots.lateralRootDipDeg': 35,   // adventitious roots from the stem bases
    'habit.subterraneanOrgan': 'StolonTubers', 'tubers.count': 10, 'tubers.stolonLengthM': 0.2, 'tubers.depthM': 0.1, 'tubers.lengthM': 0.09, 'tubers.elongation': 1.3, 'tubers.skinColor': rgb('#c9a86a'), 'roots.velamenColor': rgb('#e8e0c8'),   // oval tan tubers on white stolons, drawn full size though the plant is in flower
    'inflorescence.layout': 'Umbel', 'inflorescence.position': 'Terminal', 'inflorescence.apexFlowerProb01': 0.8, 'inflorescence.maxCount': 10, 'inflorescence.unitsPerTier': 3, 'inflorescence.flowersPerCluster': 3,   // a forked cyme of nine flowers
    'inflorescence.peduncleLengthM': 0.09, 'inflorescence.peduncleGravitropism': -0.3, 'environment.season01': 0.36, 'growth.bloomTimeYears': 0.36, 'growth.floweringTimeYears': 0.08, 'growth.phenologySpread01': 0.15, 'growth.ripeTimeYears': 0.52,
    'flower.petalCount': 5, 'flower.corollaFusion01': 0.1, 'flower.petalApexRoundness01': 0.2, 'flower.petalColor': rgb('#f4f1f6'), 'flower.centerColor': rgb('#f0c020'),   // yellow anthers
    'fruit.radiusM': 0.012, 'fruit.elongation': 1.0, 'fruit.peakPos01': 0.5, 'fruit.distalTaper01': 0, 'fruit.gravitropism': 0.9, 'fruit.immatureColor': rgb('#4f8a34'), 'fruit.matureColor': rgb('#8a9a48'),   // berries stay green, yellowing a little
    'view.distanceM': 2, 'view.targetHeightM': 0.25,
  }),
  bean: fromPaths({
    'growth.shootDieDownTimeYears': 0.7,   // herbaceous: the shoots die with the season
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'orders[0].leaf.outlineJitter01': 0.25, 'flower.variantCount': 3, 'flower.petalJitter01': 0.3, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.3,
    'fruit.setFraction01': 0.35,   // racemes of 16 flowers, about a third set pods
    'flower.petalLengthM': 0.016,   // flowers about 2 cm
    'material.leafRoughness01': 0.65,
    'fruit.densityKgPerM3': 650,   // pods with seeds
    // Runner bean: an annual twining vine winding up a pole, leaves of three broad
    // leaflets, red flowers on racemes, long green pods
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.00006, 'orders[0].tipRadiusRatio': 0.3,
    'seed': 13579, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 0.9, 'orderCount': 2, 'maxAxes': 400, 'orders[0].stemChlorophyll01': 0.9,
    'environment.support.kind': 'Stake', 'environment.support.offsetM': 0.03, 'environment.support.heightM': 2.2, 'environment.support.postRadiusM': 0.015, 'orders[0].climbing.mode': 'Twining', 'orders[0].climbing.thigmotropism': 4, 'orders[0].climbing.contactGapM': 0.001, 'orders[0].climbing.circumnutationRadiusM': 0.2, 'orders[0].climbing.selfSupportLengthM': 0.4,
    // fine steps and a helix's curvature: 12 cm steps drew the winding as chords off the pole
    'orders[0].segmentsPerM': 80, 'orders[0].tropism.bendLimit': 12, 'orders[0].tropism.gravitropism': -0.4, 'orders[0].tropism.selfWeightSag': 0.1, 'orders[0].tropism.phototropism': 0.2, 'orders[0].torsionDegPerM': 40, 'orders[0].lengthM': 2.6, 'orders[0].radiusScaleM': 0.004, 'orders[0].internodeLengthM': 0.12,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 1, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.42, 'orders[0].leaf.sizeM': 0.22, 'orders[0].leaf.laminaAspect': 1.4, 'orders[0].leaf.petioleLengthRatio': 0.35,   // trifoliate; leaflets broader than life, for a full leaf
    'orders[0].leaf.leafDensity': 1.0, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.droopDeg': 20,
    'orders[1].budBreakProb01': 0.15, 'orders[1].lengthRatio': 0.25,
    'inflorescence.layout': 'Raceme', 'inflorescence.position': 'Axillary', 'inflorescence.maxCount': 10, 'inflorescence.tierCount': 8, 'environment.season01': 0.4, 'growth.bloomTimeYears': 0.35, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.5, 'inflorescence.peduncleLengthM': 0.1, 'inflorescence.peduncleGravitropism': 0.6,
    'flower.petalColor': rgb('#d8322a'), 'fruit.radiusM': 0.009, 'fruit.elongation': 14, 'fruit.curvature01': 0.2, 'fruit.gravitropism': 0.95,
    'fruit.immatureColor': rgb('#5a9a32'), 'fruit.matureColor': rgb('#6a9a3a'),
    'view.distanceM': 3.6, 'view.targetHeightM': 1.2,
  }),
  ivy: fromPaths({
    'orders[0].leaf.outlineJitter01': 0.35,
    'material.leafCuticleGloss01': 0.5, 'material.leafRoughness01': 0.3, 'material.leafTranslucency01': 0.15,   // glossy leathery leaves
    // Ivy: stems clinging flat to a wall by adventitious roots, side shoots fanning out
    // across it, dark glossy evergreen leaves with three to five lobes in two ranks
    'orders[0].leaf.abscission01': 0.0,   // evergreen
    'wood.disusedPipesPerYear': 0.1, 'wood.woodAreaPerLeafArea': 0.00003,
    'seed': 82731, 'growth.yearsToMaturity': 8, 'growth.foliageSeasons': 6, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.6, 'orderCount': 3, 'maxAxes': 3000,
    'environment.support.kind': 'Wall', 'orders[0].climbing.mode': 'AdventitiousCling', 'orders[0].climbing.thigmotropism': 3, 'orders[0].tropism.bendLimit': 1.5, 'orders[0].climbing.contactGapM': 0.01,
    'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.1, 'orders[0].tropism.phototropism': 0.3, 'orders[0].lengthM': 2.8, 'orders[0].radiusScaleM': 0.02, 'orders[0].insertionAngleDeg': 60, 'habit.basalStemCount': 3, 'habit.basalCrownRadiusM': 0.04, 'environment.support.offsetM': 0.05,   // rooted at the wall's foot
    'orders[0].phyllotaxis': 'Distichous', 'orders[0].internodeLengthM': 0.04,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 0.13, 'orders[0].leaf.laminaAspect': 0.95, 'orders[0].leaf.laminaPeakPos01': 0.4, 'orders[0].leaf.laminaBaseRoundness01': 0.8, 'orders[0].leaf.marginLobeCount': 2, 'orders[0].leaf.marginLobeDepth01': 0.5, 'orders[0].leaf.laminaApexRoundness01': 0.5,
    'orders[0].leaf.petioleLengthRatio': 0.4, 'orders[0].leaf.leafDensity': 2, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.springColor': rgb('#2f6a30'), 'orders[0].leaf.summerColor': rgb('#1c4a22'),
    'orders[1].budBreakProb01': 0.4, 'orders[1].insertionAngleDeg': 75, 'orders[1].lengthRatio': 0.6,
    'orders[2].budBreakProb01': 0.3, 'orders[2].insertionAngleDeg': 70, 'orders[2].lengthRatio': 0.6,
    'inflorescence.layout': 'None',
    'view.distanceM': 5, 'view.targetHeightM': 1.6,
  }),
  sunflower: fromPaths({
    'growth.shootDieDownTimeYears': 0.7,   // herbaceous: the shoots die with the season
    'flower.petalLengthM': 0.07425,
    'material.leafPubescence01': 0.6, 'material.woodRoughness01': 0.8, 'material.leafRoughness01': 0.8, 'material.leafTranslucency01': 0.35, 'material.reproductiveRoughness01': 0.7,   // rough hairy leaves
    // Sunflower: one stout unbranched stem, big rough heart-shaped leaves, one large
    // head (a capitulum: a dark disc ringed with yellow rays) nodding at the top
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.00012, 'orders[0].tipRadiusRatio': 0.5,
    'seed': 90211, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 1.0, 'orderCount': 1, 'orders[0].stemChlorophyll01': 0.9, 'orders[0].phyllotaxis': 'Spiral',
    'orders[0].tropism.gravitropism': -0.9, 'orders[0].tropism.selfWeightSag': 0.05, 'orders[0].tropism.phototropism': 0.25, 'orders[0].lengthM': 2.2, 'orders[0].radiusScaleM': 0.02, 'orders[0].internodeLengthM': 0.12,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 0.42, 'orders[0].leaf.laminaAspect': 0.95, 'orders[0].leaf.laminaPeakPos01': 0.32, 'orders[0].leaf.laminaBaseRoundness01': 0.8, 'orders[0].leaf.marginSerration01': 0.12,
    'orders[0].leaf.petioleLengthRatio': 0.3, 'orders[0].leaf.leafDensity': 1.0, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.droopDeg': 55, 'orders[0].leaf.bladeArch': 0.6,   // big leaves hang from their stalks
    'inflorescence.layout': 'Capitulum', 'inflorescence.position': 'Terminal', 'inflorescence.apexFlowerProb01': 1, 'inflorescence.apexFlowerTiltDeg': 60, 'environment.season01': 0.43, 'growth.bloomTimeYears': 0.42, 'growth.floweringTimeYears': 0.08, 'growth.ripeTimeYears': 0.56, 'inflorescence.peduncleGravitropism': 0.5, 'flower.rayFloretCount': 30,
    'inflorescence.peduncleLengthM': 0.3,   // a bare neck curving over to the nodding head
    'flower.capitulumRadiusM': 0.11, 'flower.rayLengthRatio': 1.0, 'orders[0].leaf.sizeAtTipRatio': 0.45,
    'flower.discColor': rgb('#4a2e14'), 'flower.rayColor': rgb('#f5c01f'),
    'view.distanceM': 3.6, 'view.targetHeightM': 1.3,
  }),
  dahlia: fromPaths({
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.3, 'material.reproductiveRoughness01': 0.55, 'material.reproductiveTranslucency01': 0.35,
    // Dahlia 'Yellow Hammer': a dwarf bedding dahlia about 60 cm, from tubers, dark hollow stems
    // branching in opposite pairs, bronze-black pinnate leaves, single flowers of eight broad
    // flat bright yellow rays round a golden disc held just above the foliage
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.0001, 'orders[0].tipRadiusRatio': 0.4, 'orders[0].stemChlorophyll01': 0.3, 'wood.barkColor': rgb('#3e2228'), 'wood.greenStemColor': rgb('#3b3226'), 'inflorescence.stalkColor': rgb('#3e2f26'),
    'seed': 47120, 'growth.yearsToMaturity': 1, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Decussate', 'orders[0].apicalDominance01': 0.4,
    'habit.basalStemCount': 3, 'habit.basalCrownRadiusM': 0.05, 'habit.basalSpreadAngleDeg': 16, 'orderCount': 3, 'maxAxes': 400,
    'orders[0].tropism.gravitropism': -0.8, 'orders[0].tropism.selfWeightSag': 0.1, 'orders[0].tropism.phototropism': 0.25, 'orders[0].lengthM': 0.55, 'orders[0].radiusScaleM': 0.011, 'orders[0].internodeLengthM': 0.08,
    'orders[0].branchingStart01': 0.25, 'orders[0].insertionAngleDeg': 38,
    'orders[1].lengthRatio': 0.6, 'orders[1].internodeLengthM': 0.06, 'orders[1].tropism.gravitropism': -0.6, 'orders[1].budBreakProb01': 0.7,
    'orders[2].lengthRatio': 0.5, 'orders[2].internodeLengthM': 0.05,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 2, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.35, 'orders[0].leaf.sizeM': 0.14,
    'orders[0].leaf.laminaAspect': 1.2, 'orders[0].leaf.marginSerration01': 0.2, 'orders[0].leaf.petioleLengthRatio': 0.15, 'orders[0].leaf.leafDensity': 1.0, 'orders[0].leaf.leavesPerCluster': 1,   // leaflets broader than life, for a full leaf
    'orders[0].leaf.springColor': rgb('#3a2a24'), 'orders[0].leaf.summerColor': rgb('#2a2220'), 'orders[0].leaf.autumnColor': rgb('#33241f'), 'orders[0].leaf.abaxialColor': rgb('#4a2f34'),   // bronze-black all season, frost-killed not coloured
    'orders[0].leaf.sizeAtTipRatio': 0.5, 'orders[0].leaf.abscission01': 0.0,
    'inflorescence.layout': 'Capitulum', 'inflorescence.position': 'Terminal', 'inflorescence.apexFlowerProb01': 1, 'inflorescence.apexFlowerTiltDeg': 20, 'inflorescence.peduncleLengthM': 0.14, 'inflorescence.peduncleGravitropism': -0.4,
    'environment.season01': 0.55, 'growth.bloomTimeYears': 0.5, 'growth.floweringTimeYears': 0.3, 'growth.ripeTimeYears': 0.85,
    'flower.capitulumRadiusM': 0.015, 'flower.rayFloretCount': 8, 'flower.rayWhorlCount': 1, 'flower.rayLengthRatio': 2.6,   // a single head about 7 cm across
    'flower.rayWidthRatio': 1.5, 'flower.petalApexRoundness01': 0.8, 'flower.petalCurl01': 0.05, 'flower.rayInnerCupDeg': 0,
    'flower.discColor': rgb('#c97a12'), 'flower.rayColor': rgb('#f5cf12'),
    'view.distanceM': 1.8, 'view.targetHeightM': 0.35,
  }),
  elder: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.15, 'orders[0].leaf.outlineJitter01': 0.25, 'flower.variantCount': 3, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.15,
    'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.25, 'material.reproductiveTranslucency01': 0.4, 'fruit.densityKgPerM3': 1000,
    // Black elder (Sambucus nigra 'Black Lace'): a deciduous shrub of many arching stems from the
    // base, grey corky bark, finely cut purple-black pinnate leaves, broad flat cymes of tiny
    // pale pink flowers in early summer, then drooping heads of black berries
    'seed': 60917, 'growth.yearsToMaturity': 6, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].phyllotaxis': 'Decussate', 'orders[0].apicalDominance01': 0.25,
    'habit.basalStemCount': 9, 'habit.basalCrownRadiusM': 0.25, 'habit.basalSpreadAngleDeg': 28,
    'wood.disusedPipesPerYear': 0.06, 'wood.barkColor': rgb('#857a6a'), 'orders[0].tipRadiusRatio': 0.05, 'wood.woodAreaPerLeafArea': 0.0001,
    'orders[0].acrotony01': 0.3, 'orders[0].shadeTolerance01': 0.5, 'orders[0].tropism.gravitropism': -0.2, 'orders[0].tropism.selfWeightSag': 0.6, 'orders[0].tropism.phototropism': 0.4,
    'orders[0].lengthM': 2.1, 'orders[0].radiusScaleM': 0.04, 'orders[0].insertionAngleDeg': 40, 'orders[0].branchingStart01': 0.3, 'orders[0].stemChlorophyll01': 0.2, 'orderCount': 3, 'maxAxes': 1200,
    'orders[1].internodeLengthM': 0.07, 'orders[1].budBreakProb01': 0.75, 'orders[1].lengthRatio': 0.45, 'orders[1].tropism.gravitropism': -0.1,
    'orders[2].internodeLengthM': 0.05, 'orders[2].lengthRatio': 0.5,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.pinnaPairCount': 2, 'orders[0].leaf.terminalLeaflet': true, 'orders[0].leaf.pinnaLengthRatio': 0.4, 'orders[0].leaf.sizeM': 0.24,
    'orders[0].leaf.laminaAspect': 0.9, 'orders[0].leaf.marginLobeCount': 7, 'orders[0].leaf.marginLobeDepth01': 0.65, 'orders[0].leaf.petioleLengthRatio': 0.15,   // leaflets cut almost to the midrib: lace
    'orders[0].leaf.leafDensity': 1, 'orders[0].leaf.leavesPerCluster': 1,
    'orders[0].leaf.springColor': rgb('#3b2230'), 'orders[0].leaf.summerColor': rgb('#241419'), 'orders[0].leaf.autumnColor': rgb('#4a1a26'), 'orders[0].leaf.abaxialColor': rgb('#3d2a31'),
    'inflorescence.layout': 'Umbel', 'inflorescence.position': 'Terminal', 'inflorescence.unitsPerTier': 18, 'inflorescence.flowersPerCluster': 9, 'inflorescence.peduncleLengthM': 0.16, 'inflorescence.maxCount': 70, 'fruit.setFraction01': 0.8,   // flat cymes 15 cm across
    'environment.season01': 0.36, 'growth.bloomTimeYears': 0.36, 'growth.floweringTimeYears': 0.08, 'growth.ripeTimeYears': 0.65,
    'flower.petalCount': 5, 'flower.petalLengthM': 0.006, 'flower.petalColor': rgb('#f3c4d3'), 'flower.centerColor': rgb('#f1e3b0'), 'inflorescence.stalkColor': rgb('#8a6a6e'),
    'fruit.radiusM': 0.003, 'fruit.immatureColor': rgb('#5a3a3a'), 'fruit.matureColor': rgb('#140a14'),
    'view.distanceM': 6, 'view.targetHeightM': 1.2,
  }),
  hedgerow: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.15, 'orders[0].leaf.outlineJitter01': 0.3, 'flower.variantCount': 3, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.2,
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.4, 'fruit.densityKgPerM3': 1000,
    // A field hedgerow of hawthorn (Crataegus monogyna): a row of shrubs planted close, grown up
    // into one another into a dense twiggy wall; small lobed leaves, white blossom, red haws
    'seed': 73015, 'growth.yearsToMaturity': 15, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.2,
    'habit.basalStemCount': 20, 'habit.stemRowLengthM': 8, 'habit.basalCrownRadiusM': 0.3, 'habit.basalSpreadAngleDeg': 10,
    'wood.disusedPipesPerYear': 0.05, 'wood.barkColor': rgb('#5d5148'), 'orders[0].tipRadiusRatio': 0.015, 'wood.woodAreaPerLeafArea': 0.0001,
    'orders[0].acrotony01': 0.2, 'orders[0].shadeTolerance01': 0.6, 'orders[0].tropism.gravitropism': -0.35, 'orders[0].tropism.selfWeightSag': 0.3, 'orders[0].tropism.phototropism': 0.5,
    'orders[0].lengthM': 2.4, 'orders[0].radiusScaleM': 0.07, 'orders[0].insertionAngleDeg': 50, 'orders[0].branchingStart01': 0.1, 'orderCount': 4, 'maxAxes': 6000,
    'orders[1].internodeLengthM': 0.06, 'orders[1].budBreakProb01': 0.45, 'orders[1].lengthRatio': 0.5,
    'orders[2].internodeLengthM': 0.035, 'orders[2].lengthRatio': 0.5,
    'orders[3].internodeLengthM': 0.025, 'orders[3].lengthRatio': 0.45,
    'orders[0].leaf.sizeM': 0.045, 'orders[0].leaf.laminaAspect': 0.9, 'orders[0].leaf.marginLobeCount': 3, 'orders[0].leaf.marginLobeDepth01': 0.55, 'orders[0].leaf.petioleLengthRatio': 0.25,
    'orders[0].leaf.leafDensity': 1.5, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 5,
    'inflorescence.layout': 'Umbel', 'inflorescence.unitsPerTier': 9, 'inflorescence.peduncleLengthM': 0.05, 'inflorescence.maxCount': 900, 'fruit.setFraction01': 0.7,   // flat corymbs of blossom
    'environment.season01': 0.3, 'growth.bloomTimeYears': 0.3, 'growth.ripeTimeYears': 0.7,
    'flower.petalCount': 5, 'flower.petalLengthM': 0.006, 'flower.petalColor': rgb('#f6f3ea'), 'flower.centerColor': rgb('#c9a0b0'),
    'fruit.radiusM': 0.005, 'fruit.immatureColor': rgb('#7a9a3a'), 'fruit.matureColor': rgb('#b3201c'),
    'view.distanceM': 11, 'view.targetHeightM': 1.2,
  }),
  bonsai: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.12, 'orders[0].leaf.outlineJitter01': 0.2,
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.45,
    // A large trident maple bonsai (Acer buergerianum), about a metre: an old dwarfed tree, root
    // bound, its trunk short, thick at the flared base and quickly tapering with movement in it,
    // a low broad crown of short-jointed twigs and small three-lobed leaves
    'seed': 18823, 'growth.yearsToMaturity': 60, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].phyllotaxis': 'Decussate', 'orders[0].apicalDominance01': 0.5,
    'wood.woodAreaPerLeafArea': 0.003, 'wood.disusedPipesPerYear': 0.03, 'wood.barkColor': rgb('#857565'), 'wood.rootFlareRatio': 1.4, 'wood.knotSizeRatio': 0.6, 'wood.burlsPerM': 0.8, 'wood.burlSizeRatio': 0.35, 'wood.branchCollar01': 0.8, 'material.woodRoughness01': 0.75,
    'roots.lateralRootCount': 7, 'roots.lateralRootLengthM': 0.55, 'roots.lateralRootDipDeg': 6,   // nebari: root shoulders spreading over the soil
    'orders[0].lengthM': 0.9, 'orders[0].radiusScaleM': 0.2, 'orders[0].tipRadiusRatio': 0.005, 'orders[0].nutationDegPerM': 110, 'orders[0].nutationWavelengthM': 0.45,
    'orders[0].acrotony01': 0.3, 'orders[0].tropism.gravitropism': -0.3, 'orders[0].tropism.selfWeightSag': 0.2, 'orders[0].tropism.phototropism': 0.35,
    'orders[0].branchingStart01': 0.2, 'orders[0].insertionAngleDeg': 80, 'orders[0].internodeLengthM': 0.07, 'orderCount': 5, 'maxAxes': 5000,
    'orders[1].lengthRatio': 0.6, 'orders[1].insertionAngleDeg': 45, 'orders[1].tropism.gravitropism': -0.1, 'orders[1].tropism.phototropism': 0.1, 'orders[1].internodeLengthM': 0.04, 'orders[1].budBreakProb01': 0.6,
    'orders[2].lengthRatio': 0.5, 'orders[2].tropism.gravitropism': -0.3, 'orders[2].insertionAngleDeg': 40, 'orders[2].internodeLengthM': 0.025, 'orders[2].budBreakProb01': 0.6,
    'orders[3].lengthRatio': 0.5, 'orders[3].internodeLengthM': 0.018,
    'orders[4].lengthRatio': 0.45, 'orders[4].internodeLengthM': 0.012,
    'orders[0].leaf.sizeM': 0.03, 'orders[0].leaf.laminaAspect': 0.9, 'orders[0].leaf.marginLobeCount': 2, 'orders[0].leaf.marginLobeDepth01': 0.35, 'orders[0].leaf.petioleLengthRatio': 0.35,
    'orders[0].leaf.leafDensity': 2.2, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 4,   // dense, short-jointed twigs
    'orders[0].leaf.summerColor': rgb('#4f7a30'), 'orders[0].leaf.autumnColor': rgb('#c8542a'), 'inflorescence.layout': 'None', 'environment.season01': 0.4,
    'view.distanceM': 3, 'view.targetHeightM': 0.5,
  }),
  tulip: fromPaths({
    'material.leafGlaucousness01': 0.45, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.25, 'material.reproductiveRoughness01': 0.45, 'material.reproductiveTranslucency01': 0.45,
    'fruit.densityKgPerM3': 350,   // dry capsules
    // Tulip: a few broad grey-green leaves from a bulb at ground level and one cupped
    // red flower on a bare stalk
    'seed': 15091, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.01, 'orders[0].tropism.gravitropism': -0.8, 'orders[0].tropism.selfWeightSag': 0.1,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.3, 'orders[0].leaf.laminaPeakPos01': 0.35, 'orders[0].leaf.petioleLengthRatio': 0.0, 'orders[0].leaf.laminaCamber': 0.4, 'orders[0].leaf.bladeArch': 0.3,
    'orders[0].leaf.leafDensity': 0.25, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.1, 'orders[0].leaf.sizeM': 0.25, 'orders[0].leaf.abaxialColor': rgb('#6f9a7a'),
    'orders[0].leaf.springColor': rgb('#6f9a72'), 'orders[0].leaf.summerColor': rgb('#5a8a66'),
    'inflorescence.layout': 'Solitary', 'growth.bloomTimeYears': 0.1, 'growth.floweringTimeYears': 0.06, 'growth.ripeTimeYears': 0.27, 'inflorescence.peduncleLengthM': 0.35, 'inflorescence.peduncleGravitropism': -0.95,
    'flower.petalCount': 6, 'flower.corollaWhorlCount': 1, 'flower.corollaFusion01': 0, 'flower.corollaCup': 1.5,   // 2 x 3 tepals, drawn as one overlapping whorl
    'flower.petalApexRoundness01': 1, 'flower.petalCurl01': 0.5, 'flower.petalLengthM': 0.075, 'flower.petalColor': rgb('#d8202a'), 'flower.centerColor': rgb('#5a8a46'),
    'fruit.radiusM': 0.011, 'fruit.elongation': 1.8,   // a capsule 4 x 2.2 cm
    'fruit.gravitropism': 0,   // the cup held upright on its stalk
    'view.distanceM': 0.9, 'view.targetHeightM': 0.2,
  }),
  opuntia: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.9,   // a succulent: rots at the foot in standing water, lasts long dry
    'flower.variantCount': 3, 'flower.petalJitter01': 0.3, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.4,
    'fruit.setFraction01': 0.8,   // most flowers set
    'flower.petalLengthM': 0.03,   // flowers about 7 cm
    'material.leafGlaucousness01': 0.25, 'material.woodRoughness01': 0.55, 'material.leafRoughness01': 0.55, 'material.leafTranslucency01': 0.1,   // waxy pads
    'fruit.densityKgPerM3': 1000,   // prickly pears
    // Prickly pear: a shrub of flat oval pads (cladodes) jointed end to end, each new
    // pad from the rim of the last; tufts of spines on the faces, yellow flowers and
    // red fruit along the top rims
    // (each axis is one pad: forks at the rim, side pads as long as their parent;
    // pipeExp 3 and no disused pipes, so lower pads stay close to the upper ones)
    'orders[0].leaf.abscission01': 0.0,   // pads are kept
    'seed': 37465, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].bifurcationProb01': 0.323, 'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 0.3, 'orderCount': 4, 'maxAxes': 200,
    'orders[0].crossSection': 'CladodeFlat', 'orders[0].leaf.cladodeWidthRatio': 3.6, 'orders[0].leaf.cladodeThicknessRatio': 0.4, 'orders[0].leaf.cladodeOvalProfile01': 1,
    'wood.pipeModel': 'Tips', 'wood.pipeModelExponent': 3, 'wood.disusedPipesPerYear': 0, 'orders[0].tipRadiusRatio': 1, 'orders[0].lateralLengthTaper': 0, 'orders[0].acrotony01': 0,
    'wood.jointConstriction01': 0, 'wood.branchCollar01': 0, 'wood.junctionWeld': 0, 'wood.rootFlareRatio': 1,
    'orders[0].stemChlorophyll01': 0.95, 'wood.greenStemColor': rgb('#5f8a44'), 'orders[0].tropism.gravitropism': -0.5, 'orders[0].tropism.selfWeightSag': 0.02, 'orders[0].tropism.phototropism': 0.3, 'orders[0].tropism.autotropism01': 0.3, 'orders[0].torsionDegPerM': 0,
    'orders[0].lengthM': 0.38, 'orders[0].radiusScaleM': 0.034, 'orders[0].insertionAngleDeg': 35,
    'orders[0].leaf.complexity': 'SpineCluster', 'orders[0].leaf.sizeM': 0.018, 'orders[0].leaf.leafDensity': 1, 'orders[0].internodeLengthM': 0.04, 'orders[0].leaf.leavesPerCluster': 3,
    'orders[0].spines.radialCount': 3, 'orders[0].spines.radialSpreadDeg': 40, 'orders[0].spines.centralCount': 1, 'orders[0].spines.centralLengthRatio': 1.5, 'orders[0].spines.areoleRatio': 0.2,
    'orders[0].spines.radialColor': rgb('#e8dfc4'), 'orders[0].spines.centralColor': rgb('#d8cfa8'), 'orders[0].spines.areoleColor': rgb('#c9b98a'),
    'orders[0].branchingStart01': 0.85, 'orders[0].budBreakProb01': 0.95,
    'orders[1].lengthRatio': 1.5,
    'orders[2].lengthRatio': 1,
    'orders[3].lengthRatio': 0.95,
    // pads sprout at the narrow top joint
    'inflorescence.layout': 'Solitary', 'inflorescence.position': 'Terminal', 'inflorescence.flowersPerApex': 3, 'inflorescence.apexFlowerProb01': 0.6, 'flower.petalCount': 12,
    'flower.corollaWhorlCount': 2, 'flower.corollaFusion01': 0.3, 'flower.petalColor': rgb('#f2cf3a'), 'flower.centerColor': rgb('#c8d24a'), 'fruit.radiusM': 0.03,
    'inflorescence.peduncleLengthM': 0, 'fruit.gravitropism': 0, 'environment.season01': 0.24, 'growth.bloomTimeYears': 0.22, 'growth.floweringTimeYears': 0.04, 'growth.ripeTimeYears': 0.5, 'fruit.elongation': 1.4, 'fruit.immatureColor': rgb('#6a9a3a'), 'fruit.matureColor': rgb('#b0203a'),
    'view.distanceM': 3.2, 'view.targetHeightM': 0.75,
  }),
  echeveria: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.9,   // a succulent: rots at the foot in standing water, lasts long dry
    'flower.variantCount': 3, 'flower.petalJitter01': 0.25, 'fruit.variantCount': 3, 'fruit.asymmetry01': 0.2,
    'fruit.setFraction01': 0.5,   // about half set
    'flower.petalLengthM': 0.008,   // bell flowers about 1 cm
    'material.leafGlaucousness01': 0.6, 'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.15,   // succulent rosette
    'fruit.densityKgPerM3': 300,   // dry capsules
    // Echeveria: a tight ground rosette of thick spoon-shaped blue-grey leaves, the
    // outer ones spreading flat; a leaning scape of orange bells (shown in flower)
    'seed': 70771, 'habit.meristemLayout': 'BasalRosette', 'habit.basalCrownRadiusM': 0.02, 'orders[0].tropism.gravitropism': 0.1, 'orders[0].tropism.selfWeightSag': 0.02,
    'rosette.innerLeafAngleDeg': 30, 'rosette.outerLeafAngleDeg': 86,   // a shallow dish: the outer leaves lie on the ground
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.laminaAspect': 0.45, 'orders[0].leaf.laminaPeakPos01': 0.7, 'orders[0].leaf.laminaApexRoundness01': 0.85, 'orders[0].leaf.petioleLengthRatio': 0.0,
    'orders[0].leaf.laminaThicknessM': 0.01, 'orders[0].leaf.laminaCamber': 0.3, 'orders[0].leaf.bladeArch': 0.05, 'orders[0].leaf.leafDensity': 2, 'orders[0].leaf.abscission01': 0.0, 'environment.season01': 0.35,
    'orders[0].leaf.sizeM': 0.07, 'rosette.heading01': 0, 'orders[0].leaf.normalUpBias01': 0.4,
    'orders[0].leaf.springColor': rgb('#6f9a92'), 'orders[0].leaf.summerColor': rgb('#628c88'), 'orders[0].leaf.abaxialColor': rgb('#7f9494'),
    'inflorescence.layout': 'Raceme', 'growth.bloomTimeYears': 0.35, 'growth.floweringTimeYears': 0.08, 'growth.ripeTimeYears': 0.45, 'inflorescence.position': 'Axillary', 'inflorescence.scapeHeightRatio': 2.4, 'inflorescence.scapeRadiusM': 0.0025, 'inflorescence.peduncleLengthM': 0.07, 'inflorescence.peduncleGravitropism': 0.4, 'flower.petalColor': rgb('#f28a4a'), 'inflorescence.tierCount': 4,   // a slender scape from a leaf axil, nodding at the tip
    'fruit.radiusM': 0.003, 'fruit.elongation': 1.5,
    'view.distanceM': 0.6, 'view.targetHeightM': 0.1,
  }),
  dragon: fromPaths({
    'roots.vigorInWaterCulture01': 0.1, 'roots.vigorInMist01': 0.4, 'roots.vigorBareRooted01': 0.3, 'wood.stemWaterStorage01': 0.5,   // a succulent: rots at the foot in standing water, lasts long dry
    'material.leafGlaucousness01': 0.55, 'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.15, 'material.woodRoughness01': 0.7,   // stiff waxy leaves, smooth grey bark
    // Dragon tree (Dracaena draco): a thick trunk forking again and again into a dense
    // upturned umbrella, each fork ending in a tuft of stiff sword leaves and bare below it
    'seed': 31447, 'growth.yearsToMaturity': 80, 'growth.foliageSeasons': 3, 'orders[0].branchingHabit': 'Dichotomous', 'orders[0].apicalDominance01': 0.2, 'orderCount': 6, 'maxAxes': 3000, 'orders[0].budBreakProb01': 0,   // forks only
    'wood.woodAreaPerLeafArea': 0.0018, 'wood.pipeModelExponent': 2.0, 'wood.disusedPipesPerYear': 0.0, 'wood.rootFlareRatio': 1.4, 'wood.barkColor': rgb('#9a9286'),
    'orders[0].lengthM': 3.2, 'orders[0].radiusScaleM': 0.45, 'orders[0].tropism.gravitropism': -0.5, 'orders[0].tropism.selfWeightSag': 0.05, 'orders[0].tropism.phototropism': 0.1,
    'orders[0].bifurcationProb01': 0.38, 'orders[0].forkShootCount': 3, 'orders[0].forkAngleDeg': 34, 'orders[0].forkLengthRatioMin': 0.55, 'orders[0].forkLengthRatioMax': 0.7, 'orders[0].internodeLengthM': 0.06,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 0.6, 'orders[0].leaf.laminaAspect': 0.06, 'orders[0].leaf.laminaPeakPos01': 0.2, 'orders[0].leaf.laminaApexRoundness01': 0, 'orders[0].leaf.petioleLengthRatio': 0,
    'orders[0].leaf.leafDensity': 7, 'orders[0].leaf.foliageStart01': 0.8, 'orders[0].leaf.bladeArch': 0.25, 'orders[0].leaf.bladeVFoldDeg': 20, 'orders[0].leaf.abscission01': 0.0,
    'orders[0].leaf.springColor': rgb('#5e8a6a'), 'orders[0].leaf.summerColor': rgb('#4f7a5e'), 'inflorescence.layout': 'None', 'environment.season01': 0.5,
    'view.distanceM': 16, 'view.targetHeightM': 4.5,
  }),
  poplar: fromPaths({
    'habit.clusterMaxSizeRatio': 0.1,
    'material.leafRoughness01': 0.45, 'material.leafTranslucency01': 0.35,
    // Lombardy poplar (Populus nigra 'Italica'): fastigiate, every limb held steeply up
    // against the trunk in a column five times taller than wide
    'seed': 18233, 'growth.yearsToMaturity': 35, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 0.75, 'orderCount': 5, 'maxAxes': 4000,
    'wood.woodAreaPerLeafArea': 0.0001, 'wood.disusedPipesPerYear': 0.03, 'wood.barkColor': rgb('#6e675e'),
    'orders[0].lengthM': 24, 'orders[0].radiusScaleM': 0.3, 'orders[0].acrotony01': 0.3, 'orders[0].tropism.gravitropism': -1.2, 'orders[0].tropism.selfWeightSag': 0.1, 'orders[0].tropism.phototropism': 0.1,
    'orders[0].branchingStart01': 0.06, 'orders[0].budBreakProb01': 0.95, 'orders[0].internodeLengthM': 0.2, 'orders[0].insertionAngleDeg': 25,
    'orders[1].lengthRatio': 0.4, 'orders[1].insertionAngleDeg': 30, 'orders[1].tropism.gravitropism': -1.2, 'orders[1].internodeLengthM': 0.12, 'orders[1].budBreakProb01': 0.7,
    'orders[2].lengthRatio': 0.6, 'orders[2].internodeLengthM': 0.06, 'orders[2].budBreakProb01': 0.45, 'orders[2].tropism.gravitropism': -1.0,
    'orders[3].lengthRatio': 0.6, 'orders[3].internodeLengthM': 0.035,
    'orders[4].lengthRatio': 0.5, 'orders[4].internodeLengthM': 0.025,
    // triangular leaves on long flattened petioles
    'orders[0].leaf.sizeM': 0.08, 'orders[0].leaf.laminaAspect': 0.9, 'orders[0].leaf.laminaPeakPos01': 0.2, 'orders[0].leaf.laminaApexRoundness01': 0, 'orders[0].leaf.laminaBaseRoundness01': 0.2,
    'orders[0].leaf.petioleLengthRatio': 0.35, 'orders[0].leaf.leafDensity': 1.6, 'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 5,
    'orders[0].leaf.summerColor': rgb('#3f7a34'), 'inflorescence.layout': 'None', 'environment.season01': 0.35,
    'view.distanceM': 42, 'view.targetHeightM': 11,
  }),
  maple: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.1, 'orders[0].leaf.outlineJitter01': 0.2,
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.5,
    // Japanese maple (Acer palmatum): opposite (decussate) branching in layered, wider
    // than tall tiers; small deeply cut palmate leaves, red
    'seed': 60212, 'growth.yearsToMaturity': 30, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Decussate', 'orders[0].apicalDominance01': 0.35, 'orderCount': 5, 'maxAxes': 8000,
    'wood.woodAreaPerLeafArea': 0.00008, 'wood.disusedPipesPerYear': 0.05, 'wood.barkColor': rgb('#6e5f58'), 'material.woodRoughness01': 0.5,
    'orders[0].lengthM': 3.5, 'orders[0].radiusScaleM': 0.14, 'orders[0].acrotony01': 0.4, 'orders[0].tropism.gravitropism': -0.3, 'orders[0].tropism.selfWeightSag': 0.4, 'orders[0].tropism.phototropism': 0.3, 'orders[0].insertionAngleDeg': 55,
    'orders[0].branchingStart01': 0.25, 'orders[0].internodeLengthM': 0.25,
    'orders[1].lengthRatio': 0.8, 'orders[1].insertionAngleDeg': 50, 'orders[1].tropism.gravitropism': 0.1, 'orders[1].internodeLengthM': 0.1, 'orders[1].budBreakProb01': 0.5,
    'orders[2].lengthRatio': 0.55, 'orders[2].internodeLengthM': 0.06, 'orders[2].budBreakProb01': 0.5,
    'orders[3].lengthRatio': 0.5, 'orders[3].internodeLengthM': 0.035,
    'orders[4].lengthRatio': 0.45, 'orders[4].internodeLengthM': 0.025,
    'orders[0].leaf.sizeM': 0.07, 'orders[0].leaf.laminaAspect': 1.0, 'orders[0].leaf.marginLobeCount': 4, 'orders[0].leaf.marginLobeDepth01': 0.8, 'orders[0].leaf.laminaApexRoundness01': 0, 'orders[0].leaf.laminaBaseRoundness01': 0.7,
    'orders[0].leaf.marginSerration01': 0.3, 'orders[0].leaf.marginToothCount': 30, 'orders[0].leaf.petioleLengthRatio': 0.5, 'orders[0].leaf.leafDensity': 1.4,
    'orders[0].leaf.springColor': rgb('#b8343a'), 'orders[0].leaf.summerColor': rgb('#8a2232'), 'orders[0].leaf.autumnColor': rgb('#d83a1c'), 'inflorescence.layout': 'None', 'environment.season01': 0.35,
    'view.distanceM': 9, 'view.targetHeightM': 2.2,
  }),
  araucaria: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'material.leafRoughness01': 0.4, 'material.leafTranslucency01': 0.05, 'material.leafTwoSided': false,
    // Monkey puzzle (Araucaria araucana): a straight trunk with tiers of five limbs,
    // level then turning up at the ends, every limb and the trunk clad in stiff
    // overlapping triangular leaves; the lower tiers shed, leaving an umbrella crown
    'seed': 44771, 'growth.yearsToMaturity': 50, 'growth.foliageSeasons': 30, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Whorled', 'orders[0].whorlCount': 5, 'orders[0].apicalDominance01': 0.95, 'orderCount': 3, 'maxAxes': 3000,
    'wood.woodAreaPerLeafArea': 0.00012, 'wood.barkColor': rgb('#7a6a5e'),
    'orders[0].lengthM': 13, 'orders[0].radiusScaleM': 0.3, 'orders[0].tropism.gravitropism': -1, 'orders[0].tropism.phototropism': 0.05, 'orders[0].internodeLengthM': 0.5, 'orders[0].branchingStart01': 0.3, 'orders[0].budBreakProb01': 1, 'orders[0].insertionAngleDeg': 85, 'orders[0].lengthRatio': 0.35, 'orders[0].shadeTolerance01': 0.95,
    'orders[1].tropism.gravitropism': -0.5, 'orders[1].tropism.gravitropismOnset': 1.2, 'orders[1].tropism.selfWeightSag': 0.15, 'orders[1].tropism.phototropism': 0, 'orders[1].nodeDeflectionDeg': 0, 'orders[1].phyllotaxis': 'Distichous', 'orders[1].internodeLengthM': 0.3, 'orders[1].insertionAngleDeg': 60, 'orders[1].lengthRatio': 0.35, 'orders[1].budBreakProb01': 0.8,
    'orders[2].tropism.gravitropism': -0.2, 'orders[2].tropism.selfWeightSag': 0.5,
    'orders[0].leaf.complexity': 'Needle', 'orders[0].leaf.sizeM': 0.05, 'orders[0].leaf.laminaAspect': 0.4, 'orders[0].needles.perM': 400, 'orders[0].needles.angleDeg': 30, 'orders[0].leaf.leafDensity': 1.6,
    'orders[0].leaf.foliageStart01': 0, 'orders[0].leaf.bearsLeaves': 'Yes', 'orders[1].leaf.bearsLeaves': 'Yes', 'orders[2].leaf.bearsLeaves': 'Yes', 'orders[0].leaf.abscission01': 0,
    'orders[0].leaf.springColor': rgb('#3e6a3a'), 'orders[0].leaf.summerColor': rgb('#2f5a32'), 'inflorescence.layout': 'None', 'environment.season01': 0.5,
    'view.distanceM': 18, 'view.targetHeightM': 5,
  }),
  maize: fromPaths({
    'roots.vigorInWaterCulture01': 1, 'roots.vigorInMist01': 1,   // a crop grown in hydroponics and aeroponics
    'material.leafRoughness01': 0.5, 'material.leafTranslucency01': 0.45,
    // Maize (Zea mays): one unbranched culm 2.4 m, two ranks of long arching strap
    // leaves sheathing the stem, a tassel at the top and a husked ear in an axil
    'seed': 52261, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].phyllotaxis': 'Distichous', 'orders[0].apicalDominance01': 1, 'orderCount': 1,
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.00006, 'orders[0].stemChlorophyll01': 0.9, 'wood.internodeConstriction01': 0.04, 'wood.nodalRingBulgeRatio': 0.03,   // nodes a little swollen, each under its sheath's base
    'orders[0].lengthM': 2.4, 'orders[0].radiusScaleM': 0.02, 'orders[0].tipRadiusRatio': 0.3, 'orders[0].internodeLengthM': 0.17, 'orders[0].tropism.gravitropism': -1.5, 'orders[0].tropism.selfWeightSag': 0.05,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 0.85, 'orders[0].leaf.laminaAspect': 0.1, 'orders[0].leaf.laminaPeakPos01': 0.35, 'orders[0].leaf.laminaApexRoundness01': 0, 'orders[0].leaf.petioleLengthRatio': 0,
    'orders[0].leaf.nodeSheathRatio': 0.15, 'orders[0].leaf.bladeArch': 0.9, 'orders[0].leaf.bladeVFoldDeg': 14, 'orders[0].leaf.marginRuffle01': 0.25, 'orders[0].leaf.marginRuffleWaves': 12, 'orders[0].leaf.leavesPerCluster': 1, 'orders[0].leaf.leafDensity': 1.0, 'orders[0].leaf.foliageStart01': 0.05, 'orders[0].leaf.abscission01': 0,
    'orders[0].leaf.summerColor': rgb('#4a8a32'),
    'inflorescence.layout': 'Panicle', 'inflorescence.position': 'Terminal', 'inflorescence.maxCount': 1, 'inflorescence.tierCount': 6, 'inflorescence.unitsPerTier': 4, 'inflorescence.peduncleLengthM': 0.25, 'inflorescence.peduncleGravitropism': -0.6,
    'flower.petalLengthM': 0.004, 'flower.petalColor': rgb('#d8c88a'), 'fruit.setFraction01': 0, 'environment.season01': 0.55, 'growth.bloomTimeYears': 0.3, 'growth.floweringTimeYears': 0.1,
    'view.distanceM': 4.5, 'view.targetHeightM': 1.3,
  }),
  kelp: fromPaths({
    'roots.vigorInWaterCulture01': 1,   // an alga, at home in water (the holdfast only anchors it)
    'material.leafRoughness01': 0.3, 'material.leafTranslucency01': 0.55, 'material.leafCuticleGloss01': 0.6,   // slick, thin fronds
    // Bull kelp (Nereocystis): a holdfast on the seabed, a single slender stipe rising
    // 6 m to a floating bulb at the surface, long ribbon blades trailing in the current
    'seed': 70013, 'orders[0].branchingHabit': 'Monopodial', 'orders[0].apicalDominance01': 1, 'orderCount': 1,
    'environment.waterSurfaceHeightM': 6, 'environment.fluidCurrent01': 0.45, 'orders[0].buoyancy': 1.0,
    'wood.disusedPipesPerYear': 0, 'wood.woodAreaPerLeafArea': 0.00005, 'orders[0].stemChlorophyll01': 0.3, 'wood.greenStemColor': rgb('#6a5a2a'),
    'orders[0].lengthM': 6.5, 'orders[0].radiusScaleM': 0.012, 'orders[0].tipRadiusRatio': 3, 'orders[0].tropism.gravitropism': -0.2, 'orders[0].tropism.selfWeightSag': 0.6,
    'orders[0].leaf.complexity': 'Simple', 'orders[0].leaf.sizeM': 2.5, 'orders[0].leaf.laminaAspect': 0.06, 'orders[0].leaf.laminaPeakPos01': 0.3, 'orders[0].leaf.petioleLengthRatio': 0.02,
    'orders[0].leaf.marginRuffle01': 0.7, 'orders[0].leaf.marginRuffleWaves': 30, 'orders[0].leaf.foliageStart01': 0.97, 'orders[0].leaf.leafDensity': 4, 'orders[0].leaf.droopDeg': 20, 'orders[0].leaf.abscission01': 0,
    'orders[0].leaf.springColor': rgb('#8a7a2a'), 'orders[0].leaf.summerColor': rgb('#7a6224'), 'orders[0].leaf.abaxialColor': rgb('#8a7432'),
    'inflorescence.layout': 'None', 'environment.season01': 0.5,
    'view.distanceM': 9, 'view.targetHeightM': 3.2,
  }),
  acacia: fromPaths({
    'roots.vigorInWaterCulture01': 0.5, 'roots.vigorInMist01': 0.5,   // a woody plant out of soil: slow and small
    'habit.clusterMaxSizeRatio': 0.12,
    'material.leafRoughness01': 0.55, 'material.leafTranslucency01': 0.3,
    // Umbrella thorn (Vachellia tortilis): a short trunk, limbs from low on it that rise
    // and spread into a broad flat-topped crown; tiny bipinnate leaves
    'seed': 29903, 'growth.yearsToMaturity': 40, 'growth.foliageSeasons': 1, 'orders[0].branchingHabit': 'Sympodial', 'orders[0].apicalDominance01': 0.15, 'orderCount': 5, 'maxAxes': 6000,
    'wood.woodAreaPerLeafArea': 0.00015, 'wood.disusedPipesPerYear': 0.06, 'wood.barkColor': rgb('#4e4238'), 'material.woodRoughness01': 0.9,
    'orders[0].lengthM': 4, 'orders[0].radiusScaleM': 0.22, 'orders[0].tropism.gravitropism': -0.5, 'orders[0].tropism.phototropism': 0.2,
    'orders[0].branchingStart01': 0.4, 'orders[0].insertionAngleDeg': 45,
    'orders[1].bifurcationProb01': 0.19, 'orders[1].lengthRatio': 0.9, 'orders[1].insertionAngleDeg': 70, 'orders[1].tropism.gravitropism': 0.25, 'orders[1].tropism.phototropism': 0.6, 'orders[1].nodeDeflectionDeg': 18, 'orders[1].budBreakProb01': 0.55,
    'orders[2].lengthRatio': 0.6, 'orders[2].internodeLengthM': 0.08, 'orders[2].insertionAngleDeg': 75, 'orders[2].tropism.gravitropism': 0.3, 'orders[2].nodeDeflectionDeg': 16, 'orders[2].budBreakProb01': 0.5,
    'orders[3].lengthRatio': 0.5, 'orders[3].internodeLengthM': 0.04, 'orders[3].tropism.gravitropism': 0.2,
    'orders[4].lengthRatio': 0.45, 'orders[4].internodeLengthM': 0.025,
    'orders[0].leaf.complexity': 'Pinnate', 'orders[0].leaf.compoundOrder': 2, 'orders[0].leaf.pinnaPairCount': 3, 'orders[0].leaf.subPinnaPairCount': 6, 'orders[0].leaf.sizeM': 0.05, 'orders[0].leaf.laminaAspect': 0.6,
    'orders[0].leaf.leafDensity': 1.3, 'orders[0].shortShoots.share01': 0.5, 'orders[0].shortShoots.leafCount': 5, 'orders[0].leaf.clumpingIndex01': 0.5,
    'orders[0].leaf.summerColor': rgb('#5a7a3a'), 'inflorescence.layout': 'None', 'environment.season01': 0.35,
    'orders[0].armature.stipularSpineLengthM': 0.03, 'orders[0].armature.stipularSpineAngleDeg': 55, 'orders[0].armature.color': rgb('#e8e2d4'),   // paired white stipular spines
    'view.distanceM': 18, 'view.targetHeightM': 3.5,
  }),
};

// flat form, for the page state and the tools
const PRESETS = Object.fromEntries(Object.entries(PRESET_PARAMS).map(([name, p]) => [name, globalThis.VerdantParams.paramsToFlat(p)]));

Object.assign(globalThis.VerdantParams, { PRESET_PARAMS, PRESETS });
