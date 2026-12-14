# fasttsunami

The command line program of the tsunami model. How it works, its sources, the bathymetry, the two grids, the outputs and its verification: [Tsunami](../tsunami.md).

| Option | What it does | Values |
| --- | --- | --- |
| `-version` | Prints the version and compilation date |  |
| `-verbose` | Output extra debug info |  |
| `-help` | Prints the command line options |  |
| `-helpfull` | Prints the command line options, and descriptions of all other parameters |  |
| `-key` | API access token | The API Access token to be used in verification of data access or local simulation |
| `-use_key_cache` | Use cached API access token | The API Access token to be used in verification of data access or local simulation is taken from local cache |
| `-token` | API data access token, usually automatically the same as the key | The API Access token to be used in data access, usually not required as it can be the same as your key |
| `-cores` | The number of CPU cores to use when running the model | Core count |
| `-customurl` | Custom url template to use when fetching elevation data | the url template |
| `-autohazard` | Runs the tsunami of a return period for an area: the earthquake of the nearest subduction zones whose waves at the coast are exceeded once in that many years, with elevation and bathymetry downloaded | Bounding box ulx, Bounding box uly, Bounding box brx, Bounding box bry, Return period in years (between 50 and 10000), resolution, low medium or high |
| `-autoscenario` | Runs an earthquake of a given magnitude on the nearest subduction zone of an area, with elevation and bathymetry downloaded | Bounding box ulx, Bounding box uly, Bounding box brx, Bounding box bry, Moment magnitude (Mw, 7 to 9.5), resolution, low medium or high |
| `-scenarioinfo` | Prints the scenarios of return periods (100, 500, 2500 years) for a place and stops | Longitude, Latitude |
| `-dem` | Provide an elevation model as a geotiff file: the coastal grid of the model (extent and resolution) | The location of the geotiff file to load for the elevation model |
| `-d_dem` | Download the elevation model of an area: the coastal grid of the model | The name of the elevation model to download (cop30: Copernicus 30 m, ...), Resolution: 10m/20m/40m/80m/150m/300m/600m, Bounding box ulx, Bounding box uly, Bounding box brx, Bounding box bry |
| `-bathy` | Bathymetry: a raster file (elevation of the sea floor, negative below the sea, any coordinate system), or a depth in meters for a sea of constant depth | file path or depth in m |
| `-d_bathy` | Use the global bathymetry of ETOPO 2022 (NOAA NCEI, 15 arc seconds), read over the network where needed |  |
| `-bathyurl` | Another copy of the ETOPO 2022 tiles: an address with {NW} for the north-west corner of a tile (N45E000) | url template or folder |
| `-barriers` | Structures that block the water: levees, walls, buildings and the piers of bridges (GeoJSON lines and polygons with an attribute height above the ground) | Url, local file location, or inline GeoJSON |
| `-mindepth` | The least depth of the sea at the coast where the bathymetry is merged with the elevation (m, default 0.5) | m |
| `-blend` | The width of the band along the coast over which the bathymetry is eased into the elevation (m, default 4 cells) | m |
| `-quake` | An earthquake: its centroid and magnitude; the size and slip follow from the magnitude (Strasser et al. 2010) unless given | Longitude, Latitude, Moment magnitude Mw |
| `-fault` | The orientation of the fault of -quake | Strike (degrees from north, the fault dips to the right), Dip (degrees, default 15), Rake (degrees, default 90: thrust), Depth of the centroid (km, default 20) |
| `-faultsize` | The size and slip of the fault of -quake | Length (km), Width (km), Slip (m) |
| `-rigidity` | The rigidity of the crust (Pa, default 3e10) | Pa |
| `-crater` | A crater in the sea surface (an impact, an explosion, a collapse) | Longitude, Latitude, Radius (m), Depth (m) |
| `-landslide` | A landslide into or under the sea: material released in a circle, moved by the multiphase solver | Longitude, Latitude, Radius (m), Thickness (m) |
| `-displacement` | A map of the vertical change of the sea floor (m), from another model of the source | file path |
| `-nokajiura` | Puts the change of the sea floor on the surface as it is, without the smoothing of the water column (Kajiura 1963) |  |
| `-sealevel` | The still water level of the run relative to the elevation model (tide, sea level rise; m) | m |
| `-duration` | The time to simulate after the event (minutes; default: the travel time and an hour) | minutes |
| `-nodispersive` | Plain shallow water on the coastal grid (faster; no dispersion of short waves) |  |
| `-nest` | An ocean grid around the source and the coastal grid: auto (when the source is outside the elevation model), on or off | auto, on or off |
| `-oceancell` | The cell size of the ocean grid (m; default: about 600 cells across) | m |
| `-manning` | Manning's n of the sea floor and the land (default 0.025) | n |
| `-sim` | Simulate the tsunami (on by default with a source) |  |
| `-waveout` | Output file for the largest height of the sea surface above the still level (m) | file path |
| `-inunout` | Output file for the largest depth of water on land: the inundation (m) | file path |
| `-vmaxout` | Output file for the largest flow speed (m/s) | file path |
| `-arrivalout` | Output file for the arrival time of the waves (minutes after the event) | file path |
| `-initout` | Output file for the initial change of the sea surface (m) | file path |
| `-dout` | Output file for the merged elevation and bathymetry of the coastal grid (m) | file path |
| `-floorout` | Output file for the elevation after the event (land that subsided or rose; m) | file path |
| `-oceanwaveout` | Output file for the largest wave height on the ocean grid (m) | file path |
| `-oceanarrivalout` | Output file for the arrival time on the ocean grid (minutes) | file path |
| `-oceandout` | Output file for the merged elevation and bathymetry of the ocean grid (m) | file path |
| `-historyout` | A folder for the frames of the run (the sea surface, a GeoTIFF per frame and history.json, to play back or export as an animation) | folder |
| `-framedt` | The time between frames of -historyout (seconds, default 60) | s |
| `-reportout` | Output file for a summary of the run (json) | file path |
| `-cog` | Output all files in cloud optimized geotiff, despite extension used |  |
| `-pseudomercator` | Output all files in pseudo-mercator projection, if not already |  |
| `-outdir` | Output directory | directory path |
