# Verdant botanical prototype

A procedural plant generator that runs in the browser (pure WebGL2, no dependencies). 47 example species, from oak and spruce to tulip, monstera and a 0 g orbital plant, are
parameter sets for one general growth model: node-based branching, tropisms (gravity, light,
touch), shading and shedding, the pipe model for wood, growth through age, and wind.

See the hosted page (GitHub Pages), or serve this folder (`python3 -m http.server`, then
open `index.html`): the page loads `src/` and `page/` beside it. Opened straight from disk
it builds plants on its own thread (a worker can't load from a file); `node
tools/BuildPage.js verdant.html` makes a standalone copy, one file, that runs anywhere.

The page: `index.html` (markup), `page/viewer.css`, `page/Viewer.js` (the WebGL2 renderer
and the controls), and the generator's scripts in `src/`, each its own file.
Drag orbits; the wheel or a pinch zooms; a right or middle drag, Shift and drag, or two
fingers pan (choosing a plant centres it again).

## Using the generator elsewhere

The generator runs in a Web Worker behind a small message API:

- `api/PlantParams.d.ts`: the parameters as nested structs, the same names as the C++
  library's C API (`VerdantPlantParams`: `environment.gravityMps2`, `orders[k].leaf.sizeM`,
  …): units in the names, enums by name, colours linear RGB, null for auto; each with its
  range and default. A request holds only what differs from the defaults, and
  `orders[k]` holds for order k and the orders above it. `tools/ParamsCheck.js` keeps the
  defaults and the page's presets in step with it: their types and its ranges.
- `api/Verdant.d.ts`: the messages and the plant they carry (the wood as tubes, instanced
  leaves, flowers and fruit, organ sets, the supports' shapes), for TypeScript users and as the contract for every engine behind the
  worker (the C++ core built to WebAssembly, `cpp/`).
- `cpp/build/verdant-core.wasm` (`cmake --preset wasm && cmake --build --preset wasm`, in
  `cpp/`): the generator, the C++ core as
  WebAssembly (docs/cpp-port.md); `src/VerdantWasm.js` loads it and reads its output,
  and `cpp/build/generated/js/ParamsPack.js` packs the flat parameters for it.
- `src/VerdantParams.js` maps the structs onto the core's flat keys (and holds their
  defaults).
- `presets/`: the test page's plants, one JSON file each (`params` keyed by struct path, with
  `notes` on why), in the order of `presets/index.json`. They are test cases and examples,
  not part of the library: the build turns them into the page's script
  (`cpp/tools/GeneratePresets.mjs`), and the package does not carry them.
- `src/VerdantOutput.js`: readers of the output (template ids, the plant key, the
  reference decoders of instances and tubes).
- `src/VerdantWorker.js`: the worker; put it next to those, with `ParamsPack.js` in
  `../cpp/build/generated/js/` and the module in `../cpp/build/` (or set `self.VERDANT_WASM_URL`), and
  `new Worker('VerdantWorker.js')`.
- Releases (a tag `v1.2.3`): the npm package `@helpsl/verdant` (`tools/BuildPackage.js`: the
  worker with its scripts inlined, the client, the module and the types) and a zip of the
  native library for each platform, with `Verdant.h`.
- `src/VerdantClient.js`: `VerdantClient`, promises per request; keeps only the newest
  request and abandons a replaced build after 300 ms (so dragging a control stays responsive).

```js
const client = new VerdantClient(() => new Worker('src/VerdantWorker.js'));
// only what differs from the defaults (client.describe() gives those)
const plant = await client.generate({ params: { environment: { gravityMps2: 3.72 }, orders: [{ leaf: { sizeM: 0.2 } }] } });
// plant.tubes: the wood (drawn on the GPU, docs/tubes.md); plant.organSets: leaves and
// stalks as organs; plant.supports: the supports' capsules and boxes
for (const set of plant.instanceSets) {
  const t = client.template(set.template);   // a leaf blade, needle shoot, twig cluster, flower or fruit, sent once
  // draw each of t.parts (one material each; a cluster has wood and leaves) at its level,
  // set.count times from set.instances (24 bytes each: api/Verdant.d.ts); set.timeline:
  // size and ripeness at any season; set.life: the years each shows (growth playback)
}
// plant.tubes: the wood as curves (docs/tubes.md), every axis ever grown
client.forget(idsNoLongerDrawn);   // a later plant that uses one gets it again
```

Instanced shapes are templates with a content id: the worker sends each one once, in
the result of the first plant that uses it, and every plant (any seed) that makes the
same shape refers to the same id. API version 29; api/Verdant.d.ts lists
what each version changed. Each template and each plant carries its box (`bounds`):
what an engine frames its cards and impostors by (`docs/impostors.md`).

**Growth playback.** One plant output holds its whole growth up to its age: the wood as
tubes (every axis ever grown, each point with when it formed and its radius over time),
and every leaf, needle shoot, flower and fruit it ever carried with the years it shows
(`InstanceSet.life`; flowers at a shoot's tip ride it: `anchorTube`). A viewer draws the
plant at any time from 0 to its age without rebuilding it. The page does so: on a
branching plant whose foliage is all instances (flat simple or compound leaves, needles,
spines) and whose wood is round, the Time and Age sliders, and Play, move only what is
drawn (oak, birch, spruce, pine, apple, rose, baobab and others); the others rebuild at
each age (rosettes, palms, cactus and prickly pear, and plants whose foliage is not all
instances). `docs/playback-notes.md` has the details and what is approximate.

**Parametric organs (API 12, 13).** Mesh foliage that changes with age is output as each
organ's inputs over the growth time (`PlantOutput.organSets`), not as a mesh: evaluated at
any time it is exactly the organ a build at that age makes. So far every simple and every
pinnate (open pinnae) leaf of basal rosettes and tussocks, head-forming leaves included,
and the leaves and sheaths of apical rosettes, which ride the trunk tip; what is covered
is decided by the leaf and habit parameters, not by species. Open laminae are evaluated
in a vertex shader; the rest (API 13, `kind: 'recorded'`) by the core's evaluator.
`docs/parametric-organs.md` has the model, the layout and the checks.

**Gravity.** `environment.gravityMps2` grows the plant in orbit (0), on the Moon (1.62) or
on Mars (3.72): light takes over as the cue, branches stand out, roots run shallow and
nothing sags or falls. `docs/gravity.md` lists each response with the spaceflight study it
rests on, which constants are our own fits, and what is left out on purpose.

**Rooting media.** `environment.rootMedium` grows the plant in soil, in nutrient solution
(`'WaterCulture'`), in misted air (`'Mist'`) or bare-rooted with no water (`'None'`). Out of
soil the roots hang from the collar. Each species has a vigor in each medium
(`roots.vigorInSoil01` and three more): below 1 it is stunted and bears less, below about
0.6 its shoots die back, at 0 it is a dead seedling. `docs/root-media.md` has the rule; the
tolerances are judgement, not measurements.

**Site.** `environment.warmestMonthMeanC`, `coldestMonthMeanC`, `soilMoisture01`,
`soilDepthM`, `soilFertility01` and `soilPH` say where the plant grows, and `ecology` what
the species tolerates. Toward a limit it is dwarfed (a tree line's krummholz), thinned by
drought, yellowed by poor or wrong soil, or killed back by frost; past it nothing stands.
`client.site(params)` gives the vigor without growing the plant, for a world choosing which
species grow where. `docs/site.md` has the rules; the tolerances are judgement, not
measurements.

This is the reference prototype for a C++ library; the page here is a snapshot of it.
The core is C++20 in `cpp/`, built to WebAssembly with plain clang (no Emscripten, no
imports) and natively, the two bit for bit the same. `docs/cpp-port.md` has the build and
what keeps the output identical; `docs/coding-rules.md` has the naming, comment and other
rules the formatter and clang-tidy don't check.

MIT licence: see `LICENSE`.
