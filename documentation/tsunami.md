# Tsunami (FastTsunami)

FastTsunami simulates a tsunami from its source to the coast. It uses the same depth-averaged solver as the dynamic
models (`model/multiphase`): shallow water, dispersive waves in hyperbolic form wherever the water is deep enough and
the waves do not break, wetting and drying, and run-up over the land. On the map, the hazard is **Models > Tsunami**.
On the command line it is `fasttsunami`. In scripts and Python it is the tools `AutoHazardTsunami`, `RunFastTsunami`,
`TsunamiSource` and `TsunamiScenario`.

![A Mw 7.8 thrust 55 km west of an island: the sea surface after 4, 8 and 16 minutes, and the inundation](image/tsunami/island_propagation.png)

## Quick start

```
fasttsunami -key <key> -autohazard 140.90 38.30 141.05 38.15 500 medium
fasttsunami -key <key> -autoscenario 140.90 38.30 141.05 38.15 8.6 medium -historyout frames
fasttsunami -key <key> -dem coast.tif -d_bathy -quake 142.4 38.1 9.0 -fault 195 12 90 20 -duration 90
fasttsunami -scenarioinfo 141.0 38.3          (no key needed: the scenarios of 100, 500 and 2500 years)
```

`-autohazard` takes an area (west north east south, in degrees), a return period and a resolution. It downloads the
elevation (Copernicus 30 m, resampled to the resolution) and the bathymetry, picks the earthquake of the return period,
runs it, and writes the wave height, the inundation depth, the largest flow speed and the arrival time.

## Sources

| Source | Options | What it does |
| --- | --- | --- |
| Earthquake | `-quake lon lat Mw`, `-fault strike dip rake depth`, `-faultsize length width slip`, `-rigidity` | A rectangular fault in an elastic half space (Okada 1985). Without a size and slip, they follow from the magnitude (Strasser et al. 2010, interface events), with the width limited by the seismogenic depth (50 km). The horizontal movement of a sloping sea floor adds to the vertical (Tanioka and Satake 1996). The sea surface takes the movement of the floor smoothed by the water column (Kajiura 1963); `-nokajiura` turns that off. Land on the coast rises or subsides with the floor. |
| Crater | `-crater lon lat radius depth` | A parabolic cavity in the sea surface with a rim (an impact, an explosion, a collapse). |
| Landslide | `-landslide lon lat radius thickness` | Material released in a circle, which the multiphase solver moves as a mixture under the water. |
| Displacement map | `-displacement file.tif` | The vertical change of the sea floor from another model, on any grid. |

The tool **TsunamiSource** gives the floor movement and the initial sea surface of an earthquake on a map without
running the waves:

![The vertical movement of the sea floor of a Mw 8.8 thrust](image/tsunami/okada_uplift.png)

## Return periods

`-autohazard` and the tool **TsunamiScenario** use 29 subduction zones, including the Japan and Kuril trenches, Nankai,
Sunda, Makran, the Hellenic and Calabrian arcs, the Gulf of Cadiz, Cascadia, Chile and Peru, the Caribbean, Hikurangi
and Tonga. Their rates come from the convergence rate, the coupling and a truncated Gutenberg-Richter distribution with
b = 1, balanced against the moment. For a place, the program finds the zones within 1500 km. For each zone it sums the
rate of earthquakes whose wave at the coast exceeds a height, using Abe's (1979) relation
`log H = Mw - log R - 5.55`. The scenario is the magnitude where that summed rate is one over the return period, placed
on the zone that contributes most, with that zone's strike and dip.

| Place | 100 years | 500 years | 2500 years | Zone |
| --- | --- | --- | --- | --- |
| Sendai | Mw 8.5 | 8.8 | 9.0 | Japan Trench |
| Padang | 8.1 | 8.7 | 9.1 | Sunda (Sumatra-Andaman) |
| Valparaíso | 7.8 | 8.7 | 9.3 | Chile |
| Wellington | 8.1 | 8.6 | 8.8 | Hikurangi |
| Crete | 7.1 | 7.8 | 8.3 | Hellenic Arc |
| Lisbon | 7.0 | 7.6 | 8.2 | Gulf of Cadiz |

This is a screening of the near field. Tsunamis from across an ocean, and sources other than subduction earthquakes
(landslides, volcanoes, outer-rise and crustal faults), are not in the rates. For a design value, replace the
scenario with a site-specific probabilistic study.

## Elevation and bathymetry

- **The elevation model is the coastal grid.** It sets the extent and the resolution. It comes from `-dem` (your own),
  or from `-d_dem` or the automatic runs (downloaded).
- **The bathymetry fills the sea.** By default it is ETOPO 2022 (NOAA NCEI, 15 arc seconds), from `-d_bathy`. Only the
  parts of the tiles that the grids need are read over the network (GDAL `/vsicurl/`). You can also use
  `-bathy file.tif` (GEBCO, a survey, any coordinate system), `-bathyurl` (another copy of the ETOPO tiles: an address
  with `{NW}`, or a folder), or `-bathy 50` (a sea of constant depth, for checks and places without data).
