# Verdant botanical prototype

A procedural plant generator that runs in the browser (pure WebGL2, one self-contained HTML
page). 34 example species, from oak and spruce to tulip, monstera and a 0 g orbital plant, are
parameter sets for one general growth model: node-based branching, tropisms (gravity, light,
touch), shading and shedding, the pipe model for wood, growth through age, and wind.

Open `index.html` in a browser, or see the hosted page (GitHub Pages).

## Using the generator elsewhere

The generator runs in a Web Worker behind a small message API:

- `api/plant-params.d.ts`: the parameters as nested structs, the same names as the C++
  library's C API (`VerdantPlantParams`: `environment.gravityMps2`, `orders[k].leaf.sizeM`,
  …): units in the names, enums by name, colours linear RGB, null for auto; each with its
  range and default. Requests and presets hold only what differs from the defaults, and
  `orders[k]` holds for order k and the orders above it. `tools/params_check.js` keeps the
  defaults and presets in step with it.
- `api/verdant.d.ts`: the messages and the plant they carry (meshes as typed arrays, instanced
  leaves, a collider), for TypeScript users and as the contract for every engine behind the
  worker (this JavaScript one now, the C++ library built to WebAssembly later).
- `src/verdant-core.js`: the generator (no DOM, no dependencies); `src/verdant-params.js`
  maps the structs onto its own flat keys, and `src/verdant-presets.js` holds the example
  presets.
- `src/verdant-output.js`: packs a plant as the API's output (templates by content id).
- `src/verdant-worker.js`: the worker; put it next to those four and
  `new Worker('verdant-worker.js')`.
- `src/verdant-client.js`: `VerdantClient`, promises per request; keeps only the newest
  request and abandons a replaced build after 300 ms (so dragging a control stays responsive).

```js
const client = new VerdantClient(() => new Worker('src/verdant-worker.js'));
const { presets } = await client.describe();
const plant = await client.generate({ params: presets.oak });
// or only what you change: { environment: { gravityMps2: 0 }, orders: [{ leaf: { sizeM: 0.2 } }] }
// plant.meshes.wood.position (Float32Array), .index (Uint32Array), ...
for (const set of plant.instanceSets) {
  const t = client.template(set.template);   // a leaf blade, needle shoot, twig cluster, flower or fruit, sent once
  // draw each of t.parts (one material each; a cluster has wood and leaves) at its level,
  // set.count times from set.instances (22 floats each); a flower or fruit set also has
  // set.timeline (4 floats each): size and ripeness at any phenology, without a rebuild
}
client.forget(idsNoLongerDrawn);   // a later plant that uses one gets it again
```

Instanced shapes are templates with a content id: the worker sends each one once, in
the result of the first plant that uses it, and every plant (any seed) that makes the
same shape refers to the same id. API version 3 (2026-11-30); version 2 replaced the
prototype's flat parameter keys with these structs.

`index.html` stays one standalone file: `node tools/build_page.js` copies `src/` into it
(edit `src/`, never the copies in the page), and `--check` fails if they differ.

This is the reference prototype for a C++ library; the page here is a snapshot of it.

MIT licence: see `LICENSE`.
