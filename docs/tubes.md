# Drawing Verdant's tubes

Verdant exports a plant's wood as **tubes** (`PlantOutput.tubes`, a `TubeSet`; the byte
tables are in `api/Verdant.d.ts`), not as a mesh. Each tube is one axis of the plant: a
curve through points, a radius at each point that grows over time, a parent it starts on.
Engines draw them. This page explains how, for any graphics API. Two references come with
it, and both make the same geometry:

- `docs/tubes-to-mesh.js`: a CPU conversion to a triangle mesh at a growth time. Use it
  when there is no GPU tube pass, or to keep or bake a mesh. It is not part of the API.
- The viewer (helpsl/spider-net, src/verdant-viewer: Shaders.ts's `VsTube`, Tubes.ts's `UploadTubes`): the reference WebGL2 renderer, with
  instancing and no compute.

`src/VerdantMesh.js` (the page's .glb export, `tools/Gltf.js`) and the picture tools use `tubesToMesh` for the wood. (The checks of the
CPU mesh against the generator's own wood mesh, and of growth playback and the packing,
ran against the JavaScript core, removed at API 17: `tubemesh.js` and `tubecheck.js` in
the history before it.)

## What is in a TubeSet

- **Tubes**, 16 bytes each: first point, point count, parent tube, the parent's point it
  starts at, death time, branch order, cap kinds. A parent always comes before its
  children, and tubes come by branch order, the thickest of an order first (by the
  largest radius of its base point): a viewer short of budget draws the first so many
  of an order.
