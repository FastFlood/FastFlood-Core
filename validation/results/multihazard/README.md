# Hurricane Maria, Dominica

[All hazards](../RESULTS.md)

On 18 September 2017 Hurricane Maria crossed Dominica. More than 9,000 landslides came down in one night, rivers turned into debris flows and more than 90% of the roofs were damaged or gone. A station above Roseau measured 579 mm of rain. The University of Twente mapped every scar, path and deposit. This page takes the south-east of the island and asks three things: which slopes failed, where the debris went, and what the rivers did. The fourth case puts them together, because the island did not feel one hazard at a time. The last one runs rain, landslides, debris and floods in one model, the experimental multi-hazard model, over the whole catchments of the lidar map.

Where slopes fail is judged on the lidar map with cells of 10 m, debris and floods on cells of 20 m, and the storm in one model on cells of 40 m. The soil is the same everywhere. Three things were chosen on this event: the depth of the soil in the last case, that its failed soil is a mud with much clay and water, and in the fourth case a fit of where slopes fail, made on one half of the area and used on the other.

## What the depth of the soil does

The land that fails depends on the depth of the soil more than on anything else. With 0.7 m about as much land fails as was mapped. These runs are on cells of 40 m, from before the repairs of December 2026, which hardly change where slopes fail.

| Soil on gentle slopes | Failed land over mapped scars |
|---|---:|
| 1.2 m | 2.9 |
| 0.9 m | 1.7 |
| **0.7 m** | 0.9 |
| 0.5 m | 0.3 |

