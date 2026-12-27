# Parametric organs (API 12, 13)

Mesh foliage that changes with the plant's age is output as each organ's inputs, as
exact functions of the growth time, instead of as a mesh. Evaluated at any growth time,
an organ is vertex for vertex the organ a build at that age makes. This is not a blend
between baked ages: the user asked for an accurate representation (2026-12-02), and the
evaluation is the generator's own code path.

## What is parametric

Coverage is decided by the plant's parameters (botanical terms), never by species: a
preset is only a set of values, and the presets named below are the test cases that
exercise each case.

- **Blades of a basal rosette or tussock** (`habit.meristemLayout` BasalRosette,
  CaespitoseTussock) whose lamina is open: `leafComplexity` simple, not peltate
  (`petioleInsertion` ≤ 0.32), not tubular (`laminaClosure` ≤ 0.12), no tears, no round
  petiole, not over water (`bladeIsFlat` in the core). They are kind `blade`; a thick
  (succulent) lamina (`laminaThicknessM` > 0.002) adds its underside shell. Tested on
  lettuce, grass, tulip, cabbage's outer leaves; thick: aloe, echeveria, orchid.
- **Fronds of a basal rosette** (`leafComplexity` pinnate, pinnae open laminae): kind
  `frond`. A rachis walk carries the pinnae (bipinnate too), each pinna a blade; the stipe
  and rachis are tubes, and a bipinnate frond's rachillae (`rachillaRadiusFrac`) straight
  tubes after them, one a pinna, from its base along it. Pinnae shorter than 6 mm at an age are not drawn, so they grow
  in. The frond's random draws are recorded and replayed. Tested on fern.
- **Head-forming leaves of a basal rosette** (`rosette.headLeaves01` > 0): kind
  `linear` (each vertex linear in the age fraction). Tested on cabbage.
- **Any other simple lamina of a basal rosette** (API 13): tubular (`laminaClosure` >
  0.12, with `pitcherHood`, `pitcherLip`, `pitcherWing`, `pitcherMouthSlope`), peltate
  (`petioleInsertion` > 0.32, its petiole and pad, standing over or floating on water),
  torn (`laminaTears`), holed (`laminaHoles`), with a round petiole, or over water. Kind
  `recorded`: the core's own form, each leaf's draws recorded and replayed, for the
  core's evaluator (the shaders do not port these paths). Tested on pitcher, lotus.
- **Leaves of an apical rosette** (`habit.meristemLayout` ApicalRosette; simple, or
  pinnate with open pinnae), with their sheaths (`leafSheathLength`): kind `recorded`,
  anchored on the trunk tip (below). Tested on palm, banana.
- **Meshed simple leaves on branching axes**: those an instance can't stand for, a leaf
  low enough for its blade to reach the ground (it follows the floor), and the others
  `canInstanceLeaf` refuses. Kind `recorded`, with years (below). Tested on pumpkin.
- **Since made otherwise** (API 19, no meshes): tendrils are organs with per-node draws;
  culm sheaths are instances of sleeve templates, with years; cladodes and succulent stems
  are tubes with a cross-section (`TubeSet.crossSection`). Measured when they were planned: on
  pumpkin, cactus and opuntia every axis of a build at age a is, node for node, the
  full-age build's axis cut at a; on grape and bamboo axes move as the plant grows (bamboo:
  up to 0.38 m at a = 0.6), so their leaves cannot be exact from the full-age axes.
- **Not made parametric:** the wood (tubes, API 10), instanced leaves (life, API 11),
  and the posture of the whole plant, which comes from a whole-plant simulation, not a
  closed form per point.

## The model

A blade's inputs are a few numbers: its base, length, direction, side, aspect, arch,
camber, ruffle, petiole fraction, tint, wind, light, colour, and the draw that phases
its ruffle. With the age fraction x = clamp(t / years, 0.08, 1):

- base and length are **linear in x** (`a + b x`). The build checks this on every leaf
  (to 1e-9, an error if not): base and size come from `leafSize × mix(0.38, 1, x)`.
