# Roadmap: drawing cost and parameters

What an audit of the output, the reference viewer and the parameters found, and what is
still to do. Numbers are measured on the presets with `playback: false` unless said.

## Drawing cost

Still to do, most valuable first. "Checked" items were confirmed against the code and by
measurement; "unchecked" ones were found but not yet confirmed.

| Item | Measured | Change |
|---|---|---|
| Twig-cluster pool spread thin (checked) | about 30 templates × 2 parts a tree; half the draws serve under 10% of the clusters | fewer templates by default (the game sets `habit.clusterTemplateCount` 8); merge a cluster's wood and leaf parts where a viewer draws both with one program |
| Bipinnate leaves' level 1 (checked) | a copy of level 0 (acacia: 440M triangles at level 1 against 28M at level 2) | a level of its own between them |
| Sheaths and spine clusters without levels (checked) | bamboo's least is 935k triangles | levels as the leaves' |
| Flowers and fruit never thin (checked) | elder framed whole in 900 pixels: 11,340 flowers and 9,100 fruit about a pixel each, 141k triangles at their last levels (a cone, an octahedron) | prune them in the viewer as leaves are |
| Tubes under a pixel (unchecked) | sub-pixel twigs and their tips are most of the wood at every distance in the viewer | a size floor per tube in the viewer and in docs/tubes.md |
| Tube vertex shader (unchecked) | 14–19 texel fetches a vertex where 4–5 would do | bake the ring frame per point |
| Level thresholds (unchecked) | only in the viewer's constants (spider-net) | state each `lodKind`'s rule and thresholds in the API |

Done (API 32): a template's levels are integers (`TemplateMesh`: 16-bit positions in the
level's box, octahedral normals, 8-bit colours as square roots, wind, order and AO; 16-bit
indices where they reach), 33–37 bytes a vertex with the indices where the floats took
about 115: an ash's templates 141 MB → 44 MB, an oak's 44 → 14. A viewer hands them to the
GPU as they are; `decodeTemplateMesh` (output) gives floats.

Done (API 31): a wood point on a straight run is left out (within 8% of its radius of the
line between the points kept either side, its radius and the time it forms on the line's
too, and no axis or root leaving from it), and a spur has no midpoint: birch 308k points
to 185k, poplar 248k to 139k, spruce 198k to 83k, pine 213k to 155k, apple 48k to 42k. A
twig cluster that would reach into the ground is swung up about its base until it clears
it (banyan, mangrove, bush and silver fir had leaves to 0.5 m below). `roots.belowGround`
false ends each root in soil at its first point under the surface (apple 798 root points
to 14; a lettuce's roots all go). A compound leaf has a last level of one blade (ash 65M
triangles at its coarsest to 1.4M, acacia 14M to 0.46M, rowan 3.4M to 57k), and a cluster
of blades two more that keep every 2nd then every 4th leaf (`Template.lodRows` 0.5, 0.25).

## Parameters

