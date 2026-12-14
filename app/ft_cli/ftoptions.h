//
// FastTsunami: the options of the command line
//

#ifndef FTOPTIONS_H
#define FTOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLTsunamiOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("verbose","Output extra debug info",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);

    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);
    g_parser.AddOption("use_key_cache","Use cached API access token",0,{},{"The API Access token to be used in verification of data access or local simulation is taken from local cache"},false);
    g_parser.AddOption("token","API data access token, usually automatically the same as the key",1,{"STRING"},{"The API Access token to be used in data access, usually not required as it can be the same as your key"},false);
    g_parser.AddOption("cores","The number of CPU cores to use when running the model",1,{"INT"},{"Core count"},false);
    g_parser.AddOption("customurl","Custom url template to use when fetching elevation data",1,{"STRING"},{"the url template"},false);

    //automatic runs
    g_parser.AddOption("autohazard","Runs the tsunami of a return period for an area: the earthquake of the nearest subduction zones whose waves at the coast are exceeded once in that many years, with elevation and bathymetry downloaded",6,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING","STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","Return period in years (between 50 and 10000)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs an earthquake of a given magnitude on the nearest subduction zone of an area, with elevation and bathymetry downloaded",6,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","Moment magnitude (Mw, 7 to 9.5)","resolution, low medium or high"},false);
    g_parser.AddOption("scenarioinfo","Prints the scenarios of return periods (100, 500, 2500 years) for a place and stops",2,{"DOUBLE","DOUBLE"},{"Longitude","Latitude"},false);

    //elevation and bathymetry
    g_parser.AddOption("dem","Provide an elevation model as a geotiff file: the coastal grid of the model (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("d_dem","Download the elevation model of an area: the coastal grid of the model",6,{"STRING","STRING","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"The name of the elevation model to download (cop30: Copernicus 30 m, ...)","Resolution: 10m/20m/40m/80m/150m/300m/600m","Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry"},false);
    g_parser.AddOption("bathy","Bathymetry: a raster file (elevation of the sea floor, negative below the sea, any coordinate system), or a depth in meters for a sea of constant depth",1,{"DOUBLE|STRING"},{"file path or depth in m"},false);
    g_parser.AddOption("d_bathy","Use the global bathymetry of ETOPO 2022 (NOAA NCEI, 15 arc seconds), read over the network where needed",0,{},{},false);
    g_parser.AddOption("bathyurl","Another copy of the ETOPO 2022 tiles: an address with {NW} for the north-west corner of a tile (N45E000)",1,{"STRING"},{"url template or folder"},false);
    g_parser.AddOption("barriers","Structures that block the water: levees, walls, buildings and the piers of bridges (GeoJSON lines and polygons with an attribute height above the ground)",1,{"STRING"},{"Url, local file location, or inline GeoJSON"},false);
    g_parser.AddOption("mindepth","The least depth of the sea at the coast where the bathymetry is merged with the elevation (m, default 0.5)",1,{"DOUBLE"},{"m"},false);
    g_parser.AddOption("blend","The width of the band along the coast over which the bathymetry is eased into the elevation (m, default 4 cells)",1,{"DOUBLE"},{"m"},false);

    //sources
    g_parser.AddOption("quake","An earthquake: its centroid and magnitude; the size and slip follow from the magnitude (Strasser et al. 2010) unless given",3,{"DOUBLE","DOUBLE","DOUBLE"},{"Longitude","Latitude","Moment magnitude Mw"},false);
    g_parser.AddOption("fault","The orientation of the fault of -quake",4,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"Strike (degrees from north, the fault dips to the right)","Dip (degrees, default 15)","Rake (degrees, default 90: thrust)","Depth of the centroid (km, default 20)"},false);
    g_parser.AddOption("faultsize","The size and slip of the fault of -quake",3,{"DOUBLE","DOUBLE","DOUBLE"},{"Length (km)","Width (km)","Slip (m)"},false);
    g_parser.AddOption("rigidity","The rigidity of the crust (Pa, default 3e10)",1,{"DOUBLE"},{"Pa"},false);
    g_parser.AddOption("crater","A crater in the sea surface (an impact, an explosion, a collapse)",4,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"Longitude","Latitude","Radius (m)","Depth (m)"},false);
    g_parser.AddOption("landslide","A landslide into or under the sea: material released in a circle, moved by the multiphase solver",4,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"Longitude","Latitude","Radius (m)","Thickness (m)"},false);
    g_parser.AddOption("displacement","A map of the vertical change of the sea floor (m), from another model of the source",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("nokajiura","Puts the change of the sea floor on the surface as it is, without the smoothing of the water column (Kajiura 1963)",0,{},{},false);

    //the run
    g_parser.AddOption("sealevel","The still water level of the run relative to the elevation model (tide, sea level rise; m)",1,{"DOUBLE"},{"m"},false);
    g_parser.AddOption("duration","The time to simulate after the event (minutes; default: the travel time and an hour)",1,{"DOUBLE"},{"minutes"},false);
    g_parser.AddOption("nodispersive","Plain shallow water on the coastal grid (faster; no dispersion of short waves)",0,{},{},false);
    g_parser.AddOption("nest","An ocean grid around the source and the coastal grid: auto (when the source is outside the elevation model), on or off",1,{"STRING"},{"auto, on or off"},false);
    g_parser.AddOption("oceancell","The cell size of the ocean grid (m; default: about 600 cells across)",1,{"DOUBLE"},{"m"},false);
    g_parser.AddOption("manning","Manning's n of the sea floor and the land (default 0.025)",1,{"DOUBLE"},{"n"},false);
    g_parser.AddOption("sim","Simulate the tsunami (on by default with a source)",0,{},{},false);

    //outputs
    g_parser.AddOption("waveout","Output file for the largest height of the sea surface above the still level (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("inunout","Output file for the largest depth of water on land: the inundation (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vmaxout","Output file for the largest flow speed (m/s)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("arrivalout","Output file for the arrival time of the waves (minutes after the event)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("initout","Output file for the initial change of the sea surface (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("dout","Output file for the merged elevation and bathymetry of the coastal grid (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("floorout","Output file for the elevation after the event (land that subsided or rose; m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("oceanwaveout","Output file for the largest wave height on the ocean grid (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("oceanarrivalout","Output file for the arrival time on the ocean grid (minutes)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("oceandout","Output file for the merged elevation and bathymetry of the ocean grid (m)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("historyout","A folder for the frames of the run (the sea surface, a GeoTIFF per frame and history.json, to play back or export as an animation)",1,{"STRING"},{"folder"},false);
    g_parser.AddOption("framedt","The time between frames of -historyout (seconds, default 60)",1,{"DOUBLE"},{"s"},false);
    g_parser.AddOption("reportout","Output file for a summary of the run (json)",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}

#endif //FTOPTIONS_H
