# Definition files

What the core shares with its hosts is written once, in a definition file (`*.vdef`), and
generated for each language by `verdant-gen` (`cpp/tools/verdant-gen`) as the build needs
it:

| Definition | Generated (in `cpp/build/generated/`) |
|---|---|
| `api/VerdantConstants.vdef` | `include/VerdantConstants.hpp` (the core's), `include/VerdantConstants.h` (C), `api/VerdantConstants.d.ts`, `api/VerdantConstants.json` |
| `api/PlantParams.vdef` | `src/ParamList.inc` and `src/ParamEnums.hpp` (the core's table of parameters, their enums and their lists), `api/PlantParams.d.ts`, `api/PlantParams.schema.json` |
| `api/PlantOutput.vdef` | `include/VerdantOutput.h` (the output block's C structs and accessors), `api/PlantOutput.d.ts` and `api/PlantOutput.mjs` (its readers) |
| `api/Verdant.vdef` | `include/Verdant.h` (the C interface), `api/Verdant.d.ts`, `api/Verdant.mjs` (the module's loader and the worker's client) and `api/VerdantWorker.mjs` (the worker) |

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
[JS ...] [WORKER ...] [JSON ...] [SCHEMA ...] [DEFAULTS ...] [DEPENDS ...])` adds a custom target that makes the named outputs; what uses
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
enum DecodeError : u8 {  // numeric: shared by value (C enum, TypeScript Constants, JSON)
  None = 0
  // a member's own comment
  Short = 1
}

enum Phyllotaxis { Spiral Distichous Decussate Whorled }   // named: written by name

const ORGAN_STRIDE: i32 = 44
const YEARS_NEVER: f64 = 1e9

// Measured reflectance per linear sRGB primary, 0..1 each.
type Albedo = rgb        // a built-in, named for its meaning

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
  written `[r, g, b]`, linear, never sRGB text); an enum; a struct (no default); `T[]` with
  `@orders`; a fixed array `T[N]` or a list `T[]` (below).
- `T?`: null is a value (auto). `name?:` the field may be absent and has no default.
- `@range(min, max)`: a number's documented range, or each channel's for a colour; the
  schema, the preset check and the core enforce it.
- `@chroma(redLow, redHigh, blueLow, blueHigh)`: on a colour, a green (green its largest
  channel) keeps its red and blue within these shares of the green, as measured for the
  tissue; the preset check and the core enforce it, the docs say it.
- `@core(member)`: the core's name for it, where that differs.
- `@wholePlant`: inside the orders, read for the whole plant from `orders[0]`.
- `@upTo(N)`: on a host option's number (`f64`, in an `@options` struct), a number or a list
  of 1 to N of them (`number | number[]`; the schema's `anyOf`). The first is the field's
  member, the k-th a packed field of its own, `name[k]` (the core's member the field's with
  k: `outlineToleranceM1`), null where the list is shorter; one number given is a list of it
  alone.

**Structs.**
- `@params`: the root of a plant's parameters. Its leaves, depth first, are the core's
  packed fields in order. Its patch types (`VerdantParamsPatch`, `VerdantOrderPatch`) are
  generated with it.
- `@orders` (on its field): `orders[0]` is the element struct in full, `orders[k]` a patch
  of it for order k and above (`Order` scope; `@wholePlant` fields `WholePlant`).
- Arrays, both plant-wide (neither inside the orders):
  - `T[N]`, a fixed array: `f64[N]` a vector of N numbers (written whole, `[x, y, z]`, or
    null if `T[N]?`; default `null` or `[...]`), `Struct[N]` up to N of a struct (default
    `[]`, every element the struct's defaults, or a JSON list of fewer than N objects, each
    the members of an element that differ from the struct's defaults: numbers, enum members
    and booleans, `[{"kind": "Distant"}]`). A list given whole replaces the list: each
    element given starts from its default (the default list's there, else the struct's), and
    those given null or past the list take the struct's defaults. Each number is a packed
    field of its own, `path[k]` (`environment.lights[1].positionM[2]`), the core's member
    the field's with its element's number (`@core(light)`, `@core(position)`:
    `light1Position2`).
  - `T[]` without `@orders`, a list of any length: `T` a struct of numbers, its fields
    `f64`, `f64[N]` or `f64[N][M]` (the one place `[N][M]` is allowed), each required, with
    no default (`@range` on one bounds each of its numbers). The list has no default (empty
    unless a patch gives it, and then given whole). It is packed after the orders as its
    length and each element's numbers; the core holds it in `PlantParams.lists`
    (`ParamLists`, with its element struct, in `ParamEnums.hpp`).
- `@options`: a host's options, read beside the parameters (`Option` scope), packed after
  them.
- `@page`: a page's own values, saved with presets and skipped by the core (`View`, under
  `view`).

**`ts { ... }`** is TypeScript written as is, up to a line holding only `}`: for a type
the other declarations can't say.

## Records: the output block

A definition holding `record`s describes a block of plain data the core writes and hosts
read in place: `--c` writes its C structs, `--ts` its TypeScript types, `--js` an ES module
of readers.

```
// Two corners.
record Bounds { min: f64[3]; max: f64[3] }

record Template {
  id: hash64
  kind: TemplateKind          // a named enum: u8 in the block, its name in TypeScript
  lods: TemplateMesh?[]       // a list of optional records
  needleWidth?: f64           // may be absent
  template: TemplateId @c(templateId)   // its C name, where the name is a C or C++ word
}

record Blade { kind: "blade"; rows: u32 }   // a literal: in the types, not the block
union OrganSet { Blade Frond }

record PlantResult @root { plant: PlantOutput; templates: Template[] }
```

**The block.** It starts with `VerdantBlock { byteCount; root }`; every offset counts from
the block's start, so it can be copied or sent whole, and 0 is no offset (absent). The library
holds a block in parts of `PART_BYTES` (`VerdantOutputPart`; a small block is one part): a host
joins them in its own memory, as the generated module does. Each
field's C type, size and offset are fixed by the definition (explicit padding, checked by
`VERDANT_LAYOUT` asserts), the same on every platform and in WebAssembly.
- Scalars `u8` `u16` `u32` `u64` `i8` `i16` `i32` `f32` `f64` `bool` (a u8), in place.
  `hash64` is a u64; TypeScript reads it as 16 hexadecimal digits.
- `T[N]`: N in place. `T[]`: `{offset, count}`. `string`: `{offset, length}`. `index`:
  `{offset, count, width}` (u16 or u32 indices).
- A union: `{kind, offset}`, kind the variant's position.
- `T?` (or `name?:`): a list, string, index or union in place, offset 0 for absent; any
  other T a u32 offset to it.

**Readers.** C: `Verdant<Record>Get<Field>(block, record, &count)` for what a field points
to, `Verdant<Union>As<Variant>(block, value)` (null for another variant), and
`Verdant<Root>Of(block)` for each `@root` record. TypeScript: `read<Root>(block)` gives the
root as plain objects, scalar lists as typed-array views of the block (f64 lists as
number[]), absent fields left out and absent list elements null.

## Functions: the interface

A definition holding `function`s describes a library's interface. Each is a C function
(`Verdant.h`), a function of the module loaded in a thread (`Verdant.mjs`'s `load`) and a
call of the worker's client (`VerdantClient`), with the same arguments in the same order:
the worker is the module behind messages, not another interface.

```
import "PlantOutput.vdef" c "VerdantOutput.h" ts "./PlantOutput"   // its names, looked up

// What the host hears while a function runs.
event Progress(pass: string, fraction: f64)

// doc
function Generate(params: json @ts(ParamsPatch), playback: bool = true, knownTemplates: TemplateId[] = []) -> PlantResult @events(Progress) @latest
function FormLoad(form: bytes) -> u32 @local
```

- Arguments: `bool`, `u32`, `f64`, `hash64` (or an alias of one), `json`, `bytes`, a list of
  hash64, and in an event `string`. In C a json, bytes or string argument is a pointer and
  its `Length`, a list a pointer and its `Count`. `= value` lets JavaScript leave it out;
  C takes every argument. `@ts(Type)` is a json argument's TypeScript type (a string of
  JSON is taken too).
- Results: a `@root` record (C: a block; JavaScript: the record, read), `T?` for one that
  may be absent (null), `bool`, `u32`, `json` (C: its text and `*length`; JavaScript:
  parsed) or `f32[]` (C: the floats and `*count`; JavaScript: a Float32Array). A call that
  fails returns null; `VerdantError` says why, and JavaScript throws it.
- `@events(A, B)`: what it may send while it runs. In C, the callbacks given to
  `VerdantSetEvents`; in the module, the imports `env.VerdantOn<Event>`; in JavaScript,
  handlers passed last (`{ progress(pass, fraction) {} }`); from the worker, messages
  carrying the call's id.
- `@local`: the module's own (state that stays in one instance, as loaded forms): no worker
  message.
- `@latest`: a worker keeps only the newest call waiting; one it replaces is answered
  `cancelled`.

Every interface also has `VerdantAlloc` and `VerdantFree` (memory a host writes inputs
into), `VerdantError`, `VerdantOutputFree` and `VerdantOutputPart` (an output block's parts:
one of more than `PART_BYTES` comes in parts, joined in the host's memory). The exports are these and the definition's
functions (CMake reads the `function` lines).
