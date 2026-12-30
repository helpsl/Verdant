# Cards and impostors (API 16)

Verdant doesn't make billboards or impostors. Those belong to the engine: they depend on
its renderer, its atlas budget and its view distances. The output gives the engine what it
needs to build them and to cache them. The reference page draws every plant as geometry
(levels of detail, culling) and makes none of them. The one exception is a template's
coarse levels as alpha-tested cards, on request (`HostOptions.leafCards`, below).

## What the output gives

| For | Field | Notes |
|---|---|---|
| Caching a bake | `PlantOutput.key` | The same key means the same plant. A bake also depends on what is drawn: key it by (key, season, growth time) when those vary |
| Framing the plant | `PlantOutput.bounds` | Plant frame, metres, at its age. Covers the meshes, tubes, the instances there at the age and the organs, each with and without the full crop's bend. Wind is not included |
| Framing a template | `Template.bounds` | Its finest level, in template units. An instance's box is this box turned and scaled (below) |
| Placing it | `InstanceSet` | position + scale · rotate(q, p), as for drawing |
| What to bake | `Template.parts`, `tubes`, `organSets`, `supports` | The same geometry the engine draws up close. A picture a few hundred pixels across wants each part's last level: a kite a leaf, a flat blade a needle, an octahedron a fruit, a cone a flower, a twig cluster's wood as a few three-sided spans |
| When to bake again | `PlantOutput.seasonChanges` | The spans of the year in which the plant drawn changes. Between them a bake stays good |
| Its surface | `PlantOutput.materials` | glTF materials: base colour (white; colour is per vertex, `COLOR_0`), roughness, diffuse transmission, sheen, clearcoat. Bake them into the impostor's G-buffer like any other glTF material |
| Its light | `MeshStream.ao`, the instance AO byte, `TubeSet` AO | Ambient occlusion: bake it into the albedo or keep it as its own channel |
| Its sway | `PlantOutput.windRig` | An impostor sways as a whole: as the trunk (the first tube's frequency and its tip's turn) |

### An instance's box

For an instance with position `p`, scale `s` and rotation matrix `R` (from the
quaternion), and a template box with centre `c` and half extent `h`:

```
centre  = p + s · R c
half[k] = s · (|R[k][0]| h[0] + |R[k][1]| h[1] + |R[k][2]| h[2])
```

This is the box the reference page culls by (as a sphere; the viewer: spider-net's src/verdant-viewer/Instances.ts, `SortStep`).
Add the set's `loadOffset` under the crop at the season; a flower or fruit set's `loadTurn` also
turns the box about `p`, moving it by at most that angle times its reach from `p`.

## A ladder an engine can build

From near to far, each step built only from the output:

1. **Geometry at its levels.** Tubes at fewer sides and longer spans (docs/tubes.md),
   templates at their `lods` (`lodRows`, `needleWidth`, `lodSize`).
2. **Template cards.** A twig cluster is the natural card: one template placed hundreds
   of times. Render each cluster template (its wood and leaves parts) from a few views
   into an atlas. Size the cards from `Template.bounds`. Draw them with the cluster's
   instance transforms, which already sit along the branches. A single leaf or needle
   shoot is better left as its coarsest level: its last level is two triangles.
   With `HostOptions.leafCards`, the core makes such cards itself: a leaf's, a compound
   leaf's and a twig cluster's foliage's coarse levels (from the first whose `lodRows` is
   at most 2) become quads, one on a leaf's plane or three crossed for a cluster (three for
   each of up to four groups of its leaves by when they fall, so autumn thins it), and the
   part's `cards` (`LeafCards`) holds a mask of the full level's outline seen square on to
   each, with the leaves' normals in its RGB. Draw them with `PlantMaterials.leafCards`
   (alphaMode MASK, alphaCutoff 0.5), the mask's A as the base colour's alpha and its RGB
   as the normal map. The levels nearer than those stay meshes.
3. **A whole-plant impostor.** Render the plant from a hemisphere or octahedron of views,
   framed by `PlantOutput.bounds` (its centre and half diagonal give the sphere, plus a
   margin for the wind). Store albedo, normal, depth and a transmission mask per view,
   and blend the nearest views at run time. Key the atlas by `key` (and the season and
   growth time it shows).

Switch between steps by size on screen, as the reference does for levels of detail: a
step holds while its error stays under a pixel or so (docs/tubes.md, the page's
`TUBE_ERR_PX`, `BLADE_LOD_PX`, the needle rule).

## Seasons and growth

A bake shows one moment. Leaves change colour over the year (`seasonKeys`), fall
(timelines), and fruit ripens and weighs the branches down (`cropLoad`). A played-back
plant grows (`InstanceSet.life`, `TubeSet`). For an impostor that has to follow these:

- Bake per season bucket (four is usually enough; leaf fall and bare winter wood are
  the big changes) and cross-fade between them. `seasonChanges` says where buckets are
  needed: a season step that crosses none of its spans shows the same plant.
- Bake a growth playback at a few ages, or keep the plant as geometry while it grows.
  The bounds are at the build's age; a younger plant fits inside them.

## Reference

The page's Export .glb button (spider-net's `verdant-host/VerdantMesh.js`, `plantGlb`; spider-net's `verdant-host/tools/Gltf.js` in node) writes a plant as glTF 2.0 with its materials as they are, and the
templates placed by `EXT_mesh_gpu_instancing`. It shows the placement math (quaternions
from the decoded basis) and how the materials map. Any glTF impostor baker can take it
from there.
