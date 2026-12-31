# Drawing Verdant's tubes

Verdant exports a plant's wood as **tubes** (`PlantOutput.tubes`, a `TubeSet`; the byte
tables are in `api/PlantOutput.vdef`, API 33), not as a mesh. Each tube is one axis of the
plant: a curve through points, a radius at each point, a parent it starts on. Nothing in a
set is a plant's alone: wires, pipes and ropes are tubes too. Engines draw them. This page
explains how, for any graphics API. Two references come with it, and both make the same
geometry:

- spider-net's `verdant-host/tubes-to-mesh.js`: a CPU conversion of a set to a triangle mesh. Use it when there
  is no GPU tube pass, or to keep or bake a mesh. It is not part of the API.
- The viewer (helpsl/spider-net, src/verdant-viewer: Tubes.ts's `UploadTubes`, `BakeTubes`,
  `PickTubes` and `TubeRanges`; Shaders.ts's `VsTube`, `FsTubeBake`, `FsTubeSel`): the
  reference WebGL2 renderer, with instancing and no compute.

spider-net's `verdant-host/VerdantMesh.js` (the page's .glb export, spider-net's `verdant-host/tools/Gltf.js`) and the picture tools use `tubesToMesh` for the wood. (The checks of the
CPU mesh against the generator's own wood mesh, and of growth playback and the packing,
ran against the JavaScript core, removed at API 17: `tubemesh.js` and `tubecheck.js` in
the history before it.)

## What is in a TubeSet

The set is **what is drawn**: a plant's, its wood at its age.

- **Tubes**, 16 bytes each: first point, points drawn (`count`), parent tube, the parent's
  point it starts at, its corners (a polygonal stem's; 0 round), branch order, cap kinds and
  flags (a root, a profiled cross-section). Tubes come thickest first (by the largest radius among a tube's points),
  whatever their order, but never before their parent: a viewer short of budget draws the
  first so many.
- **Points**, 16 bytes each, consecutive per tube from the base: position (unorm16 × 3 over
  the set's box), a frame normal (octahedral snorm8 × 2), one radius (unorm16 ×
  `radiusMax`), AO, tint, and the old wood's two lobes under limbs (snorm8 × 4).
- **Per-set values**: the decode ranges (`positionMin`, `positionRange`, `radiusMax`), the
  junction swells and the cross-section, the tint's colour stops, and an optional
  `loadOffset` stream (the crop's weight bends the wood).

A set is only shapes: wires and ropes are tubes too. How a plant's tubes sway is its
`PlantOutput.windRig`, tube for tube and point for point beside the set (see "Wind" below).
- **`growth`** (a `TubeGrowth`), optional: how the tubes came to be, for growth playback.
  See "The growth stream" below. A renderer that only draws the plant as generated never
  reads it.

Up to API 32 a point was 28 bytes and carried its history (when it formed, six radius
keys), a tube its death, and the set `age`, `years` and `timeMax`. At API 33 the history is
the growth stream's, and the age and years are `PlantOutput.age` and `years`: a set that
isn't a plant's has neither.

## The rules every renderer follows

Drawing a set needs no time logic: every tube draws its first `count` points, each at its
radius.

1. **A tube draws** its `count` points from `first`. One of count 0 draws nothing (with a
   growth stream: a tube shed by the age).
2. **Rings.** At each point:
   - tangent: `normalize(p[min(j+1, last)] - p[max(j-1, first)])`;
   - frame normal `n`: made square to the tangent;
   - `b = cross(tangent, n)`;
   - vertex `i` of `S` sides: `c + r (n cos θ + b sin θ)`, where `θ = 2π i / S`. The normal is
     the radial direction.

   `u = i / S` around the tube; `v` is the arc length.
3. **Caps** (bits in the tube record): round is three rings over 0.65 radii, leaning along
   the tangent, as the generator's own mesh does; flat is a fan.
4. **Joints.** A child's first point lies on its parent's axis, inside the parent. The
   parent's surface hides the overlap; nothing is stitched. Where the child comes out
   through the bark it grows out of it, vertex by vertex, from one seat (the parent's
   point, axis and surface there: its cross-section's radius toward each vertex, so a
   fluted, lobed, polygonal or ribbed parent's collar follows its shape; no search over
   other tubes): a collar and a fillet,
   more in the crotch and none where an even fork's outer flank runs on along its parent,
   so a fork meets in one union; its normal turned into the parent's; and over its
   collar the parent's bark (colour, AO, and the pattern placed in the parent's space),
   with the branch bark ridge and the collar's folds as shading (`TubeSet.junctionSwell`,
   `rootJunctionSwell`, `barkRidge`, `collarWrinkles`: the formulas are in the API's
   comments). The collar is 1.5 of the child's radii long, so it needs rings of its own:
   see Span under Level of detail.
5. **Cross-sections.** A tube is round unless its record's bit 5 says profiled: ribs, a
   pad, corners (a polygonal stem) or buttresses, and old wood's flutes, lumps and lobes
   under its limbs (`TubeSet.crossSection`; the formulas are in the API's comments). Old
   wood grows in with the radius (`oldWoodRadius`), so a young stem of a profiled tube is
   round; its flutes twist along the tube's length `v` and its lumps drift along it, and
   each point's two lobes (bytes 12..15) are interpolated along a segment as its radius is.
   A tube's corners are its own (an order's `stemCornerCount`) and take the place of ribs
   or a pad; they round off between `cornerRoundRadius`' two radii, as a stem lignifies. In
   growth playback a point's lobes show from the time its limbs began (the growth record's
   byte 15), growing in to the age, and a shed limb's while it lived, until the trunk grew
   over it (`TubeGrowth.shedLobes`). A flute's floor sees less sky: its AO is dimmed by the
   groove's own depth and width (a trench's view factor), not its colour.
