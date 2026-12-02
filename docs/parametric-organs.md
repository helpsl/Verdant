# Parametric organs (API 12)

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
  and rachis are tubes. Pinnae shorter than 6 mm at an age are not drawn, so they grow
  in. The frond's random draws are recorded and replayed. Tested on fern.
- **Head-forming leaves of a basal rosette** (`rosette.headLeaves01` > 0): kind
  `linear` (each vertex linear in the age fraction). Tested on cabbage.
- **Later** (not done; the mesh as before): tubular laminae (pitchers),
  peltate laminae and laminae over water, apical rosettes (crowns on a trunk), meshed
  leaves on climbing axes, cladodes and succulent stems.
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

## Output (api/verdant.d.ts)

`PlantOutput.organSets: OrganSet[]`. Each set has `kind: 'blade'`, `rows` and `cols`
(the grid: (rows + 1) × cols vertices), `years`, `blade` (the shape all its organs share:
`BladeShape`), and `organs`: organCount × 44 floats. The layout is in the d.ts.
The organs are not in `meshes.leaves`. Cells of no area (the blade's ends) are in the
grid, so drawing the grid draws a few more triangles than the mesh did (lettuce 26,612
against 26,440).

`VerdantCore.expandLeafInstances(res)` (the kept form, every tool's full foliage) adds
the organs at the build's age after the meshed leaves, so tools and hashes see the same
leaves as before.

## Evaluators

- **JS reference:** `VerdantCore.evalOrgan(set, organ, x, buf)` and `expandOrgans(res, t)`
  (core form). It is the same `bladeMesh` code with the inputs evaluated at x.
- **GLSL (the page):** `VS_ORGAN` in page/viewer.js. There is one instanced draw per set
  (the grid's triangles, `gl_InstanceID` the organ). The organs live in an RGBA32F texture,
  11 texels an organ. Each vertex walks its blade's frames from the base to its row,
  step for step as `bladeMesh`. The JS evaluator takes about 100 ms a frame on lettuce;
  the shader is per frame and free.
  `BLADE_GLSL` holds the blade walk as a function. `VS_FROND` uses it after walking the
  rachis to the pinna's segment; a tube vertex walks the rachis with the tube's frames
  carried by parallel transport. A frond set's layout (each blade grid, then the
  tubes) is a small texture; each frond's inputs and draws are a texture row.
  Linear sets (head leaves) are drawn by `VS_MAIN` with a per-vertex rate.

## Checks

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

## The page

Rosettes still rebuild when Time or Age moves. Their flower stalks and flowers are not
organs yet; they come with the rebuild. The foliage, though, is drawn from the organs at
the slider's time (`organNow`), so it follows a drag at once, exact, and the rebuild only
brings the flowering parts.
