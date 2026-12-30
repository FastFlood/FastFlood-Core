//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWFOPTIONS_H
#define FWFOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLWildfireOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version", "Prints the version and compilation date", 0, {}, {}, false);
    g_parser.AddOption("verbose", "Output extra debug info", 0, {}, {}, false);
    g_parser.AddOption("help", "Prints the command line options", 0, {}, {}, false);
    g_parser.AddOption("helpfull", "Prints the command line options, and descriptions of all other parameters", 0, {}, {}, false);

    // DEM and terrain options
    g_parser.AddOption("autodem", "Automatic setup of an elevation model, with all best practices applied, if other options are specified, they overwrite the auto-settings", 5, {"DOUBLE", "DOUBLE", "DOUBLE", "DOUBLE", "STRING"}, {"Bounding box ulx", "Bounding box uly", "Bounding box brx", "Bounding box bry", "resolution, low medium or high"}, false);
    g_parser.AddOption("burncoast", "Adjust DEM by forcing ocean areas to 0 elevation using global land polygons", 0, {}, {}, false);
    g_parser.AddOption("fillgaps", "Fill gaps in DEM", 1, {"INT"}, {"Maximum pixel size of the gap to be filled"}, false);
    g_parser.AddOption("dfhydro", "Hydrocorrection filter on DEM", 1, {}, {}, false);
    g_parser.AddOption("dfhydrocut", "Hydrocorrection cut filter on DEM", 1, {}, {}, false);
    g_parser.AddOption("dfdtm", "Terrain model filter", 2, {"DOUBLE", "DOUBLE"}, {"Sensitivity multiplier", "Iterations"}, false);
    g_parser.AddOption("d_demfillnational", "Checks national DEMs and blends automatically", 0, {}, {}, false);
    g_parser.AddOption("d_dem", "Provide an area for automatic DEM download", 5, {"STRING", "STRING", "DOUBLE", "DOUBLE", "DOUBLE", "DOUBLE"}, {"Dataset name (e.g. cop30)", "Resolution", "ulx", "uly", "brx", "bry"}, false);
    g_parser.AddOption("dem", "Provide an elevation model as a GeoTIFF file", 1, {"STRING"}, {"Path to GeoTIFF file"}, false);

    g_parser.AddOption("customurl", "Custom URL template to use when fetching data", 1, {"STRING"}, {"The URL template"}, false);
    g_parser.AddOption("key", "API access token", 1, {"STRING"}, {"The API Access token"}, false);
    g_parser.AddOption("use_key_cache", "Use cached API access token", 0, {}, {}, false);
    g_parser.AddOption("token", "API data access token", 1, {"STRING"}, {"Data access token"}, false);
    g_parser.AddOption("cores", "Number of CPU cores to use", 1, {"INT"}, {"Core count"}, false);

    // Automated hazard and scenario
    g_parser.AddOption("autohazard", "Runs the wildfire model for automated hazard evaluation", 7, {"DOUBLE", "DOUBLE", "DOUBLE", "DOUBLE", "STRING", "STRING", "STRING"}, {"Bounding box ulx", "Bounding box uly", "Bounding box brx", "Bounding box bry", "processes/scenario (e.g. wildfire, ssp245, ssp585)", "Return Period in years (e.g. 50)", "resolution, low medium or high"}, false);
    g_parser.AddOption("autoscenario", "Runs a single wildfire scenario for a given return period", 7, {"DOUBLE", "DOUBLE", "DOUBLE", "DOUBLE", "STRING", "STRING", "STRING"}, {"Bounding box ulx", "Bounding box uly", "Bounding box brx", "Bounding box bry", "return period (e.g. 50)", "scenario (e.g. baseline, ssp245, ssp585)", "resolution, low medium or high"}, false);

    // Weather inputs
    g_parser.AddOption("temp", "Extreme ambient temperature as a value (deg C) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in deg C or GeoTIFF path"}, false);
    g_parser.AddOption("temp_comp", "Companion baseline temperature as a value (deg C) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in deg C or GeoTIFF path"}, false);
    g_parser.AddOption("d_temp", "Download ambient temperature GEV data automatically", 0, {}, {}, false);

    g_parser.AddOption("rh", "Relative humidity as a value (%) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in percent or GeoTIFF path"}, false);
    g_parser.AddOption("dewpoint", "Warm-season dew point as a value (deg C) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in deg C or GeoTIFF path"}, false);
    g_parser.AddOption("td", "Warm-season dew point (alias for -dewpoint)", 1, {"DOUBLE|STRING"}, {"Value in deg C or GeoTIFF path"}, false);

    g_parser.AddOption("wind", "10m wind speed as a scalar (km/h) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in km/h or GeoTIFF path"}, false);
    g_parser.AddOption("wind_comp", "Companion wind speed as a scalar (km/h) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value in km/h or GeoTIFF path"}, false);
    g_parser.AddOption("d_wind", "Download directional 10m wind speed GEV parameters automatically", 0, {}, {}, false);
    g_parser.AddOption("fastwind", "Path to FastWind 3D/2D wind field raster or directory", 1, {"STRING"}, {"File or directory path"}, false);
    g_parser.AddOption("fw", "Path to FastWind wind field (alias for -fastwind)", 1, {"STRING"}, {"File or directory path"}, false);

    // Landscape Fuel, Soil Moisture, and Drought
    g_parser.AddOption("fuel", "Relative fuel flammability layer F(x) in [0.01, 1.0] as a GeoTIFF", 1, {"STRING"}, {"GeoTIFF path"}, false);
    g_parser.AddOption("flammability", "Relative fuel flammability layer (alias for -fuel)", 1, {"STRING"}, {"GeoTIFF path"}, false);
    g_parser.AddOption("fuelmethod", "How the fuel flammability is made: landuse (the table of the land cover classes, default) or sb40 (the Scott and Burgan fuel model of every cell from its land cover and WorldClim climate, flammability from its fire line intensity)", 1, {"STRING"}, {"landuse or sb40"}, false);
    g_parser.AddOption("fuelmodelout", "Output file for the Scott and Burgan fuel models (codes 101 GR1 .. 204 SB4)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("forecast", "ECMWF forecast weather instead of return periods: the run (latest, or 2026_11_23/1) and the hour after it; also the weather of -spread", 2, {"STRING", "DOUBLE"}, {"Run (latest or YYYY_MM_DD/1|2)", "Hour after the run"}, false);
    g_parser.AddOption("forecastdir", "A local copy of the forecast bucket (wind/, temp/, ensq/) instead of the cloud", 1, {"STRING"}, {"Folder"}, false);
    g_parser.AddOption("spread", "Simulate the spread of a fire from the ignitions (-ignition raster or -ignitionxy) for a number of hours (Rothermel, Scott and Burgan fuels, elliptical, with the -forecast weather changing every -spreadstep minutes)", 1, {"DOUBLE"}, {"Hours"}, false);
    g_parser.AddOption("ignitionxy", "An ignition point in the coordinates of the elevation model (for -spread)", 2, {"DOUBLE", "DOUBLE"}, {"x", "y"}, false);
    g_parser.AddOption("spreadstep", "Minutes between the weather frames of -spread (default: 60)", 1, {"DOUBLE"}, {"Minutes"}, false);
    g_parser.AddOption("spreadfastwind", "Downscale the wind of every frame of -spread with FastWind over the terrain", 0, {}, {}, false);
    g_parser.AddOption("spreadweather", "Weather over time for -spread: a csv file with rows of hours, wind speed at 10 m (m/s), direction it comes from (degrees), temperature (C) and humidity (%)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("spreadwind", "Wind maps for -spread instead of the wind of the weather, such as the layers that -vxyzout of FastWind writes: towards the east and towards the north (m/s), and their height above the ground (m)", 3, {"STRING", "STRING", "DOUBLE"}, {"East (GeoTIFF path)", "North (GeoTIFF path)", "Height (m)"}, false);
    g_parser.AddOption("crowns", "The crowns of trees may burn in -spread, where the fire on the ground is intense enough (Van Wagner 1977, Cruz and others 2005)", 0, {}, {}, false);
    g_parser.AddOption("canopy", "The canopy for -crowns: the height of its base (m), its density (kg/m3) and the height of the trees (m); without it all tree cover has a base of 2 m, 0.1 kg/m3 and 10 m of crown", 3, {"STRING", "STRING", "STRING"}, {"Base (GeoTIFF path)", "Density (GeoTIFF path)", "Height of the trees (GeoTIFF path)"}, false);
    g_parser.AddOption("foliarmoisture", "Moisture of the needles and leaves for -crowns (%, default: 100)", 1, {"DOUBLE"}, {"Percent"}, false);
    g_parser.AddOption("embers", "Embers per burned hectare that still glow when they land and may start new fires in -spread (Sardoy and others 2008; default: 0, none)", 1, {"DOUBLE"}, {"Embers per hectare"}, false);
    g_parser.AddOption("emberruns", "How often -spread is repeated with other embers; the arrival is that of the middle run (default: 20)", 1, {"DOUBLE"}, {"Runs"}, false);
    g_parser.AddOption("crownout", "Output file for the burning crowns of -spread (0 the ground, 1 single trees, 2 from crown to crown)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("shareout", "Output file for the share of the runs of -embers in which a cell burns (0..1)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("arrivalout", "Output file for the fire arrival time of -spread (hours)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("rosout", "Output file for the head rate of spread of -spread (m/min)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("intensityout", "Output file for the fire line intensity of -spread (kW/m)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("flameout", "Output file for the flame length of -spread (m)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("lu", "Land cover with the codes of ESA WorldCover (10 tree, 20 shrub, 30 grass, 40 crop, 50 built-up, 60 bare, 80 water, 90 wetland, 95 mangrove) as a GeoTIFF, instead of -d_lu", 1, {"STRING"}, {"GeoTIFF path"}, false);
    g_parser.AddOption("d_lu", "Activates automatic download of land use (ESA WorldCover) to derive fuel flammability", 0, {}, {}, false);
    g_parser.AddOption("sm", "Provide volumetric soil moisture as a value (m3/m3) or GeoTIFF", 1, {"DOUBLE|STRING"}, {"Value or GeoTIFF path"}, false);
    g_parser.AddOption("d_sm", "Download global soil moisture dataset (SOILM) automatically with monthly statistics", 0, {}, {}, false);
    g_parser.AddOption("df", "McArthur Drought Factor DF (0.0 to 10.0, default: auto from soil moisture or 10.0)", 1, {"DOUBLE"}, {"Drought factor value"}, false);
    g_parser.AddOption("droughtfactor", "McArthur Drought Factor (alias for -df)", 1, {"DOUBLE"}, {"Drought factor value"}, false);

    // Fire model parameters
    g_parser.AddOption("rext", "Extreme hazard return period in years (default: 50.0)", 1, {"DOUBLE"}, {"Years (>= 2)"}, false);
    g_parser.AddOption("rcomp", "Companion baseline return period in years (default: 2.0)", 1, {"DOUBLE"}, {"Years (>= 1.5)"}, false);
    g_parser.AddOption("omega", "Hybrid hazard weighting factor between FFWI and FFDI (default: 0.5)", 1, {"DOUBLE"}, {"Weight between 0.0 and 1.0"}, false);
    g_parser.AddOption("tau", "Characteristic spatial resistance decay scale tau_0 in seconds (default: 3600.0)", 1, {"DOUBLE"}, {"Decay scale"}, false);
    g_parser.AddOption("sector", "Run a single directional sector (1 to 12) instead of all 12", 1, {"INT"}, {"Sector index 1..12 (1=North 0 deg, 4=East 90 deg, etc.)"}, false);
    g_parser.AddOption("ignition", "Provide ignition source locations as GeoTIFF mask or GeoJSON", 1, {"STRING"}, {"File path to ignition raster or vector"}, false);
    g_parser.AddOption("legacy", "Reproduce the original model exactly (no fetch blending, no grassland FDI, original fuel table and return-period handling)", 0, {}, {}, false);
    g_parser.AddOption("jointrp", "Joint return period handling: 0 = legacy component quantiles, 1 = design-event consistent (default: 1)", 1, {"INT"}, {"0 or 1"}, false);
    g_parser.AddOption("smq", "Companion soil moisture quantile used with -jointrp 1 (default: 0.10)", 1, {"DOUBLE"}, {"Quantile 0.02 - 0.5"}, false);
    g_parser.AddOption("jointsectors", "Effective number of independent directional wind events for -jointrp 1 (default: 1)", 1, {"INT"}, {"Count 1 - 12"}, false);
    g_parser.AddOption("fetchlen", "Length scale of the directional fuel-run accumulation in m (default: 750)", 1, {"DOUBLE"}, {"Metres"}, false);
    g_parser.AddOption("fetchw", "Weight of the upwind fuel-run blend in connected risk, 0 = off (default: 1.0)", 1, {"DOUBLE"}, {"Weight 0 - 1"}, false);
    g_parser.AddOption("emberlen", "Ember transport e-folding distance in m at 30 km/h wind (default: 500)", 1, {"DOUBLE"}, {"Metres"}, false);
    g_parser.AddOption("radiantdist", "Radiant heat exposure distance in m (default: 100)", 1, {"DOUBLE"}, {"Metres"}, false);
    g_parser.AddOption("nograssfdi", "Use the forest FFDI on grass/crop fuels instead of the Grassland FDI", 0, {}, {}, false);

    // Climate change adjustments
    g_parser.AddOption("climate", "Auto-sets climate change factors from CMIP6 projections", 5, {"STRING", "INT", "INT", "INT", "INT"}, {"Climate scenario (ssp124, ssp245, ssp460, ssp585)", "Period (2020..2100)", "Quantile (15, 50, 85)", "Return period in years", "Event duration"}, false);
    g_parser.AddOption("deltatt", "Explicit additive climate warming offset in deg C (delta T_cc)", 1, {"DOUBLE"}, {"Warming delta in deg C"}, false);
    g_parser.AddOption("gammawind", "Explicit multiplicative climate wind scaling factor (gamma_U)", 1, {"DOUBLE"}, {"Wind scaling factor (e.g. 1.05)"}, false);

    // Adaptations
    g_parser.AddOption("adaptations", "Polygons or polylines that alter values of input data (fuel breaks, thinning, clearing)", 1, {"STRING"}, {"Url, local file location, or inline GeoJSON containing polygons or polylines with attributes: \"fuel\" or \"flammability\" (relative fuel load 0.01 to 1.0), \"fuel_mult\" or \"thinning\" (fuel load multiplier e.g. 0.3 for 70% thinning), \"fuel_sub\" (subtractive fuel reduction), \"fuelbreak\" or \"firebreak\" (sets fuel to 0.01 bare barrier), \"ch\" or \"canopyheight\" (canopy height reduction in meters), or \"elev\"/\"elevation\" (terrain modification in meters). Negative value means ignore."}, false);

    g_parser.AddOption("sim", "Simulate wildfire model", 0, {}, {}, false);

    // Outputs
    g_parser.AddOption("ffwiout", "Output file for Realized Fosberg Fire Weather Index (FFWI) envelope raster (meteorological FFWI reduced by land use, connectivity, etc.; never above the meteorological value)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("ffdiout", "Output file for Realized McArthur Forest Fire Danger Index (FFDI) envelope raster (meteorological FFDI reduced by land use, connectivity, etc.; never above the meteorological value)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("ffwimetout", "Output file for Pure Meteorological Fosberg Fire Weather Index (FFWI) envelope raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("ffdimetout", "Output file for Pure Meteorological McArthur Forest Fire Danger Index (FFDI) envelope raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("hybout", "Output file for Normalized Hybrid Fire Hazard (H_hyb) envelope raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("jout", "Output file for Connected Landscape Risk Index (J_env) raster [0, 1]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("riskout", "Output file for Connected Landscape Risk Index (alias for -jout)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("exposureout", "Output file for combined fire exposure [0, 1], including non-fuel cells such as buildings (radiant + ember + connected risk)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("emberout", "Output file for downwind ember exposure [0, 1]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("radiantout", "Output file for radiant heat exposure [0, 1]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("curingout", "Output file for degree of grass curing [%]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("gfdiout", "Output file for pure meteorological Grassland Fire Danger Index (GFDI) envelope raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("spreadout", "Output file for Local Isotropic Spread Potential (S_env) raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("regimeout", "Output file for Dominant Hazard Regime raster (0 = Heat, 1 = Wind)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("rhout", "Output file for Coincident Extreme Relative Humidity raster (%)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("tempout", "Output file for Extreme Temperature raster (deg C)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("windout", "Output file for Extreme 10m Wind Speed raster (km/h)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("fuelout", "Output file for Fuel Flammability Layer F(x) raster", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("smout", "Output file for Volumetric Soil Moisture raster (m3/m3)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("dfout", "Output file for Realized McArthur Drought Factor raster [1.0 - 10.0]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("smdampout", "Output file for Soil Moisture Spread Damping Factor raster [0.02 - 1.0]", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("deltaout", "Output file for Adaptation Benefit raster (Delta J = J_baseline - J_adapted)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("benefitout", "Output file for Adaptation Benefit raster (alias for -deltaout)", 1, {"STRING"}, {"File path"}, false);
    g_parser.AddOption("dirout", "Output all 12 directional sector rasters (with sector prefix)", 0, {}, {}, false);
    g_parser.AddOption("allsectors", "Output all 12 directional sector rasters (alias for -dirout)", 0, {}, {}, false);
    g_parser.AddOption("dout", "Output file for elevation model", 1, {"STRING"}, {"File path"}, false);

    // Formats and directories
    g_parser.AddOption("cog", "Output all files in cloud optimized geotiff format", 0, {}, {}, false);
    g_parser.AddOption("pseudomercator", "Output all files in pseudo-mercator projection (EPSG:3857)", 0, {}, {}, false);
    g_parser.AddOption("outdir", "Output directory", 1, {"STRING"}, {"Directory path"}, false);
}

#endif // FWFOPTIONS_H
