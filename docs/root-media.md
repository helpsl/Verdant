# Rooting media: what the model does

`environment.rootMedium` says what the roots grow in: `'Soil'` (the default), `'WaterCulture'`
(hydroponics: the roots in aerated nutrient solution), `'Mist'` (aeroponics: the roots hanging
in misted air) or `'None'` (bare-rooted: no medium and no water supply). Two things follow
from it: the form of the roots, and how well the plant grows.

The tolerance numbers on this page and in the presets are judgement, not measurements. No
study gives a species a vigor from 0 to 1 in a medium; the values put plants in the order
growers know (lettuce thrives in solution, a cactus rots in it, an orchid's roots want air)
and the thresholds were chosen so that the stages read clearly. Every constant below is our
own.

## Vigor

Each plant has a vigor in each medium, 0 (cannot live in it) to 1 (thrives):

| Parameter | Medium | Default |
|---|---|---|
| `roots.vigorInSoil01` | `'Soil'` | 1 |
| `roots.vigorInWaterCulture01` | `'WaterCulture'` | 0.8 |
| `roots.vigorInMist01` | `'Mist'` | 0.8 |
| `roots.vigorBareRooted01` | `'None'` | 0 |

Only the vigor v of the current medium acts. In soil with v = 1 no rule on this page acts and
the plant is bit for bit the plant without these parameters.

| Response | Rule (v the vigor) |
|---|---|
| Stunting | Axis lengths x 0.35 at v = 0, rising linearly to x 1 at v = 1 (the main axis's length, internodes and runners). Leaf size, a rosette's crown radius and tuber length x 0.6 to x 1; stem radius x 0.6 to x 1. A taproot shrinks with the lengths. |
| Fewer flowers, fruit and tubers | The share of flower sites kept, and of tubers set, falls linearly from 1 at v = 1 to none at v = 0.4. |
| Chlorosis, then browning | The greens (leaves, sheaths, midribs, green stems) turn toward yellow, 65% of the way by v = 0.4; below v = 0.6 they turn on toward the plant's senescent colour by the tip die-back's share. |
| Die-back | Below v = 0.6 the distal share (1 - v / 0.6) x (1 - `wood.stemWaterStorage01`) of every axis is dead (none if under 0.05; live tissue turns to dead over 0.12 of the axis), on every order: dead-bark colour, no flowers, and no leaves but for a quarter of its nodes, which keep theirs, dead. An axis borne on dead wood is dead whole. Spines stay. The leaves left wilt toward hanging (linear in gravity, so not at 0 g). A rosette's oldest leaves die in the same share. |
| Stored water | With `wood.stemWaterStorage01` (a succulent stem) the tips live on the store. In water culture or mist the foot of each main stem rots instead, bark-coloured over the share (1 - v / 0.6) x storage x 0.5 of it. With no medium the stems shrivel, losing up to 0.3 of their girth. |
| Growth stops early | Below v = 0.6 the plant is built at a share of its age, down to 0.15 of it at v = 0: it grew on its seed's reserves, then died. With the stunting this makes a plant at v = 0 a small dead seedling. |
| Smaller roots | Root reach x 0.4 at v = 0, to x 1 at v = 1. |

The plant shown is the outcome at the age asked for. The same rule holds at every age, so
during playback a failing plant is failing from the start: the model does not date the
die-back.

## Roots by medium

| Medium | Roots |
|---|---|
| `'Soil'` | As before: structural or fibrous laterals in the soil, on `groundSlopeDeg`. |
| `'WaterCulture'` | A dense, fine tassel hanging from the collar: 3 x the roots, 2 x as long, 0.8 x as thick, leaving the collar 62 degrees below level, pulled plumb, cream, or in `roots.velamenColor` on a plant with velamen roots or stolons. |
| `'Mist'` | Longer, sparser and wandering: 1.5 x the roots, 2.6 x as long, a weaker pull plumb and more wander. Pale. |
| `'None'` | A few short dry stubs: 0.6 x the roots, 0.3 x as long, in `wood.deadBarkColor`. |

Out of soil `groundSlopeDeg`, `groundAspectDeg`, `roots.lateralRootDipDeg` and `tubers.depthM`
do not act. `roots.lateralRootCount` and `lateralRootLengthM` still set the roots the factors
above multiply (at most 48 from a stem). A woody plant's hanging roots are thicker, as its
roots in soil are.

A taproot hangs below the collar as it grows in soil. Stolons arch out and hang, each with
its tuber at its end (potatoes are grown this way in aeroponics). An epiphyte's aerial roots
(`roots.aerialRootDensity`) cling to their mount in every medium, and prop roots still reach
down to the level of the collar.

Gravity acts on a hanging root as on a root in soil (docs/gravity.md): with less gravity
sensed it leaves the collar flatter, wanders more and is pulled plumb less, and at 0 g not at
all, so the roots spread as a loose mat under the collar's level instead of hanging.

## The presets

Presets set a tolerance only where it differs from the default.

| Plants | Soil | Water culture | Mist | Bare-rooted | Why |
|---|---|---|---|---|---|
| Succulents: cactus, prickly pear, aloe, agave, echeveria, dragon tree, baobab | 1 | 0.1 | 0.4 | 0.3 | They rot in standing water and last a long time dry. |
| Orchid | 0.4 | 0.3 | 1 | 0.7 | An epiphyte: its roots need air. The preset is shown in `'Mist'`. |
| Monstera | 1 | 0.9 | 1 | 0.2 | A hemiepiphyte whose aerial roots take to water and humid air. |
| Hydroponic crops: lettuce, tomato, chilli, strawberry, runner bean, pumpkin, maize, potato, cabbage | 1 | 1 | 1 | 0 | Grown commercially in both. |
| Lotus, kelp | 1 | 1 | 0.8 | 0 | Aquatics. The kelp's soil value stays 1: its holdfast only anchors it, and the model has no seabed to tell from soil. |
| Trees and shrubs: oak, spruce, shrub, palm, banyan, birch, pine, apple, elder, hawthorn hedge, bonsai, maple, araucaria, acacia, grape | 1 | 0.5 | 0.5 | 0 | Woody plants grow out of soil, slowly and small. |
| The others (willow, poplar, rose, herbs, grasses, ferns, bulbs) | 1 | 0.8 | 0.8 | 0 | The defaults. |

## The medium's surface

`environment.medium.shape` (`'None'` by default) puts the medium in the output
(`PlantOutput.medium`), a prop like a support that changes nothing of the plant: `'Surface'`, its
top at the soil line, a disc on the ground's slope; `'Block'`, a cylinder of it down from there
(a seedling's plug, a root ball, a pot's fill; the pot is not drawn). Its radius and a block's
depth are `radiusM` and `depthM`, or, when null, the roots': in soil their spread and depth with a
tenth more, so every root ends in it; out of soil a plug's, three collar radii round the stems'
bases (at least 12 mm) and 1.5 times as deep, the hanging roots leaving it.

Its surface is described as the plant's are, for a host to texture: the substrate
(`substrate`: loam, clay, sand, peat compost, coir, stone wool, pine bark, perlite), its dry
albedo (`albedo`, or the substrate's measured one, from the Munsell colour of the dry
material), its moisture (`moisture01`, or the site's soil moisture in soil, 0.5 when not given;
1 in water culture, 0.8 in mist, 0 bare-rooted), the share of its albedo lost wet (about half
for soils and organic media: Lobell and Asner 2002; less for stone wool and perlite), its grains'
size and a roughness. The colour drawn is the dry albedo × (1 − that share × the moisture).

## Not modelled

- The medium as something the roots grow against: no pot, channel, water line or mist shapes
  them or is collided with. `environment.medium` only draws the medium's surface for the roots
  to end in (below).
- Water and nutrients in a medium as quantities: one number per medium stands for them. For
  roots in soil, the site's moisture, depth, fertility and pH act on their own
  (docs/site.md).
- Recovery, and a date for the die-back within the plant's life.
- Roots shaped by a container, and root colour by health (a rotting root is drawn pale).
