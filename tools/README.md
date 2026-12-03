# Prototype measuring tools

Node scripts that run the prototype's generator (`../index.html` and the `src/` it loads)
headless, to review presets by numbers and pictures and to check that a change leaves the
presets as they were. Heavy: run them as `ulimit -v 24000000; timeout ... node --max-old-space-size=14000 ...`,
one preset per process where they loop.

Inputs: **html** is the prototype page itself (`../index.html`, a standalone copy, or an older page); **gen.js** is its generator (`../src/verdant-core.js`, as the page holds it), made with
`node extract.js page.html gen.js`, and **gen_br.js** the same with `--branches` (exposes the
skeleton).

## Checks (run after every generator change)

| Script | Input | Checks |
|---|---|---|
| `compare_hashes.sh old.html new.html workdir` | html | every preset's meshes hash the same under both (old preset values): new parameters off by default change nothing |
| `AGE=0.5 node run_age.js gen.js` | gen.js | every preset builds at that age: no NaN, no degenerate triangles |
| `node run_0g.js gen.js` | gen.js | the same at 0 g |
| `node ground.js page.html` | html | the lowest point of each mesh (nothing below the ground but a tilted mount) |
| `node thin.js page.html a,b,c` | html | no stem segment gets thinner as the plant ages |
| `node applies_check.js page.html preset` | html | every control greyed out as not applying leaves the plant byte-identical when changed |
| `node pagerun.js page.html oak spruce:3` | html | the page runs with its generator worker (a real thread) and renderer (stand-in WebGL): no page errors; triangles drawn per view; `DRAG=key` drags a control 40 steps and checks the plant shown is the last value's |
| `node build_page.js out.html` | | a standalone copy of the page, one file (scripts and stylesheet inlined): to open from disk, send on its own, or keep as the old page to compare against (every tool reads either layout, and the pages before: `pagejs.js`) |
| `bash typecheck.sh` | | the worker and client against `../api/verdant.d.ts`, and (`params_check.js`) the defaults and every preset against `../api/plant-params.d.ts` (and their flat form against `../src/verdant-core-params.d.ts`) (`npm install` here first: TypeScript, a dev tool only) |
| `node organcheck.js [presets]` | src/ | parametric organs exact: the build at each age, with its organs meshed, against the full-age build's organs evaluated at that age (docs/parametric-organs.md) |
| `node organgl.js [presets]` | page served at :8765 (`VERDANT_URL`) | the page's GLSL organ evaluator (`VS_ORGAN`) against the JS one, every vertex read back (headless Chromium) |
| `node params_roundtrip.js old.html [new.html]` | html | every preset (and some edge cases) reaches the generator with the same values through the parameter structs as from the old page's flat preset: per order, key by key (much faster than hashing) |

## Pictures

| Script | Shows |
|---|---|
| `render.js page.html preset out.png [json] [yaw] [pitch]` | one view (software rasteriser), overrides as JSON; `LOD=auto` (or a level) draws leaves at their level of detail |
| `closeups.js page.html preset out.png` | 3x2 sheet: side, high, base, densest fruit, a crown leaf, age 0.5 |
| `montage.js out.png cols scale a.png b.png ...` | images side by side; scale is an integer; `CROPW=900` keeps the left 900 px of each |

## Measurements

| Script | Input | Measures |
|---|---|---|
| `table.js gen.js preset` | gen.js | bounding boxes, fruit and flower sizes and heights |
| `crown.js gen.js preset [json] [perOrder patch]` | gen.js | leaf crown width (5-95%) over height |
| `bands.js page.html preset age` | html | share of leaves in five height bands, crown radius per band |
| `lc.js page.html preset json...` | html | leaf and axis counts per override set |
| `tris.js page.html preset` | html | triangles per mesh, leaf instances expanded |
| `instcheck.js [preset,...]` | src/ | every quantised instance (API 9) decoded against the core's floats; worst errors and sizes per preset, exit 1 past tolerance |
| `tubecheck.js [preset,...]` | src/ | the tubes (API 10) play growth back: the plant at maturity read at younger ages (`AGES`) against the plant made at each (axes standing, points formed, radius), twig clusters off (`TUBE_OVER`); then the packed TubeSet decoded against the core's floats; exit 1 on a mismatch |
| `gltf.js preset out.glb [age] [season]` | src/ | the plant as glTF 2.0 binary: its materials as they are (glTF material objects), meshes with COLOR_0 (linear) and `_OCCLUSION`, the tubes and organ sets made meshes, templates placed by `EXT_mesh_gpu_instancing`. A reference for how the output maps to glTF; it passes the Khronos glTF Validator (0 errors, 0 warnings; sheen and clearcoat checked, diffuse transmission not yet supported by the validator) and loads in three.js (MeshPhysicalMaterial with sheen and clearcoat) |
| `tubemesh.js [preset,...]` | src/ | the tubes made a mesh by `../docs/tubes-to-mesh.js` against the generator's wood mesh: nearest-vertex distances both ways (mm) and triangles (what tubes don't model yet shows as wood far from any tube) |
| `instplay.js [preset,...]` | src/ | growth playback of the instances: the plant made at 1 against it made at 0.25, 0.5, 0.75, paired by origin (debug tags), per kind: only-young, moved, resized, template or timeline changed; and the meshes beside them (`../docs/playback-notes.md`) |
| `posture.js page.html preset` | html | per leaf: petiole elevation, mid-blade heading, blade face tilt |
| `windchk.js page.html preset` | html | sway and phase near the ground and at the top, per mesh |
| `skel.js gen_br.js preset order` | gen_br.js | per axis of an order: base and tip height, length, reach, direction |
| `stake2.js gen_br.js json` | gen_br.js | the tomato's stems against its stake |
| `parts.js gen.js preset [mesh] [minSize]` | gen.js | connected parts of a mesh |
| `hashrun.js gen.js presets.json [name]`, `presets_dump.js gen.js` | gen.js | used by `compare_hashes.sh` |
