# What does not agree yet

[All results](RESULTS.md)

## Do not agree: 1 cases

| Case | Hazard | Furthest off |
|---|---|---|
| [The flash floods](#the-flash-floods) | Hurricane Maria, Dominica | Overlap with the mapped flash floods (csi): 0.22, accepted at least 0.4 |

## Partly agree: 11 cases

| Case | Hazard | Furthest off |
|---|---|---|
| [Waves that keep their height](#waves-that-keep-their-height) | Coastal waves and surge | Height lost over ten wave lengths, waves of 12 s: 16.3 %, accepted at most 10 % |
| [Cascade Mountains, 2021](#cascade-mountains-2021) | Landslides and debris flows | Overlap with the mapped ground (csi): 0.29, accepted at least 0.4 |
| [Days that made history](#days-that-made-history) | Wildfire | Largest difference with the equation of the mcarthur index: 8.03 %, accepted at most 2 % |
| [Fire from crown to crown](#fire-from-crown-to-crown) | Wildfire | Winds and forests where the crowns catch fire, as they did in canada: 44.4 %, accepted at least 75 % |
| [Thomas fire, California 2017](#thomas-fire-california-2017) | Wildfire | Overlap of the two areas (csi): 0.331, accepted at least 0.4 |
| [A dark courtyard](#a-dark-courtyard) | Heat stress | Correlation over the hours: 0.74, accepted at least 0.8 |
| [Fall speed of hailstones](#fall-speed-of-hailstones) | Hail | Fall speed of a 5 cm stone: 29.8 m/s, should be 32 m/s |
| [Over hard and soft ground](#over-hard-and-soft-ground) | Noise | Soft ground, compared with hard: -2.83 dB, should be -4.97 dB |
| [The same containers, wind along the rows](#the-same-containers-wind-along-the-rows) | Wind | Bias, as part of the free wind: -0.193, accepted -0.15 to 0.15 |
| [The storm as a whole](#the-storm-as-a-whole) | Hurricane Maria, Dominica | Gain over the best single hazard: 1.03, accepted at least 1.05 |
| [The storm in one model](#the-storm-in-one-model) | Hurricane Maria, Dominica | Overlap with the mapped flash floods (csi): 0.205, accepted at least 0.4 |

## The flash floods

*Do the rivers flood where flash floods were mapped?*

Water alone reaches 25% of the mapped flash floods. The rivers of that night carried trees, boulders and the mud of thousands of landslides, and rose far above the level of the water alone. This is the case where one hazard at a time falls short.

**What would repair it.** Let the debris of the slopes and the beds of the rivers enter the flood. The multi-hazard model does the first already (multihazard/05), and that alone is not enough. Large for FastFlood itself.

![The flash floods](multihazard/03_flash_floods.png)

[All numbers](multihazard/README.md#the-flash-floods)

## Waves that keep their height

*Does a wave lose height on its way when nothing slows it down?*

Waves lose height on their way, with 25 cells to a wave, the short ones most. Close to the shore this matters little. For a wide bay use smaller cells or start the waves nearer to the coast.

**What would repair it.** Smaller cells, or a scheme that loses less height. For most coasts the way is too short to matter. Small.

![Waves that keep their height](coast/02_wave_height.png)

[All numbers](coast/README.md#waves-that-keep-their-height)

## Cascade Mountains, 2021

*And a slide of a quarter of the size, from the same scar twelve years later?*

The debris runs down to the river, about 70 m further than mapped. On its way it covers three times too much ground. The real flow stayed in a small stream channel, about as wide as one cell of 10 m, and this terrain hardly shows that channel. The model of Keck et al. was too wide here as well.

**What would repair it.** A terrain with cells of 2 to 5 m, in which the stream channel shows. At 10 m the channel is one cell wide, and the debris runs over its banks. Work: medium, the lidar data of Washington State are free.

![Cascade Mountains, 2021](landslide/09_cascades_2021.png)

[All numbers](landslide/README.md#cascade-mountains-2021)

## Days that made history

*Does the danger index stand out on the days of the great fires in Australia?*

The danger index gives 100 for the fires of 1939, as McArthur meant it, and far more for Black Saturday. It stays up to 8% below the published equations in strong wind: FastWildfire lets the effect of the wind level off above 45 km/h, on purpose.

**What would repair it.** Nothing. The wind levels off on purpose above 45 km/h, and the largest difference is 8%.

![Days that made history](wildfire/05_danger_days.png)

[All numbers](wildfire/README.md#days-that-made-history)

## Fire from crown to crown

*Does fire run through the tops of the trees as fast as it did in forests in Canada?*

Where the crowns burn, the fire is as fast as in the Canadian system, which rests on experiments and real fires: typically 0.92 times. But they catch fire in only 44% of these winds and forests. The fire on the ground below them (fuel TU5) stays too weak, a known weakness of all models that start from Rothermel's equation.

**What would repair it.** A stronger fire on the ground below the trees, for example Rothermel's rate times a factor that is calibrated on experiments, or the rule of Cruz and others (2004) that starts from the wind, the height of the crowns and the dry fuel. Medium.

![Fire from crown to crown](wildfire/06_crown_fire.png)

[All numbers](wildfire/README.md#fire-from-crown-to-crown)

## Thomas fire, California 2017

*And a fire in dry shrubs and steep hills, at its first night?*

The first night of one of the largest fires of California, 5 December 2017, with the number of embers of the Tubbs fire. The modelled fire overlaps the area that the satellite saw for 33%, and for 5% when it only runs along the ground. With the wind of FastWind over the hills the overlap is 38%, and 22% of the modelled fire lies outside the real one, was 29%. The front is 21 km from the start, where the satellite saw it at 26 km. The real fire went further south than the wind of the weather model takes it.

**What would repair it.** The wind: the real fire went further south than the hourly wind of the weather model takes it. A finer weather model, or wind measured at stations, comes first. Then fuels that are checked in the field: half of the burned area is mapped as light shrubs. Medium.

![Thomas fire, California 2017](wildfire/08_thomas_2017.png)

[All numbers](wildfire/README.md#thomas-fire-california-2017)

## A dark courtyard

*And in a courtyard where the autumn sun does not reach the ground?*

Kronhuset courtyard, one clear day in October. The typical error is 7.1 °C (bias -1.5 °C). The research model SOLWEIG reports 3 to 7 °C for these stations.

**What would repair it.** Heat from walls that were in the sun before, and sun that is reflected into the shade. One day of ten hours is little to judge by: more days first. Medium.

![A dark courtyard](heat/06_courtyard.png)

[All numbers](heat/README.md#a-dark-courtyard)

## Fall speed of hailstones

*Do hailstones fall at the right speed?*

The model is 5 to 8% slower than the table that roof tests are based on. The growth with size is right.

**What would repair it.** A little less drag for stones of 5 cm. The energy of a stone goes up by about 15% with it. Small.

![Fall speed of hailstones](hail/01_fall_speed.png)

[All numbers](hail/README.md#fall-speed-of-hailstones)

## Over hard and soft ground

*How much sound does grass take away, compared with asphalt?*

The effect of soft ground differs from the official European test cases.

**What would repair it.** The ground effect of the European method (CNOSSOS-EU) for the source, the middle and the listener apart. Small.

![Over hard and soft ground](noise/05_ground.png)

[All numbers](noise/README.md#over-hard-and-soft-ground)

## The same containers, wind along the rows

*And when the wind blows between the rows?*

With the wind along the rows most of the flow goes through the lanes. The speed is on average 0.19 of the free wind too low, and 60% of the points are within 25%.

**What would repair it.** Calibrate the drag along streets that lie in the direction of the wind. Small.

![The same containers, wind along the rows](wind/05_containers_side.png)

[All numbers](wind/README.md#the-same-containers-wind-along-the-rows)

## The storm as a whole

*Which land was hit by anything at all: a scar, debris or a flood?*

Together the two hazards overlap 26% with all land that was hit, against 26% for landslides and 5% for floods alone. Where slopes fail was fitted on one half of the area and used on the other. The flood adds little to the landslides, because the debris already runs into the same rivers. With the scars known the overlap is 52%: the paths are good, and the weak spot is where slopes fail.

**What would repair it.** Better scars: a map of the soils, and the trees that the wind took. With the mapped scars the overlap doubles. A flood that carries the debris, as in the storm in one model, would add more than water alone. Medium.

![The storm as a whole](multihazard/04_all_together.png)

[All numbers](multihazard/README.md#the-storm-as-a-whole)

## The storm in one model

*What if rain, landslides, debris and floods run together over whole catchments, in the experimental multi-hazard model?*

The failed soil mixes with the flood, thins out to 4% solids in the deep streams, and 8 million m³ of water and debris reach the sea. But the rivers stay in their channels: they are deeper than 1 m on 26% of the mapped flash floods, against 27% that FastFlood wets with water alone. The real rivers filled the floor of the valley. The model takes nothing from the beds of the rivers, and its cells of 10 m are wider than many of them. An earlier version reached 45%, but that was an error: rivers piled up when it rained. The depth of the soil, 0.7 m, was chosen on this event. Wind and trees were left out.

**What would repair it.** Rivers that take up their beds: the debris flow model can do this now, the multi-hazard model does not use it yet. Then cells of 10 m (FASTHAZARD_STORM_CELL=10, on a graphics card), so that the channels fit, and a map of the soil depth. If the lidar was flown after the storm, the rivers had already filled up by then. Medium.

![The storm in one model](multihazard/05_storm_in_one_model.png)

[All numbers](multihazard/README.md#the-storm-in-one-model)