- the young curl is (1 − x) × coil (coil 2.4 for pinnate leaves, else 0.4).
- everything else is the same at every age (the draws are kept, so nothing reshuffles).

The mesh is then `bladeMesh` (core, module level) run on those inputs. Its flat path is
a walk along the blade: row by row, the frame (direction, side, up) turns by the arch,
the curl and gravity, and is kept above the floor; each row's vertices are set across
it from the outline, fold, camber and ruffle.

The ruffle lifts a vertex at u along the blade and x across it (-1 .. 1) by
`ruffle × halfWidth × 0.34 x² u^0.7 sin(u × ruffleRad + phase + 1.6 x)`. `ruffleRad` is
the set's (`BladeShape.ruffleRad`): 2π × `leaf.marginRuffleWaves`, or 22 (3.5 waves) when
that is null; phase is the organ's own draw.

**The grid is fixed across ages.** A blade's row count depends on its curl, which fades
with age. A parametric organ keeps the rows of its curliest age (`X.coilRows`), so every
age has the same grid. Where a build at a late age used fewer rows (tulip: 6 rows past
mid-age), the organ has more (tulip 10). It is the same curve, sampled more finely.

**Draws must not depend on age.** A frond skipped a pinna under 6 mm without taking its
random draws (its tint, its blades' ruffle phases), so at a younger age every later
pinna, and every later frond, drew different numbers. `frondMesh` now takes a skipped
pinna's draws all the same. It changes nothing where no pinna is skipped. Fern's
young fronds have pinnae under 6 mm even at full age, so fern's random details (frond
angles, tints) differ from before. Its form is the same.

## Crowns on a trunk

The trunk is grown whole and then cut at the age (growPlant, 'The plant at age A'): its
nodes formed by then, and a tip between the last one and the next, with the next one's
frame. A crown set keeps the trunk's nodes (`anchor`: every node it will grow, with its
time, position, frame, radius, wind and ao), and its evaluator cuts it at x the same way.
Checked on palm and banana: the tip so cut is the build's own tip at every age (position
exactly, frame exactly; the build asserts it). The tip's radius does not change with age
on these trunks. Each leaf keeps its place round the tip (azimuth, pitch), its size as
a + b x and its draws; its sheath runs down the cut trunk.

