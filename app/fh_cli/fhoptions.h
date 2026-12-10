//
// Created for FastHeat CLI
//

#ifndef FH_CLI_FHOPTIONS_H
#define FH_CLI_FHOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLHeatOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("verbose","Output extra debug info",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);

    g_parser.AddOption("autodem","Automatic setup of an elevation model, with all best practices applied, if other options are specified, they overwrite the auto-settings",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","resolution, low medium or high"},false);
    g_parser.AddOption("burncoast","Adjust DEM by forcing ocean areas to 0 elevation using global land polygons",0,{},{},false);

    g_parser.AddOption("fillgaps","",1,{"INT"},{"Maximum pixel size of the gap to be filled, typical option is 10 "},false);

    g_parser.AddOption("dfhydro","Carry out a hydrocorrection filter on the input elevation data",1,{},{},false);
    g_parser.AddOption("dfhydrocut","Carry out a hydrocorrection filter on the input elevation data",1,{},{},false);
#if FF_HAS_OPENCV
    g_parser.AddOption("dfnoise","Noise correction filter (bilateral filter)",3,{"DOUBLE","DOUBLE","DOUBLE"},{"The radius of the filter in pixels (Default=10)","Spatial strength (default = 5)","General strength (default =1)"},false);
#endif
    g_parser.AddOption("dfdtm","Terrain model filter, attempts removal of vegetation and buildings",2,{"DOUBLE","DOUBLE"},{"Sensitivity multiplier (default = 1.0)","Iterations (default = 200)"},false);
    g_parser.AddOption("d_demfillnational","For the current DEM, checks which national DEM's might supplement and be blended in, and does so automatically",0,{},{},false);
    g_parser.AddOption("d_dem","Provide an area for which the elevation model is automatically obtained, will also determine the model domain (extent and resolution)",5,{"STRING","STRING","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"The name of the elevation model to download (Examples: cop30 - Copernicus 30m (20m/40m/...) | NHA - Netherlands National height model (5m) | usned - US national elevation map (10m)","Resolution, which will define model gridcell resolution, availabilit depends on dataset, 2.5m/5m/10m/20m/40m/80m/160m/300m/600m/1.2km","Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry"},false);

    g_parser.AddOption("customurl","Custom url template to use when fetching data",1,{"STRING"},{"the url template"},false);

    g_parser.AddOption("bn","Block Northern boundary",0,{},{},false);
    g_parser.AddOption("bs","Block Southern boundary",0,{},{},false);
    g_parser.AddOption("be","Block Eastern boundary",0,{},{},false);
    g_parser.AddOption("bw","Block Western boundary",0,{},{},false);

    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);
    g_parser.AddOption("use_key_cache","Use cached API access token",0,{},{"The API Access token to be used in verification of data access or local simulation is taken from local cache"},false);
    g_parser.AddOption("token","API data access token, usually automatically the same as the key",1,{"STRING"},{"The API Access token to be used in data access, usually not required as it can be the same as your key"},false);
    g_parser.AddOption("cores","The number of CPU cores to use when running the model, note that the fastflood method scales well up to 4 cores",1,{"INT"},{"Core count"},false);

    g_parser.AddOption("autohazard","Runs the heat model for automated hazard evaluation",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","processes (e.g. heat, or climate scenario ssp124, ssp245, ssp585)","Return Period in years (between 2 and 1000)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs a single heat scenario for a given return period or date",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","return period or date","scenario (e.g. baseline, ssp245, ssp585)","resolution, low medium or high"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("demfill","Provide an elevation model as a geotiff file to be seamlessly blended into the automatic DEM",1,{"STRING"},{"The location of the geotiff file to load and blend into the elevation model"},false);
    g_parser.AddOption("temp","Provide ambient temperature as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in degrees Celsius or path to geotiff file"},false);
    g_parser.AddOption("d_temp","Download ambient temperature data automatically",0,{},{},false);
    g_parser.AddOption("rh","Provide relative humidity as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in percent or path to geotiff file"},false);
    g_parser.AddOption("d_rh","Download relative humidity data automatically",0,{},{},false);
    g_parser.AddOption("rad","Provide solar radiation as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in W/m2 or path to geotiff file"},false);
    g_parser.AddOption("d_rad","Download solar radiation data automatically",0,{},{},false);
    g_parser.AddOption("forecast","ECMWF forecast weather as the conditions: the 2 m temperature, the 10 m wind speed and the date and hour for the sun, of a run (latest, or 2026_11_23/1) at an hour after it (0 to 72); -temp and -wind still override",2,{"STRING","DOUBLE"},{"Run (latest or YYYY_MM_DD/1|2)","Hour after the run"},false);
    g_parser.AddOption("forecastdir","A local copy of the forecast bucket (wind/, temp/, ensq/) instead of the cloud",1,{"STRING"},{"Folder"},false);
    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the heat simulation",0,{},{},false);
    g_parser.AddOption("d_bh","Activates an automatic download of building height information, to be used in the heat simulation",0,{},{},false);
    g_parser.AddOption("uhi","Enable urban heat island estimation",0,{},{},false);

    g_parser.AddOption("climate","Auto-sets climate change factors from FastFlood's global datasets",5,{"STRING","INT","INT","INT","INT"},{"The climate scenario (valid options: ssp124, ssp245, ssp460, ssp585)","the period (between 2020 and 2100)","the quantile (valid options: 15,50,85)","the return period in years, must be >=2 and <= 1000", "Event duration, 1,3 or 7 days"},false);

    g_parser.AddOption("dout","Output file for elevation model",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("tout","Base output file name for temperature / heat index. Suffixes like _utci.tif or _tmax.tif will be added.",1,{"STRING"},{"file_path_base"},false);

    // FastHeat output options
    g_parser.AddOption("utciout","Output file for peak UTCI raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("wbgtout","Output file for peak WBGT raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("petout","Output file for peak Physiological Equivalent Temperature (PET) raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("petdayout","Output file for daylight average Physiological Equivalent Temperature (PET) raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("petavgout","Output file for daylight average Physiological Equivalent Temperature (PET) raster (alias for -petdayout)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("uhiout","Output file for Urban Heat Island (UHI_max) raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("taout","Output file for peak atmospheric temperature raster (incorporating UHI)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("sunhoursout","Output file for non-shaded daily sun hours raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("wbgth38out","Output file for number of daylight hours with UTCI >= 38 degrees C (legacy name, identical to -utcih38out; use -wbgthoursout for WBGT)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("wbgthoursout","Output file for number of daylight hours with WBGT >= threshold (default 28 C, see -wbgtthreshold)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("wbgtthreshold","WBGT threshold in degrees C for -wbgthoursout (default: 28)",1,{"DOUBLE"},{"Degrees C"},false);
    g_parser.AddOption("lapserate","Elevation lapse rate in K/km used to downscale coarse temperature over the DEM (default: 6.5 for ERA5/GEV temperature, 0 for -temp input)",1,{"DOUBLE"},{"K per km"},false);
    g_parser.AddOption("legacy","Reproduce the original model exactly (original Tmrt scheme, flat ground, psychrometric WBGT, no lapse rate)",0,{},{},false);
    g_parser.AddOption("utcih38out","Output file for number of UTCI hours in day >= 38 degrees C",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("svfout","Output file for Sky View Factor raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("tmrtout","Output file for peak Mean Radiant Temperature raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("tmrtpeakout","Output file for peak Mean Radiant Temperature raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("tmrtdayout","Output file for daylight average Mean Radiant Temperature raster (incorporating full daily shadowing)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("tmrtavgout","Output file for daylight average Mean Radiant Temperature raster (alias for -tmrtdayout)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("utcidayout","Output file for daylight average UTCI raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("utciavgout","Output file for daylight average UTCI raster (alias for -utcidayout)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("chout","Output file for canopy / forest height raster",1,{"STRING"},{"file path"},false);

    // FastHeat model overrides & adaptations
    g_parser.AddOption("bh","Provide building height as a geotiff file",1,{"STRING"},{"The location of the geotiff file for building heights"},false);
    g_parser.AddOption("ch","Provide canopy / vegetation height as a geotiff file",1,{"STRING"},{"The location of the geotiff file for canopy heights"},false);
    g_parser.AddOption("forcebhvec","Force vector-based building heights download and rasterization",0,{},{},false);
    g_parser.AddOption("forcebhgrid","Force gridded building heights download",0,{},{},false);
    g_parser.AddOption("canopytrans","Forest canopy direct beam transmissivity factor (default: 0.1)",1,{"DOUBLE"},{"Transmissivity factor between 0.0 and 1.0"},false);
    g_parser.AddOption("wind","Reference wind speed v10 in m/s (default: 1.8)",1,{"DOUBLE"},{"Wind velocity in m/s"},false);
    g_parser.AddOption("albedo","Provide surface albedo raster as a geotiff file (0.0 to 1.0)",1,{"STRING"},{"The location of the geotiff file for surface albedo"},false);
    g_parser.AddOption("albedoout","Output file for surface albedo raster (0.0 to 1.0)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("deltatout","Output file for climate change delta-T temperature adjustment raster (deg C)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("climout","Output file for climate change delta-T temperature adjustment raster (alias for -deltatout)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("barriers","Provide barriers or sun walls as a vector file, web URL, or GeoJSON string",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polylines/polygons with attribute \"height\" representing barrier height in meters. A default height of 3.0 m is used when no attribute is found. Raises both elevation and building obstacle height."},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter values of input data",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polygons or polylines with attributes: \"albedo\" (surface solar reflectivity, unitless 0.0 to 1.0), \"ch\"/\"canopyheight\" (vegetation canopy height in meters), \"ch_add\"/\"canopyheight_add\" (additive canopy height in meters), \"bh\"/\"buildingheight\" (building height in meters), \"bh_add\"/\"buildingheight_add\" (additive building height in meters), \"elev\"/\"elevation\" (terrain elevation in meters), \"elev_add\"/\"elevation_add\" (additive elevation in meters), \"lu\"/\"landuse\" (ESA WorldCover class integer: 10=trees, 20=shrub, 30=grass, 50=built, 60=bare, 80=water), or \"surface\" (string keyword: grass, concrete, cool_pavement, water, trees, asphalt). For numeric fields, negative value means ignore."},false);

    g_parser.AddOption("sim","Simulate heat model",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}

#endif //FHOPTIONS_H
