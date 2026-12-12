# Definition files

What the core shares with its hosts is written once, in a definition file (`*.vdef`), and
generated for each language by `verdant-gen` (`cpp/tools/verdant-gen`) as the build needs
it:

| Definition | Generated (in `cpp/build/generated/`) |
|---|---|
| `api/VerdantConstants.vdef` | `include/VerdantConstants.hpp` (the core's), `include/VerdantConstants.h` (C), `api/VerdantConstants.d.ts`, `api/VerdantConstants.json` |
| `api/PlantParams.vdef` | `src/ParamList.inc` and `src/ParamEnums.hpp` (the core's table of parameters and their enums), `api/PlantParams.d.ts`, `api/PlantParams.schema.json` |

Every generated file starts with a comment naming its definition and saying not to modify
it (JSON, which has no comments, says so in the schema's `$comment`), and is left
read-only. None is committed. To change one, change the definition and build.

## In CMake

```cmake
include(cmake/VerdantGenerate.cmake)
verdant_generate(verdant-params DEFINITION ${root}/api/PlantParams.vdef
  CPP ${gen}/src/ParamEnums.hpp PARAM_LIST ${gen}/src/ParamList.inc
  TS ${gen}/api/PlantParams.d.ts SCHEMA ${gen}/api/PlantParams.schema.json)
```

`verdant_generate(<target> DEFINITION <file> [C ...] [CPP ...] [PARAM_LIST ...] [TS ...]
[JSON ...] [SCHEMA ...])` adds a custom target that makes the named outputs; what uses
them depends on it. A file whose text is unchanged is left alone, so what includes it is
not rebuilt. verdant-gen is a program for the machine that builds: a native build builds
it first; a cross build (WebAssembly, Android, another architecture) builds it with the
host's compiler, or uses `VERDANT_GEN_EXECUTABLE`.

`verdant-gen <file.vdef> --name <name> --check <preset.json>...` checks presets against the
parameters' definition, as the schema does (the `presets-follow-definition` test).

## The language

```
// The file's own comment: the first lines, up to a blank line. Every output repeats it.

namespace verdant        // the C++ namespace
prefix Verdant           // the C and TypeScript names' prefix

// A comment right above a declaration (no blank line between) is its documentation, in
// every output.
enum TapeOp : u8 {       // numeric: shared by value (C enum, TypeScript Constants, JSON)
  Null = 0
  // a member's own comment
  False = 1
}

enum Phyllotaxis { Spiral Distichous Decussate Whorled }   // named: written by name

const ORGAN_STRIDE: i32 = 44
const YEARS_NEVER: f64 = 1e9

// Linear RGB, 0..1 each.
type Rgb = rgb           // a built-in, named for the outputs

struct PlantParams @params {
  seed: f64 = 40921
  age01: f64 = 1 @range(0.08, 1) @core(ontogenyAge)
  orders: OrderParams[] @orders
  environment: Environment
}

ts {
export type VerdantPreset = VerdantParamsPatch & { view?: VerdantView };
}
```

**Fields.** `name: type = default`, then attributes.
- Types: `f64`; `bool`; `tristate` (`Auto`, `No`, `Yes`); `rgb` or its alias (a default
  written `"#rrggbb"`, sRGB); an enum; a struct (no default); `T[]` with `@orders`.
- `T?`: null is a value (auto). `name?:` the field may be absent and has no default.
- `@range(min, max)`: a number's documented range; the schema enforces it.
- `@core(member)`: the core's name for it, where that differs.
- `@wholePlant`: inside the orders, read for the whole plant from `orders[0]`.

**Structs.**
- `@params`: the root of a plant's parameters. Its leaves, depth first, are the core's
  packed fields in order. Its patch types (`VerdantParamsPatch`, `VerdantOrderPatch`) are
  generated with it.
- `@orders` (on its field): `orders[0]` is the element struct in full, `orders[k]` a patch
  of it for order k and above (`Order` scope; `@wholePlant` fields `WholePlant`).
- `@options`: a host's options, read beside the parameters (`Option` scope), packed after
  them.
- `@page`: a page's own values, saved with presets and skipped by the core (`View`, under
  `view`).

**`ts { ... }`** is TypeScript written as is, up to a line holding only `}`: for a type
the other declarations can't say.
