//
// Created for FastCoast CLI
//

#ifndef FCOPTIONS_H
#define FCOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLCoastOptions(ArgParser &g_parser)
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

    g_parser.AddOption("autohazard","Runs the coastal model for automated hazard evaluation",6,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","Return Period in years (between 2 and 1000)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs a single coastal flood scenario for a given return period or storm surge",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","return period or storm event","scenario","resolution, low medium or high"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("surge","Provide storm surge level as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in meters or path to geotiff file"},false);
    g_parser.AddOption("d_surge","Download storm surge elevation data automatically",0,{},{},false);
    g_parser.AddOption("tide","Provide astronomical tide level as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in meters or path to geotiff file"},false);
    g_parser.AddOption("d_tide","Download tidal elevation data automatically",0,{},{},false);
    g_parser.AddOption("slr","Provide sea level rise offset in meters",1,{"DOUBLE"},{"Sea level rise in meters (e.g. 0.5)"},false);
    g_parser.AddOption("wave_height","Provide significant wave height (Hs) as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in meters or path to geotiff file"},false);
    g_parser.AddOption("d_hs","Download significant wave height automatically",0,{},{},false);
    g_parser.AddOption("wave_period","Provide peak wave period (Tp) as a value or geotiff",1,{"DOUBLE|STRING"},{"Value in seconds or path to geotiff file"},false);
    g_parser.AddOption("d_tp","Download peak wave period automatically",0,{},{},false);
    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the coastal simulation",0,{},{},false);

    g_parser.AddOption("climate","Auto-sets climate change factors from FastFlood's global datasets",5,{"STRING","INT","INT","INT","INT"},{"The climate scenario (valid options: ssp124, ssp245, ssp460, ssp585)","the period (between 2020 and 2100)","the quantile (valid options: 15,50,85)","the return period in years, must be >=2 and <= 1000", "Event duration, 1,3 or 7 days"},false);

    g_parser.AddOption("dout","Output file for elevation model",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("hmaxout","Output file for maximum coastal water level (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vmaxout","Output file for maximum flow velocity (m/s)",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("sim","Simulate coastal model",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}

#endif //FCOPTIONS_H
