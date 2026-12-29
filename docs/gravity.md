# Gravity: what the model does and the studies behind it

Set `environment.gravityMps2` to 0 (orbit), 1.62 (the Moon) or 3.72 (Mars); the page has a
button for each. This page lists every response of the plant to gravity, the study each
rests on, and what was left out on purpose.

Plants have flown only in microgravity and on small centrifuges in orbit (0.1 to 0.8 g),
mostly as seedlings or as plants the size of Arabidopsis, for days to weeks. So everything
here about Moon and Mars gravity, and everything about trees, is interpolation. A constant
marked * is our own fit, not a measured value. s is gravity in Earth gravities
(`gravityMps2` / 9.81). The responses added for low gravity (the light boost, the seedling
setting out to the light, the angle of laterals, nutation, roots and stolons, dead leaves) are
exactly their Earth values from 1 g up. Above 1 g the weight terms stay linear in g and sensed
gravity keeps following its curve (1.03 at 15 m/s², the top of the range). No hypergravity study
is modelled.

## Responses in the model

| Response | Rule | Based on |
|---|---|---|
| Gravity is sensed with a saturating response | sensed = s(1 + h) / (s + h), with h = `environment.gravitySenseHalfG` = 0.1*: 0 at 0 g, 0.69 on the Moon, 0.87 on Mars, 1 at 1 g. It scales the gravitropism of stems, peduncles, fruit, aerial roots and the taproot. With h = 0 the response is linear in g. | The threshold is very low: oat coleoptiles respond to 0.1 g (Brown et al. 1995), their threshold dose obeys g × time reciprocity (Johnsson et al. 1995), and lentil roots respond at about 0.01 g (Driss-Ecole et al. 2008). The curve's form and h are ours: h is fitted to the responses below that fade between 0.1 and 0.3 g. |
| Light takes over as the directional cue | The main axis's phototropism is × 1.65* at 0 g, falling linearly to × 1 at 0.3* g: × 1.29 on the Moon, × 1 on Mars. | Phototropism is stronger in microgravity than at 1 g (Millar et al. 2010), and the red-light phototropism of seedlings that gravity masks is attenuated between 0.1 and 0.3 g (Kiss et al. 2012). Shoots grow to the lamp and roots away from it (Paul et al. 2012). The 0.65 has no source: the studies say "greater". The end of the fade at 0.3 g and its linear form are our reading: the study found the response attenuated there, not gone, measured it in red light only, and a later one found the hypocotyl's red response independent of gravity (Vandenbrink et al. 2016). The model applies the fade to all of the main axis's phototropism. |
| The seedling sets out toward the light | Below 0.3* g the main stem (and a sucker) leaves the seed turned from the planting axis toward the light by a share of the angle between them: order 0's `tropism.setOutTowardLight01` × the share of the light boost above unmasked (1 at 0 g, 0 from 0.3 g up). At 0 g with 1 it sets out along the light. Off (0) by default, so the plants made before it keep their shape. Without it the stem starts along the planting axis and its turn per metre (`bendLimit`) keeps a short stem near it whatever the light. | Seedlings in orbit orient their shoots by light alone: seedlings bend toward a lateral light (Millar et al. 2010; Kiss et al. 2012), and in plants grown seed to seed the main axis always grew toward the light (Link et al. 2014). How far a shoot turns before it is measured is not reported: the share is a parameter. |
| Laterals stand out from their axis | A lateral's insertion angle opens toward 90°, 0.8* of the way at 0 g (46° becomes 81°; 57° on the Moon, 51° on Mars). Laterals take no extra phototropism. | In Arabidopsis grown seed to seed in orbit, branches and siliques stood nearly perpendicular to the stem and branches often grew away from the light, while the main axis always grew toward it (Link et al. 2014). One study of one species; the paper gives the angles only in figures. |
| Nutation is weaker | The nutation imprint and the circumnutation sweep radius are × 0.5* at 0 g, × 0.84 on the Moon, × 0.94 on Mars. | Circumnutation goes on in orbit (sunflower: Brown et al. 1990) with a small amplitude that gravity amplifies: about twofold in light at 0.8 g (Johnsson et al. 2009), and a 35 to 52% smaller maximum in orbit (Wu et al. 2020). Rice coleoptiles showed none in microgravity (Kobayashi et al. 2019), so 0.5 is high for grasses. |
| Soil roots stay shallow and wander | Lateral roots dip × 0.2*, wander × 2.5* and seek their depth × 0.4* at 0 g, each blending to × 1 with sensed gravity. Below 1 g a root that wanders up stops under the surface. | Most roots formed a mat in the top 13 mm of the substrate in orbit (Link et al. 2014, a visual estimate); over a fifth of rice roots emerged into the air (Hoson 2014); roots loop and coil (Ferl & Paul 2016; Nakano et al. 2022) and some turn back toward the shoot (Nakashima et al. 2023). The mat may owe part to watering and poor aeration in orbit (Stout et al. 2001). |
| Stolons run shallow and wander | A tuber's stolon (`tubers`) is diageotropic: at 1 g it dives to `tubers.depthM` and runs level there. With less gravity sensed it takes the lateral roots' factors: its depth × 0.2*, its wander × 2.5*, its depth seeking × 0.4* at 0 g, staying under the surface. Where the tip then lies too shallow to cover its tuber, the stolon's end goes down as the tuber swells and the tuber lies level, so tubers stay buried at any gravity. | No flight study has followed a stolon's course: this is the roots' rule above applied to another soil organ that holds its angle by gravity. Tubers themselves formed normally in microgravity (Croxdale et al. 1997). |
| Aerial roots and the taproot turn from the light | An aerial root starts away from the light and bends away from it (0.6* at 0 g, gone at 0.3* g); with gravity it starts and bends down. A taproot grows along the planting axis leaning away from the light, blending to plumb with sensed gravity. | Roots grow away from directional white light in orbit (Paul et al. 2012); the roots' response to blue light is attenuated at 0.3 g, not shown to be gone (Kiss et al. 2012). Measured on plates in the light: buried lateral roots see none, so they take no light term. |
| Peduncles and fruit do not turn down | Peduncle and fruit gravitropism × sensed gravity. | Siliques nearly perpendicular to the stem in orbit (Link et al. 2014). |
| Nothing sags, hangs or falls | Self-weight sag of stems, lamina sag, leaf droop, tendril sag, buoyancy, the crop's bend of its branches, and a dead leaf's hanging pitch and collapse are linear in g. At 0 g a shed leaf stays in place until the next takes it, so a deciduous plant is in leaf all year and the opening of its new leaves is not shown; fruit stays until the next sets. | Physics: weight is proportional to g. No study has measured the sag of branches or leaves at reduced gravity. |
| Flowering, fruit set and the shapes of fruit and tubers are unchanged | No gravity term. | Life cycles complete in orbit when the air is ventilated: Brassica (Musgrave et al. 2000), Arabidopsis (Link et al. 2014), four generations of pea (Sychev et al. 2007); potato tubers formed with a normal size and shape (Croxdale et al. 1997). Earlier failures were of the gas supply (Musgrave et al. 1997). |
| Optional: longer, slimmer, weaker stems | `environment.gravimorphism`, off by default. At 1: length + 18%*, radius − 4%*, stiffness − 24%* at 0 g, and the same below `gravimorphismFloorG`. | Longer hypocotyls (Soga et al. 2002), by 16% (Kato et al. 2022), inflorescence stems 10 to 45% longer (Hoson et al. 2014), a less rigid base (Tanimura et al. 2022), 6 to 24% less lignin (Cowles et al. 1984). Off by default because lit plants were often smaller or slower in flight (Paul et al. 2012; Wu et al. 2020), and not uniformly (Califar et al. 2020). |

