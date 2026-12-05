# The C++ core (cpp/)

The generator was ported from JavaScript (the former `src/verdant-core.js`) to C++20 and
is built to WebAssembly with plain clang: no Emscripten, no JavaScript runtime generated
for it. It is now the only core: the worker runs it (engine `"VerdantWasm"`,
api/Verdant.d.ts) and the page holds an instance of its own (recorded organ sets,
materials, building without a worker). The module imports only two progress hooks, so a
few lines of JavaScript load it anywhere: a browser, a worker, node.

## Rule: the same plant, bit for bit

For the same parameters, the C++ core output exactly what the JavaScript core did at
the same `BUILD_VERSION` (17): every ported piece was compared with its JavaScript, bit
for bit, on many inputs, then whole plants, all 34 presets (the parity tests, in the
history before the JavaScript core was removed). Those plants' hashes are now the
reference (`cpp/test/Golden.mjs`), and pages are compared by their output hashes
(`tools/CompareHashes.js`). What made the bit-for-bit port possible, and still keeps the
plant the same everywhere:

- **Math.** `Math.sin`, `cos`, `tan`, `exp`, `log`, `pow`, `atan2` and the rest are V8's
  fdlibm. The core runs the same code: V8 12.4's `src/base/ieee754.cc`, fetched unchanged
  by the build (`cpp/third_party/v8`), never `<cmath>`'s, whose last bit depends on the C
  library.
  `cpp/src/JsMath.hpp` adds where JavaScript differs from C: `Math.round` rounds halves up,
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
JavaScript core built slightly different plants in different browsers. The C++
core doesn't: it carries its own maths and gives the same plant everywhere. It follows
fdlibm because that is what node, and with it the tools and their plant hashes, runs.
Switching to correctly rounded functions later (for example LLVM libc's, as V8 is doing)
is a change to `Fdlibm.hpp` and what the build fetches. It would match current Chrome instead, and any other
correctly rounded library.

## Building

Everything is built with CMake (3.24 or later), from `cpp/` (`CMakePresets.json`):

```
cmake --preset wasm   && cmake --build --preset wasm     # build/verdant-core.wasm (Ninja)
cmake --preset native && cmake --build --preset native   # the native library and verdant-check
node cpp/test/Golden.mjs                     # every preset against its recorded hashes
node cpp/test/Golden.mjs --write [presets]   # record the hashes of a deliberate change
node cpp/test/Native.mjs [verdant-check]     # a native build against the module, every preset
cmake --build --preset native --target format         # clang-format the core (format-check: CI's check)
cmake --preset native -DVERDANT_CLANG_TIDY=ON         # clang-tidy (cpp/.clang-tidy) as the core compiles
```

Nothing built or generated is in the repository. The build generates `Params.hpp`,
`ParamsPack.js` and the constants' C, JavaScript and TypeScript into `cpp/build/generated/`
(it needs node), and the page and the type checks read them there: build the module before
opening the page or running `tools/typecheck.sh`. `.github/workflows/build.yml` builds and
checks every platform (the module; Windows, macOS, Linux x64 and arm64 against it; Android)
and deploys the page, as one file, to GitHub Pages from `main`. A tag `v1.2.3` makes a
GitHub release of the npm package and a zip of each platform's library and headers, and
publishes the package to npm when the repository has an `NPM_TOKEN` secret.

Third-party code is fetched with FetchContent, pinned by SHA-256, at configure time: V8's
`ieee754.cc` and LICENSE (`cpp/third_party/v8` has the stand-ins for the V8 headers it
includes), and for the module the wasi-sdk 25 release for the host (clang, wasm-ld,
wasi-libc and libc++'s headers; `cmake/wasi-sdk.cmake`, or an installed one through
`WASI_SDK_PREFIX`). `FETCHCONTENT_FULLY_DISCONNECTED=ON` builds offline from what an earlier
configure fetched.

How it gets to no imports:

- It is a reactor with no start files: a library with no `main`.
- It links libc++'s headers but not its library. `src/platform/Wasm.cpp` gives `new`/`delete` (over
  wasi-libc's malloc, which grows memory itself) and libc++'s abort hook. Both trap.
- It is built with `-fno-exceptions -fno-rtti`. Nothing touches stdio, files or clocks.
- libc++'s compiled library isn't linked: it would bring `strtod` and stdio. The core uses
  header-only parts: `vector`, `array`, `optional`, `map`, `string_view`, and `sort` with
  a comparator. `std::string`, `unordered_map` and `to_string` aren't available; using
  one fails the link, so nothing slips in.
- The host calls `_initialize()` once after instantiating (the WASI reactor convention):
  it runs the static constructors.

The exports are the C functions of `cpp/include/Verdant.h` (`Verdant*`). The host copies
inputs into memory from `VerdantAlloc` and reads outputs back as typed arrays over
`memory.buffer`.

## Platforms

One C interface, `cpp/include/Verdant.h`, on every platform: the WebAssembly module and
native libraries (Windows, Linux, Android, macOS, any architecture), all from
`cpp/CMakeLists.txt`. Plain C, no platform attributes.

- **Nothing platform-specific in the headers or the core.** What differs per platform is in
  `src/platform/`: `Wasm.cpp` (the runtime above, and the host's hooks as the module's
  imports) and `Native.cpp` (the hooks as callbacks given to `VerdantSetHooks`). The core
  reaches them through `src/Host.hpp`. A broken invariant is `verdant::trap()`, which is
  `std::abort` (a trap in the module).
- **Exports are the build's.** The module exports the header's functions by name; a
  shared library is limited to them with `exports.map` (ELF), an exported-symbols list (Apple)
  or a `.def` written from the header (Windows).
- **The same plant everywhere.** Native builds compile as the module does: no contraction
  (`-ffp-contract=off`; MSVC's `/fp:precise` doesn't contract), no fast maths, SSE maths on
  32-bit x86. `test/Native.mjs` grows every preset with a native build (`verdant-check`,
  written in C, which also keeps the header plain C) and with the module and compares
  hashes of the plant, each recorded organ set at three ages, and the materials. Checked:
  x86-64 Linux with GCC and Clang, and aarch64 Linux (GCC, run under qemu), on every preset;
  a Windows x64 DLL cross-built with MinGW exports exactly the interface (not run).

## SIMD and threads

**SIMD** (wasm `simd128`) is on by default. Every current browser has it: Chrome and Android
since 91, Firefox since 89, Safari and iOS since 16.4 (2023). `-DVERDANT_WASM_SIMD=OFF` makes a
build without it for older devices, which a loader can pick with a feature test. Clang's
vectoriser never changes the arithmetic here (no fast-math, no FMA), so both builds give
the same bits (the golden hashes pass on each). Hand-written SIMD must keep that too: lanes do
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
| `cpp/src/Fdlibm.hpp` | V8's fdlibm, the transcendental functions (`ieee754.cc`, fetched) |
| `cpp/third_party/v8/` | Stand-ins for the V8 headers `ieee754.cc` includes |
| `cpp/src/JsMath.hpp` | JavaScript's `Math` (and ToInt32/ToUint32) over it |
| `cpp/src/Base.hpp` | Section 1 of the core: PRNG, hash32, V3, transport frames, colours |
| `cpp/src/Mesh.hpp` | Keyed colours (`Col`, up to 6 keys) and `MeshBuf` |
| `cpp/build/generated/src/Params.hpp` | Generated by the build: `Params`, one field per flat key with the same name (`auto` is `auto_`), the enums, defaults |
| `cpp/src/LightField.hpp` | Section 2: `LightField3D`, `FoliageLight` (float32 cells, as the JavaScript) |
| `cpp/src/Support.hpp`, `.cpp` | Section 2: supports, `querySurface`, `supportMesh`; `plantYear` |
| `cpp/src/OrganMesh.hpp`, `.cpp` | The organ meshes (blade, frond, peltate, tubes, sleeve, sheath, tendril, bend) and their context `LeafCtx` (the JavaScript's `X`); `DrawSource` for the leaf draws |
| `cpp/src/OrganSet.hpp`, `.cpp` | Parametric organ sets (`OrganSet`, `Organ`, `LightKeys`, `CrownAnchor`) and their evaluation: `evalOrganSet`, `evalOrgan`, `organSetBounds`, `organLight`, crowns, `expandOrgans` |
| `cpp/src/FnRef.hpp` | `FnRef`, a non-owning closure reference for the context's callbacks |
| `cpp/src/PlantParams.hpp`, `.cpp` | Decoding the packed parameters; `orderSettings` |
| `cpp/build/generated/js/ParamsPack.js` | Generated by the build: `packParams(cfg)`, a flat cfg as the module's input |
| `cpp/tools/GenerateParams.mjs` | Generates both from `src/VerdantFlatParams.d.ts` and `DEFAULTS` (CMake runs it) |
| `cpp/src/Pack.cpp`, `Pack.hpp` | Output packing (`src/VerdantOutput.js` packPlant): streams, quantised instance sets, tubes, organ sets, templates, materials, bounds |
| `cpp/src/ClusterPool.cpp` | The last few twig-cluster pools (by a hash of the reference tree's parameters), and a pool as bytes for the host to keep |
| `cpp/src/Form.cpp` | A recorded organ set as bytes (`RecordedOrganSet.form`), and read back |
| `cpp/src/ByteStream.hpp` | `ByteWriter`, `ByteReader`: the bytes of pools and forms |
| `cpp/src/Tape.hpp` | `Tape`: the output as ops (values, arrays, objects) and typed arrays, for the glue to read back |
| `src/VerdantWasm.js` | The glue: packs the flat parameters, calls `VerdantGenerate`, reads the tape into PlantOutput and Templates, adds template ids and the plant key; a recorded set's form held and evaluated (`form`), the materials (`materials`) |
| `cpp/include/Verdant.h` | The C interface, every platform's |
| `cpp/include/VerdantConstants.hpp` | The constants and enums the core shares with its hosts (tape ops, buffer types, decode errors, strides, times), written once: `enum class` and `UPPER_SNAKE` constants |
| `cpp/tools/GenerateConstants.mjs` | Makes its C (`VerdantConstants.h`), JavaScript (the global `VerdantConstants`) and TypeScript versions in `cpp/build/generated/` (CMake runs it) |
| `cpp/src/Core.cpp` | Its functions (`Verdant*`) |
| `cpp/src/Host.hpp` | The host's hooks, as the core calls them |
| `cpp/src/platform/Wasm.cpp` | The module's runtime (new/delete, traps, `_initialize`) and hooks (imports) |
| `cpp/src/platform/Native.cpp` | A native library's hooks (`VerdantSetHooks`) |
| `cpp/CMakeLists.txt`, `CMakePresets.json` | Every build: the module and the native libraries, fetching third-party code |
| `cpp/cmake/wasi-sdk.cmake` | The module's toolchain (wasi-sdk, fetched) |
| `cpp/exports.map` | A native library's exports on ELF |
| `cpp/test/Golden.mjs`, `golden.json` | Every preset's output, recorded organ sets (evaluated at 8 ages, placed for the page's shaders) and materials against recorded hashes; an adopted pool grows the same plant |
| `tools/VerdantNode.js` | The module and its scripts in node, for the tests and tools |
| `cpp/test/Native.mjs`, `VerdantCheck.c` | A native build against the module, every preset |

## Order of the port

The JavaScript core was about 6,300 lines. `growPlant` alone was about 4,400 of them: one
function whose passes share local state. The port goes in this order. At each step the
new C++ is compared with the JavaScript before the next step starts.

1. **Foundations.** Done: math, PRNG, hash32, V3, frames, sRGB.
2. **Data.** Done. Port these as types:
   - Keyed colours: 3k numbers, a plain colour counting in every key.
   - `MeshBuf`, with its optional streams (keys, timelines, origins, anchors).
   - The flat configuration: the 321 keys from `src/VerdantParams.js`, as a struct with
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
8. **Output packing.** Done. `src/VerdantOutput.js` (quantised instances, templates,
   bounds) in C++, onto a tape (`cpp/src/Tape.hpp`) that `src/VerdantWasm.js` reads back
   into the API's objects. Without libc++ there is no number formatting, so the C++ groups
   templates by an FNV of their content and the glue computes the API's ids
   (`VerdantOutput.templateId`) and the plant key (`plantKey`), and leaves out templates
   the receiver holds. One difference: a recorded organ's `key` (the JavaScript core's
   cache key, read by no viewer) is not sent.
9. **The worker.** Done. `src/VerdantWorker.js` runs only the module and answers as
   `engine: "VerdantWasm"`. It reports each pass as `progress`: the module imports
   `VerdantOnPass`, called synchronously mid-build, and the worker posts it there and then.
   Twig-cluster pools: the module keeps the last three. Each new one goes to the host as
   bytes (`VerdantOnClusterPool`, `clusterPool`), and a replacement worker takes them back
   (`clusterPools`, `VerdantAdoptPool`). A standalone page (`tools/BuildPage.js`) carries
   the module inlined. `pack-parity.mjs` checked, on all 34 presets, that the output and
   the passes equalled the JavaScript's, and that an adopted pool grows the same plant.

## The JavaScript core, retired

`src/verdant-core.js` is gone. What used it, and where each went:

1. **Parameters.** `DEFAULTS`, `VIEW_ONLY`, `LATERAL` and `orderSettings` are in
   `src/VerdantParams.js` (the parameter layer, `globalThis.VerdantParams`).
   `cpp/tools/GenerateParams.mjs` reads `DEFAULTS` there. The build version is the module's
   (`VerdantBuildVersion`), which the plant key takes.
2. **Recorded organ sets on the page.** A recorded set's `form` is the module's own bytes
   (`cpp/src/Form.cpp`: the `OrganSet` serialized, like a pool; API 17). The page holds
   an instance of the module and loads each form (`VerdantFormLoad`): its mesh at any age
   (`VerdantFormEvaluate`), and for its shaders the leaves on axes (`VerdantFormAxis`, their rows
   at x: `VerdantFormAxisPlace`, with `organBase` and `organLight`) and a crown's fronds
   (`VerdantFormCrown`, `VerdantFormCrownPlace`, with `crownPlace`). Before the JavaScript
   went, `form-parity.mjs` checked these against `evalOrganSet` and the page's own
   packing, bit for bit, on every preset at 8 ages.
3. **Small page helpers.** The materials for live edits are `VerdantMaterials`;
   `cropWeightAt` is an output reader in `src/VerdantOutput.js`.
4. **No worker.** The page builds with its own instance of the module.
5. **Tests and tools.** The parity tests became golden hashes per preset
   (`cpp/test/Golden.mjs`), recorded while the C++ core matched the JavaScript. The tools
   load the module (`tools/VerdantNode.js`); those that read the JavaScript core's
   internals were dropped (tools/README.md).
6. `src/VerdantOutput.js` keeps the API's readers: `templateId`, `plantKey`, the
   instance and tube decoders, `cropWeightAt`.

Comments in `cpp/src` cite the JavaScript core by function and line (`src/verdant-core.js
lines 3570-4449`): what each piece was ported from, in the history before its removal.
