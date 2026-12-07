# Development tools

Node scripts that build plants with the core's module (the C++ core as WebAssembly:
`cmake --preset wasm && cmake --build --preset wasm` in `../cpp` makes
`../cpp/build/verdant-core.wasm`) headless, to review presets by
numbers and pictures and to check that a change leaves the presets as they were. They load
it through `VerdantNode.js`: from the repository, or from a page (**html**: `../index.html`,
which loads `src/` and the module beside it, or a standalone copy made by `BuildPage.js`,
everything inlined). Pages from before the C++ core are not read. Heavy on big trees: run
them as `ulimit -v 24000000; timeout ... node --max-old-space-size=14000 ...`, one preset per
process where they loop.

The core's own tests are in `../cpp/test/` (`Golden.mjs`: every preset's output, recorded
organ sets and materials against recorded hashes; `../docs/cpp-port.md`).

## Checks (run after every core change)

| Script | Input | Checks |
|---|---|---|
| `node CompareHashes.js old.html new.html [presets]` | html | every preset (the old page's values) builds the same under both pages' modules: output, templates, materials, recorded organ sets by their meshes. New parameters off by default change nothing |
| `node PresetCheck.js [html] [presets] [key=value ...]` | html | every preset builds: no NaN, no degenerate triangles, the lowest point of each mesh (nothing below the ground but a tilted mount). `AGE=0.5` at that age, `G=0` at 0 g |
| `node AppliesCheck.js page.html preset` | html | every control greyed out as not applying leaves the plant byte-identical when changed |
| `node PageRun.js page.html oak spruce:3` | html | the page runs with its generator worker (a real thread) and renderer (stand-in WebGL): no page errors; triangles drawn per view; `DRAG=key` drags a control 40 steps and checks the plant shown is the last value's |
| `node BuildPage.js out.html` | | a standalone copy of the page, one file (scripts, stylesheet and the module inlined): to open from disk, send on its own, or keep as the old page to compare against |
| `node BuildPackage.js <out> 1.2.3` | | the npm package (`@helpsl/verdant`): the worker with its scripts inlined, the client, the module and the types; CI builds it for a tag `v1.2.3` |
| `bash typecheck.sh` | | the worker and client against `../api/Verdant.d.ts`, and (`ParamsCheck.js`) the defaults and every preset against `../api/PlantParams.d.ts` (and their flat form against `../src/VerdantFlatParams.d.ts`): their types, and the documented ranges (`Range a .. b`), which the two files and the page's controls must agree on (`npm install` here first: TypeScript, a dev tool only) |

## Pictures

| Script | Shows |
|---|---|
| `Render.js page.html preset out.png [json] [yaw] [pitch]` | one view (software rasteriser), overrides as JSON; `LOD=n` draws instances at that level |
| `Closeups.js page.html preset out.png` | 3x2 sheet: side, high, base, densest fruit, a crown leaf, age 0.5 |
| `Montage.js out.png cols scale a.png b.png ...` | images side by side; scale is an integer; `CROPW=900` keeps the left 900 px of each |

## Output

| Script | Input | Gives |
|---|---|---|
| `Gltf.js preset out.glb [age] [season]` | src/ | the plant as glTF 2.0 binary, as the page's Export .glb button writes it (`src/VerdantMesh.js`): its materials as they are (glTF material objects), meshes with COLOR_0 (linear) and `_OCCLUSION`, the tubes made meshes, the organ sets baked as mesh leaves, templates placed by `EXT_mesh_gpu_instancing`. A reference for how the output maps to glTF; it passes the Khronos glTF Validator (0 errors, 0 warnings; sheen and clearcoat checked, diffuse transmission not yet supported by the validator) and loads in three.js (MeshPhysicalMaterial with sheen and clearcoat) |

## Helpers

| File | For |
|---|---|
| `VerdantNode.js` | the module and its scripts in node, from the repository or a page: `load(html).flat(preset, over)`, `.build(flat)` |
| `PageJs.js` | a page's scripts, whatever its layout |

The tools that read the JavaScript core's internals (its organ, instance, tube and
tendril checks, posture and crown measurements, and the like) went with it; they are in
the history before the core was removed.
