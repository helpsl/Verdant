// Verdant's generator API: the messages between a page (or game) and the generator worker.
// The plant they carry is PlantOutput.d.ts's (api/PlantOutput.vdef), re-exported here.
//
// Units: parameters carry theirs in their names (PlantParams.d.ts); output is in metres and
// radians, in the plant's own frame, +Y up.

/** Bumped whenever a message or the output layout changes incompatibly.
 * 2: parameters are structs (PlantParams.d.ts).
 * 3: instanced shapes are Templates, sent once and referred to by id.
 * 4: flowers and fruit are instances with timelines.
 * 5: season units throughout (growth dates replace growth.phenologyStage01),
 * MeshStream.origin, PlantOutput.key.
 * 6: Template.collider.massKg, PlantOutput.materials, clusterPool/clusterPools, the
 * fruit-weight bend (MeshStream.loadOffset, InstanceSet.loadOffset, PlantOutput.cropLoad).
 * 7: flower.petalLengthM independent of the fruit; fruit.setFraction01.
 * 8: organ variants (variantCount, outlineJitter01, petalJitter01, asymmetry01);
 * GenerateOptions.bakeInstances, habit.shareTemplatesAcrossSeeds and
 * habit.reproductiveInstances removed (always instances, seed-independent templates); the
 * key never holds the season.
 * 9: quantised instance sets (24 bytes each), unorm8 timelines, snorm16 load offsets.
 * 10: wood as tubes (PlantOutput.tubes, TubeSet).
 * 11: foliage growth playback (InstanceSet.life).
 * 12: parametric organs (PlantOutput.organSets), no longer in meshes.leaves.
 * 13: RecordedOrganSet for organs the shaders don't evaluate.
 * 14: TubeSet.aoKeys (optional).
 * 15: glTF 2.0 Material objects; every colour linear RGB (was sRGB / 255);
 * material.reproductiveSubsurfaceColor; coverings as KHR_materials_sheen and
 * KHR_materials_clearcoat.
 * 16: Template.bounds, PlantOutput.bounds.
 * 17: RecordedOrganSet.form is the module's bytes, evaluated by spider-net's verdant-host/VerdantWasm.js
 * form(bytes).
 * 18: GenerateOptions.organs, bladeLod, playback and tubes.
 * 19: no meshes: the wood is tubes, foliage and flowers instances and organ sets
 * (PlantOutput.meshes, GenerateOptions.organs, bladeLod and tubes gone); supports as
 * shapes (PlantOutput.supports); TubeSet.crossSection and profiled tubes; flower and
 * fruit stalks as recorded organ sets.
 * 20: a twig cluster's wood part has levels (drawn at its foliage's level); a fruit has
 * a hull as its second level (lodKind "hull"); a needle shoot's last two levels are flat
 * blades; a palmate leaf's petiole coarsens with its blades; tubes in order of branch
 * order and thickness; PlantOutput.seasonChanges.
 * 21: environment.groundSlopeDeg and groundAspectDeg: sloping soil for the roots (level by
 * default; every plant's key changes with the new parameters).
 * 22: inflorescence.scapeCount (auto by default; every plant's key changes with it).
 * GenerateOptions.playback false also leaves out the tubes dead by the plant's age.
 * 23: flowers and small fruit have coarse levels: a flower's second level is a corolla
 * cone (lodKind "hull", lodSize), a fruit has its hull whenever that saves triangles and
 * an octahedron as its third level; a template's levels hold no vertex without a triangle.
 * 24: flower.corollaCup01 is flower.corollaCup (its range is 0 .. 1.5);
 * orders[k].bifurcationProb01 is the chance at a node itself (0.38 x the value it took
 * before); orders[k].crossSection is read for the whole plant (orders[0] only);
 * BladeShape.ruffleRad.
 * 25: orders[k].whorlTwistDeg (null: successive whorls alternate; a whorl no longer turns
 * by divergenceAngleDeg) and orders[k].leaf.laminaSag (null: the order's selfWeightSag);
 * every plant's key changes with the new parameters. leaf.laminaAspect is width / length
 * for a pinna or leaflet too (it was half that), as FrondShape.aspect is;
 * wood.internodeConstriction01 is a waist midway between two nodes, independent of
 * nodalRingBulgeRatio (it pinched the node, and only one of the two was drawn): a tube
 * has a point for it; leaf.droopDeg and angleJitterDeg turn spur and stand-in leaves too;
 * a peltate leaf's petiole takes petioleThicknessRatio, or 0.048 of the leaf's size.
 * 26: habit.subterraneanOrgan 'StolonTubers' with tubers (count, stolonLengthM, depthM,
 * lengthM, elongation, initiation01, skinColor): stolons are root tubes tinted
 * roots.velamenColor, tubers instances of 'flower' templates; and
 * orders[k].leaf.interjectedLeafletRatio (0: none). Every plant's key changes with the
 * new parameters.
 * 27: environment.rootMedium ('Soil', 'WaterCulture', 'Mist', 'None') and the plant's vigor
 * in each (roots.vigorInSoil01, vigorInWaterCulture01, vigorInMist01, vigorBareRooted01):
 * out of soil the roots hang from the collar; below vigor 1 the plant is stunted, dies back
 * and at 0 is a dead seedling (docs/root-media.md). In soil at vigor 1 (the defaults) the
 * plant is as before. wood.stemWaterStorage01 (0: none) says how a failing plant dies: from
 * its tips, or with a succulent stem from a rotting foot or by shrivelling. Leaves fall over
 * 0.12 of the year from growth.leafFallTimeYears (was 0.35), so a deciduous plant is bare
 * in winter. growth.shootDieDownTimeYears (null: never) and PlantOutput.tubes.dieDown: a
 * herbaceous plant's green stems stand dead from then till spring. A shoot that the wood of
 * a much thicker axis has grown over dies, and such wood bears no leaves or short shoots.
 * Every plant's key changes with the new parameters.
 * 28: the site (docs/site.md): environment.warmestMonthMeanC, coldestMonthMeanC,
 * soilMoisture01, soilDepthM, soilFertility01 and soilPH (each null: not given), and what a
 * species tolerates of them (`ecology`). PlantOutput.site, and `site` / `sited` (the client's
 * site()) without growing the plant, give its vigor there and what sets it. No site value
 * given: every plant is as before. Described.presets is gone: the example presets belong to
 * the test page (presets/), not to the API. Every plant's key changes with the new parameters.
 * InstanceSet.swells (tubers swell in growth playback); a lateral root's radius over time
 * follows its stem's collar. A growing axis turns aside from wood already grown, so branches
 * no longer pass through each other: branching plants' shapes change a little.
 * 29: inflorescence.layout "Spike": an unbranched axis of stalkless florets (a cereal ear,
 * a catkin, a cattail), one template an ear, with inflorescence.spikeLengthM, spikeRadiusM,
 * spikeFloretsPerM, spikeTaper01, spikeFloret (Scale, Spikelet, Flower), spikeRowCount and
 * spikeAwnLengthM. Every plant's key changes with the new parameters.
 * 30: wood.barkPattern, barkPatternScaleM, barkRelief01 and barkSecondaryColor, passed with
 * the wood's material as Material.extras.bark for the engine's shader. Every plant's key
 * changes with the new parameters. A flat pad (orders.crossSection CladodeFlat) keeps clear
 * of other wood by its width, and stiffly: it sets off swung and twisted to where it has
 * room instead of bending, and bears its flowers along its upper rim, so a plant of pads
 * changes shape.
 * 31: orders.leaf.lobing "Palmate": a simple blade's lobes radiate from the petiole's top,
 * each with its own midrib (a maple's, a grape's, a fig's), with orders.leaf.lobeTaper01.
 * Every plant's key changes with the new parameters. A tube leaves out its points on
 * straight runs (a node's point is no longer always there; an axis's or a root's parent
 * point is), and a twig cluster that would reach into the ground is swung clear of it.
 * roots.belowGround false leaves roots out below the soil. A compound leaf and a cluster
 * of blades have levels past the kite (Template.lodRows 0.5, 0.25). The staminate group:
 * catkins and pollen cones, an instance set of kind "needles" in the leaves' material, with
 * a timeline (they grow, stand in bloom and are shed within the year). fruit.wingCount and
 * its ratios: a samara's wings; fruit.cupuleCover01, cupuleSpines01: an acorn's cup, a burr.
 * orders.leaf.palmateFusion01, plicationDeg: a fan palm's joined, pleated blade.
 * orders.needles.scaleShootWidthM, sprayFlatness01: scale-leaved shoots as scaly cords.
 * wood.oldBarkFromRadiusM, oldBarkPattern, oldBarkColor: a second bark on wide stems, passed
 * as Material.extras.bark.old (extras.bark is then written for a Smooth pattern too).
 * 32: a template's levels are TemplateMesh, their streams integers (about 30 bytes a vertex
 * where a MeshStream's floats took 104); output's decodeTemplateMesh gives a level back as a
 * MeshStream. Every template's id changes.
 * 33: tubes are a generic set (TubeSet: what is drawn, 16 bytes a point, a radius each)
 * and how a plant's came to be is an optional stream of it (TubeSet.growth, TubeGrowth:
 * forming times, radius keys, deaths, aoKeys), there with GenerateOptions.playback; the
 * set of an earlier time is made from the two (output's tubesAt). TubeSet.age, years and
 * timeMax are gone: PlantOutput.age and years. Tubes come thickest first, whatever
 * their order. A blade has a level of 16 rows between the full one and its 8 rows
 * (Template.lodRows 0, 16, 8, 4, 2, 1), null where that is no coarser than the full
 * blade.
 * 34: the output is one relocatable block of plain structs (api/PlantOutput.vdef; C:
 * VerdantOutput.h), read by the generated readers (PlantOutput.mjs: readPlantResult and the
 * others), which give its arrays as views of the block: no tape. The core gives template ids
 * (Template.id, InstanceSet.template), the plant key and the playback selection. Fields are
 * their stored types: InstanceSet.swells a boolean, MeshStream's color, wind, order and ao
 * always there, no tangent, no PlantStats.ms, no InstanceStride; FormCrown's groups under
 * Crown.groups. Every template id and plant key changes. */