- **The merge.** Where the elevation model is above the sea, it stays. The sea is where the model has no value, or is
  at or below 0 m and connected to the open sea, so polders and lakes behind dikes stay dry land. Along the coast, over
  a band of a few cells (`-blend`), the depth is eased from `-mindepth` at the coast to the bathymetry, so there is no
  step or wall where the two data sets meet. Land that only the bathymetry knows, outside the elevation model, is kept
  as land.
- **Structures.** `-barriers` raises levees, walls, buildings and bridge piers onto the elevation, as the other models
  do (see [Structures](structures.md)).

## Two grids

When the source is outside the elevation model (`-nest auto`, the default) or `-nest on` is given, an **ocean grid**
covers the source and the coastal grid with a margin. Its cells are about 1/600 of its size (`-oceancell`), and at
least twice those of the coastal grid. The ocean grid carries the waves from the source. The coastal grid starts ten
minutes before they arrive. Along its edges that face the open sea, in a band of 12 cells, its water level and flow are
relaxed towards those of the ocean grid, interpolated in space and in time. Edges on land are walls. An elevation model
in degrees is run in metres of a local equirectangular projection. Over a thousand kilometres this is a few percent off,
which is within what this kind of screening is for.

By default the duration is the travel time to the coast at the speed of 2 km of water, plus an hour (`-duration` in
minutes).

## Outputs

| Option | Map |
| --- | --- |
| `-waveout` | The largest height of the sea surface above the still level (m) |
| `-inunout` | The largest depth of water on land: the inundation (m) |
| `-vmaxout` | The largest flow speed (m/s) |
| `-arrivalout` | The arrival time (minutes): at sea, when the surface is 5 cm off the still level; on land, when the first water arrives |
| `-initout` | The initial change of the sea surface (m) |
| `-dout`, `-floorout` | The merged elevation, and the elevation after the event |
| `-oceanwaveout`, `-oceanarrivalout`, `-oceandout` | The same, on the ocean grid |
| `-historyout folder`, `-framedt` | The sea surface every `framedt` seconds, as GeoTIFFs and `history.json`: play it back in the program, or export it as a GIF or MP4 |
| `-reportout` | A summary (JSON): the largest wave, the inundated area, the run-up, the first arrival, and the fault |

After a run, the results card shows the highest wave, the inundated area, the deepest water on land and the first
arrival. It also gives the inundated area by depth class (0.1–0.5, 0.5–2, 2–5 and more than 5 m).

## Verification

`test/test_tsunami.cc` and `test/test_cli_fasttsunami.cc` check the following:

- **Okada (1985), Table 2, case 2.** The displacements of the strike-slip, dip-slip and tensile dislocations match the
  published values to all four digits.
- **Scaling.** For Mw 9, the fault is 300 to 800 km long with 5 to 40 m of slip, and the moment of the fault gives the
  magnitude back to within 0.01.
- **Kajiura smoothing.** The volume of the uplift is kept to within 2%, and the peak is lowered.
- **Crater.** The rim holds its share of the volume of the cavity.
- **Wave speed.** Over 100 m of water, the front travels at √(gh) to within 5%, and half of the hump goes each way.
- **Run-up of a solitary wave on a 1:19.85 beach** (Synolakis 1987). With 5 cm cells, the computed R/d is 0.015, 0.038,
  0.083 and 0.146 for H/d = 0.005, 0.01, 0.0185 and 0.03, against 0.017, 0.040, 0.086 and 0.158 from the analytical
  run-up law. That is within 10%, and within the scatter of the experiments, which gave 0.083 to 0.091 for H/d = 0.0185.
  At H/d = 0.045 the wave breaks and runs up less than the law for non-breaking waves gives, as in the experiments.

  ![The run-up of a solitary wave against Synolakis' run-up law](image/tsunami/runup_synolakis.png)

- **Two grids.** An ocean grid of 1 km with a coastal grid of 250 m gives, on the shelf, a wave within 15% of one 250 m
  grid over everything (1.09 against 1.21 m). The run-up and the first arrival are the same. The ocean grid alone gives
  0.79 m, because 1 km cells do not resolve the short waves on the shelf. Put the sea edge of the coastal grid in deep
  water, beyond the shelf.
- **End to end.** A Mw 8 thrust off an island floods its coast. The command line runs a crater and a displacement map on
  an island, with frames, a report and a `-bathy` sea, and checks the outputs.

## Limitations

- **ETOPO download not tested here.** The automatic download of ETOPO could not be tested in the build environment,
  which cannot reach NOAA. A local copy of the tiles (`-bathyurl folder`) or `-bathy file` avoids the network.
- **Screening-level return periods.** The scenarios use Abe's relation, which is meant for screening. Use a regional
  probabilistic tsunami hazard study where one exists.
- **Breaking.** Waves break through the switch from dispersive to shallow water (Kennedy et al. 2000). The detail of
  wave fronts that break as bores (undular bores, fission) needs cells of a few metres.
- **CPU only.** The model runs on the CPU. The multiphase solver of the dynamic models has a GPU version, but the
  tsunami run does not use it yet.
- **macOS not tested.** The tsunami programs were built and tested on Linux and cross-compiled for Windows only.
