# The C++ core (cpp/)

The generator is being ported from JavaScript (`src/verdant-core.js`) to C++20 and built
to WebAssembly with plain clang: no Emscripten, no JavaScript runtime generated for it.
The module has no imports, so a few lines of JavaScript load it anywhere: a browser, a
worker, node. The worker will offer it as engine `"verdant-wasm"` (api/verdant.d.ts) behind
the same messages, so the page and other hosts don't change.

## Rule: the same plant, bit for bit

For the same parameters, the C++ core must output exactly what the JavaScript core does at
the same `BUILD_VERSION`. That is how the port is checked: every ported piece is compared
with its JavaScript, bit for bit, on many inputs (`cpp/test/parity.mjs`). Later, whole
plants are compared by their output hashes (`tools/compare_hashes.sh`). What makes that
possible:

- **Math.** `Math.sin`, `cos`, `tan`, `exp`, `log`, `pow`, `atan2` and the rest are V8's
  fdlibm. The port calls the same code (`cpp/src/fdlibm.cpp`, adapted from V8 12.4's
  `src/base/ieee754.cc`), never `<cmath>`'s, whose last bit depends on the C library.
  `cpp/src/jsmath.hpp` adds where JavaScript differs from C: `Math.round` rounds halves up,
  `max` and `min` take NaN and -0 as JavaScript does, and `hypot` is V8's (scaled, Kahan
  summed). `sqrt`, `floor` and the like are exact everywhere.
- **No reordering.** Built with `-ffp-contract=off` and without `-ffast-math`. So `a*b+c`
  rounds twice, as in JavaScript, and nothing is reassociated. Each expression is ported
  in the order JavaScript evaluates it.
- **Integers as JavaScript has them.** `x >>> 0` and `x | 0` are `js::toUint32` and
  `js::toInt32` on doubles. The PRNG keeps its state as a double, as the JavaScript does.