**Light.** A leaf's parts are shaded by the plant's light field (12³ cells or so), which
grows with the plant: a palm's young crown is lit, the grown crown shades itself. The
field is not a closed form of age. A node's leaves join it the moment the node forms, so
a crown set keeps, for each interval between node times, the field at its start and just
before its end (`light`), and a leaf at x is lit by the field linearly between the two.
At those times it is the field a build at that age makes, where the full build can give
it (`foliageAt`: exactly on palm; on banana within 0.04 of a cell's leaf area density).

A crown leaf may be still rolled (`rosette.furledLeaves`) or a dead leaf collapsing
(`rosette.deadLeafCollapse01`); the organ keeps which, and `bladeMesh` reads it (X.furl,
X.wilt). A midrib (`leaf.midribRadiusRatio`) is part of the blade, so a blade with one is
not for the shaders.

A sheath's trunk nodes are lit as the build lights them, by the crown's field at their
centres (they kept the full-age trunk's light before: up to 0.83 off at a = 0.15 on
banana; now 8e-3). The anchor's node times are fractions of the time to maturity, as x
is (they were years: an apical rosette whose `yearsToMaturity` was not 1 failed the
build's own anchor check).

**Suckers** (`rosette.suckerCount`): shoots from the corm round the stem, each a younger
stem of the same plant with its own crown (a banana's followers). The k-th emerges at
e = `suckerEmergence01` + k `suckerInterval01` of the time to maturity and grows as the
plant's stem did from then: a node the plant's stem formed at distance d forms on the
sucker at e Y plus that time, so at maturity the sucker is the plant at 1 − e (its
length then; its girth the stem's times its length fraction to the 3/4). It stands
`suckerSpacingRatio` base radii out from the stem's surface, leaning `suckerLeanDeg`
out, and its crown has fewer leaves (55% to all of the plant's, by its size). Each
stem's wood starts at its own tip's girth (a rosette's stem forms at its full width;
the plant's median tip, which a sucker would lower, is for branching plants). The
bunch stays on the plant's stem.

A sucker's crown is a set of its own: its anchor its stem, its leaves' years from its
emergence (`life`), their size a + b x from then (the leaf size of its own age, x − e),
its draws from its own stream (the plant's crown draws as before). All crowns share one
light record, kept at every stem's node times (a sucker's light changes as the plant's
crown grows: with its own stem's times only, 0.04 off at 0.85; with all, 2e-3). Banana
with two suckers (emerging at 0.5 and 0.75): positions, normals, colours, uvs and order
exact at every age, the suckers' crowns appearing at their emergence; every attribute
exact at full age; ao within 8.4e-3 at every age (the plant's), 2e-3 (the suckers').

**The trunk's girth must not change with age near the sheaths.** A base flare
(`wood.rootFlareRatio` ≠ 1) or a caudex follows each node's fraction of the trunk's
height at the age, so a young trunk's lower nodes are thicker than the full-age trunk's
there, and a sheath running down them is off (banana with a flare of 1.2: 3 cm at
a = 0.15). The anchor keeps the full-age radii.

**Not exact: the sway weight** (wind attribute 0, how far a part sways in wind). It comes
from bending the whole plant under its load at that age, which is not kept. A crown
leaf's is the full-age trunk's at the node it sits on: on palm up to 0.05 more (shader
units, 0.22 m) than a build at that age.

## Leaves on axes

The plant's axes are grown whole and cut at the age, as a crown's trunk; a leaf's node
is where it is at every age on plants whose axes do not move as they grow (pumpkin:
every node of a build at a is the full-age build's; grape, bamboo: not, see above). A
leaf on an axis keeps:

- **its years** (`life`): when it appears and falls, the years an instance of it has
  (API 11). It is drawn while t is in them. Leaves gone by the build's age are kept too
  (their draws from a fork of the stream, so the plant's own are as before).
- **its size**, a + b x: a leaf's size follows the plant's age (`leafMulA`).
- **its frame**: its node's direction and normal, and the turns its parameters give it.
- **its base**, on its node's surface: the node's centre plus a vector times the node's
  radius, which grows with age. The radius is keyed at 17 times from 0.08 to the age by
  the rule the build uses (`woodR`, capped at the junction), linearly between.
- **its light**, from the plant's light field at those 17 times (`foliageAt`), linearly
  between. A field finer than 32³ would weigh megabytes: on such a plant (oak, grape)
  each organ keeps its own light at the 17 times instead (`lightK` on the set, `lk` on
  the organ), sampled at its base from the same fields. That costs 17 deposits of the
  foliage (oak: 1.9 s of a 120 s build).

`tools/axischeck.js` matches leaves by key between the full-age organs at a and a build
at a. Pumpkin at a = 0.3, 0.6, 0.9: every leaf the build meshes is among the organs; the
organs also draw 1 to 4 leaves the build makes instances (at that age they are smaller,
clear of the ground; a leaf clear at full age is clear at every age before, so nothing is
drawn twice). Size, direction, side exact; base within 0.27 mm (9 mm without the radius
keys); light within 0.05 (0.4 without the field); the sway weight is not kept (up to
0.7, as instances).

An axis leaf keeps the rows of its curliest age (`coilRows`), as a rosette's blade does,
so its vertex count is the same at every age: a plant whose full-age leaves had 6 rows
now draws 10 (bush: 48 leaves, 1,008 → 1,584 leaf vertices).

Under a crop (the build's `loadBend`: fruit weighing its branches down) an axis organ
keeps the nodes of its branch round its base, each with its transforms under the crop
at the build's age and under the full crop (`bend`). The evaluator moves each vertex as
the build moved a meshed leaf's: by its nearest segment's transforms at its place along
it, stopping at the ground, with `lo` (its further move under the full crop, the page's
crop weight) beside it. That is the build's bend held at every age, as an instance's
and the wood's are in playback. Bush at full age: every vertex as the build's (4e-16 m),
`lo` up to 1.05 cm as the build's. Keeping only the base's segment left 72 of 1,584
vertices up to 4 mm off (those whose nearest segment is the next one).

### Tendrils

A tendril grows at a node with its leaf (`tendrilProb`, from the node's own draws, so a
node has the same tendril at every age) and lives the leaf's years. As an organ it keeps
its node's centre, direction and the side it leaves from; its length, a + b x (it
scales with the leaves, `tendrilLength` times the leaf size); its coils; the node's
radius keyed as an axis leaf's base is; its colour and wind; and its light, the stem's
there, from the field or the organ's own keys. `tendrilMesh` (module level) draws it
from those: the arc out, the grasp of a support within reach (the support is kept in
the set's scene) and the coils.

`tools/tendrilcheck.js` matches tendrils by key between the full-age organs at a and a
build at a, and compares their meshes. Pumpkin at a = 0.3, 0.6, 0.9: the same tendrils
(17, 69, 108), the same vertex counts, positions within 0.23 mm, light within 0.05.
Grape: the same tendrils (4, 19, 55), positions within 8.5 mm (its axes move as it
grows, see above; with the full-age crop bend held, 6 cm at 0.6, as its wood is in
playback), light within 0.21 with its own keys (0.7 held from full age). At full age
every tendril vertex is the build's, crop moves included (up to 12 cm).
Pumpkin and grape now mesh no leaves at all: every leaf and tendril on them is an organ
or an instance.

## Output (api/PlantOutput.vdef)

`PlantOutput.organSets: OrganSet[]`. Each set has `kind: 'blade'`, `rows` and `cols`
(the grid: (rows + 1) × cols vertices), `years`, `blade` (the shape all its organs share:
`BladeShape`), and `organs`: organCount × 44 floats. The layout is in the d.ts.
The organs are in no mesh. Cells of no area (the blade's ends) are in the
grid, so drawing the grid draws a few more triangles than the mesh did (lettuce 26,612
against 26,440).

A build with the internal flag `organsAsMesh` (the page's .glb export and the tools'
pictures; not an API option) puts the organs at the build's age into one mesh,
`plant.organMesh`, instead.

API 13 adds `kind: 'recorded'` (`RecordedOrganSet`): `form` is the core's organ set as
it is. Since API 17 it is the module's bytes (cpp/src/Form.cpp), which the module
evaluates: `VerdantWasm`'s `form(bytes).evaluate(x)` (`VerdantFormEvaluate`).

## Evaluators

- **The core:** `evalOrgan(set, organ, x, buf)` and `expandOrgans` (cpp/src/OrganSet.cpp;
  until API 17 the JavaScript core's). It is the same `bladeMesh` code with the inputs
  evaluated at x.
- **GLSL (the page):** `VsOrgan` in the viewer (spider-net's src/verdant-viewer/Shaders.ts). There is one instanced draw per set
  (the grid's triangles, `gl_InstanceID` the organ). The organs live in an RGBA32F texture,
  11 texels an organ. Each vertex walks its blade's frames from the base to its row,
  step for step as `bladeMesh`. The JS evaluator takes about 100 ms a frame on lettuce;
  the shader is per frame and free.
  `BLADE_GLSL` holds the blade walk as a function. `VS_FROND` uses it after walking the
  rachis to the pinna's segment; a tube vertex walks the rachis with the tube's frames
  carried by parallel transport; a rachilla vertex walks it to its pinna's segment, as a
  blade's does. A frond set's layout (each blade grid, then the tubes) is a small texture; each frond's inputs and draws are a texture row.
  Linear sets (head leaves) are drawn by `VS_MAIN` with a per-vertex rate.
  Recorded sets are evaluated by the core on the page's thread into a leaf mesh, and
  again when the organs' time moves: each frame if a set takes under 25 ms (pitcher 15,
  lotus 30), else at most once in four times what it last took (banana's mother crown,
  30 to 45 ms in the page; pumpkin's tendrils, 60 ms at full age and less younger). Until
  2026-12-03 such a set stayed at the time it was evaluated at until the next build
  landed: in playback, the full-age plant's (pumpkin's tendrils coiled where its vines
  had not yet grown). A crown of fronds too slow for that (palm, 150 to 450 ms) is drawn by
  `VS_FROND` while its time moves (`uploadCrownFronds` in the page): its organs packed
  by the module (`VerdantFormCrown`), fronds of one layout in one draw, and each frond's row
  (base, direction, side, sway and light) rewritten from the core's `crownPlace` and
  `organLight` (`VerdantFormCrownPlace`) when the time moves. Each frond is lit at its base there, not pinna by
  pinna as the core lights it, so the exact CPU mesh is drawn whenever the time is the
  one it was evaluated at. (The frond's own inputs, its draws and length over x, are the
  build's; a crown frond keeps no sway of its own: its trunk tip's, at x.) Headless
  (SwiftShader, a software GPU) the frond shader is slow, palm 200 ms and fern 440 ms a
  frame; on a GPU it is the fern's path. Leaves on axes (a recorded blade set, laminae
  VS_ORGAN draws, none bending under a crop) are drawn by VS_ORGAN at every time
  (`uploadAxisBlades`): packed by the module (`VerdantFormAxis`), and when the time moves the
  organs living then written to the first rows, each base from its node's radius keys
  (`organBase`) and its keyed light (`organLight`), that many instances drawn. Exact:
  pumpkin at 0.6 and 1 against the CPU mesh, 16 and 35 pixels of 134,400 differ; played
  back against rebuilt at 0.3 and 0.6, 15,140 / 15,082 and 58,674 / 58,436 triangles.
  Tendrils (no shader) stay on the CPU.

## Checks

(The checks named here ran against the JavaScript core, removed at API 17; those tools
are in the history before it. The C++ core matched it bit for bit, and `cpp/test/golden.txt`
now holds every preset to that output.)

- **Exactness (JS):** the build at age a with `organsAsMesh` (organs also meshed) against
  the build at a without, plus `expandOrgans(full-age build, a × years)`. Positions are
  compared to 1e-9 m, normals, colours and uvs to 1e-6, as multisets. Lettuce, grass,
  tulip and cabbage at a = 0.15, 0.35, 0.6, 0.85, 1: every vertex matched, none left
  over.
- **GLSL against JS:** transform feedback in headless Chromium (SwiftShader), every
  vertex at x = 0.08, 0.3, 0.55, 0.8, 1. Largest position error 0.04 mm (cabbage at
  full age, leaf 0.36 m); normals 8e-4 (lettuce), else 3e-5; colours 1.5e-7. The
  difference is float32 against double.
- **Hashes** (7b18d6b against this change, all 34 presets, leaves expanded at the
  season): 32 identical, lettuce and cabbage among them. Grass and tulip differ only by
  the fixed grid: their blades keep the young blade's 10 rows where a build past
  mid-age had 6. (The `bladeMesh` move to module level alone hashed all 34 identical.)
- **Phase 2** (thick laminae, head-forming leaves): organcheck on aloe, echeveria,
  orchid, cabbage (head and outer leaves) at 5 ages: every vertex matched. GLSL: thick
  blades within 0.03 mm, underside included. Page: the four drawn at 0.2, 0.6, 1 look as
  before (more cells where the grid keeps its young rows: orchid 1,140 → 1,788 drawn at
  0.6).
- **Hashes, phase 2** (7b18d6b against it, all 34): 29 identical, cabbage (head leaves
  as a linear set) among them. Grass, tulip, orchid: the fixed grid (orchid 630 → 990
  leaf vertices). Aloe, echeveria: the same vertices, uvs, colours and normals;
  positions differ in the last bit (at most 6e-17 m: the base evaluated as a + b x).
- **Phase 3** (fronds): organcheck on fern at 5 ages, in order, every vertex within
  1e-9 m (2e-16 at most), with pinnae appearing as the fronds grow (196,452 vertices at
  0.15, 206,538 at full age). GLSL (`VS_FROND`): within 0.04 mm on a 1.3 m frond, and the
  same pinnae shown as the JS at each age. With the draw fix taken out, the refactor
  (`frondMesh`, `polyTube` to module level) hashed fern identical.
- **Hashes, phase 3** (7b18d6b against it, all 34): as phase 2, plus fern (the draw
  fix). Palm, rose, tomato and bean, also built by `frondMesh`, are identical.
- **Page:** lettuce, grass, tulip and cabbage drawn at 0.2, 0.6 and 1 look the same as
  before the change. Moving Time moves the foliage at once, with no rebuild.

- **API 13** (recorded sets): organcheck, now also comparing wind, ao and order, on
  pitcher and lotus at 5 ages: every vertex exact. Palm and banana (sheaths included):
  positions, normals, colours, uvs, order exact at every age, and at full age every
  attribute; with ORGAN_HELD=1 (ao and sway left out) exact at every age. Ao against a
  build at that age: palm within 5e-5, banana 4e-3; sway weight as above. All the
  rosettes before (fern, grass, lettuce, cabbage, aloe, orchid, tulip, echeveria):
  every attribute exact.
- **Hashes, API 13** (7b18d6b against it, all 34): 25 identical, banana among them.
  Fern, grass, aloe, orchid, tulip, echeveria as before. Pitcher and lotus: the same
  vertices, positions differing in the last bit (at most 4.4e-16 m). Palm: the fixed grid
  (its fronds keep the young frond's rows: 63,672 → 94,584 leaf vertices); with the grid
  taken out, within 1.8e-15 m. Page: palm, banana, pitcher, lotus at 0.25 and 1 look as
  before.
- **Axis organs** (leaves and tendrils on axes; 0d9517f against it, all 34 presets, leaves
  expanded at the season): 27 identical. Pumpkin, grape, willow: the same vertices in
  another order. Oak, banyan, monstera: the fixed grid (axis leaves keep 10 rows); with
  the grid taken out, the same vertices. Bush: the grid, and with it taken out the same
  vertices (its crop bend kept, above). axischeck, tendrilcheck as above; organcheck on
  the rosettes and crowns as before. Page: pumpkin, grape, bush at 0.3 and 1 look as
  before; pumpkin and grape play their foliage back without a rebuild.

## The page

A rosette whose wood can be drawn as tubes plays back like a branching plant: one
build at full age, the trunk's tubes drawn to the growth time, the crown riding the
trunk's tip from its organs. Its flowers and fruit are instances with years: an apical
rosette's sites (palm's axillary bunches, banana's terminal one) each key the year they
flower, `(0.45 + 0.25 key) Y`, and ride the trunk's growing tip (`anchorTube`), as the
flowers at a branching plant's apices do; last year's bunches too (a node lower, still
under the crown; on a branching plant last year's stay on older wood).
`tools/instplay.js` pairs them by site (their debug tag, the site's index): palm's
flowers and fruit within 56, 41 and 125 mm at 0.5, 0.6 and 0.75 (1.8 m before last
year's rode the tip), banana's within 51 and 9 mm; their light is the grown crown's
(palm 0.39 brighter at 0.5, 0.03 at 0.75). (Each site's key is its own, by its index: it
was the count of sites kept before it, so one not yet flowering held back all after
it.) Page, played back against rebuilt at 0.25, 0.55, 0.75, 1: palm looks the same at
each; banana draws the same triangles at 0.25 and 0.55 (17,480; 31,512) and at 0.75 a
sucker emerging at 0.75 already shows. Other rosettes (no trunk tubes: lettuce, fern)
rebuild when Time or Age moves, their foliage drawn from the organs at the slider's
time (`organNow`) meanwhile, exact.
