# Wildfire

[All hazards](../RESULTS.md)

The first cases test the building blocks: the speed of the fire and the flames against Behave, the program of the US Forest Service, and then the shape and the direction of a fire. The danger index is held against the days of the great fires in Australia. At the end two real fires in California, seen by satellite in their first night. They burn with the crowns of trees and with embers. The number of embers comes from the Tubbs fire, so the Thomas fire is the real test. Both run in one wind for all hills and in the wind of FastWind, which helps in both.

| Case | Compared with | Result |
|---|---|---|
| [How fast fire spreads in 40 fuels](#how-fast-fire-spreads-in-40-fuels) | published reference | agrees |
| [The length of the flames](#the-length-of-the-flames) | published reference | agrees |
| [The shape of a fire in the wind](#the-shape-of-a-fire-in-the-wind) | published reference | agrees |
| [The same wind from other directions](#the-same-wind-from-other-directions) | exact solution | agrees |
| [Days that made history](#days-that-made-history) | real event | partly agrees |
| [Fire from crown to crown](#fire-from-crown-to-crown) | real event | partly agrees |
| [Tubbs fire, California 2017](#tubbs-fire-california-2017) | real event that set one number | agrees |
| [Thomas fire, California 2017](#thomas-fire-california-2017) | real event | partly agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## How fast fire spreads in 40 fuels

*Does the fire run as fast as in the program that the US fire services use?*

**Agrees.** The speed agrees with Behave for all 40 standard fuels, also with dry grass.

![How fast fire spreads in 40 fuels](01_spread_rate.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error, fuels without grass | 9.77 % |  | at most 10 % | yes |
| mean error, fuels with dry grass | 3.23 % |  | at most 10 % | yes |
| mean speed over the reference, fuels with dry grass | 0.97 |  |  |  |

Compared with: published reference.

Run and compare it: `python run.py wildfire/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_spread_rate](../../examples/wildfire/01_spread_rate), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_5");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=3; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "05_");
    // and more, see run.as
```

</details>

- Rothermel, R.C. (1972). A mathematical model for predicting fire spread in wildland fuels. USDA Forest Service, INT-115.
- Scott, J.H. & Burgan, R.E. (2005). Standard fire behavior fuel models. USDA Forest Service, RMRS-GTR-153.
- Behave (firelab/behave, USDA Forest Service, Missoula Fire Sciences Laboratory), run for the same fuels and weather.

## The length of the flames

*Are the flames as long as they should be?*

**Agrees.** The flames are as long as in Behave, for all kinds of fuel.

![The length of the flames](02_flame_length.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error, fuels without grass | 4.63 % |  | at most 10 % | yes |
| mean error, fuels with dry grass | 1.68 % |  | at most 15 % | yes |

Compared with: published reference.

Run and compare it: `python run.py wildfire/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_flame_length](../../examples/wildfire/02_flame_length), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_5");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=3; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "05_");
    // and more, see run.as
```

</details>

- Rothermel, R.C. (1972). A mathematical model for predicting fire spread in wildland fuels. USDA Forest Service, INT-115.
- Scott, J.H. & Burgan, R.E. (2005). Standard fire behavior fuel models. USDA Forest Service, RMRS-GTR-153.
- Behave (firelab/behave, USDA Forest Service, Missoula Fire Sciences Laboratory), run for the same fuels and weather.
- Byram, G.M. (1959). Combustion of forest fuels. In: Forest fire: control and use, McGraw-Hill.

## The shape of a fire in the wind

*Does a fire from one point grow into the right ellipse?*

**Agrees.** The fire is round without wind and grows long in the wind, with the proportions that Behave gives.

![The shape of a fire in the wind](03_ellipse.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| length / width in a wind of 0 m/s | 1 | 1 | ±12% | yes |
| length / width in a wind of 3 m/s | 1.34 | 1.33 | ±12% | yes |
| length / width in a wind of 6 m/s | 1.89 | 1.88 | ±12% | yes |
| length / width in a wind of 10 m/s | 3.16 | 3.09 | ±12% | yes |
| the last one from fires in the field (Alexander) | 3.7 |  |  |  |

Compared with: published reference.

Run and compare it: `python run.py wildfire/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_ellipse](../../examples/wildfire/03_ellipse), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=0; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=3; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=6; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=10; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
}
```

</details>

- Anderson, H.E. (1983). Predicting wind-driven wild land fire size and shape. USDA Forest Service, INT-305.
- Alexander, M.E. (1985). Estimating the length-to-breadth ratio of elliptical forest fire patterns.

## The same wind from other directions

*Does a fire run as fast in every direction?*

**Agrees.** On flat land the front should come equally far in every direction. In a strong wind it reaches only 98% of the distance when the wind lies between two of the 16 directions in which the fire can step. The fire then runs with its side forward, and a long ellipse is slow on its side. This makes real fires in strong wind too small.

![The same wind from other directions](04_wind_directions.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| slowest direction over the right speed, wind 3 m/s | 0.952 |  | at least 0.9 | yes |
| slowest direction over the right speed, wind 8 m/s | 0.983 |  | at least 0.9 | yes |

Compared with: exact solution.

Run and compare it: `python run.py wildfire/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_wind_directions](../../examples/wildfire/04_wind_directions), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=180.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=187.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=195.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=202.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=210.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "05_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=217.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "06_");
    // and more, see run.as
```

</details>

- Finney, M.A. (2002). Fire growth using minimum travel time methods. Can. J. For. Res. 32, 1420-1424. doi:10.1139/x02-068

## Days that made history

*Does the danger index stand out on the days of the great fires in Australia?*

**Partly agrees.** The danger index gives 100 for the fires of 1939, as McArthur meant it, and far more for Black Saturday. It stays up to 8% below the published equations in strong wind: FastWildfire lets the effect of the wind level off above 45 km/h, on purpose.

![Days that made history](05_danger_days.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference with the equation of the McArthur index | 8.03 % |  | at most 2 % | **no** |
| largest difference with the equation of the Fosberg index | 8.47 % |  | at most 3 % | **no** |
| McArthur's worst case | 100 | 100 | ±15% | yes |
| Black Saturday, reported 120 to 190 | 187 |  | 120 to 200 | yes |

Compared with: real event.

Run and compare it: `python run.py wildfire/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_danger_days](../../examples/wildfire/05_danger_days), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/temperature_map.tif", "temperature_map_in");
    DataLoad("inputs/humidity_map.tif", "humidity_map_in");
    DataLoad("inputs/wind_map.tif", "wind_map_in");
    DataLoad("inputs/drought_factor_map.tif", "drought_factor_map_in");
    Save(RunTool("FireRiskIndex", "temperature_map=temperature_map_in; humidity_map=humidity_map_in; wind_map=wind_map_in; drought_factor_map=drought_factor_map_in"), "");
}
```

</details>

- Noble, I.R., Bary, G.A.V. & Gill, A.M. (1980). McArthur's fire-danger meters expressed as equations. Aust. J. Ecol. 5, 201-203.
- Karoly, D. (2009). Bushfires and extreme heat in south-east Australia: an index of 120 to 190 on 7 February 2009.
- Fosberg, M.A. (1978). Weather in wildland fire management: the fire weather index.

## Fire from crown to crown

*Does fire run through the tops of the trees as fast as it did in forests in Canada?*

**Partly agrees.** Where the crowns burn, the fire is as fast as in the Canadian system, which rests on experiments and real fires: typically 0.92 times. But they catch fire in only 44% of these winds and forests. The fire on the ground below them (fuel TU5) stays too weak, a known weakness of all models that start from Rothermel's equation.

![Fire from crown to crown](06_crown_fire.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| speed over the speed in Canada where the crowns burn, typical | 0.923 |  | 0.67 to 1.5 | yes |
| winds and forests where the crowns catch fire, as they did in Canada | 44.4 % |  | at least 75 % | **no** |
| largest difference of the speed where the crowns burn | 19.6 % |  |  |  |

Compared with: real event.

Run and compare it: `python run.py wildfire/06`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [06_crown_fire](../../examples/wildfire/06_crown_fire), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=4.166666666666667; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=5.555555555555555; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=6.944444444444445; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "03_");
    // and more, see run.as
```

</details>

- Forestry Canada Fire Danger Group (1992). Development and structure of the Canadian Forest Fire Behavior Prediction System. ST-X-3. Curves fitted to experiments and wildfires.
- Van Wagner, C.E. (1977). Conditions for the start and spread of crown fire. Can. J. For. Res. 7, 23-34.
- Cruz, M.G., Alexander, M.E. & Wakimoto, R.H. (2005). Development and testing of models for predicting crown fire rate of spread in conifer forest stands. Can. J. For. Res. 35, 1626-1639.

## Tubbs fire, California 2017

*How far had the fire that reached Santa Rosa come after five and a half hours?*

**Agrees.** The night fire that ran into Santa Rosa on 9 October 2017. The modelled fire overlaps the area that the satellite saw for 56%, and for 11% when it only runs along the ground. With the wind of FastWind over the hills the overlap is 60%, and 17% of the modelled fire lies outside the real one, was 14%. The front is 23 km from the start, where the satellite saw it at 18 km. This fire was used to choose the number of embers, so it is no independent test. The Thomas fire is. The model lets embers fly over the city to the hills behind it, and it does not burn the houses.

![Tubbs fire, California 2017](07_tubbs_2017.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap of the two areas (CSI) | 0.556 |  | at least 0.4 | yes |
| overlap with the wind of FastWind (CSI) | 0.599 |  | at least 0.4 | yes |
| modelled area over observed area | 0.706 |  | 0.5 to 2 | yes |
| distance of the front | 22.9 km | 18.1 km | ±35% | yes |
| overlap of a fire along the ground only (CSI) | 0.106 |  |  |  |
| burned area that the model finds | 60.9 % |  |  |  |
| modelled area that did not burn | 13.7 % |  |  |  |
| burned area that the model finds with FastWind | 68.3 % |  |  |  |
| modelled area that did not burn with FastWind | 17.1 % |  |  |  |
| area seen by the satellite | 99.3 km² |  |  |  |

Compared with: real event that set one number.

Run and compare it: `python run.py wildfire/07`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [07_tubbs_2017](../../examples/wildfire/07_tubbs_2017), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100"), "01_");
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100; crowns=true; embers=30"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100; crowns=true; embers=30; fastwind=true"), "03_");
    // and more, see run.as
```

</details>

- Lautenberger, C. et al., ELMFIRE validation suite: landscape (LANDFIRE), weather and satellite points of this fire. github.com/lautenberger/elmfire
- Schroeder, W. et al. (2014). The new VIIRS 375 m active fire detection data product. Remote Sens. Environ. 143, 85-96.
- Sardoy, N. et al. (2008). Numerical study of ground-level distribution of firebrands generated by line fires. Combust. Flame 154, 478-488.
- Schroeder, M.J. (1969). Ignition probability. USDA Forest Service. The equation as in Behave.

## Thomas fire, California 2017

*And a fire in dry shrubs and steep hills, at its first night?*

**Partly agrees.** The first night of one of the largest fires of California, 5 December 2017, with the number of embers of the Tubbs fire. The modelled fire overlaps the area that the satellite saw for 33%, and for 5% when it only runs along the ground. With the wind of FastWind over the hills the overlap is 38%, and 22% of the modelled fire lies outside the real one, was 29%. The front is 21 km from the start, where the satellite saw it at 26 km. The real fire went further south than the wind of the weather model takes it.

![Thomas fire, California 2017](08_thomas_2017.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap of the two areas (CSI) | 0.331 |  | at least 0.4 | **no** |
| overlap with the wind of FastWind (CSI) | 0.384 |  | at least 0.4 | **no** |
| modelled area over observed area | 0.538 |  | 0.5 to 2 | yes |
| distance of the front | 20.7 km | 26.3 km | ±35% | yes |
| overlap of a fire along the ground only (CSI) | 0.0496 |  |  |  |
| burned area that the model finds | 38.2 % |  |  |  |
| modelled area that did not burn | 29 % |  |  |  |
| burned area that the model finds with FastWind | 43 % |  |  |  |
| modelled area that did not burn with FastWind | 21.8 % |  |  |  |
| area seen by the satellite | 232 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py wildfire/08`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [08_thomas_2017](../../examples/wildfire/08_thomas_2017), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100"), "01_");
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100; crowns=true; embers=30"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100; crowns=true; embers=30; fastwind=true"), "03_");
    // and more, see run.as
```

</details>

- Lautenberger, C. et al., ELMFIRE validation suite: landscape (LANDFIRE), weather and satellite points of this fire. github.com/lautenberger/elmfire
- Schroeder, W. et al. (2014). The new VIIRS 375 m active fire detection data product. Remote Sens. Environ. 143, 85-96.
- Sardoy, N. et al. (2008). Numerical study of ground-level distribution of firebrands generated by line fires. Combust. Flame 154, 478-488.
- Schroeder, M.J. (1969). Ignition probability. USDA Forest Service. The equation as in Behave.

## What to improve

| What | Why | Work |
|---|---|---|
| The limit on the wind | The three weakest fuels (GR1, SH1, TL1) are up to a third slower than Behave, because of the limit that Rothermel set on the wind. Andrews and others (2013) advise to leave it out | small |
| Crowns that catch fire too rarely | In 44% of the winds and forests where the Canadian system has a crown fire. The fire on the ground is too weak below trees | medium |
| Houses that burn | Santa Rosa lost thousands of houses. In the model a town is bare ground that only embers cross | large |

Repaired in December 2026: dry grass, the width of fires in wind, the directions between the 16 steps of the grid, and all 40 fuel models. New: crowns and embers. [FIXES.md](../../FIXES.md) tells how.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| GOFER, hourly fire edges from GOES | Growth hour by hour of 28 fires in California | now, open |
| FEDS, fire events from VIIRS | Edges every 12 hours, worldwide | now, NASA |
| LANDFIRE fuels and Monitoring Trends in Burn Severity | Fuels and final edges of all large US fires | now, public domain |
| FireSat satellites | Fires of 5 by 5 m, many times a day | from 2026 on, step by step |
