# Examples

Example scripts with example data, for learning the scripting language of FastHazard and as starting points for your
own work. Most run without downloading anything.

Open them in the application: **Script > Examples** has a menu per category (the working folder is set to the folder
of the script, so the file names in the scripts work), then **Run** (F5). They are plain files in `scripts/<category>/`
too: copy one and change it, or run it without a window:

    fhscript "data/examples/scripts/Statistics/02_distributions_and_extremes.as" -wd "data/examples/scripts/Statistics"

(Without a window the map, chart and time slider functions do nothing; everything else runs.) Pictures and files they
make are written to `output/`.

| Category | Script | What it shows | Needs |
|---|---|---|---|
| Basics | 01_view_and_style | loading data, colours, ranges, hillshade, interpolation of cells, 3D, screenshots, map export | window |
| Basics | 02_map_algebra | maps in calculations, functions and windows, resampling, reclassifying, saving maps | |
| Terrain | 01_terrain_analysis | slope, aspect, curvature, wetness index, contour lines, viewshed | |
| Terrain | 02_dem_download_and_terrain_products | elevation for any area with the FastFlood elevation tool, then hillshade, slope, aspect, curvatures, ruggedness, position, landforms, wetness, streams, stream order, catchments, height above the stream, contours (all saved) | internet, account (else the example valley) |
| Hydrology | 01_drainage_and_streams | fill depressions, drain directions, upstream area, stream order, streams as polygons | |
| Hydrology | 02_rain_gauges_to_a_rain_map | rain gauges to a rain map, a building density map | |
| Hydrology | 03_groundwater_and_springs | a 3D groundwater model under a steep island: depth of the water table, springs and seepage, a dry period | |
| Flood models | 01_dynamic_flood_fullflood | the interactive flood model (FullFlood): pictures over time, time series, profile | window |
| Flood models | 02_live_river_flood_flowdynamic | FlowDynamic step by step from the script: a fluctuating inflow hydrograph of your own as the boundary condition, the depth on the map and the hydrograph chart updated live (MapLive, ChartShow), maxima, the run in the time slider | |
| Flood models | 03_rapid_flood_scenarios | the rapid flood model (FastFlood) on your own data for five storms, the flooded area per storm in a chart | account |
| Hazard models | 01_automatic_hazard_models | the hazard models and their options, automatic flood and wind runs | internet, account |
| Hazard models | 02_wind_field_3d | a 3D wind field on levels above the terrain: slices, transects, volume rendering | window |
| Dynamic models | 01_debris_flow_island | a debris flow released at the head of a valley of the island, with entrainment of the bed, frames in the time slider (SimulateDebrisFlow; GPU when there is one) | |
| Dynamic models | 02_landslide_runout_island | the factor of safety of a saturated island, the cells that fail and their dynamic runout (SimulateLandslideDynamic) | |
| Dynamic models | 03_coastal_waves_island | a shelf made around the island, then surge and waves running up its coast with the dispersive model (SimulateCoastalWaves) | |
| Dynamic models | 04_wind_rans_and_gusts | the RANS wind field over the ridges (the dynamic mode of FastWind), and the gusts of an LES box nested in it (Experimental::WindGusts) | |
| Dynamic models | 05_multihazard_storm_island | experimental: rain, landslides, wind, trees and boulders at once in one storm (Experimental::MultiHazard) | |
| Dynamic models | 06_live_multihazard_scripted | experimental: a live model run minute by minute from the script, with a slope released, boulders dropped, a pier added, the rain and the wind changed (Experimental::Simulation...) | |
| Dynamic models | 07_mudflow_down_the_valley | a mudflow from an inflow hydrograph into the valley, compared with clear water (SimulateDebrisFlow with material mudflow) | |
| Vectors | 01_vector_processing | buffer, select by location and attribute, field calculator, join by location, dissolve, distance, saving | |
| Statistics | 01_statistics_and_charts | statistics, zonal statistics, correlation, histogram, scatter, charts, saving charts as pictures | |
| Statistics | 02_distributions_and_extremes | a table described, a trend, L-moments, five distributions fitted and compared (Kolmogorov-Smirnov), return levels with confidence bounds | |
| Statistics | 03_return_periods_gumbel | a Gumbel fit to annual maxima, return levels, a chart | |
| Imagery and classification | 01_land_cover_classification | NDVI, k-means and Gaussian mixture (unsupervised), maximum likelihood and a random forest from training areas (supervised), accuracy, sieve, class names | |
| Machine learning | 01_landslide_susceptibility_ml | logistic regression, random forest and gradient boosting on terrain factors, spatial cross validation, importance of the factors, a susceptibility map, the model saved | |
| Machine learning | 02_parallel_calibration_and_learning | parallel maps, GPU kernels, calibration, a random forest, a design storm | |
| Data and downloads | 01_climate_and_datasets | the climate of a place, data sources, fetching a dataset for an area | internet, account |
| Data and downloads | 02_data_downloads | FastHazard datasets for an area and values at a point, Sentinel-2 from a STAC catalog (NDVI), any cloud optimized GeoTIFF, the ECMWF forecast, a web API (each part on its own) | internet (account for some) |
| Data and downloads | 03_tiles_and_cogs | cloud optimized GeoTIFFs and PMTiles (vector and raster), in the background with progress | |
| Animation | 01_sun_and_sea_level | sun and shadows over a day (AnimatedShading), your own animation with eased keyframes rendered in parallel (Animation), opened in the time slider | |

## The example data (`data/`)

A synthetic valley of 3.2 x 4 km in UTM zone 31N (EPSG:32631, around 5.76 E 51.40 N), 10 m cells:

| File | Content |
|---|---|
| valley_dem.tif | elevation (m): a valley with a meandering river, hills, a town on a terrace and a pond |
| landuse.tif | land use: 1 forest, 2 grassland, 3 built-up, 4 water, 5 crops |
| manning.tif, ksat.tif | roughness (Manning's n) and infiltration capacity (mm/h) from the land use |
| river.geojson | the centre line of the river |
| buildings.geojson | 180 buildings with use, height and floors |
| roads.geojson | two roads with type, traffic and speed |
| districts.geojson | four districts with a population |
| rain_gauges.geojson | 14 rain gauges with the rain of an event (mm) |
| outlets.geojson | three points on the river: two gauging stations and the outlet of the valley |
| rain_event.csv | a rain event: intensity (mm/h) every 10 minutes for 3 hours |
| annual_maxima.csv | 30 years of annual maximum discharge of the river (m3/s) |
| island_dem.tif | lidar elevation of a steep island at 20 m cells (UTM 20N, the sea has no data): for terrain, landslides and groundwater |
| dem_lidar.tif | the same lidar at its full resolution |

The data is made by `make_example_data.py` (numpy only); run it again to make it again.

## Writing your own

Every tool of the toolbox is also a function (`RunTool("Name","param=value; ...")` or the tool name directly), and
every function is documented in the application (**Script > Functions**, or F1 on a name in the editor).