export type ApiVersion = 34;

import type { VerdantPlantParams, VerdantParamsPatch, VerdantPreset } from './PlantParams';
export type * from './PlantParams';
/** Complete parameters (Described.defaults). */
export type PlantParams = VerdantPlantParams;
/** Only what differs from the defaults (a request; a preset without its view). */
export type ParamsPatch = VerdantParamsPatch;
/** An example parameter set. */
export type Preset = VerdantPreset;

import type { PlantOutput, Template, TemplateId, SiteVigor } from './PlantOutput';
export type * from './PlantOutput';

/** How a plant comes out. An unknown option or a value of the wrong kind answers `error`.
 * Each changes PlantOutput.key, so a cache keyed by it keeps them apart. */
export interface GenerateOptions {
  /** Send progress messages. Default true. */
  progress?: boolean;
  /** Growth playback. false: only what the plant shows at its age. Instances gone by
   * then are left out with their streams, InstanceSet.life and anchorTube are absent, a
   * set left empty is dropped, and templates only it used aren't sent. The tubes come
   * without their growth stream (TubeSet.growth), and so without those shed by then
   * (shed branches, self-pruned twigs) and their points, the rest keeping their order.
   * Default true. */
  playback?: boolean;
}

/** Page → worker. `id`s are chosen by the sender and echoed in replies. */
export type ToWorker =
  /** Ask for the engine and its defaults. */
  | { type: 'describe'; id: number }
  /** Ask for a plant's vigor on its site, without growing it (answered `sited`, or `error`). */
  | { type: 'site'; id: number; params: ParamsPatch }
  /** Build a plant. One build at a time; only the newest request waits, and a replaced
   * one is answered `cancelled`. params need only differ from Described.defaults. */
  | { type: 'generate'; id: number; params: ParamsPatch; options?: GenerateOptions }
  /** Drop a waiting request (answered `cancelled`). A build already running can't be
   * interrupted (the engine doesn't yield mid-build): to abandon one, terminate the worker. */
  | { type: 'cancel'; id: number }
  /** The receiver dropped these templates: send them again if a later plant uses them. */
  | { type: 'forget'; ids: TemplateId[] }
  /** Pools a previous worker sent (`clusterPool`), so a replacement doesn't regrow their
   * reference trees. */
  | { type: 'clusterPools'; pools: { key: string; pool: unknown }[] };

export interface Described {
  apiVersion: ApiVersion;
  /** "VerdantWasm" (the C++ core as WebAssembly). */
  engine: string;
  defaults: PlantParams;
}

/** Worker → page. */
export type FromWorker =
  /** Sent once when the worker has loaded. */
  | { type: 'ready'; apiVersion: ApiVersion; engine: string }
  | ({ type: 'described'; id: number } & Described)
  | { type: 'sited'; id: number; site: SiteVigor }
  /** Building: `pass` names the stage; fraction 0..1 of the expected work. */
  | { type: 'progress'; id: number; pass: string; fraction: number }
  /** The plant and the templates this worker hasn't sent before (a new worker resends
   * all); typed arrays are transferred, not copied. */
  | { type: 'result'; id: number; plant: PlantOutput; templates: Template[] }
  | { type: 'cancelled'; id: number }
  | { type: 'error'; id: number; message: string }
  /** An opaque twig-cluster pool (habit.clusterMaxSizeRatio), sent mid-build before the
   * result. Keep the last few for a replacement worker (`clusterPools`). A pool serves
   * every seed and season with the same other settings, and ages within one step. */
  | { type: 'clusterPool'; key: string; pool: unknown };