Earlier versions of this page said that the debris raises the rivers to 45% of the mapped flash floods. That was mostly an error of the model: rivers in steep valleys piled up when it rained ([FIXES.md](../../FIXES.md#debris-water-and-solids)). With the repair they run on to the sea.

| Case | Compared with | Result |
|---|---|---|
| [Where the slopes failed](#where-the-slopes-failed) | real event | agrees |
| [Where the debris went](#where-the-debris-went) | real event | agrees |
| [The flash floods](#the-flash-floods) | real event | does not agree |
| [The storm as a whole](#the-storm-as-a-whole) | real event | partly agrees |
| [The storm in one model](#the-storm-in-one-model) | real event that set one number | partly agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## Where the slopes failed

*Do the slopes that failed in the hurricane come out as the weak ones?*

**Agrees.** With soil full of water, as after 426 mm of rain, the model knows weak slopes from strong ones (0.72). Most of that is the slope itself (0.71). The height of the land adds more than the balance of forces: fitted on one half of the area, both together score 0.79 on the other half. The wind was stronger up there, and took the trees.

![Where the slopes failed](01_where_slopes_fail.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| skill (AUC; 0.5 is chance, 1 is perfect) | 0.724 |  | at least 0.7 | yes |
| the same for the slope alone | 0.711 |  |  |  |
| the same for safety and height, fitted on half of the area and tested on the other | 0.792 |  |  |  |
| failed places in the weakest fifth of the land | 39.6 % |  |  |  |

Compared with: real event.

Run and compare it: `python run.py multihazard/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_where_slopes_fail](../../examples/multihazard/01_where_slopes_fail), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../../data/examples/data/dem_lidar.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.2; saturation=1; max_safety=100; friction=35; cohesion=3; density=1700"), "");
}
```

</details>

- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819
- Pasch, R.J., Penny, A.B. & Berg, R. (2018). Tropical cyclone report: Hurricane Maria. National Hurricane Center: more than 500 mm of rain on Dominica.

## Where the debris went

*From the scars that were mapped, does the debris flow to the right places?*

**Agrees.** The debris finds 68% of the mapped paths. It also goes further down the rivers than was mapped as landslide: there the mappers drew a flash flood, with the same mud in it.

![Where the debris went](02_where_debris_went.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mapped paths and deposits that the model reaches | 68.5 % |  | at least 60 % | yes |
| overlap with the mapped landslides (CSI) | 0.446 |  | at least 0.4 | yes |
| the same by chance | 0.0779 |  |  |  |
| modelled area over mapped area | 1.61 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py multihazard/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_where_debris_went](../../examples/multihazard/02_where_debris_went), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../../data/examples/data/island_dem.tif", "dem_in");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in; fluids=fluids_in"), "");
}
```

</details>

- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819

## The flash floods

*Do the rivers flood where flash floods were mapped?*

**Does not agree.** Water alone reaches 25% of the mapped flash floods. The rivers of that night carried trees, boulders and the mud of thousands of landslides, and rose far above the level of the water alone. This is the case where one hazard at a time falls short.

![The flash floods](03_flash_floods.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap with the mapped flash floods (CSI) | 0.22 |  | at least 0.4 | **no** |
| mapped flash floods that the model reaches | 25.3 % |  | at least 60 % | **no** |
| the overlap by chance | 0.00786 |  |  |  |
| CSI of FastFlood for the whole south-east, global validation | 0.17 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py multihazard/03`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [03_flash_floods](../../examples/multihazard/03_flash_floods), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
```

</details>

- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819
- Pasch, R.J., Penny, A.B. & Berg, R. (2018). Tropical cyclone report: Hurricane Maria. National Hurricane Center: more than 500 mm of rain on Dominica.
- Rain measured at Canefield Airport, Dominica, every 10 minutes during Hurricane Maria (data/multihazard/maria/canefield_rainfall.txt).

## The storm as a whole

*Which land was hit by anything at all: a scar, debris or a flood?*

**Partly agrees.** Together the two hazards overlap 26% with all land that was hit, against 26% for landslides and 5% for floods alone. Where slopes fail was fitted on one half of the area and used on the other. The flood adds little to the landslides, because the debris already runs into the same rivers. With the scars known the overlap is 52%: the paths are good, and the weak spot is where slopes fail.

![The storm as a whole](04_all_together.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap of both hazards together (CSI) | 0.263 |  | at least 0.25 | yes |
| gain over the best single hazard | 1.03 |  | at least 1.05 | **no** |
| overlap when the scars are known | 0.516 |  | at least 0.4 | yes |
| the overlap by chance | 0.0694 |  |  |  |
| land that was hit | 14.4 % |  |  |  |

Compared with: real event.

Run and compare it: `python run.py multihazard/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_all_together](../../examples/multihazard/04_all_together), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../../data/examples/data/dem_lidar.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.2; saturation=1; max_safety=100; friction=35; cohesion=3; density=1700"), "01_");
    DataLoad("../../../../data/examples/data/island_dem.tif", "dem_in_2");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in_2; solids=solids_in; fluids=fluids_in"), "02_");
    DataLoad("inputs/solids_2.tif", "solids_in_5");
    DataLoad("inputs/fluids_2.tif", "fluids_in_6");
    Save(RunTool("FlowDebrisFast", "dem=dem_in_2; solids=solids_in_5; fluids=fluids_in_6"), "03_");
}
```

</details>

- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819
- Pasch, R.J., Penny, A.B. & Berg, R. (2018). Tropical cyclone report: Hurricane Maria. National Hurricane Center: more than 500 mm of rain on Dominica.

## The storm in one model

*What if rain, landslides, debris and floods run together over whole catchments, in the experimental multi-hazard model?*

**Partly agrees.** The failed soil mixes with the flood, thins out to 4% solids in the deep streams, and 8 million m³ of water and debris reach the sea. But the rivers stay in their channels: they are deeper than 1 m on 26% of the mapped flash floods, against 27% that FastFlood wets with water alone. The real rivers filled the floor of the valley. The model takes nothing from the beds of the rivers, and its cells of 10 m are wider than many of them. An earlier version reached 45%, but that was an error: rivers piled up when it rained. The depth of the soil, 0.7 m, was chosen on this event. Wind and trees were left out.

![The storm in one model](05_storm_in_one_model.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap with the mapped flash floods (CSI) | 0.205 |  | at least 0.4 | **no** |
| mapped flash floods that the model reaches | 26.2 % |  | at least 60 % | **no** |
| failed land over mapped scars | 0.874 |  | 0.5 to 2 | yes |
| the overlap by chance | 0.0174 |  |  |  |
| overlap of the flood alone (FastFlood) | 0.237 |  |  |  |
| mapped flash floods that the flood alone reaches | 27.3 % |  |  |  |
| overlap with all land that was hit | 0.107 |  |  |  |
| water and debris from the land that end up in the sea | 7.89 million m³ |  |  |  |
| solids in the streams deeper than 1 m, at their peak | 3.53 % |  |  |  |

Compared with: real event that set one number.

Run and compare it: `python run.py multihazard/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_storm_in_one_model](../../examples/multihazard/05_storm_in_one_model), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("ExperimentalMultiHazard", "dem=dem_in; processes=landslides; storm=0,6,0,0; 10,1.2,0,0; 20,9,0,0; 30,7.8,0,0; 40,3,0,0; 50,0,0,0; 60,3,0,0; 70,2.4,0,0; 80,0.6,0,0; 90,2.4,0,0; 100,1.8,0,0; 110,0.6,0,0; 120,2.4,0,0; 130,3,0,0; 140,4.2,0,0; 150,4.2,0,0; 160,2.4,0,0; 170,3.6,0,0; 180,3,0,0; 190,3.6,0,0; 200,4.8,0,0; 210,15,0,0; 220,11.4,0,0; 230,3.6,0,0; 240,12,0,0; 250,13.8,0,0; 260,16.2,0,0; 270,15,0,0; 280,27,0,0; 290,11.4,0,0; 300,7.8,0,0; 310,18,0,0; 320,15.6,0,0; 330,10.2,0,0; 340,10.8,0,0; 350,8.4,0,0; 360,27.6,0,0; 370,13.8,0,0; 380,11.4,0,0; 390,21.6,0,0; 400,31.2,0,0; 410,24.6,0,0; 420,34.8,0,0; 430,50.4,0,0; 440,37.8,0,0; 450,71.4,0,0; 460,26.4,0,0; 470,33,0,0; 480,23.4,0,0; 490,52.8,0,0; 500,59.4,0,0; 510,66.6,0,0; 520,123.6,0,0; 530,121.2,0,0; 540,106.2,0,0; 550,66.6,0,0; 560,12.6,0,0; 570,1.8,0,0; 580,25.2,0,0; 590,69,0,0; 600,75,0,0; 610,33,0,0; 620,10.2,0,0; 630,18.6,0,0; 640,42.6,0,0; 650,44.4,0,0; 660,41.4,0,0; 670,45,0,0; 680,81,0,0; 690,73.8,0,0; 700,86.4,0,0; 710,46.8,0,0; 720,7.2,0,0; 730,13.2,0,0; 740,10.2,0,0; 750,14.4,0,0; 760,22.2,0,0; 770,9,0,0; 780,12,0,0; 790,7.2,0,0; 800,34.2,0,0; 810,8.4,0,0; 820,5.4,0,0; 830,5.4,0,0; 840,3,0,0; 850,5.4,0,0; 860,1.8,0,0; 870,0,0,0; 880,0,0,0; 890,0.6,0,0; 900,0.6,0,0; soil_depth=0.7; friction_angle=35; cohesion=3000; infiltration=20; wetness=0.5; material=mudflow; manning=0.08; frames=0; folder=; gpu=auto"), "");
}
```

</details>

- Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819
- Pasch, R.J., Penny, A.B. & Berg, R. (2018). Tropical cyclone report: Hurricane Maria. National Hurricane Center: more than 500 mm of rain on Dominica.
- Rain measured at Canefield Airport, Dominica, every 10 minutes during Hurricane Maria (data/multihazard/maria/canefield_rainfall.txt).
- FastHazard, ExperimentalMultiHazard: documentation/dynamic-models.md

## What to improve

| What | Why | Work |
|---|---|---|
| **Rivers that take up their beds** | The real rivers filled whole valley floors with boulders and mud from their beds. The debris flow model can erode a bed now, the multi-hazard model does not use it yet | medium |
| **Smaller cells for the storm in one model** | It runs on cells of 40 m, and many streams are narrower. With a graphics card: `FASTHAZARD_STORM_CELL=10` | small |
| Terrain from before the storm | If the lidar was flown after the storm, the rivers had already filled up and cut new channels by then | needs data |
| **A map of the soil depth** | The model now takes one (`soil_depth_map`). The University of Twente made one for Dominica (doi:10.5281/zenodo.15224886, on request) | small, with the map |
| Strength of the soil from a map | One soil for all slopes gives less skill than the slope alone. Strength from the geology, and calibration on half of the scars | medium |
| The wind that took the trees | Bare slopes lose the strength of roots and catch more rain. FastWind and the tree model exist, and both can feed the stability | medium |
| Surge and waves at the coast | 19 heights of 1.0 to 3.7 m were measured. The waves offshore are needed first | medium |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| The full inventory of the island, and that of storm Erika (2015) | Calibrate on one storm, test on the other | now, Zenodo 10.5281/zenodo.15224819 |
| Lidar of Dominica (World Bank, 2018) | Terrain at 1 m | through the government of Dominica |
| Building damage assessment of 2017 and Copernicus EMSR246 | Damage by wind, water and debris | now, partly |
| USGS inventory of Maria on Puerto Rico, over 70,000 landslides | The same storm on another island | now, public domain |
