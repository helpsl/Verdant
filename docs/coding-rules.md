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
- The C API's names start with `Verdant` (`VerdantSetEvents`, `VerdantFormEvaluate`), with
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
- One name per concept across C++, the d.ts, the hosts and the docs. When the core calls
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
- Colours in parameters are physical: albedo (the share of light a surface reflects) and
  transmittance, per linear sRGB primary, written `[r, g, b]`, each 0..1 and within the range
  measured for that tissue (`@range`). Never sRGB hex. The output's colours are the same
  linear values, as glTF expects; the core keeps them internally to the byte.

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
  functions are listed there with their shapes (see `cpp/src/ParamsJson.cpp`).
- The d.ts documents every field with its unit, its range and when it is absent.

## The core (cpp/src)

**What it may use**
- No `std::string`, `std::unordered_map`, `std::to_string`, iostreams, or `printf` and
  friends. The module links libc++'s headers but not its compiled library. Text comes in
  as `std::string_view`, and numbers go out through `BlockWriter`/`ByteStream`.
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
- `ctest` must pass for the native build and the WebAssembly one: every preset grows to
  the hashes in `cpp/test/golden.txt` on both. CI checks this on every push.
- A preset's `plant=` hash is what it grows, not its key: a new API or generator version,
  or a parameter added at a default that changes nothing, leaves it alone. A golden that
  moves means that plant came out different.
- An intended change to the plants is recorded with the `golden-record` target, or taken
  from the `golden` artifact a failed CI run attaches, and lands with the change (a
  follow-up commit on its branch is fine: the PR is squashed), with the reason in the
  message. Say which presets moved and why.
- A change that should leave the plants alone must leave `cpp/test/golden.txt` alone.
- A new option defaults to the old behaviour. For example `flowersPerCluster = 1` keeps
  umbels as they were.

## The API
- The API outputs procedural data: tubes, instances, organ sets and support shapes. Turning
  a plant into triangles is not part of it; a host does that (spider-net's
  `verdant-host/VerdantMesh.js` and `tubes-to-mesh.js` are the reference).
- `api/Verdant.vdef` (the functions and events) and `api/PlantOutput.vdef` (what they
  return) are the contract. A change to either bumps `API_VERSION` and adds a line to its
  changelog.
- A parameter is one documented field of `api/PlantParams.vdef`, with its unit in the name,
  its default and, for a number, its range. The core's table, `PlantParams.d.ts` and the
  JSON Schema are generated from it; nothing generated is edited by hand or committed.
- A constant or enum a host needs is declared in `api/VerdantConstants.vdef`, not in a
  header.
- No scripts here: the build, the tests and the packaging are CMake and C++. What a
  browser needs to run the module lives with the page, in spider-net.

## Presets
- Each preset opens with a comment naming the species or cultivar (Latin name in
  brackets) and describing its habit, leaves, flowers and fruit in a sentence or two, as a
  field guide would.
- Sizes, counts and colours are taken from the real plant. A value chosen for looks rather
  than botany gets a trailing comment saying so.
- After changing a preset, look at it in the page (spider-net) at its default view and
  close up.

## Repository
- Build outputs (`cpp/build/`, built pages, `.wasm`) are never committed.
- Commit messages: a one-line summary of the effect, then a short body saying why, if it
  isn't obvious.
- Before pushing: `--target format`, the native build, and `ctest -R` for the presets and
  checks the change is about. Pushing a branch runs every platform's build, the full
  suites (native and WebAssembly), clang-tidy and the format check on GitHub; a PR is
  opened once its branch's run is green. Run a full suite locally only to chase a
  failure.
