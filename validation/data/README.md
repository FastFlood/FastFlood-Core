# Data in this folder

Everything that the cases need to run without internet, about 3 MB: the terrain and the other input of the models, and the measurements to compare with. A folder per hazard, and in it one per place.

```
data/
  flood/       events.json, and observed.tif for each of the ten floods
  tsunami/     beach, island (laboratory), okushiri, tohoku: sea bed, source, what was measured
  landslide/   cascades_2009, cascades_2021, olympic_mountains, acheron: terrain, slide, change of the ground or deposit
               dominica: drop and length of 125 landslides
  wildfire/    tubbs, thomas: terrain, fuels, canopy, start, weather, satellite points; behave.csv
  heat/        gustav_adolfs, gvc, kronenhuset: buildings and trees; gothenburg: weather and radiation; utci.csv
  wind/        bolund, must, okc: terrain or buildings, masts and wind tunnels
  drought/     balance.csv, wichita.csv
  multihazard/ maria: rain at Canefield, and the mapped landslides and floods
```

Not here:

- **Dominica's terrain** is in [`data/examples/data`](../../data/examples/data) of FastHazard, because the examples of the program use it too: `dem_lidar.tif` (10 m) and `island_dem.tif` (20 m).
- **The input of the ten real floods.** FastFlood downloads the terrain, rain and discharges with your key.
- **Input that a case makes itself**, such as the slope of a landslide test, is in `examples/`, next to the commands that use it.

Every file keeps the terms of its source. Give the credit when you pass the files on. Three sources state no terms or are pending: ask them before you make this folder public.

| Files | What | Source | Terms |
|---|---|---|---|
| `flood/*/observed.tif` | Observed extents of ten floods, 700 cells across | National Historic Flood Inventory (US), Copernicus EMS (EMSR857), Government of Canada, State of Queensland, EOS-RS Singapore, own satellite analysis | public domain (US), Copernicus free use, Open Government Licence Canada, CC BY 4.0 (Queensland), see EOS-RS |
| `flood/events.json` | Settings and scores of these floods | FastFlood global validation, December 2026 | Fast Hazard B.V. |
| `tsunami/beach`, `island`, `okushiri` | Laboratory runs and Okushiri 1993 | NTHMP benchmark problems, github.com/rjleveque/nthmp-benchmark-problems (sea bed from grid OK08, the island from OK03) | open, for benchmarking |
| `tsunami/tohoku` | Sea bed (ETOPO), source of Fujii et al., DART buoys | github.com/rjleveque/tohoku2011-paper1, NOAA | public domain (NOAA). The authors of the repository say that permission to post the source models of others is pending: ask before you publish `source.tif` |
| `landslide/dominica/reach.csv` | Drop and length of 125 landslides | made in the FastHazard landslide study from the inventory below and the Copernicus elevation model | as the inventory |
| `landslide/cascades_2009`, `cascades_2021`, `olympic_mountains` | Terrain before the slide, depth of the slide, change of the ground, 10 m | Keck et al. (2024), github.com/keckje/MassWastingRunout-training-materials, as GeoTIFF | **the repository states no licence**: ask before you publish them |
| `landslide/acheron` | Terrain, slide, deposit and impact area, 10 m | M. Mergili and J. Krenn, training data of r.avaflow, as GeoTIFF | **the site states no licence**: ask before you publish them |
| `multihazard/maria/canefield_rainfall.txt` | Rain every 10 minutes during Maria, Canefield Airport, Dominica: 426 mm in 31 hours, up to 124 mm/h. The date and clock time of minute 0 are not in the file | supplied by FastHazard, from the station at the airport | ask the owner of the station before you publish it |
| `multihazard/maria/mapped.tif` | Scars, paths and flash floods, south-east Dominica | University of Twente, doi:10.5281/zenodo.15224819 | check the Zenodo page before you publish it |
| `wildfire/behave.csv` | Speed and flames of 40 fuels | Behave, github.com/firelab/behave, run for this validation | public domain (USDA Forest Service) |
| `wildfire/tubbs`, `thomas` | Terrain, fuels, canopy, weather, satellite points | LANDFIRE, NASA FIRMS (VIIRS), collected in github.com/lautenberger/elmfire | public domain data. The collection has the Commons Clause: do not sell it |
| `heat/gothenburg`, `gustav_adolfs`, `gvc`, `kronenhuset` | City models, weather and measured radiation | Lindberg et al., University of Gothenburg, in github.com/UMEP-dev/solweig | GPL-3.0 for these files |
| `heat/utci.csv` | Values of the UTCI | github.com/FedericoTartarini/validation-data-comfort-models | MIT |
| `drought/balance.csv`, `wichita.csv` | Water balance of 11 cities, weather of Wichita | R package SPEI on CRAN (CRU data, NOAA) | GPL-2 for these files |
| `wind/bolund` | Terrain, roughness and masts of Bolund | Risø DTU, Bechmann et al. (2009), Risø-R-1658 | free with credit |
| `wind/must`, `okc` | Buildings and wind tunnel points | COST Action 732, EWTL, University of Hamburg | free for validation, with credit |