## Not modelled, on purpose

- Roots bending toward blue or red light (Vandenbrink et al. 2016; Millar et al. 2010):
  seen in seedlings under one-sided monochromatic light, and opposite to the white-light
  result the model follows.
- A handedness or angle of root skew: it differs between ecotypes and was measured on
  plates (Paul et al. 2012). The extra wander stands in for it.
- The slow spontaneous curve of seedlings (Hoson et al. 1999, 2004): it is about a tenth
  as fast as a gravitropic bend (Hoson 2014) and species differ.
- A change of size at 0 g by default, in either direction: the studies disagree (see
  gravimorphism above).
- Stems growing in random directions in the dark or under short days (Wu et al. 2020): the
  model has no photoperiod.
- Reaction wood: it follows bending stress, not gravity (Kwon et al. 2001).
- Roots bending toward moisture (Takahashi et al. 1999; Morohashi et al. 2017): the model
  has no moisture field.
- Water without drainage, root-zone hypoxia, warmer leaves without convection, thinner
  leaves (Stout et al. 2001; Kitaya et al. 2003; Stutte et al. 2006): real, but not the
  plant's form.
- A blend across the switches at 0.05 g (a climber's "up", a climber's flop past its
  self-support, a fruit resting on the ground): the Moon and Mars are on the side of Earth.
