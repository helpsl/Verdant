# Growth playback: working notes (2026-12-02)

Work in progress: playing a plant's growth back from one generation, with no
regeneration as the Time slider moves. These notes carry the state between sessions;
the decisions behind them are in the Verdant repo (`docs/PLAN.md` §5.4.6).

## Decided by the user

- **Wood:** done (API 10, `PlantOutput.tubes`; `docs/tubes.md`). Every axis ever grown,
  shed ones too. Points are 28 bytes with six (time, radius) keys. `tools/tubecheck.js`
  passes on every preset with wood, with twig clusters off.
- **Everything ever grown plays back:** every leaf, flower and fruit the plant grew, each
  with the years it appears and falls, as already done for shed branches, plus twig
  cluster templates per age band. One generation then plays the whole plant's growth.

## Where it stands

- **Wood:** tubes (API 10), drawn by the page (`VS_TUBE`; T for the wood mesh).
- **Leaves, needles, juvenile foliage: done (API 11, `InstanceSet.life`).** The core emits
  every one the plant ever carried with its [appear, gone) years, solved through the date
  blend (`leafI`, `juvI`, `tipI` in PASS 4; `playbackPrep` in PASS 1A keeps the history
  dates, each node's crown-time child, each axis's death, and an early shoot's bare time
  on a 24-age grid). Gone ones sit apart in `st.gone` / `res.leafSetsGone`, so the core's
  sets are the plant at the age and every tool and hash sees what it did. A node's
  foliage is drawn in pieces: before, while and after its side shoots stand (spurs grow
  only where none does). A site on a growing tip shows from when the tip passes it.
  Gone leaves sit on the wood (`pbR`) and are sized by the leaf size at the middle of
  their life. They are shaded by the foliage then too (`lightInst`: the light field
  rebuilt at the nearest eighth of the life, `foliageAt` from PASS 1A, made as needed):
  under the grown crown's shade a played-back young tree was visibly darker than one
  built at its age (apple at 0.5; the build about 10% slower). Mesh foliage stays at the age (the user, 2026-12-02).