**Browsers disagree on Math's last bit.** Node 22 (V8 12.4) and Firefox use fdlibm. Current
Chrome (checked on Chromium 158) uses correctly rounded functions for nearly all of them:
sin, cos, tan, exp, log, atan2, acos and the rest match a 200-bit reference on every
input tried. fdlibm is 1 ulp off on 3–25% of inputs. Safari uses the system's maths. So the
JavaScript core already builds slightly different plants in different browsers. The C++
core doesn't: it carries its own maths and gives the same plant everywhere. It follows
fdlibm because that is what node, and with it the tools and their plant hashes, runs.
Switching to correctly rounded functions later (for example LLVM libc's, as V8 is doing)
is a change to `fdlibm.cpp` alone. It would match current Chrome instead, and any other
correctly rounded library.

## Building

```
cpp/build.sh            # build/verdant-core.wasm, build/verdant-test.wasm
cpp/build.sh native     # also a native build (any compiler), to run the code off wasm
node cpp/test/parity.mjs
```

The build needs clang and wasm-ld 16 or later, a wasm32-wasi sysroot and libc++ for it. On
Debian and Ubuntu: `apt install clang lld wasi-libc libc++-dev-wasm32
libclang-rt-dev-wasm32`. The wasi-sdk release works too (`WASI_SYSROOT`).

How it gets to no imports:

- It is a reactor with no start files: a library with no `main`.
- It links libc++'s headers but not its library. `src/rt.cpp` gives `new`/`delete` (over
  wasi-libc's malloc, which grows memory itself) and libc++'s abort hook. Both trap.
- It is built with `-fno-exceptions -fno-rtti`. Nothing touches stdio, files or clocks.
- libc++'s compiled library isn't linked: it would bring `strtod` and stdio. The core uses
  header-only parts: `vector`, `array`, `optional`, `map`, `string_view`, and `sort` with
  a comparator. `std::string`, `unordered_map` and `to_string` aren't available; using
  one fails the link, so nothing slips in.
- The host calls `_initialize()` once after instantiating (the WASI reactor convention):
  it runs the static constructors.

The result is a few kilobytes so far. The exports are C functions (`vd_*`). The host
copies inputs into memory from `vd_alloc` and reads outputs back as typed arrays over
`memory.buffer`.

## SIMD and threads

**SIMD** (wasm `simd128`) is on by default. Every current browser has it: Chrome and Android
since 91, Firefox since 89, Safari and iOS since 16.4 (2023). `SIMD=0 cpp/build.sh` makes a
build without it for older devices, which a loader can pick with a feature test. Clang's
vectoriser never changes the arithmetic here (no fast-math, no FMA), so both builds give
the same bits (parity passes on each). Hand-written SIMD must keep that too: lanes do
independent work, and nothing is reassociated or fused. Relaxed SIMD (with its fused
multiply-add) stays off.

**Threads** are possible in every current browser, phones included, but have a cost:

- Wasm threads need a `SharedArrayBuffer`. A page only gets one when it is cross-origin
  isolated: served with `Cross-Origin-Opener-Policy: same-origin` and
  `Cross-Origin-Embedder-Policy: require-corp`. GitHub Pages can't set headers, so the hosted
  page would need a service worker that adds them. Pages that embed third-party content
  can find the headers awkward.
- Without Emscripten the runtime is ours: the `wasm32-wasi-threads` target, one worker per
  thread instantiating the same module over the shared memory, stacks and thread-local
  storage set up per thread, and atomics to wait.

So the plan is:

1. Build single-threaded first.
2. Keep the core ready for threads: no mutable globals, all state in a context passed down,
   work split into independent jobs (each axis already has its own seeded stream).
3. Add a threaded build later, used only when `crossOriginIsolated` is true, and
   single-threaded otherwise.

Threads can't change the plant either: jobs write to their own slots and are merged in a
fixed order. Meanwhile, hosts already get parallelism across plants by running several
workers, each with its own instance.

## Layout

| File | What |
|---|---|
| `cpp/src/fdlibm.cpp`, `fdlibm.hpp` | V8's fdlibm, the transcendental functions |
| `cpp/src/jsmath.hpp` | JavaScript's `Math` (and ToInt32/ToUint32) over it |
| `cpp/src/base.hpp` | Section 1 of the core: PRNG, hash32, V3, transport frames, colours |
| `cpp/src/mesh.hpp` | Keyed colours (`Col`, up to 6 keys) and `MeshBuf` |
| `cpp/src/params.gen.hpp` | Generated: `Params`, one field per flat key with the same name (`auto` is `auto_`), the enums, defaults |
| `cpp/src/field.hpp` | Section 2: `LightField3D`, `FoliageLight` (float32 cells, as the JavaScript) |
| `cpp/src/support.hpp`, `.cpp` | Section 2: supports, `querySurface`, `supportMesh`; `plantYear` |
| `cpp/src/organs.hpp`, `.cpp` | The organ meshes (blade, frond, peltate, tubes, sleeve, sheath, tendril, bend) and their context `LeafCtx` (the JavaScript's `X`); `DrawSource` for the leaf draws |
| `cpp/src/organset.hpp`, `.cpp` | Parametric organ sets (`OrganSet`, `Organ`, `LightKeys`, `CrownAnchor`) and their evaluation: `evalOrganSet`, `evalOrgan`, `organSetBounds`, `organLight`, crowns, `expandOrgans` |
| `cpp/src/fnref.hpp` | `FnRef`, a non-owning closure reference for the context's callbacks |
| `cpp/src/params.hpp`, `.cpp` | Decoding the packed parameters; `orderSettings` |
| `cpp/js/params-pack.js` | Generated: `packParams(cfg)`, a flat cfg as the module's input |
| `cpp/tools/gen_params.mjs` | Generates both from `src/verdant-core-params.d.ts` and `DEFAULTS` |
| `cpp/src/pack.cpp`, `pack.hpp` | Output packing (`src/verdant-output.js` packPlant): streams, quantised instance sets, tubes, organ sets, templates, materials, bounds |
| `cpp/src/pool.cpp` | The last few twig-cluster pools (by a hash of the reference tree's parameters), and a pool as bytes for the host to keep |
| `cpp/src/tape.hpp` | `Tape`: the output as ops (values, arrays, objects) and typed arrays, for the glue to read back |
| `src/verdant-wasm.js` | The glue: packs the flat parameters, calls `vd_generate`, reads the tape into PlantOutput and Templates, adds template ids and the plant key |
| `cpp/src/core.cpp` | The module's exports (`vd_*`) |
| `cpp/src/rt.cpp` | The wasm runtime: new/delete, traps |
| `cpp/test/*_exports.cpp` | Test exports, built into `verdant-test.wasm` only |
| `cpp/test/parity.mjs` | Compares them with the JavaScript core |
| `cpp/test/grow-parity.mjs` | growPlant pass by pass against the JavaScript (probes 1–9; `pool` mode) |
| `cpp/test/pack-parity.mjs` | The whole output (plant and templates) against `VerdantOutput.packPlant`, value for value |
| `cpp/test/native_main.cpp` | The native build's entry |

## Order of the port

The JavaScript core is about 6,300 lines. `growPlant` alone is about 4,400 of them: one
function whose passes share local state. The port goes in this order. At each step the
new C++ is compared with the JavaScript before the next step starts.

1. **Foundations.** Done: math, PRNG, hash32, V3, frames, sRGB.
2. **Data.** Done. Port these as types:
   - Keyed colours: 3k numbers, a plain colour counting in every key.
   - `MeshBuf`, with its optional streams (keys, timelines, origins, anchors).
   - The flat configuration: the 321 keys from `src/verdant-params.js`, as a struct with
     names generated from `DEFAULTS`, so `cfg.leafSize` reads as in JavaScript.

   The parameters' struct-to-flat mapping stays in JavaScript at first and moves to C++
   later.
3. **Section 2.** Done. The voxel light field, supports and obstacle queries
   (`buildSupport`, `querySurface`, `supportMesh`), and `plantYear`.
4. **Organ meshes.** Done. `polyTube`, `leafTube`, `frondMesh`, `peltateMesh`, `sleeveMesh`,
   `sheathMesh`, `bladeMesh`, `tendrilMesh`, `bendMesh`. Each is a pure function of its
   inputs: compare the meshes.
5. **Organ evaluation.** Done. `evalOrgan`, `evalOrganSet`, `organSetBounds`, crowns. This is
   also what the page calls per frame for recorded organs, so it is the first piece worth
   switching over early.
6. **growPlant** (done), split at its passes into functions over a shared `Growth` state:
   - the axis growth simulation, year by year
   - shading and shedding
   - the pipe model
   - wood tubes and meshes
   - foliage placement and instances
   - flowers and fruit
   - organs recorded over time

   Each pass is checked by comparing the state it leaves (hashed) with the JavaScript's at
   the same point. The JavaScript gets matching hooks for that; they change no output.
7. **After growth.** Done. Materials, crop bend, seasons, cluster pools and instance
   expansion (lines 5797 to the end).
8. **Output packing.** Done. `src/verdant-output.js` (quantised instances, templates,
   bounds) in C++, onto a tape (`cpp/src/tape.hpp`) that `src/verdant-wasm.js` reads back
   into the API's objects. Without libc++ there is no number formatting, so the C++ groups
   templates by an FNV of their content and the glue computes the API's ids
   (`VerdantOutput.templateId`) and the plant key (`plantKey`), and leaves out templates
   the receiver holds. One difference: a recorded organ's `key` (the JavaScript core's
   cache key, read by no viewer) is not sent.
9. **The worker.** Done. `src/verdant-worker.js` runs only the module and answers as
   `engine: "verdant-wasm"`. It reports each pass as `progress`: the module imports
   `vd_on_pass`, called synchronously mid-build, and the worker posts it there and then.
   Twig-cluster pools: the module keeps the last three. Each new one goes to the host as
   bytes (`vd_on_cluster_pool`, `clusterPool`), and a replacement worker takes them back
   (`clusterPools`, `vd_adopt_pool`). A standalone page (`tools/build_page.js`) carries
   the module inlined. `node cpp/test/pack-parity.mjs` checks, on all 34 presets, that the
   output and the passes equal the JavaScript's, and that an adopted pool grows the same
   plant.

The worker now runs only the C++ core. The JavaScript core (`src/verdant-core.js`) is
still loaded for the steps below, and is the reference the parity tests compare against
until they are replaced.

## Retiring the JavaScript core

What still uses `src/verdant-core.js`, and where each goes:

1. **Parameters.** `DEFAULTS`, `VIEW_ONLY`, `BUILD_VERSION`, `LATERAL` and
   `orderSettings` move to `src/verdant-params.js` (data and the parameter layer, not the
   generator). `cpp/tools/gen_params.mjs` reads them there.
2. **Recorded organ sets on the page.** The page evaluates them each frame
   (`evalOrganSet`, `organBase`, `organLight`, `crownPlace`, and `packBlade`/`packFrond`
   for the GPU path). They move into a page-side instance of the module. A recorded
   set's `form` becomes the module's own bytes (the `OrganSet` serialized, like a pool),
   and the module exports the evaluation over a loaded form. This changes the API's
   `RecordedOrganSet.form` from a plain object to an opaque buffer.
3. **Small page helpers.** `plantMaterials` (live material edits) and `cropWeightAt`
   become module exports.
4. **No worker.** The page's fallback build runs the module on the page thread.
5. **Tests and tools.** The parity tests become golden output hashes per preset
   (`compare_hashes.sh`), recorded before the JavaScript core goes. The dev tools that
   grow plants through `VerdantCore` (`axischeck`, `tendrilcheck`, `instplay`,
   `tubecheck`, `organcheck`, `gltf.js` and others) move to the module, or are dropped.
6. Then `src/verdant-core.js` and `verdant-output.js`'s `packPlant` and `stream` are
   deleted. `verdant-output.js` keeps the API's decoders, `templateId` and `plantKey`.