6. **The crop.** Add `loadOffset × cropWeight(season)` to every point (`PlantOutput.cropLoad`;
   the same weight as the instances and meshes).
7. **Wind.** See "Wind" below: the tubes bend as bones, and the instances ride their
   points.

The last point of an axis still growing is its tip where it has got to, not a node: it is
drawn as any other point.

Decoding, in shading-language pseudo-code (little-endian 32-bit words, four a record;
every field lies within one word):

```
point P:
pos      = posMin + vec3(P.x & 0xffff, P.x >> 16, P.y & 0xffff) / 65535 * posRange
octUV    = snorm8((P.y >> 16) & 0xff), snorm8(P.y >> 24)
radius   = (P.z & 0xffff) / 65535 * radiusMax
ao, tint = (P.z >> 16) & 0xff, P.z >> 24                       (/ 255)
lobes    = snorm8(P.w bytes 0..3) * lobeMax                    (two lobes: x, y each)

tube T: first = T.x; count = T.y & 0xffff; parent = (T.y >> 16) | (T.z & 0xffff) << 16;
        parentPoint = T.z >> 16; corners = T.w & 0xff;         ((T.w >> 8) & 0xff is 0)
        order = (T.w >> 16) & 0xff; capStart = (T.w >> 24) & 3; capEnd = (T.w >> 26) & 3;
        root = (T.w >> 28) & 1; profiled = (T.w >> 29) & 1
```

Put the records on the GPU as they come: storage buffers, or integer textures where there
are none (the viewer uses RGBA32UI textures, 2048 texels a row: a texel a point, a texel
a tube). Decoding is a few shifts. Don't expand to floats.

## The growth stream: the set of time t

