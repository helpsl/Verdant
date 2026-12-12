# Verdant

Procedural plants from a general botanical growth model: the C++ generator as a
WebAssembly module, `verdant-core.wasm`.

The module has no imports but two hooks (`env.VerdantOnPass`, `env.VerdantOnClusterPool`)
and exports the C interface in `Verdant.h`:

1. Write a plant's parameters as JSON, holding only what differs from the defaults
   (`PlantParams.d.ts` documents each and `PlantParams.schema.json` checks them;
   `presets/` holds example plants, each file's `params`), into memory from `VerdantAlloc`.
2. `VerdantParamsFromJson` packs them; `VerdantGenerate` grows the plant.
3. Read the output back from the tape (`VerdantTapeOps`, `VerdantTapeChars`,
   `VerdantTapeBuffer`): a `PlantOutput`, as `Verdant.d.ts` lays it out. `VerdantTapeOp`
   in `VerdantConstants.h` says how a value is written.

The module is the whole generator. A host supplies what runs it: a worker, a reader for
the tape, whatever draws the plant.
