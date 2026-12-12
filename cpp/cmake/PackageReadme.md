# Verdant

Procedural plants from a general botanical growth model: the C++ generator as a
WebAssembly module, `verdant-core.wasm`.

The module has no imports but two hooks (`env.VerdantOnPass`, `env.VerdantOnClusterPool`)
and exports the C interface in `Verdant.h`:

1. Write a plant's parameters as JSON, holding only what differs from the defaults
   (`PlantParams.d.ts` documents each and `PlantParams.schema.json` checks them;
   `presets/` holds example plants, each file's `params`), into memory from `VerdantAlloc`.
2. `VerdantParamsFromJson` packs them; `VerdantGenerate` grows the plant.
3. The result is one block in module memory (`VerdantBlock`: its byte count, then the
   root), valid until the next call. Copy `byteCount` bytes from it and read it with
   `readPlantResult` (`@helpsl/verdant/output`: `PlantOutput.d.ts`, `PlantOutput.mjs`),
   which gives the plant as typed-array views of the copy; in C, `VerdantOutput.h`
   declares its structs and accessors.

The module is the whole generator. A host supplies what runs it: a worker, whatever draws
the plant.
