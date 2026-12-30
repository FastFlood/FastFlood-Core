On 18 September 2017 Hurricane Maria crossed Dominica. More than 9,000 landslides came down in one night, rivers turned into debris flows and more than 90% of the roofs were damaged or gone. A station above Roseau measured 579 mm of rain. The University of Twente mapped every scar, path and deposit. This page takes the south-east of the island and asks three things: which slopes failed, where the debris went, and what the rivers did. The fourth case puts them together, because the island did not feel one hazard at a time. The last one runs rain, landslides, debris and floods in one model, the experimental multi-hazard model, over the whole catchments of the lidar map.

Where slopes fail is judged on the lidar map with cells of 10 m, debris and floods on cells of 20 m. The storm in one model runs on cells of 40 m, or finer with a graphics card. The soil has the same average strength everywhere. In the last case four things were chosen on this event: the cohesion, so that as much land fails as was mapped; the material, a mud with much clay and water; the wetness of the soil before the storm (0.8); and the depth from which water counts as a flood. In the fourth case it is a fit of where slopes fail, made on one half of the area and used on the other.

## How slopes fail in the storm model

The soil is not uniform, and no map shows where it is weak. The model gives it weak and strong spots of about 40 m. Where a spot fails, the ground drops and the soil around it stands at a scarp. It can fail too, until all that is left stands. This is the iterative failure method (van den Bout et al. 2018).

The failure method alone, on the soil of this case when it is full of water, average of three soils with other random spots:

| | Mapped | Cells that fail one by one | Iterative failure |
|---|---:|---:|---:|
| Landslide, median | 2,400 m² | 100 to 200 m² | 2,100 m² |
| Number of landslides | 652 | 5,000 to 17,000 | 880 |

The area that fails hardly depends on the cells. It does depend on the cohesion. The case uses 10.5 kPa:

| Cohesion | Cells of 10 m | 20 m | 40 m |
|---|---:|---:|---:|
| 9 kPa | 10.7% | 10.7% | 10.1% |
| 10 kPa | 6.2% | 6.1% | 5.5% |
| 11 kPa | 3.5% | 3.4% | 2.8% |
| Mapped scars | 4.7% | | |

What the model can not know is which slope fails. Its landslides have the right size and lie on slopes as steep as the real ones (39°, mapped 41°). They hit mapped scars 1.6 times as often as chance. The steepest ground alone does better, 2.0 times, because the weak spots are random. Weathering, old landslides and layers in the soil decide that, and there is no map of them here.

Earlier versions of this page said that the debris raises the rivers to 45% of the mapped flash floods. That was mostly an error of the model: rivers in steep valleys piled up when it rained ([FIXES.md](../../FIXES.md#debris-water-and-solids)). With the repair they run on to the sea.

## What to improve

| What | Why | Work |
|---|---|---|
| **Rivers that take up their beds** | The real rivers filled whole valley floors with boulders and mud from their beds. The debris flow model can erode a bed now, the multi-hazard model does not use it yet | medium |
| **Smaller cells for the storm in one model** | On cells of 40 m many streams are wider than they are. With a graphics card: `FASTHAZARD_STORM_CELL=10` | small |
| Terrain from before the storm | If the lidar was flown after the storm, the rivers had already filled up and cut new channels by then | needs data |
| **A map of the soil depth** | The model now takes one (`soil_depth_map`). The University of Twente made one for Dominica (doi:10.5281/zenodo.15224886, on request) | small, with the map |
| **Strength of the soil from a map** | It decides which slope fails. The scars lie mostly below 400 m of height, which one soil for the whole island can not give. Strength from the geology, and calibration on half of the scars | medium |
| The wind that took the trees | Bare slopes lose the strength of roots and catch more rain. FastWind and the tree model exist, and both can feed the stability | medium |
| Surge and waves at the coast | 19 heights of 1.0 to 3.7 m were measured. The waves offshore are needed first | medium |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| The full inventory of the island, and that of storm Erika (2015) | Calibrate on one storm, test on the other | now, Zenodo 10.5281/zenodo.15224819 |
| Lidar of Dominica (World Bank, 2018) | Terrain at 1 m | through the government of Dominica |
| Building damage assessment of 2017 and Copernicus EMSR246 | Damage by wind, water and debris | now, partly |
| USGS inventory of Maria on Puerto Rico, over 70,000 landslides | The same storm on another island | now, public domain |