- **instplay** (`old` plant at 1, shown at each age by its life): oak leaves only/extra
  0/0 at 0.25 and 0.5, 6/2 of 334k at 0.75; apple 0/0, 0/0, 1/1; bush 0/0, 2/0, 17/0.
  Juvenile: a few per age (the sprays' shape grows with age: templates per age band).
  Leaf bases still move 16 to 140 mm (bark), sizes match after the set-wide uniform.
- **Changed at the age (deliberate):** each juvenile site draws from its own leaf stream
  (it took whatever the last node left, so its season and variant changed with age):
  presets with juvenile foliage hash differently from before. Nothing else changes:
  bush, apple, birch hashed identical before this last change.
- **The Time slider plays back (2026-12-02).** On a branching plant whose foliage is all
  instances (`foliageInstanced`: simple flat leaves, needles; not compound, tubular,
  thick leaves) and whose wood is round, the page builds the plant at full age once and draws it at
  the growth time (`growYears`, from Time or Age): no rebuild while either moves (oak,
  apple: 0 builds over a scrub). Tubes take `uGrow`; instance sets test their years in
  the vertex shader (`uLifeMode` 1: life in the bend's slot, sets that don't bend; 2:
  the appear year in the record's spare byte 23, flowers and fruit that bend); leaves
  scale by the leaf size for the age (`uLeafScale`), twig clusters grow in over a tenth
  of the life (`uGrowIn`). Each LOD level's share of a set is kept in appear order, in classes by
  lifespan (`LIFE_CLASS`): the instances alive at the growth time are one range per class
  (binary searches on the appear years and the running latest gone year: `drawRanges`),
  drawn from an offset (streams bound from the range's first instance; WebGL 2 has no
  base instance). Moving Time sorts nothing; the LOD sort runs only when the eye moves,
  a few ms a frame (`SORT_MS`). Play, frame JS time (headless): oak median 0.5 ms, worst
  9 ms (was 60 ms at the window re-sorts); apple median 1.5, worst 7 ms (tip-anchored
  flowers and fruit: tube tip paths decoded once, `tubePath`). Leaf triangles drawn
  against those alive: oak 45.5 y 245k / 243k, 70.5 y 1.87M / 1.65M. Tube segments and single-level instance sets
  (twig clusters' wood, flowers, fruit) are kept in the order they form or appear, and
  only the prefix formed by the growth time is drawn. Oak, triangles drawn, played back
  against rebuilt at the age: 20.5 y 5,948 / 5,942; 45.5 y 392k / 375k; 70.5 y
  3.23M / 2.94M (twig clusters); 100 y equal. Meshed leaves and stalks (the full-age plant's) show only at
  the age and after 0.7 of maturity. Engine Inspection's checkbox "Time Plays One Plant
  Back" turns it off (rebuild at each age, exact). Others rebuild as before.
- **Parametric organs (API 12, docs/parametric-organs.md):** a rosette's flat blades
  are output as their inputs over the growth time and drawn by `VS_ORGAN` at
  `organNow()`, exact at every age. Rosettes with a trunk (palm, banana) play back with
  their crown on its tip and their flowers dated; the others rebuild for their flowering
  parts.
  API 13: other laminae (tubular, peltate, torn) and crown leaves as `recorded` sets,
  evaluated by the core in the page (re-evaluated as Time moves where under 25 ms).
- Flowers and fruit carry the year their site first flowers (node formed and the onset
  key: `site.appear`); twig clusters the years their root axis stands.
- `tools/instcheck.js` checks the life stream (days); `tools/instplay.js` plays back.
- **Hashes (2026-12-02, session start against the 18:37 build, old preset values):** 32
  presets identical; spruce and pine differ only in their needle sets' order (the
  instances, sorted, hash the same: needle templates are made as needles are emitted,
  and the gone ones now make some first). The later changes (compound leaves as
  instances, each flowering site's own draws, the baobab) change those presets on purpose.
- **Hashes (2026-12-02 evening, bde3273 against 9575421, all 34 presets):** 30
  identical; cactus and opuntia differ on purpose (spines as instances); spruce and pine
  differ only in the needle sets' order (their sets sorted hash the same: 14,640 and
  2,373 instances). The page smoke test (29 presets built and scrubbed through Time)
  shows no errors.

## What instplay found (twig clusters off)

- **"Only young" leaves** are leaves the young plant carries that have fallen by full
  age (oak at 0.75: 227,555 of 333,982). Emitting everything ever grown adds exactly
  these. Counted over the life, leaf positions ever carried are ×1.4 to ×2.3 of those at
  the age: bush 8,437 → 11,570, apple 11,756 → 17,015, oak 116,744 → 253,932, birch
  266,267 → 440,235, spruce 189,970 → 390,969.
- **Leaf size** grows with the plant's age (`leafMulA = mix(0.38, 1, age)`): young leaves
  are ×0.35 to ×0.86 of the old ones. That is one function of time per set, a uniform.
- **Leaf bases move** 5 to 50 mm (banyan up to 260 mm at 0.25), because a leaf sits at
  `nd.radius × 0.92` off the axis and rides the bark as it thickens.
- **Templates with age baked in:** `vernCoil = (1 - age)` (leaf curl), the needle
  template's stem-radius bucket, and juvenile stand-in sprays whose length grows with
  age (`mainL`). The juvenile sprays' wood is in the wood mesh.
- **Flowers and fruit:** the median move is about 10 mm (bark and crop), but sites at a
  shoot's apex ride the young plant's growing tip, up to 0.7 to 1 m from where the old
  plant has them (apple, orbital, cactus, lotus, banana, grass). Template variants change
  (apple at 0.75: 1,207 of 2,126). The causes: a site's onset key counts the sites kept
  on its axis (`nOn`), and the phenology draw (`phRNG`) is taken in site order, so both
  depend on which sites a given age keeps. Site picks ranked against the crown's height
  at the age (`inflHeightMin`, `inflHeightBias`) differ by age too.
- **Mesh foliage, out of reach of instances:** compound, peltate, tubular and thick
  leaves, and leaves near the ground, go into the leaves mesh (`canInstanceLeaf`). Rose
  has 4.9 million leaf-mesh vertices, baobab 426,000, fern 207,000, bamboo 550,000.
  Rosettes, ferns, palms' fronds, lettuce, cabbage and aloe scale the whole plant with
  age, with no dated nodes. Spur pegs, sheaths and tendrils are mesh too.

## Answered by the user (2026-12-02)

- **Shape baked into templates:** templates per age band (leaf curl, needle templates by
  stem radius, juvenile sprays), not mature shapes held through playback.
- **Flowers on growing tips:** anchor the instance to its tube's tip (the tube and
  point go in the record).
- **Mesh foliage:** leave it at the age for now.

- **Record:** as proposed (the user): `InstanceSet.life`, count × 2 unorm16, API 11.

Also to settle in code (no design choice): solve each leaf's on and off years through
the date blend, as the tubes do (`nd.t` is blended after PASS 1A; `nd.t0` is the
history date). For an ordinary node, full leaves show from `s·Y/(Y−T+s)` to
`(s+F)·Y/(Y−T+s)`, with F = foliage years, then cut by the fixed `bareFrom` and the
axis's death. `renewFrom` (early shoots) and `crownT` (juvenile foliage) are blended
too; `bareFrom` and `spurOff` are not.

## Order of work (advisor's plan, agreed)

1. ~~Leaves, needles and juvenile foliage~~ (done; left: age-band templates for leaf
   curl, needles by stem radius, juvenile sprays).
2. ~~Wire the Time slider to `uGrow`~~ (done, with flowers' and clusters' appear years).
   Compound leaves (pinnate, palmate) on axes are instances since (baobab, rose, tomato,
   bean play back). Twig clusters: a playback build turns them off (every twig plays back
   on its own; drawn, they saved nothing: oak 5.27M triangles without, 5.64M with, the
   build 5% slower); their own years stay in the output for other viewers.
   Flowers and fruit at an axis's apex ride its growing tip (InstanceSet.anchorTube: the
   page moves them on the CPU by tip(t) - tip(age) when t moves), and each site keeps its
   own draws at every age (onset key per node, phenology, fruit set, variant): instplay
   apple and bush flowers and fruit 0 only / 0 extra / 0 template at 0.5 and 0.75.
   A plant whose built foliage is mostly mesh all the same (pumpkin: leaves near the
   ground; bamboo: culm sheaths; grape: tendrils) rebuilds at each age (the page checks
   after a playback build: mesh leaf triangles over instanced ones).
   Gone leaves and needle shoots keep what they formed with: a needle shoot's template
   by its appear year's size, a compound leaf's by its curl then (0.05 and 0.1 steps).
   Juvenile sprays play back at their longest, each part from when the spray reached it.
   Spine clusters are instances too (BUILD_VERSION 9). A plant whose wood tubes can't
   show (ribbed or flat sections, nodal bulges: cactus, prickly pear) draws its wood
   mesh and rebuilds at each age (`woodAsTubes` in the page). The LOD sort runs as a
   job over frames (`sortStart` / `sortStep`), so a re-sort no longer stalls a frame
   (oak, a fast sweep: median 9.8 ms, p95 91 ms a frame in the headless test).
   Left:
   playback for the remaining mesh foliage (peltate, tubular, thick leaves, ground
   rosettes: they still rebuild; palm and banana now play back, docs/parametric-organs.md); (tried 2026-12-02 and dropped: a ground rosette drawn as the grown one
   scaled by the leaf size factor. Lettuce matched, but the size at young ages runs 4 to
   25% above that factor (echeveria worst; the crown radius isn't scaled with the
   leaves), a fern's fronds uncoil with age, an orchid sits on its board, and those
   rosettes rebuild in 2 to 50 ms anyway: fern (300 ms) and palm (150 ms) are the slow
   ones, and neither scales);
   (done 2026-12-03, API 14: the bark's light in playback, TubeSet.aoKeys, docs/tubes.md;
   it was the grown crown's at every age); tubes for ribbed and flat stems; leaf bases that move
   with bark growth (16 to 140 mm).
3. Flowers and fruit. A rosette's flowers and fruit (palm, banana) keep the grown crown's
   light in playback; instplay shows 0.39 / 0.22 / 0.03 off for palm and 0.11 / 0.25 for
   banana at 0.5 / 0.6 / 0.75. Left as it is (2026-12-03): the rebuilt plant's own value
   jumps with age (palm 0.56, 0.39, 0.15, 0.18; banana 0.81, 0.45, 0.70 at 0.5, 0.6,
   0.75, 1), because a crown-centre site is lit at one point inside the leaf cluster. A
   smoother light for those sites (several samples round the site) would change the
   hashes, and would be the thing to do before matching them.
   Since API 15 the lighting is the engine's: the plant's materials are glTF material
   objects and its baked AO is occlusion data (glTF's occlusion: indirect light only), which
   an engine with its own (SSAO, GI) may ignore; matching it more closely here is low priority.
4. ~~Clusters~~: off in playback builds (above).

## Checks

(The checks named here ran against the JavaScript core, removed at API 17; those tools
are in the history before it. The C++ core matched it bit for bit, and `cpp/test/golden.mjs`
now holds every preset to that output.)

`bash tools/typecheck.sh`;
`tools/tubecheck.js`, `tools/instcheck.js`, `tools/instplay.js`, `tools/pagerun.js
index.html <preset>`. Mesh hashes against a saved old page (`node tools/build_page.js
old.html` before the change; the page is split into files since 2026-12-02):
`HASH_SEASON=1 bash tools/compare_hashes.sh old.html index.html <dir>` (about an hour).
