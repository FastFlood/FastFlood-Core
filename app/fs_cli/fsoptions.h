//
// Created by basti on 09/07/2026.
//

#ifndef FSOPTIONS_H
#define FSOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLSlideOptions(ArgParser &g_parser)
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
    g_parser.AddOption("dout","Provide an output filename for Elevation (meter)",1,{"STRING"},{"Output file location"},false);

    g_parser.AddOption("autohazard","Automatic setup of a model, with all best practices applied, if other options are specified, they overwrite the auto-settings",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING","INT","STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry", "processes (all)", "Return period (>= 2 and <= 1000 years","resolution, low medium or high"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("rain","Provide rainfall as a value or as a geotiff file/cvs file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("man","Provide manning as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("sm","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("mult_man","Provide manning multiplier as a value",1,{"DOUBLE"},{"The value of the manning multiplier"},false);
    g_parser.AddOption("mult_inf","Provide infiltration multiplier as a value",1,{"DOUBLE"},{"The value of the infiltration multiplier"},false);
    g_parser.AddOption("mult_rain","Provide rainfall multiplier as a value",1,{"DOUBLE"},{"The value of the rainfall multiplier"},false);
    g_parser.AddOption("mult_sus","Provide slope instability susceptibility multiplier as a value",1,{"DOUBLE"},{"The value of the slope instability susceptibility multiplier"},false);
    g_parser.AddOption("mult_coh","Provide soil cohesion multiplier as a value",1,{"DOUBLE"},{"The value of the cohesion multiplier"},false);
    g_parser.AddOption("mult_ifa","Provide internal friction angle multiplier as a value",1,{"DOUBLE"},{"The value of the internal friction multiplier"},false);
    g_parser.AddOption("runout_packing","How compact the moving mass of the runout stays for its flow height (1: it thins with the spread of its travel distances, lower: thicker downstream; default 0.6)",1,{"DOUBLE"},{"The exponent, 0 to 1"},false);
    g_parser.AddOption("mult_bfa","Provide basal friction angle multiplier as a value",1,{"DOUBLE"},{"The value of the basal friction multiplier"},false);
    g_parser.AddOption("initstab","Assume initial stability, enforce no failure before rainfall",0,{},{},false);
   g_parser.AddOption("ifa","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("coh","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("usehydro","Explicitly rely on hydrology for stability calculations, instead of only on refined regional ML-based outcomes",0,{},{},false);
    g_parser.AddOption("designstorm","Auto-sets precipitation intensity from a design storm taken from FastFlood's global datasets",2,{"INT","DOUBLE"},{"The return period in years (valid options: 2,5,10,20,40,50,100,200,500,1000)","The duration of the event in hours (valid options: 3,6,12,24,48,72,120,240)"},false);
    g_parser.AddOption("climate","Auto-sets climate change factors from FastFlood's global datasets",5,{"STRING","INT","INT","INT","INT"},{"The climate scenario (valid options: ssp124, ssp245, ssp460, ssp585)","the period (between 2020 and 2100)","the quantile (valid options: 15,50,85)","the return period in years, must be >=2 and <= 1000", "Event duration, 1,3 or 7 days"},false);
    g_parser.AddOption("susrp","Return period for the susceptibility-based slope stability calibration",1,{"DOUBLE"},{"The return period in years, between 2 and 1000"},false);

    g_parser.AddOption("bfa","Provide basal friction angle as a value or geotiff, or auto (default) for the apparent friction from the volume and drop of the landslides",1,{"DOUBLE|STRING"},{"Value, path to geotiff file or auto"},false);
    g_parser.AddOption("sd_ref_scale","The soil depth that can fail as a multiple of the regional soil depth (SoilGrids) of the rapid calibration (default 3)",1,{"FLOAT"},{"The multiple"},false);
    g_parser.AddOption("runout_pulses","Number of pulses of the runout, each over the terrain with the deposits of the earlier pulses (default 3, 1 for a single pass)",1,{"INT"},{"The number of pulses"},false);
    g_parser.AddOption("dens","Provide soil density as a value or geotiff",1,{"DOUBLE|STRING"},{"Value or path to geotiff file"},false);
    g_parser.AddOption("pga","Provide Peak Ground Acceleration (PGA) as a value or geotiff",1,{"DOUBLE|STRING"},{"Value or path to geotiff file"},false);
    g_parser.AddOption("theta","Provide soil moisture (theta) as a value or geotiff",1,{"DOUBLE|STRING"},{"Value or path to geotiff file"},false);
    g_parser.AddOption("sd","Provide soil depth as a value or geotiff",1,{"DOUBLE|STRING"},{"Value or path to geotiff file"},false);
    g_parser.AddOption("flood","Provide flood water heights (meter) as a geotiff, e.g. the maximum water height of a FastFlood run; the runout flows into this water. Resampled to the elevation model when it has another grid",1,{"STRING"},{"Path or url of the geotiff file"},false);
    g_parser.AddOption("d_pga","Download PGA map automatically",0,{},{},false);
    g_parser.AddOption("d_sd","Download Soil Depth map automatically",0,{},{},false);
    g_parser.AddOption("d_sus","Download Landslide Susceptibility map automatically",1,{"INT"},{"return period, in years, between 2 and 1000"},false);
    g_parser.AddOption("d_suseq","Download Landslide Susceptibility map automatically, considering earthquake trigger",1,{"INT"},{"return period, in years, between 2 and 1000"},false);
    g_parser.AddOption("cal_runout","Rapid calibration for runout",0,{},{},false);
    g_parser.AddOption("cal_fos","Rapid calibration for stability (FOS)",0,{},{},false);
    g_parser.AddOption("erosion_active","Enable erosion simulation",0,{},{},false);

    g_parser.AddOption("fosout","Output file for Factor of Safety (FOS)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("fdout","Output file for Failure Depth",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("hmaxout","Output file for Max Flow Height",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vmaxout","Output file for Max Flow Velocity",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("depout","Output file for Deposition",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("erout","Output file for Erosion",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("sdout","Output file for Soil Depth",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("soildepth","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("d_ifa","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("d_coh","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the flood simulation",0,{},{},false);
    g_parser.AddOption("d_inf","Activates an automatic download of infiltration information, to be used in the flood simulation",0,{},{},false);

    g_parser.AddOption("darc_soildepth","Simulate runout",0,{},{},false);
    g_parser.AddOption("darc_stability","Simulate runout",0,{},{},false);
    g_parser.AddOption("darc_runout","Simulate runout",0,{},{},false);

    g_parser.AddOption("arc_soil","Simulate runout",0,{},{},false);
    g_parser.AddOption("arc_stability","Simulate runout",0,{},{},false);
    g_parser.AddOption("arc_runout","Simulate runout",0,{},{},false);

    g_parser.AddOption("sources","Manual landslide initiation areas",1,{"STRING"},{"Url or local geojson/shapefile"},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter values of input data",1,{"STRING"},{"Url or local file location to a geojson, containing polygons or polylines with an attribute \"elevation\" (meters),\"manning\" (surface roughness coefficient), \"inf\" (mm/hour)\", \"coh\" for cohesion (kPa), \"ifa\" for internal friction angle (radians), \"sd\" for soil depth (meter), \"sus\" for sustainability (between 0 and 1 unitless), or rain \"precipitation\" (mm/hour), for all, negative value means ignore"},false);
    g_parser.AddOption("barriers","Input barriers to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"height\", representing the height in meters of the barrier. A height of 10 is used when no attribute is found."},false);


    g_parser.AddOption("sim_runout","Simulate runout",0,{},{},false);
    g_parser.AddOption("sim_soildepth","Simulate soil depth",0,{},{},false);
    g_parser.AddOption("sim_stability","Simulate stability",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}


#endif //FSOPTIONS_H