Every parameter is read by the model (none is dead), the defaults and all presets fit
their declared types and documented ranges (spider-net's `verdant-host/tools/ParamsCheck.js`), and every preset
builds without NaN.

### New parameters, in botanical terms

Each defaults to what the model does now. Ranked by how many species it opens up and how
visible the trait is.

1. **Spike** (`inflorescence.layout: 'Spike'`) is in (API 29): an unbranched axis of
   stalkless florets drawn as one template an ear, with `spikeLengthM`, `spikeRadiusM`,
   `spikeFloretsPerM`, `spikeTaper01`, `spikeFloret: 'Scale' | 'Spikelet' | 'Flower'`,
   `spikeRowCount` and `spikeAwnLengthM`. Wheat, barley, rye, pearl millet and bulrush use
   it. Still to do: a spike that bends along its own length (a catkin hangs straight from
   its stalk; a foxtail does not arch), and a spadix's bare tip.
2. **Palmate lobing** (`orders.leaf.lobing: 'Pinnate' | 'Palmate'`, `lobeTaper01`) is in
   (API 31): 2N + 1 lobes for `marginLobeCount` N, radiating from the petiole's top, each a
   blade with its own midrib, overlapping its neighbours out to the sinus
   (`marginLobeDepth01`), the outermost `palmateHalfSpreadDeg` from the middle one. Maple,
   trident maple, grape, fig, ivy, hops, the currants, the cucurbits, papaya and cassava
   use it. Still to do: lobes that are themselves lobed (a plane's, a sycamore's), and a
   plane and a sweetgum preset.
3. **Staminate structures** (the `staminate` group: `layout: 'None' | 'Catkin'`, `position`,
   `countPerShoot`, `shootShare01`, `lengthM`, `radiusM`, `pendulous01`, `color`,
   `bloomTimeYears`, `sheddingTimeYears`) are in (API 31): a second, flower-only structure
   beside the inflorescence, a scaly spike at a shoot's tip or in its last axils, hanging
   or stiff, drawn as an instance set with the leaves and gone once shed. Birch, alder,
   hazel, hornbeam, the oaks, poplar, aspen and the willows bear catkins; pine, spruce,
   fir and larch bear pollen cones. Still to do: a maize ear beside its tassel (a
   pistillate structure on another axis), and catkins that sway on their own stalk.
4. **Fan palm leaves** (`orders.leaf.palmateFusion01`, `plicationDeg`) are in (API 31): a
   palmate compound leaf's segments joined to their neighbours for a share of their length,
   the blade between them folded to a crease. The doum palm uses it. Still to do: a
   costapalmate leaf's midrib (`costaRatio`), drooping segment tips (`segmentTipDroopDeg`),
   and presets for Washingtonia, Sabal, Livistona, Trachycarpus and Licuala.
5. **Growth units** (`orders.growthUnitNodes`, `unitAcrotony01`, `unitInternodeTaper01`,
   `epitony`): rhythmic growth, with laterals clustered at each unit's end (Rauh's and
   Scarrone's models) and bud break biased to the upper or lower side of leaning axes.
6. **Fruit accessories** (`fruit.wingCount`, `wingLengthRatio`, `wingWidthRatio`,
   `wingSpreadDeg`; `fruit.cupuleCover01`, `cupuleSpines01`) are in (API 31): papery wings
   from a fruit's base, and a cup over it in `flower.calyxColor`, smooth or spined. Maple
   and ash bear samaras, the oaks acorns in their cups, hazel its husked nut, beech its
   burr. Still to do: a cup's overlapping scales, a husk's ragged rim, a lime's bract, and
   presets for elm and chestnut.
7. **Stilt roots and pneumatophores** (`roots.stiltRootCount`, `stiltRootHeight01`,
   `stiltRootSpreadRatio`, `stiltRootArch01`; `roots.pneumatophoreDensity`,
   `pneumatophoreHeightM`): mangroves, Pandanus, stilt palms, bald-cypress knees.
8. **Bark** (`wood.barkPattern`: Smooth, Furrowed, Plated, Scaly, PeelingPapery,
   ExfoliatingPatches, Fibrous, Lenticellate, RingScarred, LeafBases; `barkPatternScaleM`,
   `barkRelief01`, `barkSecondaryColor`) is in (API 30): passed with the wood's material
   as `extras.bark` for the engine's shader, and drawn by the page's. 44 woody presets
   name theirs. `wood.oldBarkFromRadiusM`, `oldBarkPattern` and `oldBarkColor` are in (API 31): a
   second bark on stems past a radius (`extras.bark.old`): a birch's black, fissured base
   under its white trunk, a pine's plates under its orange upper trunk. Still to do: a
   plane's or eucalyptus's preset, and relief in the silhouette (a cork oak's is a
   centimetre deep).
9. **Scale leaves** (`orders.needles.scaleShootWidthM`, `sprayFlatness01`) are in (API 31):
   a shoot clothed in pressed scale leaves is drawn as one scaly cord a segment, round or
   flattened and lying level, in place of its needles. Cypress, juniper and tamarisk use
   it. Still to do: **short-shoot whorls** (`needles.onShortShoots`: larch and cedar needle
   whorls), sprays that branch in one plane, and a thuja preset.
10. **Scapes** (`inflorescence.scapeLeanDeg`, `scapeNodeCount`, `scapeLeafRatio`,
    `scapeLengthJitter01`): leafy, jointed flowering stems. Reeds, sedges, cereals.
    `scapeCount` is in (API 22).
11. **Androecium** (`flower.stamenCount`, `stamenLengthRatio`, `stamenSpreadDeg`,
    `filamentColor`, `antherColor`; `petalCount` down to 0): brush flowers. Eucalyptus,
    bottlebrush, acacia, mimosa, passion flower. A stamen spread of 0 gives a nightshade's
    anther cone, which the potato and tomato now show as a sphere in `flower.centerColor`.
12. **Underground stems** (`tubers.eyeCount`, `eyeDepth01`, `eyeColor`; `habit.subterraneanOrgan`
    `'Rhizome'`, `'Bulb'`, `'Corm'`): a tuber's eyes, and the storage stems of iris, ginger,
    tulip, onion and crocus. `'StolonTubers'` with `tubers.count`, `stolonLengthM`, `depthM`,
    `lengthM`, `elongation`, `initiation01` and `skinColor` is in (API 26): a potato's.
13. **Leaflet gradient** (`orders.leaf.pinnaSizePeak01`): where along the rachis the pinnae
    are longest. A potato's or tomato's leaflets grow larger toward the tip; the envelope now
    peaks a third of the way along and is small at both ends. `interjectedLeafletRatio`, the
    small leaflets between the pairs of a leaf on a branching axis, is in (API 26); rosette
    and crown fronds (silverweed, meadowsweet) do not take it yet.
14. **Rooting media**: `environment.rootMedium` (`'Soil'`, `'WaterCulture'`, `'Mist'`,
    `'None'`) and `roots.vigorInSoil01`, `vigorInWaterCulture01`, `vigorInMist01`,
    `vigorBareRooted01` are in (API 27): hanging roots out of soil, and a plant stunted,
    dying back or dead by its vigor in the medium (`docs/root-media.md`). Still to do: a
    medium's own shape (a net pot, a channel, a water line), roots that follow a container,
    waterlogged and dry soil as degrees of one medium, and a die-back that sets in during
    playback at its own date.
15. **Site**: `environment.warmestMonthMeanC`, `coldestMonthMeanC`, `soilMoisture01`,
    `soilDepthM`, `soilFertility01`, `soilPH` and the `ecology` tolerances are in (API 28):
    a plant dwarfed, thinned, yellowed or killed back by where it grows, and its vigor there
    without growing it (`docs/site.md`). Still to do: a season's length from the
    temperature (leaf-out, leaf fall and flowering dates), salt, snow, and the rest of a
    species' ecology as data a world can read: shade tolerance as a site factor, pioneer or
    climax, mature height, floristic region, usual associates. Those would let a world build
    its community tables from the species files instead of keeping its own.
16. **Forest-grown form** (`environment.standDensity01`, or the neighbours' height and
    distance): a tree in a closed stand has a long bare trunk and a narrow high crown; in
    the open it is broad and low. The light field and the shedding of shaded branches are
    there; what is missing is shade from the sides and the race upward it causes.
17. **Age classes**: saplings, mature and old trees of one species. `growth.ontogenyAge01`
    builds a plant young, but presets are tuned at maturity: young ones need checking
    species by species (the baobab's young roots are a known fault), and an old tree needs
    what age adds (a broken top, dead limbs, a hollowing trunk).

## Species by community

By the communities a world needs: the presets in `presets/` that stand for each.

| Community | Presets |
|---|---|
| Boreal forest | spruce, Scots pine, birch, larch, aspen, rowan, juniper |
| Temperate broadleaf | oak, beech, hornbeam, lime, ash, birch, hazel, holly, elder, hawthorn, dog rose, ivy, fern |
| Montane / subalpine | spruce, silver fir, mountain pine, green alder |
| Riverside and wetland | willow, poplar, alder, reed, bulrush, lotus |
| Heath and poor sandy soil | Scots pine, birch, heather, bilberry, gorse |
| Mediterranean | holm oak, cork oak, stone pine, olive, cypress, lentisk; agave, aloe (as planted exotics) |
| Savanna | baobab, umbrella thorn, marula, fever tree, doum palm, savanna grass |
| Tropical rainforest | kapok, canopy tree, banyan, palm, tree fern, liana, mangrove, banana, bamboo, monstera, orchid, fern |
| Desert | cactus, prickly pear, agave, dragon tree, date palm, tamarisk, creosote bush |
| Steppe | grass, feather grass, sagebrush |
| Tundra / alpine | dwarf birch, dwarf willow, cottongrass |

Some stand in for a form the parameters above will give them:

- Larch bears its needles singly along the shoots, not in whorls on short shoots (9).
- Juniper, cypress and tamarisk draw their scale leaves as short needles on green twigs (9).
- Reed's plumes stand straight at the tips of its canes; they do not lean one way (10).
- Mangrove lets props down from trunk and boughs; no roots arch out from the bole (7).
- Liana climbs a post that stands in for its host tree.
- Dwarf willow keeps one short upright stem among its creeping ones.

### Food crops

The plants a farmed world grows, by how they are used.

| Crop | Presets |
|---|---|
| Orchard fruit | apple, pear, cherry, plum, peach, fig, pomegranate, olive |
| Citrus and tropical fruit | orange, lemon, mango, avocado, papaya, pineapple, banana, date palm |
| Soft fruit and vines | strawberry, raspberry, blackcurrant, gooseberry, blueberry, grape, kiwi |
| Fruiting vegetables | tomato, chilli, bell pepper, aubergine, cucumber, courgette, pumpkin, watermelon, melon |
| Pulses and oilseeds | bean, pea, soybean, peanut, rapeseed, sunflower |
| Roots and tubers | potato, sweet potato, cassava, carrot, beetroot, sugar beet, radish, onion, leek |
| Leaves, stalks and heads | lettuce, cabbage, spinach, kale, chard, celery, rhubarb, cauliflower, broccoli, artichoke |
| Cereals and canes | wheat, barley, oats, rye, rice, maize, sorghum, pearl millet, sugarcane |
| Drinks | coffee, cocoa, tea, hops |

Their stand-ins:

- Onion's bulb, and the storage roots of carrot, beetroot, sugar beet and radish, are one swollen taproot; sweet potato, cassava and peanut bear theirs as tubers on short underground stems.
- Cauliflower's curd and broccoli's head are one disc flower head on a short stalk.
- Leek's shank is a pseudostem of leaf sheaths; its leaves spiral round it, not in two ranks.
- Courgette is a rosette of stalked leaves with its fruit on a short stalk at the centre; it has no stem.
- Oats, rice, sorghum and maize bear their grain on a panicle of single units, not of spikelets.
- Tea is a free-grown bush, not a plucked table.
- Hops climb a single pole.
