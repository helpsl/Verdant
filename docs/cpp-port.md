# The C++ core (cpp/)

The generator was ported from JavaScript (the former `src/verdant-core.js`) to C++20 and
is built to WebAssembly with plain clang: no Emscripten, no JavaScript runtime generated
for it. It is now the only core: a worker runs it (engine `"VerdantWasm"`,
the package's `VerdantWorker.mjs`) and a page can hold an instance of its own (recorded organ sets,
materials, building without a worker). The module imports only two progress hooks, so a
few lines of JavaScript load it anywhere: a browser, a worker, node. Those lines (the
worker and its client) live with the page, in helpsl/spider-net
(`verdant-host`); this repository holds no script.

## Rule: the same plant, bit for bit

For the same parameters, the C++ core output exactly what the JavaScript core did at
the same `BUILD_VERSION` (17): every ported piece was compared with its JavaScript, bit
for bit, on many inputs, then whole plants, all 34 presets (the parity tests, in the
history before the JavaScript core was removed). Those plants' hashes are now the
reference, carried forward through every deliberate change since (`cpp/test/golden.txt`:
each preset's hashes, which every platform's build must give). What made the bit-for-bit port possible, and still keeps the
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
ctest --test-dir build/native -j 8                       # every preset against its recorded hashes
cmake --preset wasm -DVERDANT_CHECK=ON && cmake --build --preset wasm && ctest --test-dir build/wasm -j 8
                                                         # the same from WebAssembly (verdant-check.wasm, run by wasmtime)