- **Points**, 28 bytes each, consecutive per tube from the base: position (unorm16 × 3 over
  the set's box), a frame normal (octahedral snorm8 × 2), when the point formed, six
  (time, radius) keys, AO, tint, and wind sway, flutter and phase.
- **Per-set values**: the decode ranges (`positionMin`, `positionRange`, `timeMax`,
  `radiusMax`, `swayMax`, `phaseRange`), `age` (the latest time the set shows), the tint's
  colour stops, and an optional `loadOffset` stream (the crop's weight bends the wood).

Times are in years since the plant began. A viewer picks a **growth time** `t` from 0 to
`age`. At `t = age` it draws the plant as generated; at a smaller `t` it plays growth back.
Points never move as a plant ages, so playback needs no other data.

## The rules every renderer follows

At growth time `t`:

1. **A tube stands** while `formed(first point) <= t < death`. Otherwise draw nothing for it.
2. **Its points formed by `t`** are the first `k + 1` (formed times rise along a tube).
3. **The growing tip.** If point `k + 1` exists but hasn't formed, the tube ends partway
   toward it:
   - centre `mix(p[k], p[k+1], g)`, where `g = (t - formed[k]) / (formed[k+1] - formed[k])`;
   - radius and frame are point `k + 1`'s.
4. **Radius at `t`.** Use the point's six keys: linear between keys, held before the first
   and after the last. `end = min(age, death)` turns the key bytes back into times.
5. **Rings.** At each point:
   - tangent: `normalize(p[min(j+1, last)] - p[max(j-1, first)])`;
   - frame normal `n`: made square to the tangent;
   - `b = cross(tangent, n)`;
   - vertex `i` of `S` sides: `c + r (n cos θ + b sin θ)`, where `θ = 2π i / S`. The normal is
     the radial direction.

   `u = i / S` around the tube; `v` is the arc length.
6. **Caps** (bits in the tube record): round is three rings over 0.65 radii, leaning along
   the tangent, as the generator's own mesh does; flat is a fan.
7. **Joints.** A child's first point lies on its parent's axis, inside the parent. The
   parent's surface hides the overlap; nothing is stitched.
8. **The crop.** Add `loadOffset × cropWeight(season)` to every point (`PlantOutput.cropLoad`;
   the same weight as the instances and meshes).
9. **Wind.** Use the same function as for the leaf and fruit instances, with the point's
   sway, flutter and phase, so leaves stay on their twigs. Verdant's sway is the static
   deflection at the point under a reference wind, already integrated from the plant's
   base, so a child's base sways as its parent does there. A renderer that bends the
   skeleton itself instead (a GPU pass walking up the hierarchy) adds the parent's move at
   the child's `parentPoint` to the child's own: children follow their parents.

Decoding, in shading-language pseudo-code (little-endian 32-bit words: `a` is bytes
0..15, `b` is 16..27; every field lies within one word):

```
pos      = posMin + vec3(a.x & 0xffff, a.x >> 16, a.y & 0xffff) / 65535 * posRange
octUV    = snorm8((a.y >> 16) & 0xff), snorm8(a.y >> 24)
formed   = (a.z & 0xffff) / 65535 * timeMax                    (key 0's time)
radiusTop = (a.z >> 16) / 65535 * radiusMax                   (the largest key's radius)
keyTime1..5 = formed + (a.w bytes 0..3, b.x & 0xff) / 255 * max(0, end - formed)
radius0..5  = radiusTop * (b.x bytes 1..3, b.y bytes 0..1, b.z byte 3)^2 / 255^2
ao, tint = (b.y >> 16) & 0xff, b.y >> 24                       (/ 255)
sway, flutter, phase = b.z & 0xff, (b.z >> 8) & 0xff, (b.z >> 16) & 0xff   (/ 255, then ranges)

tube: first = T.x; count = T.y & 0xffff; parent = (T.y >> 16) | (T.z & 0xffff) << 16;
      parentPoint = T.z >> 16; death = (T.w & 0xffff) == 0xffff ? never : (T.w & 0xffff) / 65534 * age;
      order = (T.w >> 16) & 0xff; capStart = (T.w >> 24) & 3; capEnd = (T.w >> 26) & 3
```

Put the records on the GPU as they come: storage buffers, or integer textures where there
are none (the prototype uses two RGBA32UI textures, 2048 texels a row: words 0..3 and
4..6 of each point). Decoding is a few
shifts. Don't expand to floats.

## Path 1: instancing, no compute

This fits WebGL2, GLES 3, D3D11-class hardware, or anything without indirect draws. It is
what the prototype does.

- **One instance per segment** (two consecutive points of a tube). The instance attribute
  is `(first point, tube)`. The vertex stream is empty: the vertex id is a ring (0 or 1)
  and a side. A static index buffer per side count joins ring 0 to ring 1.
- **One instance per tube tip** for its dome: the same idea with rings 0..3. The vertex
  shader finds the tip by binary search over the tube's formed times.
- **Hidden geometry is collapsed.** A segment not yet formed, or a tube not standing,
  moves every vertex outside the clip volume, so the GPU drops its triangles. A plant
  playing growth back needs no new buffers, only the time uniform.
- **Detail.** Sort tubes into a few side counts (for example 3, 4, 6, 8, 12, 16) by the
  projected radius of their thickest point, on the CPU each frame or when the camera moves
  enough. Draw each class with its own instance list. Under about a pixel, draw a tube as
  lines (one per segment) or camera-facing ribbons.
- **Cost.** Wood is a few hundred thousand segments at most (oak about 200,000 points with
  its shed branches, which a frame mostly skips). Per vertex, the shader reads four
  points.

## Path 2: GPU-driven

This fits Vulkan, D3D12, Metal, WebGPU, or an engine's own GPU-driven pipeline. The same
records feed a culling and expansion pass instead of the CPU:

1. **Cull per tube** (or per run of segments) against the frustum and occlusion. Use a
   bound from its points and `radiusMax`, or a precomputed per-tube sphere. Drop tubes
   not standing at `t`.
2. **Pick detail per segment** from its projected radius: a side count, a ribbon, or a
   line.
3. **Write compacted instance lists and indirect draw arguments**, one per detail class.
   Or, with mesh shaders, have one workgroup expand a run of segments into a meshlet
   (for example 16 segments × 8 sides).
4. **Draw.** The vertex or mesh stage runs the rules above unchanged.

Bounds for culling can come from the points alone: a segment lies within its two points
plus their radius at `t`. The wind and crop moves are small and bounded by `swayMax` and
`loadOffsetMax`, so pad the bounds by them.

## Level of detail

Tubes are most of a big tree's triangles, and most of them belong to twigs a pixel or two
wide. The reference renderer (the viewer's Tubes.ts, `TubeLod`) picks, per tube, as the eye
moves (a tenth of its distance):

- **Sides**: the fewest of 3, 4, 6, 8, 12 whose polygon stays within a pixel of
  the circle (a polygon of S sides falls short by r (1 - cos(pi / S))), at most the
  order's (12 trunk, 8 branches, 6 beyond). The tube's base radius and its nearest point
  (base, middle or tip) decide. One count for the whole tube, so its rings always meet.
- **Span**: a tube whose segments are straight (under 8 sides) is drawn over every 2nd,
  4th … 32nd point, as many as leave the points passed within half a pixel of the
  segment on screen: a straight twig is one piece, a curling one many. Growing (playback),
  a segment's far ring stops at the last point formed by then, as a one-point segment's does.
- **Tips**: a dome of three rings; at 3 or 4 sides a cone (its base ring and apex),
  6 triangles at 3 sides, not 18. On a spruce the domes over its twigs' tips were 640 000
  of its 1.05 M bark triangles.
  A tube under a pixel in radius has no tip drawn, and its segments that span several
  points no collar worked out where they leave their parent.
- **Ribbons**: a tube under a pixel in radius is two triangles facing the eye, as wide
  as the tube is seen from there and with a round stem's normals: 4 vertices a piece, not
  8. Tubes of three sides or fewer are drawn without the bark's pattern (too small to
  show it; its colours' mean), and a vertex looks up no more than it needs: nothing of
  when its points formed once the plant is grown. A birch on a phone (426 × 772, 11 m):
  1.78 M vertices of wood to 0.62 M.
- **Thin tubes**: none is drawn thinner than a quarter of a pixel in radius, and of those
  thinner, the share that covers as much (a tenth as thick, one in ten; by the tube's
  number, so the same ones as the eye moves). A birch at its default view: 250 000 pieces
  to 74 000, 1.5 M triangles to 0.45 M.

Drawn triangles for the wood at the default view (960 × 640, before the coarser rules and cones): oak 3.37 M to 0.83 M, birch 6.08 M to
0.97 M, spruce 5.57 M to 1.26 M; the pictures match. At 1440 × 900 with them, the wood of the oak is 0.55 M (was 1.06 M), the spruce 0.62 M (1.32 M). Any renderer can do the same from
the records: both choices need only the points.

**Culling.** At the same pick, a tube whose bounding sphere is outside the view is
left out. The sphere comes from its points, its base radius, and the crop's and wind's
moves. The view is widened so nothing visible is missing before the next pick: the apex
is pulled back by 0.3 of the eye's distance, and the angles are widened by 0.3 rad. The
instance sets' level sorts cull the same way (`cullFrustum`). Those sorts run over frames,
so what they cull is kept as a sparse coarse stand-in (an eighth, at the coarsest level),
not dropped: a view that turns before the next sort lands shows coarse foliage there,
never a hole, and never waits for the sort. The tubes are picked in one pass (oak about
8 ms), in a frame that sorts no instances. At the default view the whole plant is in view, so nothing
is culled. Zoomed in on the oak (3 m away), 2.0 to 2.5 M triangles are drawn, against
3.7 to 4.3 M.

**Baking the points.** Each point is read by 20 to 50 vertices (its rings, and its
neighbours' tangents). The page works out each point's position (with the crop's move),
radius at `t`, formed time and AO once per growth time. These go into two float
textures (`bakeTubes`, `FS_TUBE_BAKE`; needs `EXT_color_buffer_float`), and the vertex
shader reads them. They are baked again only when the growth time or the crop's weight
changes, so every frame during playback and not at all while the plant stands still.
The pictures are identical. The tubes' share of the frame drops by about a fifth on
the oak and a third on the spruce (SwiftShader). Without float targets, the vertex
shader works the values out itself.

## Shading

- **Colour.** `tint` runs along the set's `tintColors` stops, evenly spaced: dead bark,
  bark, green stem, velamen. Multiply by AO.
- **AO over time** (`aoKeys`, API 14, optional: pointCount × 4 unorm8). A point's AO
  under the foliage at 1, 2, 4 and 6 eighths of `age`; its record's AO is at `age`. At
  time t take u = t / age and interpolate linearly between those five (held before
  1/8), so a young plant played back has the young crown's shade on its bark, not the
  grown one's. The core lights each from the foliage a build at that age has: every axis
  then standing, shed ones too, on that age's dates. The page reads them as one R32UI
  texel a point (`aoAt` in VS_TUBE). `tools/tubecheck.js` prints the keys' AO at each
  age against the younger plant's: bush 0.001 to 0.002 mean (the grown plant's AO
  drawn there was 0.18 to 0.71 off), pumpkin 0.001 to 0.003, grape and palm 0.
- **Material.** `PlantOutput.materials.wood`, a glTF material (`pbrMetallicRoughness.roughnessFactor`; not double-sided: a closed solid).
- **Far off.** Cards and impostors are the engine's: docs/impostors.md.
- **Bark textures.** Use `u` around (from the frame normal, so the bark doesn't twist
  along the tube) and `v` the arc length in metres. Divide `v` by the circumference for
  square texels.
- **Bark pattern** (`materials.wood.extras.bark`, API 30; absent for smooth bark): which
  of nine patterns the bark has (`pattern`), its size (`scaleM`), depth (`relief01`) and
  second colour (`secondaryColor`: furrows, fresh patches, lenticels, scars), for the
  engine's own bark shader or texture set. It belongs on points tinted bark or dead bark,
  not on green stems, and on stems wide enough to have it: the page fades it in from a
  radius of a fifth of `scaleM` to four fifths. The page draws each as solid noise at the
  surface point in the tube's own space (its place on the cross-section and the arc
  length, both over `scaleM`), which has no seam round the tube and none where it
  tapers, with the height's slope as the normal (`BarkGlsl` in the viewer's Shaders.ts). The
  tubes themselves are the same with or without a pattern.

## Not yet in tubes

A node's ring and an internode's waist are in the tubes, as points of their own: the node's
point swollen between two shoulder points, and a narrowed point midway between two nodes.
The generator's wood mesh still has a few shapes that tubes lack: branch collars,
buttresses, ribbed and flat (cladode) stems, and the blend of normals where a branch meets
its parent. They are planned as generic tube values
(lobes, flattening, a radius profile at joints; docs/PLAN.md §5.4.6). The wood mesh leaves
the API when they land.
