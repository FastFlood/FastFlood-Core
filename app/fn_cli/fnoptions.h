//
// Created for FastNoise CLI
//

#ifndef FNOPTIONS_H
#define FNOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLNoiseOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("verbose","Output extra debug info",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);

    g_parser.AddOption("autodem","Automatic setup of an elevation model, with all best practices applied, if other options are specified, they overwrite the auto-settings",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","resolution, low medium or high"},false);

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

    g_parser.AddOption("autohazard","Runs the noise pollution model for automated hazard/exposure evaluation",6,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","noise metric (e.g. lden, lnight)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs a single noise pollution scenario for a given source or condition",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","source type (road, rail, industry, aircraft)","scenario","resolution, low medium or high"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("bh","Provide building height raster as a geotiff file (m)",1,{"STRING"},{"Building height raster"},false);
    g_parser.AddOption("ch","Provide canopy / forest height raster as a geotiff file (m)",1,{"STRING"},{"Canopy height raster"},false);
    g_parser.AddOption("lu","Provide land use raster as a geotiff file (ESA WorldCover)",1,{"STRING"},{"Land use raster"},false);
    g_parser.AddOption("sources","Provide noise emission sources as a vector file (GeoJSON/Shapefile)",1,{"STRING"},{"File path to noise sources"},false);
    g_parser.AddOption("barriers","Provide acoustic barriers or noise screens as a vector file, web URL, or GeoJSON string",1,{"STRING"},{"Url, local file location, or inline GeoJSON with attribute \"height\" (meters, default 3.0 m)"},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter values of input data",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polygons or polylines with attributes: \"ch\"/\"canopyheight\"/\"vegetation\" (vegetation canopy height in meters, enables acoustic foliage attenuation and soft ground absorption), \"ch_add\"/\"canopyheight_add\" (additive canopy height in meters), \"elev\"/\"elevation\" (terrain elevation in meters), \"elev_add\"/\"elevation_add\" (additive elevation in meters), \"bh\"/\"buildingheight\" (building obstacle height in meters), \"bh_add\"/\"buildingheight_add\" (additive building height in meters), \"barriers\"/\"height\" (acoustic barrier height in meters), \"sources\"/\"noise\"/\"sound_level\"/\"db\"/\"emission\" (sound emission level in dBA), \"traffic\" (road traffic flow in vehicles/day), or \"ground_abs\" (acoustic ground absorption coefficient, 0.0 to 1.0). For numeric fields, negative value means ignore."},false);
    g_parser.AddOption("traffic","Provide road traffic flow and speed data as a value or file",1,{"DOUBLE|STRING"},{"Value or file path"},false);
    g_parser.AddOption("d_traffic","Download road traffic network data automatically from OpenStreetMap",0,{},{},false);
    g_parser.AddOption("rail","Provide rail traffic flow and type data as a value or file",1,{"DOUBLE|STRING"},{"Value or file path"},false);
    g_parser.AddOption("d_rail","Download rail network and traffic data automatically from OpenStreetMap",0,{},{},false);
    g_parser.AddOption("airports","Provide airport / runway noise sources as a vector file (GeoJSON/Shapefile) or geotiff",1,{"STRING"},{"File path to airport sources"},false);
    g_parser.AddOption("d_airports","Download airport and aeroway infrastructure automatically from OpenStreetMap",0,{},{},false);
    g_parser.AddOption("industry","Provide industrial and port noise sources as a vector file (GeoJSON/Shapefile) or geotiff",1,{"STRING"},{"File path to industrial sources"},false);
    g_parser.AddOption("d_industry","Download industrial and port infrastructure automatically from OpenStreetMap",0,{},{},false);
    g_parser.AddOption("ground_abs","Provide ground acoustic absorption coefficient (0.0 to 1.0)",1,{"DOUBLE|STRING"},{"Acoustic ground absorption factor or geotiff"},false);
    g_parser.AddOption("temp","Provide air temperature for atmospheric acoustic attenuation (deg C)",1,{"DOUBLE"},{"Temperature in Celsius"},false);
    g_parser.AddOption("rh","Provide relative humidity for atmospheric acoustic attenuation (%)",1,{"DOUBLE"},{"Relative humidity in percent"},false);
    g_parser.AddOption("wind_speed","Provide wind speed for acoustic refraction effects (m/s)",1,{"DOUBLE"},{"Wind speed in m/s"},false);
    g_parser.AddOption("wind_dir","Provide wind direction in degrees relative to north",1,{"DOUBLE"},{"Wind direction clockwise from north"},false);
    g_parser.AddOption("speed","Default road traffic speed in km/h (default 50)",1,{"DOUBLE"},{"Speed in km/h"},false);
    g_parser.AddOption("surface","Road surface type: dab (standard), zoab (porous asphalt), klinkers (bricks)",1,{"STRING"},{"Surface type"},false);
    g_parser.AddOption("receiver_height","Receiver assessment height in meters above ground (default 4.0 m)",1,{"DOUBLE"},{"Receiver height in m"},false);
    g_parser.AddOption("background","Background ambient noise level in dBA (default 35.0)",1,{"DOUBLE"},{"Background level in dBA"},false);
    g_parser.AddOption("max_dist","Maximum acoustic calculation radius in meters (default 2500.0 m)",1,{"DOUBLE"},{"Maximum distance in m"},false);
    g_parser.AddOption("nokruispunt","Disable intersection (kruispunt) acceleration correction",0,{},{},false);
    g_parser.AddOption("heavy_pct","Percentage of heavy vehicles for intersection acceleration correction (default 10%)",1,{"DOUBLE"},{"Heavy vehicle percentage (0-100)"},false);

    g_parser.AddOption("d_lu","Activates an automatic download of land use / ground absorption information",0,{},{},false);
    g_parser.AddOption("d_bh","Activates an automatic download of building height information for acoustic diffraction/reflection",0,{},{},false);

    g_parser.AddOption("dout","Output file for elevation model",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("nout","Base output file name for noise pollution maps. Suffixes like _lden.tif, _lday.tif, _lnight.tif will be added.",1,{"STRING"},{"file_path_base"},false);
    g_parser.AddOption("ldenout","Output file for Lden (Day-Evening-Night noise level in dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("ldayout","Output file for Lday (Day period noise level in dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("leveningout","Output file for Levening (Evening period noise level in dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("lnightout","Output file for Lnight (Night period noise level in dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("sourcesout","Output file for rasterized noise sources (dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("kruispuntout","Output file for detected kruispunten correction (dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("airportsout","Output file for rasterized airport / runway noise sources (dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("industryout","Output file for rasterized industrial and port noise sources (dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("barriersout","Output file for rasterized acoustic barriers (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("reflout","Output file for facade reflections boost (dBA)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("bounces","Number of acoustic reflection bounces off building facades (default 2, up to 3)",1,{"INT"},{"Number of bounces (1, 2, or 3)"},false);
    g_parser.AddOption("roadspeedout","Output file for rasterized road speed limits (km/h)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("chout","Output file for canopy / forest height raster (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("groundabsout","Output file for ground acoustic absorption raster (0.0 - 1.0)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("streetout","Output file for classified road network with attributes (GPKG/GeoJSON)",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("sim","Simulate noise pollution model",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}

#endif //FNOPTIONS_H
