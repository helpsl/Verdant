# The site: what the model does

Six values say where a plant grows, each null (the default) when not given:

| Parameter | Meaning |
|---|---|
| `environment.warmestMonthMeanC` | Mean temperature of the warmest month: the growing season's warmth |
| `environment.coldestMonthMeanC` | Mean temperature of the coldest month: the winter's cold |
| `environment.soilMoisture01` | Soil moisture in the growing season: 0 dry, 0.5 moist, 1 waterlogged |
| `environment.soilDepthM` | Depth of soil the roots can use |
| `environment.soilFertility01` | 0 barren .. 1 rich |
| `environment.soilPH` | Acid below 7, lime-rich above |

Verdant takes the site's values as they are; a world works them out (temperature from
latitude and height, moisture from climate, nearness to water and the lie of the land, soil
from slope and bedrock). The `ecology` group says what a species tolerates of each. With no
site value given every plant is exactly the plant without these parameters.

The tolerances in the presets and every constant on this page are judgement, set to put
species in the order field botany knows (a spruce above a beech, a willow in wetter ground
than a pine); none is a measurement.

## Vigor

Each factor gives a stress from 0 (inside the species' tolerance) to 1 (at or past a limit).

| Factor | Tolerance | Stress |
|---|---|---|
| Summer warmth | `ecology.warmestMonthMinC` .. `warmestMonthMaxC` (10 .. 30) | 0 from 4 °C inside each limit, rising linearly to 1 at the limit: cool summer below, hot summer above |
| Winter cold | `coldestMonthMinC` .. `coldestMonthMaxC` (-20 .. none) | the same over 6 °C: frost below, a winter too mild above (a plant that needs one) |
| Soil moisture | `soilMoistureMin01` .. `soilMoistureMax01` (0.25 .. 0.8) | the same over 0.15: drought below, waterlogging above |
| Soil pH | `soilPHMin` .. `soilPHMax` (5 .. 7.5) | the same over 0.75: too acid below, too limy above |
| Soil depth | `soilDepthNeededM` (0.5) | 1 - depth / needed |
| Soil fertility | `soilFertilityNeeded01` (0.4) | 0.6 x (1 - fertility / needed): poor soil alone does not kill |

A null limit is no limit. The soil's four factors act only on roots in soil
(`environment.rootMedium`).

The plant's vigor is the least of 1 - each stress and of its vigor in its rooting medium
(docs/root-media.md): the factor it tolerates least sets its size, and two mild stresses do
not add up. `PlantOutput.site` gives the vigor, the factor that sets it (`limitedBy`) and
whether the plant is a dead seedling (`dead`); the client's `site(params)` (the `site`
message, `VerdantSite` in C) gives the same without growing the plant. A world placing
plants asks it of each candidate species at a spot and keeps those that do well: a tree
line is then where the warmest month falls below what trees tolerate, not a height.

## What each factor does

Sizes follow the vigor v as in docs/root-media.md: axis lengths x 0.35 .. 1, leaves and stem
girth x 0.6 .. 1, flowers and fruit none below v = 0.4. Beyond that each factor has its own
mark (s its stress):

| Factor | Mark |
|---|---|
| Cool summer | Krummholz: lengths x a further (1 - 0.4 s), and wind flagging raised by 0.5 s on every order, so with wind the dwarfed tree is trained to leeward. No yellowing, no die-back until v < 0.25. |
| Frost, hot summer | Shoots die back from their tips from v < 0.6, their leaves browning. |
| Drought | Leaves x a further (1 - 0.3 s) and 0.6 of them kept at s = 1; tips die back from v < 0.6 (a stem with stored water, `wood.stemWaterStorage01`, keeps its tips and shrivels instead); roots reach 1.4 x as far and run 1.6 x as steeply down. |
| Waterlogging | Yellowing; tips die back from v < 0.6 (a succulent stem rots from its foot instead); a shallow root plate (dip x 0.2 at s = 1). |
| Thin soil | Dwarfing, and the same shallow root plate. |
| Poor soil, wrong pH | Dwarfing and yellowing. |
| A winter too mild | Dwarfing. |

A factor that only dwarfs lets the plant live down to v = 0.25; below that it too dies back,
and at v = 0 every plant is a dead seedling.

## Not modelled

- A season's length: leaf-out, leaf fall and flowering keep their dates whatever the
  temperature.
- Weather and years: one site value stands for the plant's whole life, so a plant failing
  is failing from the start (as in docs/root-media.md).
- Salt, snow load and snow cover (a krummholz mat is what the snow protects), fire, grazing.
- Neighbours: shade and crowding from a stand, which shape a forest tree more than its soil
  does (docs/roadmap.md).
- Aquatics and epiphytes take the soil values at their word: the lotus's tolerance says
  standing water, the orchid's needs no soil, the kelp's limits are all open.
