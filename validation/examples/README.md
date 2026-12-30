# Run the simulations by hand

Every validation case as a small example: the same input and the same settings, without Python. The folders are written by `run.py` while a case runs, so they always show what the case does.

| In a folder | What |
|---|---|
| `run.bat`, `run.sh` | the commands, for Windows and for Linux |
| `run.as` | the script with the tools of FastHazard, where the case uses tools. `run.bat` and `run.sh` start it too |
| `inputs/` | the maps and tables that the case made. Measured terrain comes from [`../data`](../data/README.md) |
| `out/` | your results, as GeoTIFF. It is not in the repository |

## How

Put the programs of FastHazard on the PATH, go to a folder and start it:

```bat
set PATH=C:\Program Files\FastHazard;%PATH%
cd validation\examples\landslide\11_acheron
run.bat
```

```sh
export PATH=/opt/fasthazard:$PATH
cd validation/examples/landslide/11_acheron
sh run.sh
```

There are two ways to run a model, and the examples have both:

- **On the command line**, one program per hazard: `fastflood`, `fastwind`, `fasttsunami`, `fasthail`, `fastdrought` and so on. `-help` lists the options.
- **In a script**, with any tool of FastHazard. `fhscript run.as` runs it without a window. In the program you can open the same file, run it and see the maps. This is the pattern:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    array<string>@ maps = RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; material=debris flow");
    for(uint i = 0; i < maps.length(); i++) DataSave(maps[i], "out/" + maps[i] + ".tif");
}
```

Open the maps in FastHazard or QGIS. To compare them with the measurements and get the figure of the case, use `python run.py landslide/11` in the folder `validation`.

The ten real floods download their terrain and rain. Set your key first: `set FASTHAZARD_KEY=...` or `export FASTHAZARD_KEY=...`.

## Floods

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [A dam that breaks](flood/01_dam_break) | `SimulateDebrisFlow` | 2 | [figure and numbers](../results/flood/README.md#a-dam-that-breaks) |
| [A river with a steady flow](flood/02_river) | `fastflood` | 3 | [figure and numbers](../results/flood/README.md#a-river-with-a-steady-flow) |
| [Iowa, USA, 2010](flood/03_ia_flood_2010_a) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#iowa-usa-2010) |
| [Petropavl, Kazakhstan, 2024](flood/04_kz_4) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#petropavl-kazakhstan-2024) |
| [St. John River, NB, Canada, 2019](flood/05_can_3) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#st-john-river-nb-canada-2019) |
| [Rockhampton, Australia, 2011](flood/06_australia_8) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#rockhampton-australia-2011) |
| [Xai-Xai, Mozambique, 2026](flood/07_xaixai_2026) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#xai-xai-mozambique-2026) |
| [Limburg, Netherlands, 2021](flood/08_netherlands_2021) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#limburg-netherlands-2021) |
| [Tropical Storm Lee, United States, 2011](flood/09_lee_2011_c) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#tropical-storm-lee-united-states-2011) |
| [Hurricane Maria, Puerto Rico, 2017](flood/10_puertorico_2) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#hurricane-maria-puerto-rico-2017) |
| [West Virginia, United States, 2016](flood/11_wv_flood_2016) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#west-virginia-united-states-2016) |
| [North Central, Vietnam, 2025](flood/12_vietnam_kajiki_2) | `fastflood` | 1 | [figure and numbers](../results/flood/README.md#north-central-vietnam-2025) |

## Tsunami

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [A wave that runs up a beach](tsunami/01_beach) | `fasttsunami` | 5 | [figure and numbers](../results/tsunami/README.md#a-wave-that-runs-up-a-beach) |
| [A wave around an island](tsunami/02_island) | `fasttsunami` | 1 | [figure and numbers](../results/tsunami/README.md#a-wave-around-an-island) |
| [The sea floor after an earthquake](tsunami/03_earthquake_source) | `TsunamiSource` | 2 | [figure and numbers](../results/tsunami/README.md#the-sea-floor-after-an-earthquake) |
| [From the deep ocean to the shelf](tsunami/04_ocean_to_shelf) | `fasttsunami` | 1 | [figure and numbers](../results/tsunami/README.md#from-the-deep-ocean-to-the-shelf) |
| [Okushiri, Japan 1993](tsunami/05_okushiri_1993) | `fasttsunami` | 1 | [figure and numbers](../results/tsunami/README.md#okushiri-japan-1993) |
| [Tohoku, Japan 2011](tsunami/06_tohoku_2011) | `fasttsunami` | 1 | [figure and numbers](../results/tsunami/README.md#tohoku-japan-2011) |

## Coastal waves and surge

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [Long and short waves](coast/01_wave_length) | `SimulateCoastalWaves` | 5 | [figure and numbers](../results/coast/README.md#long-and-short-waves) |
| [Waves that keep their height](coast/02_wave_height) | `SimulateCoastalWaves` | 2 | [figure and numbers](../results/coast/README.md#waves-that-keep-their-height) |
| [Waves that run up a beach](coast/03_beach_run_up) | `SimulateCoastalWaves` | 4 | [figure and numbers](../results/coast/README.md#waves-that-run-up-a-beach) |
| [Waves that grow and break](coast/04_shoaling) | `SimulateCoastalWaves` | 1 | [figure and numbers](../results/coast/README.md#waves-that-grow-and-break) |
| [A storm surge over low land](coast/05_surge) | `SimulateCoastalWaves` | 1 | [figure and numbers](../results/coast/README.md#a-storm-surge-over-low-land) |

## Landslides and debris flows

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [When a slope fails](landslide/01_factor_of_safety) | `SlopeStability` | 36 | [figure and numbers](../results/landslide/README.md#when-a-slope-fails) |
| [Rain that makes a slope unstable](landslide/02_rain_and_slope) | `ShallowLandslide` | 1 | [figure and numbers](../results/landslide/README.md#rain-that-makes-a-slope-unstable) |
| [Slopes that slide in an earthquake](landslide/03_earthquake) | `NewmarkDisplacement` | 5 | [figure and numbers](../results/landslide/README.md#slopes-that-slide-in-an-earthquake) |
| [Dry sand let loose on a slope](landslide/04_dry_avalanche) | `SimulateDebrisFlow` | 11 | [figure and numbers](../results/landslide/README.md#dry-sand-let-loose-on-a-slope) |
| [A column of sand that falls over](landslide/05_sand_column) | `SimulateDebrisFlow` | 5 | [figure and numbers](../results/landslide/README.md#a-column-of-sand-that-falls-over) |
| [The debris flow flume of the USGS](landslide/06_usgs_flume) | `SimulateDebrisFlow` | 1 | [figure and numbers](../results/landslide/README.md#the-debris-flow-flume-of-the-usgs) |
| [Large landslides go further](landslide/07_reach_and_size) | `FlowDebrisFast` | 8 | [figure and numbers](../results/landslide/README.md#large-landslides-go-further) |
| [Cascade Mountains, 2009](landslide/08_cascades_2009) | `SimulateDebrisFlow` | 1 | [figure and numbers](../results/landslide/README.md#cascade-mountains-2009) |
| [Cascade Mountains, 2021](landslide/09_cascades_2021) | `SimulateDebrisFlow` | 1 | [figure and numbers](../results/landslide/README.md#cascade-mountains-2021) |
| [Olympic Mountains, 1980s](landslide/10_olympic_mountains) | `SimulateDebrisFlow` | 1 | [figure and numbers](../results/landslide/README.md#olympic-mountains-1980s) |
| [Acheron rock avalanche, New Zealand](landslide/11_acheron) | `SimulateDebrisFlow` | 2 | [figure and numbers](../results/landslide/README.md#acheron-rock-avalanche-new-zealand) |

## Wildfire

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [How fast fire spreads in 40 fuels](wildfire/01_spread_rate) | `FireSpread` | 6 | [figure and numbers](../results/wildfire/README.md#how-fast-fire-spreads-in-40-fuels) |
| [The length of the flames](wildfire/02_flame_length) | `FireSpread` | 6 | [figure and numbers](../results/wildfire/README.md#the-length-of-the-flames) |
| [The shape of a fire in the wind](wildfire/03_ellipse) | `FireSpread` | 4 | [figure and numbers](../results/wildfire/README.md#the-shape-of-a-fire-in-the-wind) |
| [The same wind from other directions](wildfire/04_wind_directions) | `FireSpread` | 26 | [figure and numbers](../results/wildfire/README.md#the-same-wind-from-other-directions) |
| [Days that made history](wildfire/05_danger_days) | `FireRiskIndex` | 1 | [figure and numbers](../results/wildfire/README.md#days-that-made-history) |
| [Fire from crown to crown](wildfire/06_crown_fire) | `FireSpread` | 18 | [figure and numbers](../results/wildfire/README.md#fire-from-crown-to-crown) |
| [Tubbs fire, California 2017](wildfire/07_tubbs_2017) | `FireSpread` | 3 | [figure and numbers](../results/wildfire/README.md#tubbs-fire-california-2017) |
| [Thomas fire, California 2017](wildfire/08_thomas_2017) | `FireSpread` | 3 | [figure and numbers](../results/wildfire/README.md#thomas-fire-california-2017) |

## Heat stress

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [UTCI, the temperature that a person feels](heat/01_utci) | `UTCI` | 1 | [figure and numbers](../results/heat/README.md#utci-the-temperature-that-a-person-feels) |
| [The sky seen from a street](heat/02_canyon_sky) | `SkyViewFactor` | 6 | [figure and numbers](../results/heat/README.md#the-sky-seen-from-a-street) |
| [The length of a shadow at noon](heat/03_shadow) | `Shadow` | 3 | [figure and numbers](../results/heat/README.md#the-length-of-a-shadow-at-noon) |
| [A square in Gothenburg](heat/04_square) | `SkyViewFactor`, `Shadow`, `MeanRadiantTemperature` | 79 | [figure and numbers](../results/heat/README.md#a-square-in-gothenburg) |
| [Between buildings and trees](heat/05_campus) | `SkyViewFactor`, `Shadow`, `MeanRadiantTemperature` | 61 | [figure and numbers](../results/heat/README.md#between-buildings-and-trees) |
| [A dark courtyard](heat/06_courtyard) | `SkyViewFactor`, `Shadow`, `MeanRadiantTemperature` | 21 | [figure and numbers](../results/heat/README.md#a-dark-courtyard) |

## Drought

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [Less rain in a dry month](drought/01_dry_becomes_drier) | `fastdrought` | 1 | [figure and numbers](../results/drought/README.md#less-rain-in-a-dry-month) |
| [The drought of once in 50 years](drought/02_once_in_fifty_years) | `fastdrought` | 1 | [figure and numbers](../results/drought/README.md#the-drought-of-once-in-50-years) |
| [Kansas in the drought of 2011](drought/03_kansas_2011) | `fastdrought` | 1 | [figure and numbers](../results/drought/README.md#kansas-in-the-drought-of-2011) |
| [The same drought, two degrees warmer](drought/04_warming) | `fastdrought` | 4 | [figure and numbers](../results/drought/README.md#the-same-drought-two-degrees-warmer) |

## Hail

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [Fall speed of hailstones](hail/01_fall_speed) | `fasthail` | 1 | [figure and numbers](../results/hail/README.md#fall-speed-of-hailstones) |
| [Impact energy of one hailstone](hail/02_impact_energy) | `fasthail` | 1 | [figure and numbers](../results/hail/README.md#impact-energy-of-one-hailstone) |
| [Fall speeds measured in the field](hail/03_measured_speeds) | `fasthail` | 1 | [figure and numbers](../results/hail/README.md#fall-speeds-measured-in-the-field) |
| [Hail in a storm wind](hail/04_wind_driven) | `fasthail` | 4 | [figure and numbers](../results/hail/README.md#hail-in-a-storm-wind) |
| [TORRO hailstorm intensity scale](hail/05_torro) | `fasthail` | 1 | [figure and numbers](../results/hail/README.md#torro-hailstorm-intensity-scale) |
| [The size where roofs start to break](hail/06_roof_damage) | `fasthail` | 1 | [figure and numbers](../results/hail/README.md#the-size-where-roofs-start-to-break) |

## Noise

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [Noise next to a long road](noise/01_road) | `NoiseRayTrace` | 1 | [figure and numbers](../results/noise/README.md#noise-next-to-a-long-road) |
| [Noise of one machine](noise/02_single_source) | `NoiseRayTrace` | 1 | [figure and numbers](../results/noise/README.md#noise-of-one-machine) |
| [The same road in other directions](noise/03_all_directions) | `NoiseRayTrace` | 6 | [figure and numbers](../results/noise/README.md#the-same-road-in-other-directions) |
| [Behind a noise barrier](noise/04_barrier) | `NoiseRayTrace` | 10 | [figure and numbers](../results/noise/README.md#behind-a-noise-barrier) |
| [Over hard and soft ground](noise/05_ground) | `NoiseRayTrace` | 3 | [figure and numbers](../results/noise/README.md#over-hard-and-soft-ground) |

## Wind

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [The same wind from every direction](wind/01_all_directions) | `fastwind` | 8 | [figure and numbers](../results/wind/README.md#the-same-wind-from-every-direction) |
| [Bolund hill, the blind test](wind/02_bolund_blind) | `fastwind` | 4 | [figure and numbers](../results/wind/README.md#bolund-hill-the-blind-test) |
| [Bolund hill, all four directions](wind/03_bolund_other) | `fastwind` | 4 | [figure and numbers](../results/wind/README.md#bolund-hill-all-four-directions) |
| [Rows of containers in a wind tunnel](wind/04_containers) | `fastwind` | 1 | [figure and numbers](../results/wind/README.md#rows-of-containers-in-a-wind-tunnel) |
| [The same containers, wind along the rows](wind/05_containers_side) | `fastwind` | 1 | [figure and numbers](../results/wind/README.md#the-same-containers-wind-along-the-rows) |
| [The centre of Oklahoma City](wind/06_oklahoma_city) | `fastwind` | 1 | [figure and numbers](../results/wind/README.md#the-centre-of-oklahoma-city) |

## Hurricane Maria, Dominica

| Example | Runs | How often | What to expect |
|---|---|---:|---|
| [Where the slopes failed](multihazard/01_where_slopes_fail) | `SlopeStability` | 1 | [figure and numbers](../results/multihazard/README.md#where-the-slopes-failed) |
| [Where the debris went](multihazard/02_where_debris_went) | `FlowDebrisFast` | 1 | [figure and numbers](../results/multihazard/README.md#where-the-debris-went) |
| [The flash floods](multihazard/03_flash_floods) | `fastflood` | 1 | [figure and numbers](../results/multihazard/README.md#the-flash-floods) |
| [The storm as a whole](multihazard/04_all_together) | `SlopeStability`, `FlowDebrisFast`, `fastflood` | 4 | [figure and numbers](../results/multihazard/README.md#the-storm-as-a-whole) |
| [The storm in one model](multihazard/05_storm_in_one_model) | `ExperimentalMultiHazard`, `fastflood` | 2 | [figure and numbers](../results/multihazard/README.md#the-storm-in-one-model) |
