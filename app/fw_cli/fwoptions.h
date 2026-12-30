//
// Created by basti on 09/07/2026.
//

#ifndef FWOPTIONS_H
#define FWOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLWindOptions(ArgParser &g_parser)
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

    g_parser.AddOption("autohazard","Runs the wind model for 12 directions (30 degree increments) and outputs maximums.",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","processes (e.g. wind, or climate scenario like windssp1242095q15)","Return Period in years (between 2 and 1000)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs a single wind scenario for a given angle.",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "DOUBLE|STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","return period in years (between 2 and 1000)","resolution, low medium or high","angle of the wind direction in degrees relative to north for the scenario, clockwise, or 'max'"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("man","Provide manning as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("rl","Provide the aerodynamic roughness length (m) as a value or as a geotiff file (instead of the one from the land use or Manning's n)",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("bh","Provide the building height (m) as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("vxbcond","A regional estimate of vx to be used as a boundary condition",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("vybcond","A regional estimate of vx to be used as a boundary condition",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("d_vxbcond","Download a regional estimate of vx to be used as a boundary condition",2,{"DOUBLE", "DOUBLE|STRING"},{"The return period of the speeds","the angle of the wind boundary condition, in degrees relative to north, or 'max'"},false);
    g_parser.AddOption("d_vybcond","Download a regional estimate of vy to be used as a boundary condition",2,{"DOUBLE","DOUBLE|STRING"},{"The return period of the speed","the angle of the wind boundary condition, in degrees relative to north, or 'max'"},false);

    g_parser.AddOption("forecast", "The 10 m wind of an ECMWF forecast as the boundary condition: the run (latest, or 2026_11_23/1) and the hour after it", 2, {"STRING","DOUBLE"}, {"Run (latest or YYYY_MM_DD/1|2)","Hour after the run"}, false);
    g_parser.AddOption("forecastdir", "A local copy of the forecast bucket (wind/, temp/, ensq/) instead of the cloud", 1, {"STRING"}, {"Folder"}, false);
    g_parser.AddOption("dynamic","The steady RANS solver with k-epsilon turbulence (the dynamic mode) instead of the fast solver, for one wind: the boundary condition, -autoscenario or -forecast; slower, more detailed",0,{},{},false);
    g_parser.AddOption("dynamic_grid","With -dynamic: the cells of the elevation per column of the solver (1: the same grid, 2: twice as coarse) and the largest number of iterations",2,{"INT","INT"},{"Cells per column","Iterations"},false);
    g_parser.AddOption("dynamic_gpu","With -dynamic: the GPU (auto: when this program and computer have one, else the CPU; on: an error without it; off)",1,{"STRING"},{"auto|on|off"},false);
    g_parser.AddOption("angle","Angle of the wind boundary condition, in degrees relative to north, or 'max'",1,{"DOUBLE|STRING"},{"angle"},false);
    g_parser.AddOption("mult_man","Provide manning multiplier as a value",1,{"DOUBLE"},{"The value of the manning multiplier"},false);
    g_parser.AddOption("climate","Auto-sets climate change factors from CMIP6 extreme wind projections",1,{"STRING"},{"The climate change scenario, period (between 2020 and 2100), and quantile (q15, q50, q85) as a contiguous string (e.g. ssp2452050q50)"},false);
    g_parser.AddOption("dout","Output file for elevation model",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("bhout","Output file for building height",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("vxyzout","Base output file name for x,y,z velocity. Suffixes like _vx_2m.tif will be added.",1,{"STRING"},{"file_path_base"},false);
    g_parser.AddOption("gout","Base output file name for gust velocity. Suffixes like _gust_2m.tif will be added.",1,{"STRING"},{"file_path_base"},false);
    g_parser.AddOption("pout","Base output file name for dynamic pressure. Suffixes like _p_2m.tif will be added.",1,{"STRING"},{"file_path_base"},false);
    g_parser.AddOption("vtotout","Base output file name for total velocity magnitude. Suffixes like _2m.tif will be added.",1,{"STRING"},{"file_path_base"},false);

    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the flood simulation",0,{},{},false);
    g_parser.AddOption("d_bh","Activates an automatic download of land use information, to be used in the flood simulation",0,{},{},false);

    g_parser.AddOption("forcebhvec", "Force building height data from vector data", 0, {}, {}, false);
    g_parser.AddOption("forcebhgrid", "Force building height data from gridded data", 0, {}, {}, false);

    g_parser.AddOption("sources","Manual landslide initiation areas",1,{"STRING"},{"Url or local geojson/shapefile"},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter values of input data",1,{"STRING"},{"Url or local file location to a geojson, containing polygons or polylines with an attribute \"elevation\" (meters),\"manning\" (surface roughness coefficient), \"inf\" (mm/hour)\", \"coh\" for cohesion (kPa), \"ifa\" for internal friction angle (radians), \"sd\" for soil depth (meter), \"sus\" for sustainability (between 0 and 1 unitless), or rain \"precipitation\" (mm/hour), for all, negative value means ignore"},false);
    g_parser.AddOption("barriers","Input barriers to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"height\", representing the height in meters of the barrier. A height of 10 is used when no attribute is found."},false);


    g_parser.AddOption("sim","Simulate runout",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);

    g_parser.AddOption("n_iters_sweepshadow", "Iterations for the shadow sweeping", 1, {"INT"}, {"default: 6"}, false);
    g_parser.AddOption("ref_wind_height", "Reference height for the input wind field (the height the boundary wind was measured at)", 1, {"FLOAT"}, {"default: 10 for downloaded winds (ERA5-Land, forecasts), 2 for -vxbcond/-vybcond"}, false);
    g_parser.AddOption("bc_ref_roughness", "The roughness length (m) of the surface the boundary wind was measured over; every cell gets the wind for its own roughness (terrain factor of EN 1991-1-4)", 1, {"FLOAT"}, {"default: downloaded boundary conditions: the mean roughness of the land in the area (they are the wind over land); else 0.05 (open land, as weather stations)"}, false);
    g_parser.AddOption("legacy_roughness", "The earlier roughness: Manning x 25 as the roughness length, the log profile of the reference roughness above 2.5 z0", 0, {}, {}, false);
    g_parser.AddOption("no_roof_output", "Do not give the layers inside buildings the wind on the roof (they are 0 then)", 0, {}, {}, false);
    g_parser.AddOption("urban_resolve_dx", "At this cell size (m) or finer every building is an obstacle; coarser, only buildings the grid resolves (3 cells across, compact) are obstacles, the others urban canopy", 1, {"FLOAT"}, {"default: 5"}, false);
    g_parser.AddOption("urban_max_building_area", "A group of building cells larger than this (m2) is not one building but buildings that touch in the grid: urban canopy", 1, {"FLOAT"}, {"default: 25000"}, false);
    g_parser.AddOption("urban_porosity", "Multiplier on the porosity of buildings next to gaps the grid does not resolve (alleys and streets of one or two cells): porosity = (1 - built fraction of the 5 x 5 cells) x how badly the gaps are resolved. 0: all buildings solid", 1, {"FLOAT"}, {"default: 1"}, false);
    g_parser.AddOption("urban_porosity_cells", "The gap width in cells from which the flow through a gap is resolved (buildings next to wider gaps stay solid)", 1, {"FLOAT"}, {"default: 6"}, false);
    g_parser.AddOption("urban_wake", "In towns, where the buildings are in the roughness length already: the blockage of their wakes as a part of the full blockage (1: full, as single buildings)", 1, {"FLOAT"}, {"default: 0.5"}, false);
    g_parser.AddOption("urban_wake_floor", "In towns, where the buildings are in the roughness length already: the lowest shade of the wakes below roof height (0: no limit), rising to no shade at twice the building height", 1, {"FLOAT"}, {"default: 0.5"}, false);
    g_parser.AddOption("urban_plan_fraction", "The built part of fully built-up land for gridded building heights (plan area fraction, 0 to 1); a cell gets this times the share of built-up land use around it", 1, {"FLOAT"}, {"default: 0.35"}, false);
    g_parser.AddOption("n_iters_flow", "Iterations for the potential flow", 1, {"INT"}, {"default: 250"}, false);
    g_parser.AddOption("n_iters_turb", "Iterations for the turbulence propagation", 1, {"INT"}, {"default: 3"}, false);
    g_parser.AddOption("velocity_deficit_coefficient", "Velocity shadowing coefficient (the wakes of the terrain)", 1, {"FLOAT"}, {"default: 0.5"}, false);
    g_parser.AddOption("velocity_deficit_angle_strength", "Critical shadowing angle", 1, {"FLOAT"}, {"default: 1.0"}, false);
    g_parser.AddOption("wake_diffusion_rate", "Wake expension rate", 1, {"FLOAT"}, {"default: 0.1"}, false);
    g_parser.AddOption("alpha_sq", "Vertical weight ratio multiplier", 1, {"FLOAT"}, {"default: 0.1"}, false);
    g_parser.AddOption("layers_z", "Heights of the vertical model layers (comma separated, increasing), e.g. 1,2,3,5,10,20,50,100,500", 1, {"STRING"}, {"comma separated layer heights in meters"}, false);
    g_parser.AddOption("layers_sc", "Horizontal coarsening per layer relative to the layer below, only 1 or 3 (comma separated, same count as layers_z, first must be 1). Default: 1 for layers up to 10 m, 3 above", 1, {"STRING"}, {"comma separated scale factors (1 or 3)"}, false);
    g_parser.AddOption("momentum", "The simplified momentum relaxation after the potential flow: the return flow at cliffs and behind steep slopes. On by default; -n_iters_momentum 0 leaves it out, which is faster", 0, {}, {}, false);
    g_parser.AddOption("n_iters_momentum", "Iterations of the momentum relaxation (0 = off)", 1, {"INT"}, {"default: 50"}, false);
    g_parser.AddOption("rotor_strength", "Strength of building cavity/wake rotors (0 = off, 1 = nominal Roeckle)", 1, {"FLOAT"}, {"default: 0.5"}, false);
    g_parser.AddOption("urban_displacement", "Multiplier on the urban displacement-height effect (0 = off)", 1, {"FLOAT"}, {"default: 1.0"}, false);
    g_parser.AddOption("urban_canopy", "Multiplier on the urban canopy profile below roof height (0 = off)", 1, {"FLOAT"}, {"default: 1.0"}, false);
    g_parser.AddOption("urban_radius", "Neighbourhood radius for building morphology in meters", 1, {"FLOAT"}, {"default: 100"}, false);
    g_parser.AddOption("mg_levels", "Multigrid: total number of grid levels for the potential solver, each extra level 2x coarser (0 or 1 = off)", 1, {"INT"}, {"default: 3"}, false);
    g_parser.AddOption("mg_fine_iters", "Multigrid: max solver iterations on each warm-started level (0 = automatic)", 1, {"INT"}, {"default: 0"}, false);
    g_parser.AddOption("windmills", "Wind turbines as points (geojson/shapefile/url). Attributes: hub_height [m], rotor_radius [m] (or rotor_diameter), ct (thrust coefficient, default 0.8), rated_power [kW], cut_in, cut_out [m/s], name", 1, {"STRING"}, {"Url or local file location of a point layer"}, false);
}


#endif //FWOPTIONS_H
