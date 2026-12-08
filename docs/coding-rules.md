# Coding rules

The rules the tools can't check. `cpp/.clang-format` sets the layout and `cpp/.clang-tidy`
sets the identifier casing and the static checks (every warning is an error). This file
covers what a name or comment should say, what the core may use, and how the output, the
API and the presets are kept.

## Names

**Casing**
- C++ (the casing clang-tidy checks): types, enum members and free functions `PascalCase`;
  methods, members, variables and parameters `camelCase`; `constexpr` and static
  constants `UPPER_SNAKE`; namespaces `lower_case`.
- JavaScript: functions, methods and variables `camelCase`; classes and the scripts'
  globals (`VerdantOutput`, `VerdantMesh`) `PascalCase`; constants `UPPER_SNAKE`.
- The C API's names start with `Verdant` (`VerdantSetHooks`, `VerdantFormEvaluate`), with
  no snake_case.

**Say what it is**
- A name says what the thing is or does in the plant's terms: `peduncleDirection`,
  `rayTipRgb`, `stalkAppear`, `capitulumRadius`. Avoid `dir2`, `tmp`, `data`, `val`,
  `helper`, `info` and `manager`.
- Single letters only where the maths uses them: `x`, `y`, `z` for coordinates; `t` and
  `u` for a parameter along something; `i`, `j`, `k` for indices; `a`, `b` for a pair being
  mixed. Anything that lives beyond a few lines gets a full name.
- Don't encode the type (`vecSide`, `dLength`, `bVisible`). Encode the unit or range
  instead (below).
- Booleans read as a fact: `hasCap`, `compound`, `curPlayback`, `isOwner`.
- A function that computes a value is named for the value (`SupportPrimitives`,
  `tubeReaches`, `liveInstances`). A function that makes or changes something is named for
  the act (`emitPetal`, `addShootTube`, `uploadMesh`, `forgetUnused`).
- One name per concept across C++, JavaScript, the d.ts and the docs. When the core calls
  a stalk a `Stalk`, the API, the viewer and the docs call it a stalk too.

**Botanical words and units**
- Use the botanist's word when there is one: phyllotaxis, peduncle, capitulum, ray floret,
  pinna, petiole, culm, scape, sheath, stolon, cyme, umbel. A reader who knows plants
  should recognise every parameter.
- A parameter's name ends with its unit or range: `M` (metres), `Deg`, `Years`, `Mps2`,
  `KgPerM3`, `01` (a fraction from 0 to 1), `Ratio` (relative to a named size), `Count`,
  `Prob01`. For example `insertionAngleDeg`, `apicalDominance01`, `peduncleLengthM`,
  `budBreakProb01`.
- Inside the core: lengths in metres, angles in radians (degrees only at the parameter
  boundary), growth time in years, the season as a fraction of the year (0 = early spring).
- Colours in parameters are sRGB hex (`rgb('#2c0710')`). Colours in the output are linear
  RGB, as glTF expects.

## Constants
- A tuning value gets a named `UPPER_SNAKE` constant when it is used more than once, has a
  meaning worth naming (`RAY_TIP_LIGHTEN`, `SHEATH_LENGTH_STEP`, `UMBEL_RING_STEP`), or
  would surprise a reader inline.
- A one-off botanical proportion may stay inline (clang-tidy's magic-number check is off
  for this reason), with a short comment when it isn't obvious, as in
  `0.044 * headScale  // the ray's base off the disc's rim`.

## Comments
- Comment only what the code can't say: why, the botany behind a number, a unit, an
  invariant, a trap. Don't narrate the next line.
- Keep them short: a phrase or a sentence, lower case unless it starts a block. Name the
  thing, then say it: `// the tips a lighter shade of the ray's own hue`.
- No history in code. Comments don't mention what code used to do or what replaced it;
  that belongs in commit messages.
- No filler: no "Note that", "This function...", "Helper to...", "Simply", "Basically", or
  restating the name.
- A file starts with one block saying what it is for and what it needs. A module's public
  functions are listed there with their shapes (see `src/VerdantMesh.js`,
  `docs/tubes-to-mesh.js`).
- The d.ts documents every field with its unit, its range and when it is absent.

## The core (cpp/src)

**What it may use**
- No `std::string`, `std::unordered_map`, `std::to_string`, iostreams, or `printf` and
  friends. The module links libc++'s headers but not its compiled library. Text comes in
  as `std::string_view`, and numbers go out through `Tape`/`ByteStream`.
- Nothing platform-specific in the core or its headers. Platform code lives in
  `cpp/src/platform/` (`Wasm.cpp`, `Native.cpp`). No V8 or other third-party declarations
  leak into our headers.

**Output identical everywhere**
- Maths goes through `js::` (`JsMath.hpp`, fdlibm): `js::Sin`, `js::Pow`, `js::Round`,
  `js::Min`, `js::Max`. Don't call `std::sin` and friends. `sqrt`, `fabs`, `floor`, `ceil`,
  `trunc` and `fmod` are exact and may be used directly.
- Floating-point expressions keep their order. Don't regroup a sum or hoist a product for
  speed: the plant's bits depend on it, and the native and wasm builds must agree.
- Loops that step a `double` counter stay `double`. An integer counter visits different
  values.
- Randomness comes only from the seeded generators the grower already threads through. A
  new draw goes at the end of a sequence, or in its own stream, so existing plants don't
  shift.

**When the output changes**
- `node cpp/test/Native.mjs` must report every preset the same in native and wasm.
- An intended change to the plants is recorded with `node cpp/test/Golden.mjs --write`, in
  the same commit as the change, with the reason in the message.
- A change that should leave the plants alone must leave `cpp/test/golden.json` alone.
- A new option defaults to the old behaviour. For example `flowersPerCluster = 1` keeps
  umbels as they were.

## The API and the page
- The API outputs procedural data: tubes, instances, organ sets and support shapes. Turning
  a plant into triangles is not part of it; that lives in `src/VerdantMesh.js` (the page's
  Export .glb button and the tools) and in `docs/tubes-to-mesh.js` as a reference.
- `api/Verdant.d.ts` is the contract. A change to the output or the options bumps
  `ApiVersion`, adds a line to its changelog, and updates the worker's `apiVersion`.
  `bash tools/typecheck.sh` must pass.
- JavaScript files start with `// @ts-check` (the mesher's `// @ts-nocheck` is the
  exception). Scripts work both as a browser global and as a Node module, as
  `src/VerdantMesh.js` does.
- The viewer keeps antialiasing on.

## Presets
- Each preset opens with a comment naming the species or cultivar (Latin name in
  brackets) and describing its habit, leaves, flowers and fruit in a sentence or two, as a
  field guide would.
- Sizes, counts and colours are taken from the real plant. A value chosen for looks rather
  than botany gets a trailing comment saying so.
- The page's label in `PRESET_GROUPS` names the plant as a gardener would:
  `Dahlia 'Yellow Hammer'`, `Black Elder`.
  Each preset sits in the one group that says what kind of plant it is.
- After changing a preset, look at it in the page at its default view and close up.

## Repository
- Build outputs (`cpp/build/`, built pages, `.wasm`) are never committed.
- Commit messages: a one-line summary of the effect, then a short body saying why, if it
  isn't obvious.
- Before pushing: build wasm and native, `--target format`, `tools/typecheck.sh`,
  `cpp/test/Native.mjs`, and `cpp/test/Golden.mjs` (with `--write` only for an intended
  change).