cmake --build build/native --target golden-record        # record the hashes of a deliberate change
build/native/verdant-check --record test/golden.txt ../presets/oak.json    # or of some presets
cmake --build --preset wasm --target package-files       # the release's package, in build/package
cmake --build --preset native --target format         # clang-format the core (format-check: CI's check)
cmake --preset native -DVERDANT_CLANG_TIDY=ON         # clang-tidy (cpp/.clang-tidy) as the core compiles
```

Nothing built or generated is in the repository, and nothing but CMake and the compiler
runs in the build: verdant-gen (`cpp/tools/verdant-gen`, built first) writes what the
definition files in `api/` define into `cpp/build/generated/` (`cmake/VerdantGenerate.cmake`,
docs/definitions.md). `.github/workflows/build.yml`
builds and tests every platform (the module, under wasmtime; Windows, macOS, Linux x64 and
arm64; Android is built only). Publishing a GitHub release (tag `v1.2.3`) attaches the
package (`cmake/Package.cmake`: the module, `Verdant.h`, the types, the constants and the
presets) and a zip of each platform's library and headers to it, and publishes the package
to npm when the repository has an `NPM_TOKEN` secret.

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

The exports are the C functions of `Verdant.h` (generated from `api/Verdant.vdef`) (`Verdant*`). The host copies
inputs into memory from `VerdantAlloc` and reads outputs back as typed arrays over
`memory.buffer`; the package's generated `Verdant.mjs` does both.

## Platforms

One C interface, `Verdant.h` (generated from `api/Verdant.vdef`), on every platform: the WebAssembly module and
native libraries (Windows, Linux, Android, macOS, any architecture), all from
`cpp/CMakeLists.txt`. Plain C, no platform attributes.

- **Nothing platform-specific in the headers or the core.** What differs per platform is in
  `src/platform/`: `Wasm.cpp` (the runtime above, and the events as the module's
  imports) and `Native.cpp` (the events as callbacks given to `VerdantSetEvents`). The core
  reaches them through `src/Host.hpp`. A broken invariant is `verdant::trap()`, which is
  `std::abort` (a trap in the module).
- **Exports are the build's.** The module exports the definition's functions by name; a
  shared library is limited to them with `exports.map` (ELF), an exported-symbols list (Apple)
  or a `.def` written from the definition (Windows).
- **The same plant everywhere.** Native builds compile as the module does: no contraction
  (`-ffp-contract=off`; MSVC's `/fp:precise` doesn't contract), no fast maths, SSE maths on
  32-bit x86. `verdant-check` (written in C, which also keeps the header plain C) grows
  every preset and compares hashes of the plant, each recorded organ set at eight ages, the
  materials and the site with those recorded (`test/golden.txt`); built as a WASI program
  from the module's sources and flags, it holds WebAssembly to the same lines. Checked:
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
| `api/PlantParams.vdef` | The parameters, defined once: the generated `ParamList.inc` (one a row: the field the core reads, its kind, default and documented name) and `ParamEnums.hpp` (their enums) |
| `cpp/src/Params.hpp` | `Params` (a member per row), the field table and the packed form's hash, all from that list |
| `cpp/src/ParamsJson.cpp` | The parameters read from JSON by their documented names, and packed; a JSON number as the nearest double |
| `cpp/src/LightField.hpp` | Section 2: `LightField3D`, `FoliageLight` (float32 cells, as the JavaScript) |
| `cpp/src/Support.hpp`, `.cpp` | Section 2: supports, `querySurface`, `supportMesh`; `plantYear` |
| `cpp/src/OrganMesh.hpp`, `.cpp` | The organ meshes (blade, frond, peltate, tubes, sleeve, sheath, tendril, bend) and their context `LeafCtx` (the JavaScript's `X`); `DrawSource` for the leaf draws |
| `cpp/src/OrganSet.hpp`, `.cpp` | Parametric organ sets (`OrganSet`, `Organ`, `LightKeys`, `CrownAnchor`) and their evaluation: `evalOrganSet`, `evalOrgan`, `organSetBounds`, `organLight`, crowns, `expandOrgans` |
| `cpp/src/FnRef.hpp` | `FnRef`, a non-owning closure reference for the context's callbacks |
| `cpp/src/PlantParams.hpp`, `.cpp` | Decoding the packed parameters; `orderSettings` |
| `cpp/src/Pack.cpp`, `Pack.hpp` | Output packing: streams, quantised instance sets, tubes, organ sets, templates, materials, bounds |
| `cpp/src/ClusterPool.cpp` | The last few twig-cluster pools (by a hash of the reference tree's parameters), and a pool as bytes for the host to keep |
| `cpp/src/Form.cpp` | A recorded organ set as bytes (`RecordedOrganSet.form`), and read back |
| `cpp/src/ByteStream.hpp` | `ByteWriter`, `ByteReader`: the bytes of pools and forms |
| `cpp/src/Block.hpp` | `BlockWriter`: the output as one relocatable block of the structs `api/PlantOutput.vdef` defines |
| `api/Verdant.vdef` | The interface, every platform's: its functions and events, generated as `Verdant.h` and the package's module, worker and client (docs/definitions.md) |
| `api/VerdantConstants.vdef` | The constants and enums the core shares with its hosts (decode errors, strides, times), written once; generated as `VerdantConstants.hpp` for the core and C, TypeScript and JSON for hosts |
| `cpp/tools/verdant-gen/`, `cpp/cmake/VerdantGenerate.cmake` | The definition files' generator and the CMake function that runs it (docs/definitions.md) |
| `cpp/src/Core.cpp` | Its functions (`Verdant*`) |
| `cpp/src/Host.hpp` | The events, as the core calls them |
| `cpp/src/platform/Wasm.cpp` | The module's runtime (new/delete, traps, `_initialize`) and events (imports) |
| `cpp/src/platform/Native.cpp` | A native library's events (`VerdantSetEvents`) |
| `cpp/CMakeLists.txt`, `CMakePresets.json` | Every build: the module and the native libraries, fetching third-party code |
| `cpp/cmake/wasi-sdk.cmake` | The module's toolchain (wasi-sdk, fetched) |
| `cpp/exports.map` | A native library's exports on ELF |
| `cpp/cmake/Package.cmake`, `package.json.in`, `PackageReadme.md` | The release's package |
| `cpp/test/VerdantCheck.c`, `golden.txt` | Every preset's plant, recorded organ sets (evaluated at 8 ages, placed for a host's shaders), materials and site against recorded hashes; an adopted pool grows the same plant. One CTest test a preset |

## Order of the port

The JavaScript core was about 6,300 lines. `growPlant` alone was about 4,400 of them: one
function whose passes share local state. The port goes in this order. At each step the
new C++ is compared with the JavaScript before the next step starts.

1. **Foundations.** Done: math, PRNG, hash32, V3, frames, sRGB.
2. **Data.** Done. Port these as types:
   - Keyed colours: 3k numbers, a plain colour counting in every key.
   - `MeshBuf`, with its optional streams (keys, timelines, origins, anchors).
   - The flat configuration: the 321 keys from the host's `VerdantParams.js`, as a struct with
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
8. **Output packing.** Done. the host's `VerdantOutput.js` (quantised instances, templates,
   bounds) in C++. (It first went onto a tape of ops that the host read back into the API's
   objects; since API 34 it is one block of plain structs, `api/PlantOutput.vdef`, with the
   template ids, the plant key and the playback selection made in C++ too.) Without libc++ there is no number formatting, so the C++ groups
   templates by an FNV of their content and the glue computes the API's ids
   (`VerdantOutput.templateId`) and the plant key (`plantKey`), and leaves out templates
   the receiver holds. One difference: a recorded organ's `key` (the JavaScript core's
   cache key, read by no viewer) is not sent.
9. **The worker.** Done. the host's `VerdantWorker.js` runs only the module and answers as
   `engine: "VerdantWasm"`. It reports each pass as `progress`: the module imports
   `VerdantOnPass` (now `VerdantOnProgress`), called synchronously mid-build, and the worker posts it there and then.
   Twig-cluster pools: the module keeps the last three. Each new one goes to the host as
   bytes (`VerdantOnClusterPool`, `clusterPool`), and a replacement worker takes them back
   (`clusterPools`, `VerdantAdoptPool`). Since API 34 the worker is generated from
   `api/Verdant.vdef` and ships with the module, each message a function. A standalone page carries
   the module inlined. `pack-parity.mjs` checked, on all 34 presets, that the output and
   the passes equalled the JavaScript's, and that an adopted pool grows the same plant.

## The JavaScript core, retired

`src/verdant-core.js` is gone. What used it, and where each went:

1. **Parameters.** The core holds its own (`api/PlantParams.vdef`: each field, its
   default and its documented name) and reads them from JSON. A page's flat form of them
   (one key a control) is the host's, in its `VerdantParams.js`. The build version is the module's
   (`BUILD_VERSION` in `Core.cpp`), which the plant key, made by the core, takes.
2. **Recorded organ sets on the page.** A recorded set's `form` is the module's own bytes
   (`cpp/src/Form.cpp`: the `OrganSet` serialized, like a pool; API 17). The page holds
   an instance of the module and loads each form (`VerdantFormLoad`): its mesh at any age
   (`VerdantFormEvaluate`), and for its shaders the leaves on axes (`VerdantFormAxis`, their rows
   at x: `VerdantFormAxisPlace`, with `organBase` and `organLight`) and a crown's fronds
   (`VerdantFormCrown`, `VerdantFormCrownPlace`, with `crownPlace`). Before the JavaScript
   went, `form-parity.mjs` checked these against `evalOrganSet` and the page's own
   packing, bit for bit, on every preset at 8 ages.
3. **Small page helpers.** The materials for live edits are `VerdantMaterials`;
   `cropWeightAt` is an output reader in the host's `VerdantOutput.js`.
4. **No worker.** The page builds with its own instance of the module.
5. **Tests and tools.** The parity tests became golden hashes per preset
   (`cpp/test/golden.txt` now), recorded while the C++ core matched the JavaScript. The tools
   load the module (a node loader); those that read the JavaScript core's
   internals were dropped .
6. the host's `VerdantOutput.js` keeps the API's readers: `templateId`, `plantKey`, the
   instance and tube decoders, `cropWeightAt`.

Comments in `cpp/src` no longer refer to the JavaScript core; the history before its
removal shows what each piece was ported from.