- Ground and water: the soil plane, floors and water surfaces stay where they are at 0 g.

## References

- Brown AH, Chapman DK, Johnsson A, Heathcote D (1995) Gravitropic responses of the Avena coleoptile in space and on clinostats. I. Gravitropic response thresholds. Physiologia Plantarum 95:27-33.
- Brown AH, Chapman DK, Lewis RF, Venditti AL (1990) Circumnutations of sunflower hypocotyls in satellite orbit. Plant Physiology 94:233-238.
- Califar B, Sng NJ, Zupanska A, Paul A-L, Ferl RJ (2020) Root skewing-associated genes impact the spaceflight response of Arabidopsis thaliana. Frontiers in Plant Science 11:239.
- Cowles JR, Scheld HW, Lemay R, Peterson C (1984) Annals of Botany 54 (Suppl 3):33-48.
- Croxdale J, Cook M, Tibbitts TW, Brown CS, Wheeler RM (1997) Structure of potato tubers formed during spaceflight. Journal of Experimental Botany 48:2037-2043.
- Driss-Ecole D, Legué V, Carnero-Diaz E, Perbal G (2008) Gravisensitivity and automorphogenesis of lentil seedling roots grown on board the International Space Station. Physiologia Plantarum 134:191-201.
- Ferl RJ, Paul A-L (2016) The effect of spaceflight on the gravity-sensing auxin gradient of roots: GFP reporter gene microscopy on orbit. npj Microgravity 2:15023.
- Hoson T (2014) Plant growth and morphogenesis under different gravity conditions: relevance to plant life in space. Life 4:205-216.
- Hoson T, Soga K, Mori R, et al. (1999) Morphogenesis of rice and Arabidopsis seedlings in space. Journal of Plant Research 112:477-486.
- Hoson T, Soga K, Mori R, Saiki M, Nakamura Y, Wakabayashi K, Kamisaka S (2004) Journal of Plant Research 117:449-455.
- Hoson T, Soga K, Wakabayashi K, et al. (2014) Plant Biology 16 (Suppl 1):91-96.
- Johnsson A, Brown AH, Chapman DK, Heathcote D, Karlsson C (1995) Gravitropic responses of the Avena coleoptile in space and on clinostats. II. Is reciprocity valid? Physiologia Plantarum 95:34-38.
- Johnsson A, Solheim BGB, Iversen T-H (2009) Gravity amplifies and microgravity decreases circumnutations in Arabidopsis thaliana stems: results from a space experiment. New Phytologist 182:621-629.
- Kato S, Murakami M, Saika R, Soga K, et al. (2022) Plants 11:465.
- Kiss JZ, Millar KDL, Edelmann RE (2012) Phototropism of Arabidopsis thaliana in microgravity and fractional gravity on the International Space Station. Planta 236:635-645.
- Kitaya Y et al. (2003) The effect of gravity on surface temperatures of plant leaves. Plant, Cell & Environment 26:497-503.
- Kobayashi A, Kim HJ, Tomita Y, et al. (2019) Circumnutational movement in rice coleoptiles involves the gravitropic response: analysis of an agravitropic mutant and space-grown seedlings. Physiologia Plantarum 165:464-475.
- Kwon M, Bedgar DL, Piastuch W, Davin LB, Lewis NG (2001) Phytochemistry 57:847-857.
- Link BM, Busse JS, Stankovic B (2014) Seed-to-seed-to-seed growth and development of Arabidopsis in microgravity. Astrobiology 14:866-875.
- Millar KDL, Kumar P, Correll MJ, Mullen JL, Hangarter RP, Edelmann RE, Kiss JZ (2010) A novel phototropic response to red light is revealed in microgravity. New Phytologist 186:648-656.
- Morohashi K, Okamoto M, Yamazaki C, et al. (2017) Gravitropism interferes with hydrotropism via counteracting auxin dynamics in cucumber roots: clinorotation and spaceflight experiments. New Phytologist.
- Musgrave ME, Kuang A, Matthews SW (1997) Plant reproduction during spaceflight: importance of the gaseous environment. Planta 203:S177-S184.
- Musgrave ME, Kuang A, Xiao Y, Stout SC, Bingham GE, Briarty LG, Levinskikh MA, Sychev VN, Podolski IG (2000) Gravity independence of seed-to-seed cycling in Brassica rapa. Planta 210:400-406.
- Nakano M, Furuichi T, Sokabe M, Iida H, Yano S, Tatsumi H (2022) Entanglement of Arabidopsis seedlings to a mesh substrate under microgravity conditions in KIBO on the ISS. Plants 11:956.
- Nakashima J, Pattathil S, Avci U, Chin S, Sparks JA, Hahn MG, Gilroy S, Blancaflor EB (2023) Glycome profiling and immunohistochemistry uncover changes in cell walls of Arabidopsis thaliana roots during spaceflight. npj Microgravity 9:68.
- Paul A-L, Amalfitano CE, Ferl RJ (2012) Plant growth strategies are remodeled by spaceflight. BMC Plant Biology 12:232.
- Soga K, Wakabayashi K, Kamisaka S, Hoson T (2002) Planta 215:1040-1046.
- Stout SC, Porterfield DM, Briarty LG, Kuang A, Musgrave ME (2001) Evidence of root zone hypoxia in Brassica rapa L. grown in microgravity. International Journal of Plant Sciences 162:249-255.
- Stutte GW, Monje O, Hatfield RD, Paul A-L, Ferl RJ, Simone CG (2006) Microgravity effects on leaf morphology, cell structure, carbon metabolism and mRNA expression of dwarf wheat. Planta 224:1038-1049.
- Sychev VN, Levinskikh MA, Gostimsky SA, Bingham GE, Podolsky IG (2007) Spaceflight effects on consecutive generations of peas grown onboard the Russian segment of the International Space Station. Acta Astronautica 60:426-432.
- Takahashi H et al. (1999) A spaceflight experiment for the study of gravimorphogenesis and hydrotropism in cucumber seedlings. Journal of Plant Research 112:497-505.
- Tanimura Y, Mabuchi A, Soga K, et al. (2022) Suppression of secondary wall formation in the basal supporting region of Arabidopsis inflorescence stems under microgravity conditions in space. Biological Sciences in Space 36:1-8.
- Vandenbrink JP, Herranz R, Medina FJ, Edelmann RE, Kiss JZ (2016) A novel blue-light phototropic response is revealed in roots of Arabidopsis thaliana in microgravity. Planta 244:1201-1215.
- Wu Y, Xie J, Wang L, Zheng H (2020) Life 10:26.
