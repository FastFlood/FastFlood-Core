# Landslides and debris flows

[All hazards](../RESULTS.md)

Three questions: when does a slope fail, how fast does the debris move, and how far does it go. The first cases have exact answers, then come a laboratory, the debris flow flume of the USGS and the landslides of Hurricane Maria on Dominica. The largest of those give the real reach of landslides against their size. The last cases are real landslides, one by one, with the ground measured before and after.

| Case | Compared with | Result |
|---|---|---|
| [When a slope fails](#when-a-slope-fails) | exact solution | agrees |
| [Rain that makes a slope unstable](#rain-that-makes-a-slope-unstable) | exact solution | agrees |
| [Slopes that slide in an earthquake](#slopes-that-slide-in-an-earthquake) | published reference | agrees |
| [Dry sand let loose on a slope](#dry-sand-let-loose-on-a-slope) | exact solution | agrees |
| [A column of sand that falls over](#a-column-of-sand-that-falls-over) | laboratory | agrees |
| [The debris flow flume of the USGS](#the-debris-flow-flume-of-the-usgs) | laboratory | agrees |
| [Large landslides go further](#large-landslides-go-further) | real event | agrees |
| [Cascade Mountains, 2009](#cascade-mountains-2009) | real event | agrees |
| [Cascade Mountains, 2021](#cascade-mountains-2021) | real event | partly agrees |
| [Olympic Mountains, 1980s](#olympic-mountains-1980s) | real event that set one number | agrees |
| [Acheron rock avalanche, New Zealand](#acheron-rock-avalanche-new-zealand) | real event that set one number | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## When a slope fails

*Is the balance between weight, friction, cohesion and water right?*

**Agrees.** Weight, friction, cohesion and water add up as in the textbook. Until December 2026 cohesion counted 9.8 times too much in this tool and the water added weight twice; both are repaired.

![When a slope fails](01_factor_of_safety.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error, dry soil without cohesion | 0.000206 % |  | at most 3 % | yes |
| largest error, wet soil without cohesion | 0.000202 % |  | at most 5 % | yes |
| largest error, dry soil with cohesion | 0.000185 % |  | at most 5 % | yes |
| factor of safety of a dry slope of 30° with 5 kPa | 1.52 | 1.52 |  |  |

Compared with: exact solution.

Run and compare it: `python run.py landslide/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_factor_of_safety](../../examples/landslide/01_factor_of_safety), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0; max_safety=100"), "01_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0.5; max_safety=100"), "02_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=1; max_safety=100"), "03_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0; max_safety=100"), "04_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0.5; max_safety=100"), "05_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=1; max_safety=100"), "06_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0; max_safety=100"), "07_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0.5; max_safety=100"), "08_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=1; max_safety=100"), "09_");
    // and more, see run.as
```

</details>

- Skempton, A.W. & DeLory, F.A. (1957). Stability of natural slopes in London clay. Proc. 4th Int. Conf. Soil Mech. Found. Eng. 2, 378-381.

## Rain that makes a slope unstable

*Does the soil get wetter down the slope as it should, and weaker?*

**Agrees.** The water collects down the slope and the soil weakens just as the equations say.

![Rain that makes a slope unstable](02_rain_and_slope.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error of the wetness | 0.00227 |  | at most 0.05 | yes |
| largest error of the factor of safety | 0.00134 |  | at most 0.05 | yes |

Compared with: exact solution.

Run and compare it: `python run.py landslide/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_rain_and_slope](../../examples/landslide/02_rain_and_slope), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("ShallowLandslide", "dem=dem_in; recharge=50.0; transmissivity=65; cohesion=2; friction=33; depth=1.0; density=1900"), "");
}
```

</details>

- Montgomery, D.R. & Dietrich, W.E. (1994). A physically based model for the topographic control on shallow landsliding. Water Resour. Res. 30, 1153-1171. doi:10.1029/93WR02979
- Pack, R.T., Tarboton, D.G. & Goodwin, C.N. (1998). The SINMAP approach to terrain stability mapping.

## Slopes that slide in an earthquake

*How far does a slope move when the ground shakes?*

**Agrees.** The displacement follows the fit to the records of 2270 earthquakes.

![Slopes that slide in an earthquake](03_earthquake.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference | 0.000603 % |  | at most 5 % | yes |

Compared with: published reference.

Run and compare it: `python run.py landslide/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_earthquake](../../examples/landslide/03_earthquake), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/safety.tif", "safety_in");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.2"), "01_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.3"), "02_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.4"), "03_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.6"), "04_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.8"), "05_");
}
```

</details>

- Jibson, R.W. (2007). Regression models for estimating coseismic landslide displacement. Eng. Geol. 91, 209-218. doi:10.1016/j.enggeo.2007.01.013

## Dry sand let loose on a slope

*Does a mass of dry material run down a slope at the right speed?*

**Agrees.** The speed is right on slopes up to 40°.

![Dry sand let loose on a slope](04_dry_avalanche.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| acceleration of an even layer on 20° | 1.73 m/s² | 1.73 m/s² | ±10% | yes |
| acceleration of an even layer on 30° | 3.41 m/s² | 3.41 m/s² | ±10% | yes |
| acceleration of an even layer on 40° | 4.98 m/s² | 4.98 m/s² | ±10% | yes |
| distance after 10 s | 203 m | 200 m | ±10% | yes |
| largest error of the distance | 6.47 % |  | at most 15 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py landslide/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_dry_avalanche](../../examples/landslide/04_dry_avalanche), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=2.0; frames=2; folder=out/01_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "01_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=4.0; frames=2; folder=out/02_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "02_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=6.0; frames=2; folder=out/03_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "03_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=8.0; frames=2; folder=out/04_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "04_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=10.0; frames=2; folder=out/05_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "05_");
    DataLoad("inputs/dem_2.tif", "dem_in_3");
    DataLoad("inputs/release_2.tif", "release_in_4");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_3; release=release_in_4; duration=4; frames=2; folder=out/06_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "06_");
    // and more, see run.as
```

</details>

- Mangeney, A., Heinrich, P. & Roche, R. (2000). Analytical solution for testing debris avalanche numerical models. Pure Appl. Geophys. 157, 1081-1096. doi:10.1007/s000240050018
- Hergarten, S. & Robl, J. (2015). Modelling rapid mass movements using the shallow water equations in Cartesian coordinates. Nat. Hazards Earth Syst. Sci. 15, 671-685. doi:10.5194/nhess-15-671-2015

## A column of sand that falls over

*How far does a pile of sand spread when its wall is taken away?*

**Agrees.** Low piles spread as in the laboratory. The grains hold each other, so they push the sand out with about half of the force of water (Jaky 1944). The spread in the model depends on the friction angle, here 31°. In the laboratory it did not.

![A column of sand that falls over](05_sand_column.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean error for low columns (height up to 1.5 times the width) | 6.02 % |  | at most 20 % | yes |
| error for the highest column | -8.28 % |  |  |  |

Compared with: laboratory.

Run and compare it: `python run.py landslide/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_sand_column](../../examples/landslide/05_sand_column), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=25; frames=2; folder=out/01_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "01_");
    DataLoad("inputs/release_2.tif", "release_in_3");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_3; duration=25; frames=2; folder=out/02_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "02_");
    DataLoad("inputs/release_3.tif", "release_in_4");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_4; duration=25; frames=2; folder=out/03_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "03_");
    DataLoad("inputs/release_4.tif", "release_in_5");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_5; duration=25; frames=2; folder=out/04_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "04_");
    DataLoad("inputs/release_5.tif", "release_in_6");
    // and more, see run.as
```

</details>

- Lube, G., Huppert, H.E., Sparks, R.S.J. & Freundt, A. (2005). Collapses of two-dimensional granular columns. Phys. Rev. E 72, 041301. doi:10.1103/PhysRevE.72.041301

## The debris flow flume of the USGS

*How far does 10 m³ of real debris run out at the end of a long flume?*

**Agrees.** The front races down the flume and stops where the debris stopped in the experiments.

![The debris flow flume of the USGS](06_usgs_flume.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| length of the deposit | 11 m | 15.9 m | ±40% | yes |
| speed of the front between 32 and 66 m | 10.9 m/s |  | 7 to 16 m/s | yes |
| depth of the deposit | 0.531 m |  |  |  |

Compared with: laboratory.

Run and compare it: `python run.py landslide/06`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [06_usgs_flume](../../examples/landslide/06_usgs_flume), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=40; frames=80; folder=out/frames; gpu=off; material=debris flow; solid_fraction=0.6"), "");
}
```

</details>

- Iverson, R.M., Logan, M., LaHusen, R.G. & Berti, M. (2010). The perfect debris flow? Aggregated results from 28 large-scale experiments. J. Geophys. Res. 115, F03005. doi:10.1029/2009JF001514
- Major, J.J. (1997). Depositional processes in large-scale debris-flow experiments. J. Geol. 105, 345-366: deposits of 15 and 16.7 m long.

## Large landslides go further

*Does the debris reach as far as real landslides of the same size?*

**Agrees.** The drop divided by the length of the path falls with the size of the landslide, close to the line through 204 landslides from all over the world.

![Large landslides go further](07_reach_and_size.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| typical factor between model and the line of 204 landslides | 1.24 |  | at most 1.35 | yes |
| the largest landslide reaches further than the smallest: ratio of H/L | 0.648 |  | at most 0.9 | yes |
| median H/L on Dominica | 0.585 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py landslide/07`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [07_reach_and_size](../../examples/landslide/07_reach_and_size), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in; fluids=fluids_in"), "01_");
    DataLoad("inputs/solids_2.tif", "solids_in_4");
    DataLoad("inputs/fluids_2.tif", "fluids_in_5");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_4; fluids=fluids_in_5"), "02_");
    DataLoad("inputs/solids_3.tif", "solids_in_6");
    DataLoad("inputs/fluids_3.tif", "fluids_in_7");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_6; fluids=fluids_in_7"), "03_");
    // and more, see run.as
```

</details>

- Corominas, J. (1996). The angle of reach as a mobility index for small and large landslides. Can. Geotech. J. 33, 260-271. doi:10.1139/t96-005
- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: the landslides of Hurricane Maria on Dominica, 2017. The 125 that a 30 m elevation model can resolve.

## Cascade Mountains, 2009

*Does a debris avalanche of 90,000 m³ run down the slope and stop in the valley, as the real one did?*

**Agrees.** A wet slope near Mount St. Helens gave way during rain on snow, and the debris stopped in the river valley below. The model does the same with the standard material: no number was fitted to this slide. The model spreads somewhat wider than the mapped ground.

![Cascade Mountains, 2009](08_cascades_2009.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mapped ground that the model reaches | 98.3 % |  | at least 60 % | yes |
| overlap with the mapped ground (CSI) | 0.586 |  | at least 0.4 | yes |
| distance that the debris runs | 907 m | 844 m | ±20% | yes |
| highest speed | 32.7 m/s |  |  |  |
| volume of the slide | 91,500 m³ |  |  |  |

Compared with: real event.

Run and compare it: `python run.py landslide/08`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [08_cascades_2009](../../examples/landslide/08_cascades_2009), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=31; folder=out/frames; gpu=off; material=debris flow"), "");
}
```

</details>

- Keck, J., Istanbulluoglu, E., Campforts, B., Tucker, G. & Horner-Devine, A. (2024). A landslide runout model for sediment transport, landscape evolution, and hazard assessment applications. Earth Surf. Dynam. 12, 1165-1191. doi:10.5194/esurf-12-1165-2024
- Terrain before the slide, depth of the slide and measured change of the ground, 10 m: github.com/keckje/MassWastingRunout-training-materials, folder inputs.

## Cascade Mountains, 2021

*And a slide of a quarter of the size, from the same scar twelve years later?*

**Partly agrees.** The debris runs down to the river, about 70 m further than mapped. On its way it covers three times too much ground. The real flow stayed in a small stream channel, about as wide as one cell of 10 m, and this terrain hardly shows that channel. The model of Keck et al. was too wide here as well.

![Cascade Mountains, 2021](09_cascades_2021.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mapped ground that the model reaches | 95.1 % |  | at least 60 % | yes |
| overlap with the mapped ground (CSI) | 0.29 |  | at least 0.4 | **no** |
| distance that the debris runs | 842 m | 770 m | ±20% | yes |
| highest speed | 25.1 m/s |  |  |  |
| volume of the slide | 22,481 m³ |  |  |  |

Compared with: real event.

Run and compare it: `python run.py landslide/09`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [09_cascades_2021](../../examples/landslide/09_cascades_2021), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=31; folder=out/frames; gpu=off; material=debris flow"), "");
}
```

</details>

- Keck, J., Istanbulluoglu, E., Campforts, B., Tucker, G. & Horner-Devine, A. (2024). A landslide runout model for sediment transport, landscape evolution, and hazard assessment applications. Earth Surf. Dynam. 12, 1165-1191. doi:10.5194/esurf-12-1165-2024
- Terrain before the slide, depth of the slide and measured change of the ground, 10 m: github.com/keckje/MassWastingRunout-training-materials, folder inputs.

## Olympic Mountains, 1980s

*Do small slides in a logged valley turn into debris flows that follow the streams?*

**Agrees.** The small slides pick up the wet bed and follow the streams, nearly to where the real ones stopped. They take about half of the debris from the bed that was measured. The share of the stress that erodes, 0.1, was chosen with this place in view. It gives a few centimetres per second, as in the flume of the USGS and at Illgraben.

![Olympic Mountains, 1980s](10_olympic_mountains.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mapped ground that the model reaches, within a cell | 90 % |  | at least 60 % | yes |
| model within a cell of the mapped ground | 80.9 % |  | at least 60 % | yes |
| overlap with the mapped ground (CSI) | 0.368 |  |  |  |
| volume of the slides | 8,246 m³ |  |  |  |
| debris from the bed | 17,547 m³ | 33,725 m³ |  |  |

Compared with: real event that set one number.

Run and compare it: `python run.py landslide/10`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [10_olympic_mountains](../../examples/landslide/10_olympic_mountains), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=600; frames=61; folder=out/frames; gpu=off; material=debris flow; erosion=0.1; erodible_depth=1.2"), "");
}
```

</details>

- Keck, J., Istanbulluoglu, E., Campforts, B., Tucker, G. & Horner-Devine, A. (2024). A landslide runout model for sediment transport, landscape evolution, and hazard assessment applications. Earth Surf. Dynam. 12, 1165-1191. doi:10.5194/esurf-12-1165-2024
- Terrain before the slide, depth of the slide and measured change of the ground, 10 m: github.com/keckje/MassWastingRunout-training-materials, folder inputs.

## Acheron rock avalanche, New Zealand

*Does a rock avalanche of 6 million m³ turn into the valley and run on for 3.5 km?*

**Agrees.** The avalanche hits the other side of the valley, turns and follows the valley, as the real one did about 1100 years ago. This is the standard material of a wet landslide, with no number changed. The standard dry rock avalanche stops after a quarter of the way. So the material was chosen on this event: ground full of water carried part of the weight.

![Acheron rock avalanche, New Zealand](11_acheron.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mapped ground that the model reaches | 89.5 % |  | at least 60 % | yes |
| overlap with the mapped ground (CSI) | 0.601 |  | at least 0.4 | yes |
| distance that the debris runs | 2,610 m | 2,847 m | ±20% | yes |
| highest speed | 52.9 m/s |  |  |  |
| overlap of the deposits deeper than 1 m (CSI) | 0.588 |  |  |  |
| overlap with a dry material, the standard rock avalanche (CSI) | 0.238 |  |  |  |
| distance with the dry material | 673 m | 2,847 m |  |  |
| volume of the slide | 6,366,036 m³ |  |  |  |

Compared with: real event that set one number.

Run and compare it: `python run.py landslide/11`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [11_acheron](../../examples/landslide/11_acheron), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=2; folder=out/01_frames; gpu=off; material=rock avalanche"), "01_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=31; folder=out/02_frames; gpu=off; material=landslide (saturated soil)"), "02_");
}
```

</details>

- Smith, G.M., Davies, T.R., McSaveney, M.J. & Bell, D.H. (2006). The Acheron rock avalanche, Canterbury, New Zealand: morphology and dynamics. Landslides 3, 62-72. doi:10.1007/s10346-005-0012-1
- Mergili, M., Fischer, J.-T., Krenn, J. & Pudasaini, S.P. (2017). r.avaflow v1, an advanced open-source computational framework for the propagation and interaction of two-phase mass flows. Geosci. Model Dev. 10, 553-569. doi:10.5194/gmd-10-553-2017
- Terrain, release, deposit and impact area, 10 m: M. Mergili & J. Krenn, r.avaflow, training data Acheron, avaflow.org.

## What to improve

| What | Why | Work |
|---|---|---|
| A standard material for large rock avalanches | The dry one stops after a quarter of the way at Acheron, the wet landslide reaches 84% of the ground (landslide/11). Large avalanches have less friction (Lucas and others 2014: the volume to the power −0.0774), and with that the dry one still stops halfway. More avalanches of different size can tell what is right | medium |
| Streams narrower than a cell | The slide of 2021 in the Cascades spreads three times too wide, because the stream that held it is one cell of 10 m wide (landslide/09). A terrain of 2 to 5 m, or streams burnt into it | medium |
| Debris from the bed | In the Olympic Mountains the flows take half of the measured debris (landslide/10). A map of how wet the beds are, and the water of the streams, come first | medium |
| Piles and the friction angle | The spread of a column depends on the angle in the model, and not in the laboratory | medium |
| Set the cohesion again | FastSlide counted cohesion a hundred times too little. Now it counts in full, and maps with a cohesion set by hand give fewer landslides. The automatic calibration takes care of itself | medium |
| Pull of an earthquake | The force of the ground motion lowers the grip on the slope without the friction angle in it. Newmark's formula has it | small |
| Friction from real landslides | The reach of landslides in your own inventory (1.9 million, with drop and length on a 30 m elevation model) can set the friction per rock type and size | medium |

Changed in December 2026: the debris model works out the behaviour of the mixture from its grains, rivers run on in the rain, and beds erode by the stress of the flow ([FIXES.md](../../FIXES.md#debris-water-and-solids), which also says which numbers were chosen with these cases in view). Cohesion in the factor of safety now has the right unit, in the tool and in FastSlide, and the ground water no longer adds its weight twice in the tools. Slopes in FastSlide are stronger for the same cohesion than before, so a calibration by hand has to be made again.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Your harvest of 1.9 million landslides, 80,000 of them from rain | Drop over length by size, trigger and rock | now, in your landslide folder |
| USGS debris flow flume, videos and sensors | Depth and pressure in time at 32 and 66 m | now, public domain |
| GDCLD, 9 earthquakes with mapped landslides | Where slopes fail in an earthquake, with NewmarkDisplacement | now, CC BY 4.0 |
| NISAR satellite | Slow landslides and new scars under trees, every 12 days | 2026 and later |