With `playback` (Generate's default) the set comes with its history,
`TubeSet.growth`. It is used for one thing only: to make **the set of an earlier time**
`t`, from 0 to `growth.age` (years since the plant began; `PlantOutput.age`). That set has
the same tubes and points, at the same indices, and is drawn by the rules above. So the
time logic lives in one place, the step that makes the set, and no drawing code knows of
it. With `playback` false there is no stream, and the set holds only the tubes standing at
the age.

- **Tubes**, 4 bytes each, tube for tube with the set's: the points the tube has, and its
  death. With a growth stream the set holds every tube the plant ever grew: one shed by
  the age has its points (where they were at its death) and `count` 0, so the set as it
  is still draws only the plant at its age.
- **Points**, 16 bytes each, point for point with the set's: when the point formed, the
  largest radius key, five key times and six key radii, and when its lobes under limbs begin.
- **`aoKeys`**, optional: pointCount × 4 unorm8, the point's AO at four earlier ages.
- **`shedLobes`**, optional: 12-byte records, a point's each, of the lobes under limbs shed by
  the age (none of them in the set itself): the point, its two lobes, and when they began,
  were shed and were grown over.
- `age`, `timeMax` and a `radiusMax` of its own (a shed branch's keys may pass the set's).

The set of time `t`:

1. **A tube stands** while `formed(first point) <= t < death`. Otherwise its count is 0.
2. **Its points formed by `t`** are the first `k + 1` (formed times rise along a tube: a
   binary search).
3. **The growing tip.** If point `k + 1` exists, it is drawn too (count `k + 2`), placed
   partway from point `k`: `mix(p[k], p[k+1], g)`, where
   `g = (t - formed[k]) / (formed[k+1] - formed[k])`. Its radius and frame are its own.
   A formed point never moves. An axis still growing at the age has its tip as its last
   point, formed at `age`, so the same rule ends at the set itself.
4. **Radius at `t`.** From the point's six keys: linear between keys, held before the
   first and after the last. `end = min(age, death)` turns the key bytes back into times.
5. **AO at `t`**: from `aoKeys` (see Shading).
6. **Lobes at `t`**: none before the point's limbs began (`lobesFrom`), then growing in
   linearly to the age; plus a `shedLobes` record's, rising from when they began to when
   shed and falling to none when grown over; the sum clamped to ±lobeMax.

Everything else (frame, tint, wind, the crop's move) is the set's. At `t >= age` the set
of `t` is the set.

```
growth point G:
formed    = (G.x & 0xffff) / 65535 * timeMax                   (key 0's time)
peak      = (G.x >> 16) / 65535 * growth.radiusMax             (the largest key's radius)
keyTime1..5 = formed + (G.y bytes 0..3, G.z & 0xff) / 255 * max(0, end - formed)
radius0..5  = peak * (G.z bytes 1..3, G.w bytes 0..2)^2 / 255^2
lobesFrom = (G.w >> 24) / 255 * age                            (lobes x clamp((t - lobesFrom) / (age - lobesFrom), 0, 1))

growth tube (one word W): points = W & 0xffff;
        death = (W >> 16) == 0xffff ? never : (W >> 16) / 65534 * age
```

`tubesAt(set, t)` in spider-net's `verdant-host/VerdantOutput.js` is the CPU reference: it returns a set with no
growth stream, its counts, tips' places, radii and AO as at `t`. A mesh of an earlier time
is `tubesToMesh(tubesAt(plant.tubes, t))`. The viewer does the same on the GPU, a point
and a tube at a time (the bake and the pick, below).

## Path 1: instancing, no compute

This fits WebGL2, GLES 3, D3D11-class hardware, or anything without indirect draws. It is
what the viewer does. Per frame, in three steps, with nothing done a tube on the CPU:

1. **Bake** (`BakeTubes`, `FsTubeBake`): a pixel a point, into float textures, the point's
   place (with the crop's move), radius and AO; from the set as it is, or from the growth
   stream at `t`.
2. **Pick** (`PickTubes`, `FsTubeSel`): a pixel a tube, into an RGBA16UI texture, what the
   tube is drawn as: its side count (0: not drawn), the points its segments span, whether
   its tip is drawn, and its point count now.
3. **Draw** (`VsTube`): segments and tips as instances from static lists.

Both passes are skipped while what they depend on stands still (the bake: the time and the
crop's weight; the pick: those and the view).

- **One instance per segment** (two points of a tube, or 4 or 16 apart for a far tube).
  The instance attribute is `(first point, tube)`. The vertex stream is empty: the vertex
  id is a ring and a side. A static index buffer per side count joins the rings.
- **One instance per tube tip** for its dome: the same idea with rings 0..3, at the tube's
  last point now (the pick's count).
- **A draw per side count, kind and step**, each over the same static instance lists, with
  its class and side count as uniforms. The vertex shader reads its tube's pick texel and
  collapses the instance (every vertex outside the clip volume, so the GPU drops its
  triangles) unless the tube was picked for the draw's class; also a segment
  starting at or past the tube's last point now. A plant playing growth back needs no new
  buffers, only the time uniform.
- **The lists are bounded, not rebuilt** (`TubeRanges`): per draw, a few searches or a pass over the tubes
  find the stretch of its list that can hold picked tubes. See Level of detail.
- **Cost.** Wood is a few hundred thousand segments at most (oak about 200,000 points with
  its shed branches, which a frame mostly skips). Per vertex, the shader reads four
  baked points, with no decoding of time.

## Path 2: GPU-driven

This fits Vulkan, D3D12, Metal, WebGPU, or an engine's own GPU-driven pipeline. The same
records feed a culling and expansion pass:

1. **Make the set of `t`**, if growth is played back: a compute pass over the points (the
   bake) and the tubes (their counts).
2. **Cull per tube** (or per run of segments) against the frustum and occlusion. Use a
   bound from its points and `radiusMax`, or a precomputed per-tube sphere. Drop tubes
   of count 0.
3. **Pick detail per tube or segment** from its projected radius: a side count, a ribbon,
   or a line.
4. **Write compacted instance lists and indirect draw arguments**, one per detail class
   (where Path 1 collapses instances in the vertex shader instead). Or, with mesh
   shaders, have one workgroup expand a run of segments into a meshlet (for example 16
   segments × 8 sides).
5. **Draw.** The vertex or mesh stage runs the rules above unchanged.

Bounds for culling can come from the points alone: a segment lies within its two points
plus their radius. The crop's move is bounded by `loadOffsetMax`, so pad the bounds by it,
and by the wind's: a tube's tip moves at most its length times its largest turn (`turnMax`
times the wind's factor) plus its base's move. With a growth stream, bound a tube by all the
points it has: a formed point never moves and a growing tip lies between two of them.

## Wind

`PlantOutput.windRig` says how a plant's tubes sway, from the same beam the generator bends
under the crop (`orders.tropism.stemModulusGpa`), pushed by the wind on the bark and the
leaves:

- **Each tube**: its frequency (Hz), the first bending mode of it with all it bears (Rayleigh's
  quotient over its own bend), and a phase. Frequency 0: it has no sway of its own (a spur,
  a root) and moves only as its parent does where it leaves it.
- **Each point**: its tube's own turn there from the tube's base under the reference wind
  (`referenceSpeedMps`), and `free`, 0 where a support holds the point.

Drawing it, as skinning does, before the tube's vertices are made:

1. **The wind's factor for a tube** at time t, for a wind of speed v from direction w (level,
   unit): `b = (v / referenceSpeedMps)² · (mean + swing · sin(2π f t + phase))`. The mean
   share and the swing are the renderer's (a steady push and its gusts); f and phase the
   tube's.
2. **Its own bend.** Walk the tube from its base, carrying a rotation R (identity at the base)
   and the bent position of the last point. Segment j → j+1 turns by
   `b · (turn[j+1] - turn[j])` about `normalize(cross(tangent_j, w))`; add that to R and
   place point j+1 at the last point plus R × (p[j+1] - p[j]). At a held point (free 0) set R
   back to identity and keep the point where it is.
3. **Children follow.** A tube's base and everything on it is moved and turned as its parent's
   point `parentPoint` is: its points are first carried by that point's move and rotation,
   then bent by their own. Tubes come parents first, so one walk in order does it on the CPU;
   on the GPU one pass a branch order, each reading the last.
4. **Instances** with an `attachPoint` (`InstanceSet.attachPoint`) are carried by that point's
   move and rotation (about the point), then sway on their own by their sway byte, as a leaf
   on its stalk. Those without one sway by their sway byte from the plant's base.

The result for each point is a rotation and a move. A renderer keeps them in a texture a
point (or a tube's frame where the points are dense) and reads them where it makes a
tube's rings and where it places an instance.

## Level of detail

Tubes are most of a big tree's triangles, and most of them belong to twigs a pixel or two
wide. The reference renderer picks, per tube, on the GPU (`FsTubeSel`; the constants are
in Tubes.ts). The pick reads, a tube, what `UploadTubes` worked out once: its bounding
sphere, its base radius, the most sides it may have, and how far its points lie from
segments spanning 4 and 16 of them.

- **Sides** (`TubeSides`: 3, 4, 6, 8, 12, 16, 24, 48; `TubeMaxPx`): the fewest whose
  polygon stays within a pixel of the circle (a polygon of S sides falls short by
  r (1 - cos(pi / S))), at most the tube's own: 12 on a trunk, 8 on its branches, 6
  beyond, and as many as a profiled tube's ribs, pad or buttresses, corners or old wood want (12 to 48). The
  tube's base radius and its nearest point (base, middle or tip) decide. One count for the
  whole tube, so its rings always meet.
  Old wood and corners count only once they show: a tube whose profile moves its surface by
  `profile` of its radius is picked as one 1 + `profile` × `profileBend` as wide when that
  is a pixel or more on screen (`TubeProfilePx`), and as round below it.
- **Span** (`TubeSteps`: 1, 4, 16; `TubeBendPx`): a tube whose segments are straight (under
  `TubeCurveSides`, 8) is drawn over every 4th or 16th point, the longest that leaves the
  points passed within half a pixel of the segment on screen: a straight twig is one
  piece, a curling one many. A tube of 8 sides or more is of every point, its segments
  four rings along a curve through them. A segment's far ring stops at the tube's last
  point now.
- **Tips**: a dome of three rings; at 3 or 4 sides a cone (its base ring and apex),
  6 triangles at 3 sides, not 18. On a spruce the domes over its twigs' tips were 640 000
  of its 1.05 M bark triangles.
  A tube under a pixel in radius (`TubeCapPx`) has no tip drawn.
- **Collars**: a child tube's first segment (from its parent's axis) runs to its second
  point whatever its span, in two pieces, both of its class's rings: the collar, from the
  base to where the axis is 1.5 of its radii out of the bark, its rings closing on the
  bark (at R + 1.5 r (j / (n - 1))² from the parent's axis, ring 0 at the base), and the
  rest of the segment, evenly. A curved tube's collar has four rings in that span, a
  straight one's two (a cone from inside the bark to the collar's end). The collar is an
  instance of its own in the segment list (the tube's number with its top bit set): one
  more a child tube, none for ribbons. `tubes-to-mesh.js` gives its first segment the same
  four collar rings. Tubes of three sides or fewer (`progTubeFar`), and the CPU mesh's
  colours, keep the crotch ridge's shade and the collar folds' mean shade (1 - 0.15 ×
  collarWrinkles × (1 - x)), but not their bumps or the parent's bark pattern.
- **Ribbons**: a tube under a pixel in radius is two triangles a segment facing the eye, as
  wide as the tube is seen from there and with a round stem's normals: two vertices a
  ring, 4 a piece, not 8. Tubes of three sides or fewer are drawn without the bark's
  pattern (too small to show it; its colours' mean).
- **Thin tubes** (`TubeThinPx`): none is drawn thinner than a quarter of a pixel in
  radius, and of those thinner, the share that covers as much (a tenth as thick, one in
  ten; by a hash of the tube's number, so the same ones as the eye moves).
- **Not drawn**: the pick writes side count 0 for a tube out of the frustum, one dropped
  as too thin, and (count 0) one not standing at the time.

Any renderer can do the same from the records: every choice needs only the points.

**Classes and lists.** What a tube can be picked as is one of a few classes
(`TubeClasses`): a span of radii in pixels each, two of ribbons, then one a side count; a
tube that may have no more sides than a class's stays in it at any size above. A tube's
step in a class is fixed (the longest that keeps its points within half a pixel of its
segments at the class's largest size), so each class has one list of segments and one of
tips, made once: the pieces of every tube that can be in the class, at its step there.

**Ranges.** A draw whose every instance is collapsed still costs its vertices: sending
every list whole costs several times what shows. So each draw submits only the stretches
of its list that can hold tubes picked for it (`TubeRanges`), found on the CPU without
making any list:

- **A set far off next to its size** (its farthest point within 1.6 times its nearest:
  one of a forest). Its nearest and farthest distances bound every tube's size on screen.
  The lists are ordered by radius, falling, so the tubes that can be of a class are one
  stretch, found by binary search: a few searches a set, whatever its size. The thinnest
  class's list is ordered by radius over the tube's thin-share hash instead (a tube is
  dropped once its radius in pixels is under that share of `TubeThinPx`), so the thin
  tubes still drawn are a prefix: a tree far off sends little more than it shows.
- **A set the eye is near or in.** Those bounds say nothing there (measured on an apple
  close up: nine times the pieces that show). So the classes each tube may be picked for
  are worked out tube by tube, as the pick does (three distances a tube; from its
  bounding sphere while growth plays back, its points moving), and each draw submits the
  runs of its list whose tubes may be of its class: a second copy of the lists is
  ordered cell by cell of the set's box (tubes near one another are picked alike, so
  the runs are long), and runs a few tubes apart are joined. A pass over the tubes, no
  buffer written. Run every frame it cost an oak 5 ms a frame; so each tube's classes
  are all it may be picked for within a move of a tenth of the eye's distance, and the
  pass runs again only past that.

The pick stays the GPU's either way: the ranges only bound what is sent, and the vertex
shader drops what was not picked.

## Shading

- **Colour.** `tint` runs along the set's `tintColors` stops, evenly spaced: dead bark,
  bark, green stem, velamen. Multiply by AO.
- **AO over time** (`TubeGrowth.aoKeys`, optional: pointCount × 4 unorm8; `TubeSet.aoKeys`
  from API 14 to 32). A point's AO under the foliage at 1, 2, 4 and 6 eighths of `age`;
  its record's AO is at `age`. At time t take u = t / age and interpolate linearly between
  those five (held before 1/8), so a young plant played back has the young crown's shade
  on its bark, not the grown one's. The core lights each from the foliage a build at that
  age has: every axis then standing, shed ones too, on that age's dates. It is part of
  making the set of `t`: `tubesAt` writes it into the point's AO, and the viewer's bake
  reads the keys as one R32UI texel a point (`aoAt` in `FsTubeBake`). `tools/tubecheck.js`
  (in the history, see above) printed the keys' AO at each age against the younger
  plant's: bush 0.001 to 0.002 mean (the grown plant's AO drawn there was 0.18 to 0.71
  off), pumpkin 0.001 to 0.003, grape and palm 0.
- **Material.** `PlantOutput.materials.wood`, a glTF material (`pbrMetallicRoughness.roughnessFactor`; not double-sided: a closed solid).
- **Far off.** Cards and impostors are the engine's: docs/impostors.md.
- **Bark textures.** Use `u` around (from the frame normal, so the bark doesn't twist
  along the tube) and `v` the arc length in metres. Divide `v` by the circumference for
  square texels. A fork's shoot (a tube leaving its parent's last point) carries on its
  parent's bark: its frame normal already runs on from the parent's, and its `v` starts at the
  parent's `v` there (`TubeSet`, "A fork"), so the pattern runs across the fork without a seam.
- **Bark pattern** (`materials.wood.extras.bark`, API 30; absent for smooth bark): which
  of nine patterns the bark has (`pattern`), its size (`scaleM`), depth (`relief01`) and
  second colour (`secondaryColor`: furrows, fresh patches, lenticels, scars), for the
  engine's own bark shader or texture set. It belongs on points tinted bark or dead bark,
  not on green stems, and on stems wide enough to have it: the page fades it in from a
  radius of a fifth of `scaleM` to four fifths. The page draws the baked maps
  (`extras.bark.texture`) by the angle round the tube and the arc length: a whole number
  of tiles round it, blended between the two counts nearest the girth so it has no seam
  and none where it tapers, and `scaleM` metres per pattern size along it (`barkMaps` in
  the viewer's Shaders.ts). So its blocks don't repeat on a grid, the page reads the tile
  stochastically (Heitz and Neyret 2018): at three offsets a point, one for each corner of a
  triangle lattice whose cells are 2 pattern sizes round and 4 along, a whole number round the
  tube so it closes. The offsets go round and along, with no rotation, and the three are blended
  in Gaussianized values so the contrast holds (`bStochastic`). A glTF export carries the plain
  repeating tile. With an outer colour (`outer`, API 39: a eucalypt's grey-brown
  strips) the pattern's bark takes it in place of the point's bark colour, by the same fade,
  so thin limbs keep their own. The
  tubes themselves are the same with or without a pattern.
- **Bark at a joint.** Over a child's collar its bark is its parent's, blended into its own
  (`TubeSet.junctionSwell`'s comments): the vertex passes a second place, in the parent's
  space (round the parent from its frame normal at the seat, along it by the seat's arc
  length), and the fragment samples the pattern twice where the blend is between 0 and 1,
  once elsewhere. The page does so (`barkAt` in `BarkGlsl`). The ridge and the collar's
  folds are heights the fragment turns into a bent normal from its screen derivatives
  (`bumped`), so they need no rings of their own.
- **Bark shape** (`extras.bark.shape`, API 39): the pattern's general controls, so oak,
  ash and chestnut are not one Furrowed bark: the furrows' twist, ridges interlacing in a
  net round lens-shaped furrows (ash) or broken into blocks (oak) at a set spacing, the
  furrows' width against the ridges', flat-topped ridges and plates, the plates' aspect
  and the depth of the cracks between them, lenticels' length and spacing, the share of
  bark peeling and how far its edges curl, and how irregular the pattern's scale is. The
  maps (`BarkTexture`) are baked per plant from the pattern and these values
  (cpp/src/BarkTexture.cpp, `BarkMaps(BarkShape)`, the last six shapes kept), at 128
  texels a pattern size: a 512 × 1024 tile, 2 MB a map and 4 MB a bark (8 MB with an old
  bark of another pattern). At 1.5 m from a trunk a screen shows about 500 to 1000 pixels
  a metre, and the coarsest common pattern (0.08 m) has 1600 texels a metre, so the
  density is not raised. A twist is rounded to a whole number of lattice cells over the
  tile so it still repeats (steps of about 6° on the coarsest patterns). The viewer draws
  the maps, so it draws the same variety; an engine with its own bark shader reads
  `shape`.

## Not yet in tubes

A node's ring and an internode's waist are in the tubes, as points of their own: the node's
point swollen between two shoulder points, and a narrowed point midway between two nodes.
The generator's wood mesh still has a few shapes that tubes lack: buttresses, ribbed and
flat (cladode) stems. They are planned as generic tube values
(lobes, flattening, a radius profile at joints; docs/PLAN.md §5.4.6). The wood mesh leaves
the API when they land.
