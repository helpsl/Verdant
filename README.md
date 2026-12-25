# Verdant botanical prototype

A procedural plant generator: the C++ core, built to WebAssembly for the browser and natively for engines. 145 example species, from oak and spruce to tulip, monstera and a 0 g orbital plant, are
parameter sets for one general growth model: node-based branching, tropisms (gravity, light,
touch), shading and shedding, the pipe model for wood, growth through age, and wind.

This repository is the generator and what documents it: C++, built by CMake, with no
script in the build or the tests. What runs it in a browser (the worker, its client, the
reader of its output, a mesher) and the page that shows its plants (a WebGL2 viewer with a
control for every parameter) are in [helpsl/spider-net](https://github.com/helpsl/spider-net)
(`verdant-host`, `src/verdant-viewer`, `pages/verdant`); its
`scripts/update-verdant.ts --viewer --from <this checkout>` takes a build of this
repository there before a release holds it.

## Using the generator elsewhere

- `api/Verdant.vdef`: the interface, its functions and events, defined once and generated as
  the C header (`Verdant.h`, the same in the WebAssembly module and the native libraries)
  and the package's JavaScript: the module loaded in a thread (`Verdant.mjs`: `load`), the
  worker (`VerdantWorker.mjs`) and its client (`VerdantClient`), every function called the
  same way. Parameters go in as JSON, the plant comes back as one relocatable block of plain
  structs.
- `api/PlantParams.vdef`: the parameters, defined once, as nested structs
  (`environment.gravityMps2`, `orders[k].leaf.sizeM`, …): units in the names, enums by
  name, surface colours as measured albedo (reflectance per linear sRGB primary, written
  `[r, g, b]`, 0..1, each field held to the range measured for its tissue) and
  transmittance, null for auto; each with its doc, range
  and default. A plant is described by what differs from the defaults, and `orders[k]`
  holds for order k and the orders above it. The build generates from it the core's table,
  `PlantParams.d.ts` and `PlantParams.schema.json` (docs/definitions.md); the release's
  package carries the last two.
- `api/VerdantConstants.vdef`: the constants and enums the core shares with its hosts
  (decode errors, strides, times), generated as C, C++, TypeScript and JSON.
- `api/PlantOutput.vdef`: the plant the block carries (the wood as tubes, instanced leaves,
  flowers and fruit, organ sets, the supports' shapes), generated as C structs and
  accessors (`VerdantOutput.h`) and TypeScript readers (`PlantOutput.d.ts`, `.mjs`) that
  give it as typed-array views of the block.
- `presets/`: the example plants, one JSON file each (`params` keyed by struct path, with
  `notes` on why), in the order of `presets/index.json`. They are the tests' cases too:
  each grows to the hashes recorded in `cpp/test/golden.txt` on every platform.
- `cpp/build/verdant-core.wasm` (`cmake --preset wasm && cmake --build --preset wasm`, in
  `cpp/`): the generator as WebAssembly (docs/cpp-port.md), with no imports but its two
  events.
- Releases (a tag `v1.2.3`): the package `@helpsl/verdant` (the module, its worker and
  JavaScript, `Verdant.h`, the types above, the shared constants and the presets) and a zip of the native library for
  each platform, with its headers.

```c
const char json[] = "{\"environment\": {\"gravityMps2\": 3.72}, \"orders\": [{\"leaf\": {\"sizeM\": 0.2}}]}";   /* only what differs from the defaults */
const VerdantBlock* block = VerdantGenerate(json, sizeof json - 1, 1, NULL, 0);   /* playback; no templates held */
if (block) {
  /* block->byteCount bytes, valid until the next call, in parts of VERDANT_PART_BYTES: joined first if more than one */
  uint8_t* whole = malloc(block->byteCount);
  uint32_t at = 0, bytes;
  for (uint32_t index = 0; at < block->byteCount; index++, at += bytes) memcpy(whole + at, VerdantOutputPart(index, &bytes), bytes);
  block = (const VerdantBlock*)whole;
  uint32_t count;
  const VerdantPlantResult* result = VerdantPlantResultOf(block);
  const VerdantInstanceSet* sets = VerdantPlantOutputGetInstanceSets(block, &result->plant, &count);
  free(whole);   /* (the output stays the library's until VerdantOutputFree or the next call) */
} else {
  uint32_t length;
  const char* why = VerdantError(&length);
}
```

In a browser, through the package's worker (the same function, a promise of its result):

```js
import { VerdantClient } from '@helpsl/verdant';
const client = new VerdantClient(new Worker(new URL('@helpsl/verdant/worker', import.meta.url), { type: 'module' }));
const held = new Map();   // the templates this page keeps, by id
const { plant, templates } = await client.generate({ environment: { gravityMps2: 3.72 }, orders: [{ leaf: { sizeM: 0.2 } }] }, true, [...held.keys()]);
for (const t of templates) held.set(t.id, t);   // only those not held already
// plant.tubes: the wood (drawn on the GPU, docs/tubes.md); plant.organSets: leaves and
// stalks as organs; plant.supports: the supports' capsules and boxes
for (const set of plant.instanceSets) {
  const t = held.get(set.template);   // a leaf blade, needle shoot, twig cluster, flower or fruit
  // draw each of t.parts (one material each; a cluster has wood and leaves) at its level,
  // set.count times from set.instances (24 bytes each: api/PlantOutput.vdef); set.timeline:
  // size and ripeness at any season; set.life: the years each shows (growth playback)
}
```

Instanced shapes are templates with a content id: every plant (any seed) that makes the
same shape refers to the same id, and a result leaves out those the caller says it holds
(`knownTemplates`). API version 34; api/Verdant.vdef lists what each version changed. Each template and each plant carries its box (`bounds`):
what an engine frames its cards and impostors by (`docs/impostors.md`).

**Growth playback.** One plant output holds its whole growth up to its age: the wood as
tubes (every axis ever grown, each point with when it formed and its radius over time),
and every leaf, needle shoot, flower and fruit it ever carried with the years it shows
(`InstanceSet.life`; flowers at a shoot's tip ride it: `anchorTube`). A viewer draws the
plant at any time from 0 to its age without rebuilding it. The page (spider-net) does so: on a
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
`VerdantSite` gives the vigor without growing the plant, for a world choosing which
species grow where. `docs/site.md` has the rules; the tolerances are judgement, not
measurements.

The core is C++20 in `cpp/`, built to WebAssembly with plain clang (no Emscripten, no
imports) and natively, the two bit for bit the same. `docs/cpp-port.md` has the build and
what keeps the output identical; `docs/coding-rules.md` has the naming, comment and other
rules the formatter and clang-tidy don't check.

MIT licence: see `LICENSE`.
