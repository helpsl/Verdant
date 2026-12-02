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

- The page draws the wood as tubes (`VS_TUBE`; press T for the wood mesh), always at
  the plant's age. **The Time slider still regenerates.** It can't drive `uGrow` until
  foliage, flowers and fruit play back too, or a sapling would carry the mature crown.
- Not yet seen in a real browser: the shader compiles and links (glslang), and the page
  runs under `tools/pagerun.js`'s stand-in GL only.
- `tools/instplay.js` (new) pairs each instance of a plant made at 1 with the plant made
  at 0.25, 0.5 and 0.75, by origin. Origins come from debug-only tags
  (`hooks.instTags`, kept beside each set as `ids`, never output). It shows which age
  reads in the foliage and fruit passes matter.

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

## Open questions for the user (not yet asked)

1. **Record:** an optional per-set stream of appear and gone years beside `timeline`
   (count × 2 unorm16, 4 bytes an instance, absent when nothing changes), and the same
   per vertex for the meshes; API 11.
2. **Shape baked into templates** (leaf curl by age, needle templates by stem radius,
   juvenile sprays): keep mature shapes in playback, or templates per age band.
3. **Flowers on growing tips:** show a site only once its node forms (fixed place; a
   young plant flowers a little later than generating at that age shows), or anchor the
   instance to its tube's tip (needs the tube and point in the record).
4. **Mesh foliage:** a per-vertex years stream on the leaves and reproductive meshes
   (heavy: rose ×1.5 of 4.9 M vertices), make compound leaves instances, or leave mesh
   foliage at the age for now.

Also to settle in code (no design choice): solve each leaf's on and off years through
the date blend, as the tubes do (`nd.t` is blended after PASS 1A; `nd.t0` is the
history date). For an ordinary node, full leaves show from `s·Y/(Y−T+s)` to
`(s+F)·Y/(Y−T+s)`, with F = foliage years, then cut by the fixed `bareFrom` and the
axis's death. `renewFrom` (early shoots) and `crownT` (juvenile foliage) are blended
too; `bareFrom` and `spurOff` are not.

## Order of work (advisor's plan, agreed)

1. Leaves, needles and juvenile foliage on woody presets, with clusters off and no
   crop, until `instplay.js` shows the old plant reproducing every young one.
2. Wire the Time slider to `uGrow` for the tubes and those sets: the first thing
   visible.
3. Flowers and fruit.
4. Clusters last: pools are keyed by `ageQ`, but tubes skip cluster axes, so the default
   view won't play back fully until this lands.

## Checks

`node tools/build_page.js` after src edits, then `--check`; `bash tools/typecheck.sh`;
`tools/tubecheck.js`, `tools/instcheck.js`, `tools/instplay.js`, `tools/pagerun.js
index.html <preset>`. Mesh hashes against a saved old page:
`HASH_SEASON=1 bash tools/compare_hashes.sh old.html index.html <dir>` (about an hour).
