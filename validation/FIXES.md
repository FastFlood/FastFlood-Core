# What the validation repaired

The cases found eighteen errors in the models. All are repaired, in December 2026. Fires got crowns and embers, which were missing.

![Before and after](results/repairs.png)

| Repaired | Case | Before | Now |
|---|---|---|---|
| [Cohesion on slopes](#cohesion-on-slopes) | [landslide/01](results/landslide/README.md) | Wrong unit | As in the textbook |
| [Fire in dry grass](#fire-in-dry-grass-and-all-40-fuels) | [wildfire/01](results/wildfire/README.md) | A third too slow, 15 fuels of the 40 | As Behave, all 40 fuels |
| [Fire between 16 directions](#fire-between-16-directions) | [wildfire/04](results/wildfire/README.md) | 60% of the right speed in the worst direction | 98% |
| [The width of fires](#the-width-of-fires) | [wildfire/03](results/wildfire/README.md) | 8.8 times as long as wide in strong wind | 3.2 times (Behave: 3.1) |
| [Hail damage and TORRO classes](#hail-damage-and-torro-classes) | [hail/05 and 06](results/hail/README.md) | Damage from 1.3 cm | Damage from 3.7 cm |
| [Evaporation in a warmer climate](#evaporation-in-a-warmer-climate) | [drought/04](results/drought/README.md) | 5% per °C | 2.75% per °C |
| [Noise barriers](#noise-barriers) | [noise/04](results/noise/README.md) | 4 or 13 dB, depending on the grid | About 8 dB, as it should be |
| [One source of noise](#one-source-of-noise) | [noise/02](results/noise/README.md) | 11 dB too loud at 800 m | 2 dB too quiet |
| [Tsunami source on a map](#tsunami-source-on-a-map) | [tsunami/05](results/tsunami/README.md) | Ran out of memory with a second grid | Okushiri within the limits |
| [The sea after a wave](#the-sea-after-a-wave) | [tsunami/06](results/tsunami/README.md) | The sea sank by 0.70 m | 0.04 m |
| [Debris on steep slopes](#debris-water-and-solids) | [landslide/04](results/landslide/README.md) | 41% too much speed on 30° | Exact |
| [Piles of sand](#debris-water-and-solids) | [landslide/05](results/landslide/README.md) | Spread twice as far as in the laboratory | 6% from it |
| [Mud that keeps its pressure](#debris-water-and-solids) | [landslide/06](results/landslide/README.md) | Deposit of 8 m, measured 16 | 11 m |
| [Rivers in the rain](#debris-water-and-solids) | [multihazard/05](results/multihazard/README.md) | Rivers in steep valleys filled up when it rained, up to 15 m | They run on |
| [Thin layers on crests](#debris-water-and-solids) | [landslide/11](results/landslide/README.md) | Films of a few tenths of a millimetre at 700 m/s and more, which also made runs up to 30 times slower | Within the energy of the fall |
| [Soil that fails in a storm](#debris-water-and-solids) | [multihazard/05](results/multihazard/README.md) | The multi-hazard model let it go with the pressure of still water, whatever the material | With the pressure and the water of the material |
| [Threads in a script](#debris-water-and-solids) | `test/test_rasterflow.cc` | `FlowDynamic` gave other answers with more threads: 3.0 m/s and not 3.6 | The same with any number |
| [Rain from a table](#rain-from-a-table) | [multihazard/02](results/multihazard/README.md) | FastFlood stopped with an error after a good run | Works |

| New | Case | Before | Now |
|---|---|---|---|
| [Weather and FastWind for fires](#the-wind-for-a-fire) | [wildfire/07 and 08](results/wildfire/README.md) | One wind | Every hour, over the hills |
| [Return flow behind hills](#return-flow-behind-hills) | [wind/02 and 03](results/wind/README.md) | An option | Standard, error on Bolund 18% and not 28% |
| [Failures that grow into landslides](#slopes-that-fail-in-a-storm) | [multihazard/05](results/multihazard/README.md) | Loose cells: the median landslide was 100 m² on cells of 10 m, and its debris stopped after 20 m | Landslides of the size that was mapped, whatever the cells, and debris that runs into the gullies |
| Soil depth from a map in the multi-hazard model | [multihazard/05](results/multihazard/README.md) | One depth | `soil_depth_map` |
| [Crowns and embers](#crowns-and-embers) | [wildfire/07 and 08](results/wildfire/README.md) | Overlap 4% and 2% | 60% and 38% |

**What this changes for results.** Slopes in FastSlide are stronger for the same cohesion, so a calibration by hand has to be made again. Fires in grass and in strong wind get larger, small hail does no damage, and noise maps change by a few dB behind walls and buildings. Debris is slower on steep slopes, and piles of dry material spread less. The other results stay as they were.

## Cohesion on slopes

The forces on the slope were in kilograms per m² and the cohesion in Pa or kPa. Cohesion counted 9.8 times too much in the tool SlopeStability and about 100 times too little in FastSlide. The tools also added the weight of the ground water to a soil that already had it. Both now use one function, in Pa: `InfiniteSlopeForces` in `model/fastslide/stability.h`.

## Fire in dry grass, and all 40 fuels

The fuels of one size class are now added together before they are weighed (Albini 1976). FireSpread also has all 40 fuel models of Scott and Burgan, where the 25 others used to count as bare ground. 37 of them are within 0.2% of Behave in the unit tests. GR1, SH1 and TL1 are slower, because FastHazard keeps Rothermel's limit on the wind and Behave leaves it out.

## Fire between 16 directions

The fire goes from cell to cell in 16 directions. In strong wind the front is narrow, and between two directions it falls behind.

The repair lets the fire reach a cell from every point on the line between two neighbours, not only from their centres. The run time stays the same.

- Worst direction in a wind of 8 m/s: 98% of the right speed, was 60%.

## The width of fires

Fires were far too narrow in strong wind. Anderson's formula (1983) for the shape has one set of numbers for miles per hour and one for metres per second. The code took the numbers for metres per second with a wind in miles per hour, so the wind counted 2.24 times. Behave and ELMFIRE both use 0.1147 and 0.0692 for miles per hour. FastHazard does so now too.

- In 10 m/s over shrubs a fire is 3.2 times as long as wide. Behave gives 3.1. It was 8.8.
- The first version of case wildfire/03 used the same wrong numbers as reference and did not see it. It now compares with Behave itself.
- The burned area of the ground fires grows two to three times: overlap 4 to 10% for the Tubbs fire and 2 to 5% for the Thomas fire.
- This changes every fire in wind. The speed of the front stays the same.
- Crown fires have the shape of Rothermel (1991), as in Behave.

## Crowns and embers

FireSpread knew only fire along the ground. It now has two more ways to go on, in `algorithms/fire/crownember.h`. Both are off unless you ask for them, so earlier results stay the same.

- **Crowns.** The trees burn where the fire below them is intense enough (Van Wagner 1977). A dense canopy carries the fire by itself, at the speed of Cruz and others (2005).
- **Embers.** Every burned hectare throws embers ahead with the wind (Sardoy and others 2008). They start a fire when they land on dry fuel (Schroeder 1969). Where they land is chance, so the fire runs 20 times. The map shows the middle run and the share of the runs in which a cell burns.

The number of embers is the only number that was calibrated: 30 per hectare gives the best overlap on the Tubbs fire. From 20 to 100 it hardly matters. It was used unchanged for the Thomas fire.

| Overlap with the burned area | Tubbs (calibrated) | Thomas (the test) |
|---|---:|---:|
| Along the ground, as before | 4% | 2% |
| Along the ground, with the right width | 11% | 5% |
| With crowns and embers | 56% | 33% |
| And with the wind of FastWind | 60% | 38% |

Where crowns burn, the fire is typically 0.92 times as fast as in the Canadian system. But they catch fire too rarely.

## The wind for a fire

- **Weather over time.** FireSpread takes a table with the wind, temperature and humidity of every hour (`weather=table`, or `-spreadweather` in FastWildfire). It could only take one wind, or a forecast.
- **FastWind** can blow the fire over the hills (`fastwind=true`, or `-spreadfastwind`), or maps that it made before (`wind_east`, `wind_north`, or `-spreadwind`).
- The fire now takes the wind of FastWind at 6 m and over open land. It took the wind at 2 m between the plants. But the fuel models expect the wind at 20 feet above the plants, and take the drag of the plants off themselves, so it counted twice. Runs with FastWind therefore change.
- FastWind runs once for every 5 degrees of wind direction, and not for every hour.

## Return flow behind hills

FastWind had a step after the potential flow for the wind that turns back at a cliff and behind a steep hill (`-momentum`), and it was off. It is now on, in the program, the app, the scripts and the wind for fires. `-n_iters_momentum 0` turns it off.

- The error in the speed on Bolund is 18%, and 28% without the step. In the blind test of the same hill the linear models had 24% on average, and the RANS models 15%.
- Wind that meets the gentle side of the hill gets worse: 21%, and 14% without the step.
- The lengths in the step are in metres and fit a hill of this size. On a hill five times as large it does nothing.

## Hail damage and TORRO classes

Many small stones no longer break a roof by their number alone. The TORRO class follows the middle of each class in the table of the scale, up to H10.

## Evaporation in a warmer climate

Climate models give 1.5 to 4% more evaporation per degree (Scheff and Frierson 2014), because warm air holds more water but also gets moister. FastDrought takes the middle of that.

## Noise barriers

Eight of the 16 sound rays go two cells one way and one cell the other. They step over a wall of one cell. The screening also treated every wall as if it stood halfway between the road and the listener.

The repair looks at the two cells in between. It keeps the obstacle that stands highest as seen from the source, and takes the detour over that place (Maekawa).

- The wall at 40 m gives 8.0 dB (Maekawa: 7.7), and at 30 m 9.1 dB (8.5).
- Moving the wall by one cell now changes the level by 1.6 dB at most. It was 9.8.
- All noise maps with buildings or walls change by a few dB.

## One source of noise

Sound of a road loses 3 dB when the distance doubles, sound of one machine 6 dB. FastNoise always uses the road.

The repair adds the option `points` to the tool NoiseRayTrace, for machines and wind turbines. Without the option nothing changes. FastNoise itself could use it for its industry sources, which is a choice for later.

- From 50 to 800 m the level falls by 29.7 dB (physics with air: 27.8). It was 16.7.

## Tsunami source on a map

Three errors that hide each other, all in runs with a second, coarser grid for the ocean:

1. A source given as a map had no place, so the ocean grid started at longitude and latitude 0 and filled the memory.
2. The sea was filled from the edges of the grid. When the bathymetry ends before the edge, the whole ocean stayed dry, without a warning.
3. The time step was never more than one second, also in the deep ocean with cells of kilometres.

All three are repaired.

- Okushiri with the coast at 150 m: the measured heights are 1.10 times the modelled ones, with a scatter of 1.47. Tsunami services ask for 0.8 to 1.2 and below 1.6. On one grid of 300 m it was 1.66.
- The 2011 tsunami runs in 57 seconds and not 329. The buoys give the same result: 2.6 minutes and 0.95 of the height.
- The unit tests of the tsunami model pass.

## The sea after a wave

At an open edge the water of a wave ran out and nothing came back, so the sea sank behind the wave. The edge now lets a crest out and lets water in when the sea is below its normal level.

- At the four buoys of 2011 the sea ends 0.04 m below its level. It was 0.70 m.
- The height of the first wave at the buoys is 1.03 times the measured one. It was 0.95.
- The laboratory cases, the coast and the landslides give the same results as before.
- The version for the graphics card has this too.

## Rain from a table

FastFlood reads rain from a map or from a table. With a table it first tried the map, kept the error of that try, and stopped at the end with "fatal error", although the simulation was fine. The error is now cleared.

## Slopes that fail in a storm

The multi-hazard model let every cell fail for itself, and each cell had its own random cohesion. On cells of 10 m the storm on Dominica gave thousands of failures of a single cell. Each spread to a layer of 10 cm and stopped one or two cells further on. The total area was right, the landslides were not.

- **Iterative failure** (van den Bout et al. 2018). The soil that fails lowers the ground, and next to the scarp the steepest side of a cell counts. So the soil around it can fail in turn, until all that is left stands.
- **Weak spots with a size of their own.** The cohesion varies over about 40 m and no longer from cell to cell. The area that fails is now nearly the same on cells of 10, 20 and 40 m.
- **More soil on steep slopes.** The soil thinned from 25° and was nearly gone at 50°, so failures came where the real ones did not (no better than chance). It now thins from 40 to 70°.
- **A warning** when the soil is too weak to stand before the storm. The steepest slopes then counted as rock, and the failures moved to gentler ones.

FastSlide is not changed. It has the iterative method already, as an option.

## Debris: water and solids

The multiphase solver and the script function `FlowDebris` were two models. They are now one (`model/multiphase/mpsolver.h`), with two phases that each have their own velocity (Pudasaini 2012). `FlowDebris` had errors of its own: gravity on the solids counted 1.4 times, and with more than one thread a run could stop early, so each run gave another answer. `FlowDynamic`, for water, had the same error with threads. FastSlide keeps its own rapid runout.

**Repaired**

- **Slopes.** The solids are pulled with g times sine times cosine of the slope, and no longer with the tangent (Hergarten and Robl 2015). An even layer has the exact speed from 15 to 40°, in every direction.
- **Rivers in the rain.** Rain lies as a thin film on the sides of a valley. The scheme took that film for the surface of the river, pushed the river against the side and left it unable to run on. Rivers in steep valleys filled up as soon as it rained, up to 15 m deep and at 60 m/s. This held back the storm on Dominica more than any property of the soil.
- **Thin layers keep a sane speed.** On a crest a film of a few tenths of a millimetre got the push of a layer of metres: 750 m/s in the test that now guards it.
- **Momentum goes by mass**, so it stays the same where heavy debris runs into water.
- **Soil that fails in a storm** starts with the pressure and the water of its material. The multi-hazard model used that of still water and 55% solids for every material.

**New**

- **The grains set the behaviour.** Viscosity, yield stress, the drag between the phases, a drag on the solids with the square of their speed and the time that excess pore pressure needs to leak away all follow from the sizes of the grains and how many there are (`model/multiphase/mpgrains.h`).
- **Mud runs far without a trick.** Its clay and silt make the water heavy, so the larger grains float and hardly rub. The mudflow no longer needs excess pressure.
- **Erosion that does not run away:** the stress of the flow above the strength of the bed, over the momentum the soil has to get. The growth of McDougall and Hungr is still there.
- **All viscous stresses** of Pudasaini (2012), and virtual mass as an option.
- **Blocks** that are not broken up yet (Pudasaini and Mergili 2024). When a block breaks is a rule of our own: where the ground bends it upwards with more than its strength.
- **Maps** for the friction, cohesion, grain size, clay and silt, density, solid fraction and how far the material is broken up.
- A map `solids_at_peak`: how much of the flow was solid when it was deepest.

**How blind are the cases?** Three numbers were chosen with these cases in view: the pore pressure of the debris flow (1.48 times that at rest, on the flume of the USGS), the clay and silt in the wet landslide (20%, close to its earlier friction) and the share of the stress that erodes (0.1, a few cm/s as at Illgraben and in the flume; the Olympic Mountains). The drag on the solids was first that of colliding grains, which stopped the flume far too early. It is now that of a rough bed.

Water alone gives nearly the same results as before. Only thin water on steep, rough ground differs. The flow runs on the graphics card too.
