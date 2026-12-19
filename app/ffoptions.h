#ifndef FFOPTIONS_H
#define FFOPTIONS_H

#include "../common/defines.h"

inline void AddCLOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);
    g_parser.AddOption("sim","Tasks the app to actually run a simulation using the FastFlood method",0,{},{},false);
    g_parser.AddOption("nolu","With -autohazard: no land use download (the default roughness, or -man)",0,{},{},false);
    g_parser.AddOption("noinf","With -autohazard: no infiltration download (the default infiltration, or -inf)",0,{},{},false);
    g_parser.AddOption("noautoriver","With -autohazard: no automatic river boundary conditions (for example with own -bcond)",0,{},{},false);
    g_parser.AddOption("prepareonly","Only prepares the inputs (with -autohazard or -autoforecast no simulation is run), to write and inspect them with -dout, -manout, -luout, -ksatout",0,{},{},false);
    g_parser.AddOption("designstorm","Auto-sets precipitation intensity from a design storm taken from FastFlood's global datasets",2,{"INT","DOUBLE"},{"The return period in years (valid options: 2,5,10,20,40,50,100,200,500,1000)","The duration of the event in hours (valid options: 3,6,12,24,48,72,120,240)"},false);
    g_parser.AddOption("designsnowmelt","Auto-sets snowmelt intensity from a design event taken from FastFlood's global datasets",2,{"INT","DOUBLE"},{"The return period in years (valid options: 2,5,10,20,40,50,100,200,500,1000)","The duration of the event in hours (valid options: 3,6,12,24,48,72,120,240)"},false);
    g_parser.AddOption("designstormscale","Auto-scales precipitation intensity based on the size of the region considered. Use basin-scale for fluvial flood triggers, or default (off) for flash flood",2,{"DOUBLE","DOUBLE"},{"The scale in km length","The duration of the event in days (valid options: 1,3,7 or 14)"},false);
    g_parser.AddOption("climate","Auto-sets climate change factors from FastFlood's global datasets",5,{"STRING","INT","INT","INT","INT"},{"The climate scenario (valid options: ssp124, ssp245, ssp460, ssp585)","the period (between 2020 and 2100)","the quantile (valid options: 15,50,85)","the return period in years, must be >=2 and <= 1000", "Event duration, 1,3 or 7 days"},false);
    g_parser.AddOption("d_dem","Provide an area for which the elevation model is automatically obtained, will also determine the model domain (extent and resolution)",5,{"STRING","STRING","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"The name of the elevation model to download (Examples: cop30 - Copernicus 30m (20m/40m/...) | NHA - Netherlands National height model (5m) | usned - US national elevation map (10m)","Resolution, which will define model gridcell resolution, availabilit depends on dataset, 2.5m/5m/10m/20m/40m/80m/160m/300m/600m/1.2km","Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry"},false);
    g_parser.AddOption("d_demfillnational","For the current DEM, checks which national DEM's might supplement and be blended in, and does so automatically",0,{},{},false);
    g_parser.AddOption("burncoast","Adjust DEM by masking ocean areas using global land polygons",0,{},{},false);
    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the flood simulation",0,{},{},false);
    g_parser.AddOption("d_inf","Activates an automatic download of infiltration information, to be used in the flood simulation",0,{},{},false);
    g_parser.AddOption("channel","Activate 1D-2D coupled channel flow simulation.",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"Scaling for exponential channel width law","Exponent for exponential channel width law","Scaling for exponential channel depth law","Exponent for exponential channel depth law","Minimum cross-section area for channel to be included as channel cell"},false);
    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);
    g_parser.AddOption("use_key_cache","Use cached API access token",0,{},{"The API Access token to be used in verification of data access or local simulation is taken from local cache"},false);
    g_parser.AddOption("token","API data access token, usually automatically the same as the key",1,{"STRING"},{"The API Access token to be used in data access, usually not required as it can be the same as your key"},false);
    g_parser.AddOption("climout","Downloads and writes to a csv table, climate change trends in extreme precipitation from FastFlood's global datasets",5,{"STRING"},{"Location of the csv file to write to"},false);
    g_parser.AddOption("idfout","Downloads and writes to a csv table, extrem precipitation IDF curves, from FastFlood's global datasets",5,{"STRING"},{"Location of the csv file to write to"},false);
    g_parser.AddOption("autohazard","Automatic setup of a model, with all best practices applied, if other options are specified, they overwrite the auto-settings",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING","INT","STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry", "Scenario (flashflood, fluvialflood, dambreak,coastal,climate or any combination of these in a contiguous string)", "Return period (>= 2 and <= 1000 years","resolution, low medium or high"},false);
    g_parser.AddOption("autoforecast","Automatic setup of a model, with all best practices applied, if other options are specified, they overwrite the auto-settings",9,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING","STRING","INT","INT","STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry", "Scenario (flashflood, fluvialflood, dambreak,coastal,climate or any combination of these in a contiguous string)", "date to use, or \"latest\"", "what start time relative to forecast data, in hours", "Duration of the rain event ","resolution, low medium,high or veryhigh, or one of the resolutions out of 2.5m/5m/10m/20m/40m/80m/160m/300m/600m/1.2km"},false);
    g_parser.AddOption("autoriver","Automatic setup of river discharge boundary conditions",1,{"INT"},{"Return period (>= 2 and <= 1000 years"},false);
    g_parser.AddOption("flatcor","Flat terrain correction",0,{},{},false);
    g_parser.AddOption("verbose","Print all debugging info",0,{},{},false);
    g_parser.AddOption("noautorefine","Automated refinement not activated, the model does not run the core processes of hydrology and routing at lower resolution while maintains the full resolution output",0,{},{},false);
    g_parser.AddOption("nochandxcor","The model should not correct automatically for the interplay between channel 1D-2D coupling and cellsize",0,{},{},false);
    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("protectionlevels","Use global protectionleveldata for the urban drainage and flood protection estimation",1,{"INT"},{"protection level in years (should be above 2)"},false);
    g_parser.AddOption("d_protectionlevels","Use global protectionleveldata for the urban drainage and flood protection estimation",0,{},{},false);
    g_parser.AddOption("fplout","Write the flood protection levels used in the simulation (return period in years, FLOPROS based with -d_protectionlevels) to a geotiff file",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("autodem","Automatic setup of an elevation model, with all best practices applied, if other options are specified, they overwrite the auto-settings",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","resolution, low medium or high"},false);
    g_parser.AddOption("nogem15","Disable blending the GEM15 elevation layer during national DEM blending",0,{},{},false);

    g_parser.AddOption("rainregion","Specify a specific rainfall value for a certain rectangular subdomain",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry", "rain intensity (mm/h)"},false);
    //g_parser.AddOption("bcondwhmap","Add a boundary condition water height map",0,{},{},false);
    g_parser.AddOption("autoprocessgridfeed","Automatically determin distance to major rivers/coast/dams in order to run lower resolution larger domain simulations to cover the sources for flood water in those processes",0,{},{},false);
    g_parser.AddOption("chandeprextr","For the channel output, correct for large depressions like polders by extruding it so its flow patterns can be resolved",0,{},{},false);

    g_parser.AddOption("noautobcond","Disable the automatic boundary conditions during the auto-hazard or auto-forecast process",0,{},{},false);
    g_parser.AddOption("bcondgrid","River boundary condition input grids for discharge and drainage area (used instead of downloaded data)",2,{"STRING","STRING"},{"The location of the discharge geotiff file (m3/s)","The location of the drainage area geotiff file (km2 or m2)"},false);
    g_parser.AddOption("cal","Flag indicating a calibration should be run",0,{},{},false);
    g_parser.AddOption("cal_method","Flag indicating calibration method, either 'brute' (default) 'simplex', 'bgfs' or 'gradient'",1,{"STRING"},{"calibration method, either 'brute' (default) 'simplex', 'bgfs' or 'gradient'"},false);
    g_parser.AddOption("cal_man","Calibration active for Mannings surface roughness (active by default)",3,{"INT","DOUBLE","DOUBLE"},{"Number of variations (minimum 1, default = 6)","Beginning multiplier (Default = 0.5)","Ending multiplier (default = 1.5)"},false);
    g_parser.AddOption("cal_inf","Calibration active for infiltration rates (active by default) ",3,{"INT","DOUBLE","DOUBLE"},{"Number of variations (minimum 1, default = 6)","Beginning multiplier (Default = 0.5)","Ending multiplier (default = 1.5)"},false);
    g_parser.AddOption("cal_chan","Calibration active for channel depth (not active by default) ",3,{"INT","DOUBLE","DOUBLE"},{"Number of variations (minimum 1, default = 6)","Beginning multiplier (Default = 0.5)","Ending multiplier (default = 1.5)"},false);
    g_parser.AddOption("cal_conc","Calibration active for concentration speeds (not active by default) ",3,{"INT","DOUBLE","DOUBLE"},{"Number of variations (minimum 1, default = 6)","Beginning multiplier (Default = 0.5)","Ending multiplier (default = 1.5)"},false);
    g_parser.AddOption("obs_flood","Calibration data for flood extent, should be a binary flood map or shapefile ",1,{"STRING"},{"location of raster or vector file with observed flood extent"},false);
    g_parser.AddOption("obs_q","Calibration data for peak discharge",1,{"STRING"},{"Location of vector file with points, with attribute qpeak in cubic meters per second"},false);
    g_parser.AddOption("obs_wh","Calibration data for peak water depth",1,{"STRING"},{"Location of vector file with points, with attribute whpeak in meters"},false);
    g_parser.AddOption("d_obs_flood","Auto-download calibration data for flood extent, a 10-year return period binary flood map only for larger streams, rivers and coastlines, not flash floods",1,{"INT"},{"Return period to be extracted from the satellite based flood extent observations, default is 10 years"},false);
    g_parser.AddOption("d_obs_q","Auto-download observation data for peak discharge",1,{"INT"},{"Return period for which the discharge value is estimated based on merged observations and re-analysis. Should be years between 2 and 100"},false);
    g_parser.AddOption("obs_flood_wh","Minimum water height to be considered flooding, default is 0.25 meters",1,{"DOUBLE"},{"Water height threshold to be considered flooding (m)"},false);
    g_parser.AddOption("customurl","Custom url template to use when fetching data",1,{"STRING"},{"the url template"},false);
    g_parser.AddOption("d_sm","Auto-download soil moisture estimate",1,{"DOUBLE"},{"Quantile of the sm distribution to pick throughout the year. Typical for flood events is around 0.9"},false);

    g_parser.AddOption("d_cal","Get automated calibration for Mannings surface roughness (active by default)",0,{},{},false);

    g_parser.AddOption("refine","Run the refinement model",1,{"STRING","STRING"},{"High-resolution elevation model, location of a geotiff file","Low resolution water height, location of a geotiff file, or <whout> to indicate the output from the simulation must be used directly"},false);

    g_parser.AddOption("dynamic","Activates dynamic simulation, and allows the selection of timestep, duration and number of output moments.",3,{"DOUBLE","DOUBLE","DOUBLE"},{"The total time in hours to run the model","The number of outputs to generate (e.g. 30)","The refinement threshold, which enables a quicker switch to higher detail when higher than 1 (default =1)"},false);
#if FF_CLI_GPU
    g_parser.AddOption("gpu","Runs the dynamic model on the GPU (OpenGL 4.3 compute shaders), prints the GPUs that are available",0,{},{},false);
    g_parser.AddOption("gpudevice","Runs the dynamic model on this GPU (the number from -gpulist)",1,{"INT"},{"GPU number"},false);
    g_parser.AddOption("gpulist","Prints the GPUs of this computer (name, brand, memory, capabilities) and stops",0,{},{},false);
    g_parser.AddOption("gpuuniform","On the GPU, the subgrid cells of -gpusubgrid everywhere (no finer tiles along streams, in towns and at walls)",0,{},{},false);
    g_parser.AddOption("gpusubgrid","On the GPU, the subgrid solver with cells of N x N cells of the elevation model, the base size where little happens (default 0: automatic, about 60 m cells; 2 to 128, 64 and 128 only for very large areas; 1 off); tiles get finer along streams, in towns and at walls (see -gpuuniform); depths and velocities are given at the full resolution",1,{"INT"},{"N"},false);
    g_parser.AddOption("gpults","On the GPU, uses local timestepping as the CPU solver (every cell its own timestep)",0,{},{},false);
    g_parser.AddOption("gpuexact","On the GPU, computes the terms that the CPU computes in double precision also in double precision",0,{},{},false);
#endif
    g_parser.AddOption("dyn_nocache","Disables super-cell caching, whereby regions with only minimal temporal changes in flow state are approximated in time linearly temporarily.",0,{},{},false);
    g_parser.AddOption("dyn_nosdt","Disables spatially dynamic (varying) timesteps.",0,{},{},false);
    g_parser.AddOption("dynlimitedmomentum","Uses the local inertial approximation (no advection of momentum, as in LISFLOOD-FP) for the momentum of cached supercells, instead of the full shallow water fluxes. Off by default.",0,{},{},false);
    g_parser.AddOption("dyncachingsens","Sensitivity of the supercell caching in the dynamic model: scales all caching tolerances. 1.0 is the default, 2.0 caches twice as easily, 0.5 is twice as strict.",1,{"DOUBLE"},{"Sensitivity (default 1.0)"},false);
    g_parser.AddOption("dynkinematicrunoff","Uses the kinematic wave velocity (Manning with the water surface slope) for flow thinner than this fraction of the cell size, in the dynamic model. Off by default.",1,{"DOUBLE"},{"Fraction of the cell size, for example 0.002"},false);
    g_parser.AddOption("dyndepthrefine","Refines the grid of the dynamic model on water depth alone, also for deep water with a smooth surface, which otherwise stays at a coarser level.",0,{},{},false);
    g_parser.AddOption("dt","Timestep to use (sub-step iterations are automatic)",1,{"DOUBLE"},{"The value of the timestep"},false);
    g_parser.AddOption("dtmin","Timestep to use at least (sub-step iterations can not go lower)",1,{"DOUBLE"},{"The value of the minimum timestep"},false);
    g_parser.AddOption("baseflow","Baseflow, an initial state of river flow is calculated based on the input that this baseflow value is observed at the outlet of the region",1,{"DOUBLE"},{"The baseflow at the region outlet (m3/s)"},false);
    g_parser.AddOption("d_baseflow","Baseflow, an initial state of river flow is calculated based on the input that this baseflow value is observed at the outlet of the region",0,{},{},false);

    g_parser.AddOption("forecast","Loads a weather forecast as rainfall input data, or a discharge forecast in case of automated river discharge boundary condition",3,{"STRING","INT","INT","INT","INT"},{"The forecast moment: DD-MM-YYYY, or 'latest' to use the latest available","The forecast data stream, where 6 is the morning forecast datastream and 18 is the afternoon forecast stream (or '-1' for the latest)","the ensemble member (only 0 available at the moment)", "the time to start the simulation (relative to start of forecast, in hours)","the duration in hours"},false);
    g_parser.AddOption("forecast_q","Loads a discharge forecast for the automated river setup",3,{"STRING","INT","INT"},{"The forecast moment: DD-MM-YYYY","The ensemble member (only 0 available at the moment)","THe time relative to start of forecast in hours"},false);
    g_parser.AddOption("maxlrres","Maximum grid size (width or height) to be used in the low resolution map for automatic refinement, default is 1300",1,{"INT"},{"maximum width or height for the low-resolution processing,default is 1500"},false);

    g_parser.AddOption("cores","The number of CPU cores to use when running the model, note that the fastflood method scales well up to 4 cores",1,{"INT"},{"Core count"},false);

    g_parser.AddOption("difc","Diffusivity Coefficient, determines the diffusion of discharge waves in a long river system, uses exponential decay to mimic the height-spread relationship in the physics, default value of 0.1",1,{"DOUBLE"},{"diffusivity coefficient (default = 0.001)"},false);
    g_parser.AddOption("delta","Small value increment used in terrain hydrocorrection and flow network calculation",1,{"DOUBLE"},{"The delta value (default = 0.001)"},false);
    g_parser.AddOption("ddepr","Account for depression (do not hydrocorrect, combine with the dfhydro command to pre-correct the data)",0,{},{},false);
    g_parser.AddOption("quality","Quality level of the simulation",1,{"DOUBLE"},{"Low: 1, Medium: 4, High: 7, VeryHigh: 11"},false);

    g_parser.AddOption("dfhydro","Carry out a hydrocorrection filter on the input elevation data",1,{},{},false);
    g_parser.AddOption("dfhydrocut","Carry out a hydrocorrection filter on the input elevation data",1,{},{},false);
#if FF_HAS_OPENCV
    g_parser.AddOption("dfnoise","Noise correction filter (bilateral filter)",3,{"DOUBLE","DOUBLE","DOUBLE"},{"The radius of the filter in pixels (Default=10)","Spatial strength (default = 5)","General strength (default =1)"},false);
#endif
    g_parser.AddOption("dfdtm","Terrain model filter, attempts removal of vegetation and buildings",2,{"DOUBLE","DOUBLE"},{"Sensitivity multiplier (default = 1.0)","Iterations (default = 200)"},false);
    g_parser.AddOption("dfriver","Terrain filter to remove bridges in large rivers from dsm data",0,{},{},false);

    g_parser.AddOption("timeslice","For the time-implicit model, the flood map normally represents the peak during the event. Use this option to get a map for a certain moment relative to the start of the event",1,{"DOUBLE"},{"Time in seconds"},false);
    g_parser.AddOption("windvx","Provide wind speed (x-direction) as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("winduy","Provide wind speed (y-direction) as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("demfill","Provide an elevation model as a geotiff file to be seamlessly blended into the automatic DEM",1,{"STRING"},{"The location of the geotiff file to load and blend into the elevation model"},false);
    g_parser.AddOption("rain","Provide rainfall as a value or as a geotiff file/cvs file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("rain_dt","If a rainfall timeseries is provided, overwrite (if any) time interval between the rainfall datasets",1,{"DOUBLE"},{"Rainfall data time interval (in hours)"},false);
    g_parser.AddOption("man","Provide manning as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("man_chan","Provide channel manning coefficient",1,{"DOUBLE"},{"The value for the channel manning, default is 0.02"},false);
    g_parser.AddOption("man_cscprof","Manning multiplier in the cross-section (channel and floodplain) conveyance of the rapid model (default 1.0; 2.0 before the reach slope), to align the rapid model with the dynamic model",1,{"DOUBLE"},{"The multiplier (default 1.0)"},false);
    g_parser.AddOption("fpl_chan","Strength of the flood protection level in the river channel size (0 - 1, default 0.6, about 4 x the conveyance at protection level 100; 1 = about 11 x, 0 = no effect)",1,{"DOUBLE"},{"The strength (default 0.3)"},false);
    g_parser.AddOption("inf","Provide infiltration as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("sm","Provide soil moisture as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("raf","Rainfall analysis fraction, between 0 and 1, default 0.85",1,{"DOUBLE"},{"Rainfall analysis fraction"},false);
    g_parser.AddOption("p24h","Use FastFloods blended high resolution hourly national precipitation forecasts",0,{},{},false);
    g_parser.AddOption("osmchanshape","Use open street map data to guide stream routes in urban areas.",0,{},{},false);

    g_parser.AddOption("mult_man","Provide manning multiplier as a value",1,{"DOUBLE"},{"The value of the manning multiplier"},false);
    g_parser.AddOption("mult_inf","Provide soil moisture fmultiplier as a value",1,{"DOUBLE"},{"The value of the infiltration multiplier"},false);
    g_parser.AddOption("mult_sm","Provide infiltration multiplier as a value",1,{"DOUBLE"},{"The value of the infiltration multiplier"},false);
    g_parser.AddOption("sm_offset","Added to the relative soil moisture after -mult_sm (default 0.00, higher means less infiltration, 0 for no effect)",1,{"DOUBLE"},{"The offset (fraction)"},false);
    g_parser.AddOption("mult_rain","Provide rainfall multiplier as a value",1,{"DOUBLE"},{"The value of the rainfall multiplier"},false);
    g_parser.AddOption("mult_chan","Provide channel dimension multiplier as a value or as a geotiff file",1,{"DOUBLE|STRING"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("mult_qbcond","Provide discharge boundary condition multiplier as a value",1,{"DOUBLE"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("mult_runoff","Provide runoff multiplier as a value",1,{"DOUBLE"},{"The value or location of the geotiff file to load"},false);
    g_parser.AddOption("mult_fpl","Provide flood protection level multiplier as a value",1,{"DOUBLE"},{"The value for the multiplier"},false);

    g_parser.AddOption("qout_dyn","Provide an output filename for Discharge timeseries (cubic meter per second)",1,{"STRING"},{"Output file location"},false);

    g_parser.AddOption("nochanwh","Indicate the channel water height should not be part of the output map (default = false, so channel water is included)",0,{},{},false);
    g_parser.AddOption("nowcheck","Indicate insignificant rainfall should not be simulated, simulations with all rainfall/q sources below 1-e6, and no refinement are skipped (default = true)",0,{},{},false);

    g_parser.AddOption("backwater","Backwater in the static model: water levels controlled from downstream (confluences with larger rivers, the sea), spread into the connected floodplain. 2 = standard step method on cross sections of the elevation model (default), 1 = simple (friction slope from the normal state, wide channel), 0 = off",1,{"DOUBLE"},{"2, 1 or 0"},false);
    g_parser.AddOption("predist","Initial water distribution of the static model: 3 = the blend (default): the river levels of 2 close to the rivers, the cascade of all flow further away (fading over about 200 m), so a level where it matters and a gradual fringe elsewhere; 2 = the rivers (see -predist_da) get a water level from cross sections perpendicular to the river, spread over the connected terrain below it (highest level wins, falling with the river slope downstream; independent of the grid orientation), the cascade for the other flow; 1 = the cascaded cross sections for all flow (former)",1,{"DOUBLE"},{"3, 2 or 1"},false);
    g_parser.AddOption("predist_qmin","Discharge (m3/s) from which -predist 2 treats the flow as a river with a water level (default 1)",1,{"DOUBLE"},{"Discharge in m3/s"},false);
    g_parser.AddOption("flowlen","Pre-distribution volumes with the true river length per cell: the four-direction routing passes a river at an angle to the grid through a staircase of cells (up to sqrt(2) times more cells at 45 degrees), the volume per cell is scaled with the mean direction of the river. 1 = on (default), 0 = off",1,{"DOUBLE"},{"1 or 0"},false);
    g_parser.AddOption("flatres","Flats of the routing elevation (filled depressions, hydro-flattened water, flat floors): 1 = drain along the middle of the flat, towards lower and away from higher terrain (Garbrecht-Martz, default), 0 = only towards the outlet (former)",1,{"DOUBLE"},{"1 or 0"},false);
    g_parser.AddOption("riversplit","River splits (side channels around islands, distributaries) inside the permanent water of the bathymetry estimate (OpenStreetMap water areas or SWOT river widths): a fraction of a main river (>= 500 km2) is routed into a branch of that water that cannot be seen from the main river in a straight line through the water and that the routing does not use. 1 = on (default), 0 = off",1,{"DOUBLE"},{"1 or 0"},false);
    g_parser.AddOption("splitout","Write the river splits (-riversplit) as lines (geojson): the forced path from the main river into the branch, with the fraction, the widths, the drainage area and the point where the branch water returns or leaves",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("backwater_maxraise","Largest raise of a river level by the backwater (m, default 10)",1,{"DOUBLE"},{"Raise in meters"},false);
    g_parser.AddOption("backwater_drawdown","With -backwater 2: also lower river levels below normal depth (drawdown towards a lower downstream level; 1 = on, default 0)",1,{"DOUBLE"},{"1 = on, 0 = off"},false);
    g_parser.AddOption("backwater_lateral","Largest distance (m) over which a raised backwater level spreads into the floodplain (default 2000)",1,{"DOUBLE"},{"Distance in meters"},false);
    g_parser.AddOption("backwater_qmin","Smallest discharge (m3/s) of the river network on which the backwater levels propagate (default 1)",1,{"DOUBLE"},{"Discharge in m3/s"},false);
    g_parser.AddOption("reachslope","Reach slope of the static cross-section conveyance: 0 = former (drop of the routing elevation over 10 river widths, at most 2 km), 1 = from 1 m3/s a least squares fit on the water surface heights over an adaptive reach (at least a 2 m drop, at most 20 km), 2 = the same from 50 m3/s, the main rivers (default)",1,{"DOUBLE"},{"The method (0, 1 or 2)"},false);
    g_parser.AddOption("reachslope_q","Discharge (m3/s) from which the fitted reach slope is used (overrides -reachslope)",1,{"DOUBLE"},{"The discharge (m3/s)"},false);
    g_parser.AddOption("slopeout","Write the slope used in the cross-section conveyance of the static FastFlood model (m/m: the reach slope along the flow path where valid, otherwise the local estimate; minimum 1e-5)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("whout","Provide an output filename for Maximum Water Height (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("dout","Provide an output filename for Elevation (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("dlrout","Provide an output filename for low resolution internal Elevation (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("dchout","Provide an output filename for channelized Elevation (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("manout","Provide an output filename for Mannings coefficient",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("luout","Write the lu class file to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("soilclayout","Write the soil clay (fraction of fine earth) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("soilsiltout","Write the soil silt (fraction of fine earth) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("soilsandout","Write the soil sand (fraction of fine earth) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("soilorganicout","Write the soil organic (mass fraction) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("soilgravelout","Write the gravel sand (volumetric fraction) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("ksatout","Write the infiltration map (saturated hydraulic conducitivty, mm/hour) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("ksattopout","Write the infiltration map for the top layer influenced by vegetation (saturated hydraulic conducitivty, mm/hour) to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("thetasout","Write the porosity map (relative, 0-1)to a geotiff file",1,{"STRING"},{"The location of the geotiff file to write"},false);
    g_parser.AddOption("qout","Provide an output filename for Peak Discharge (cubic meter per second)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("chwout","Provide an output filename for the channel width (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("chhout","Provide an output filename for the channel depth (meter)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("vout","Provide an output filename for peak velocity (meter per second)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("drainageareaout","Provide an output filename for drainage area (km2)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("relmindabcond","Relative minimum drainage area to include an automatically downloaded fluvial boundary condition. Set to 0 to include all (default is 0.25)",1,{"DOUBLE"},{"relative threshold, 0.0 means include all boundary conditions, 1.0 means only include those with at least a drainage area equal or higher than the model domain"},false);
    g_parser.AddOption("precalib","",0,{},{},false);

    g_parser.AddOption("nofillgaps","",0,{},{},false);
    g_parser.AddOption("fillgaps","",1,{"INT"},{"Maximum pixel size of the gap to be filled, typical option is 10 "},false);
    g_parser.AddOption("rainout","Provide an output filename for the time-averaged precipitation map (mm/h): the rain alone, without the discharge boundary conditions (those are written with -bcondout)",1,{"STRING"},{"Output file location"},false);

    g_parser.AddOption("clout","Provid an output filename for catchment length map (meters), only valid in fastflood rapid simulation",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("cbout","Provide an output filename for catchment shape parameter map b (-), only valid in fastflood rapid simulation",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("ssout","Provide an output filename for fractional steady state factor (-), only valid in fastflood rapid simulation",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("vupout","Provide an output filename for average upstream velocity (meter per second), only valid in fastflood rapid simulation",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("floodobsout","Provide an output filename for the observational flood map, 1 for flood and 0 for no flood",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("calrepout","Provide an output filename for the calibration report output file, a csv table",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("vxout","Provide an output filename for peak velocity components (meter per second)",1,{"STRING"},{"Output file locations for x and y components"},false);
    g_parser.AddOption("vyout","Provide an output filename for peak velocity components (meter per second)",1,{"STRING"},{"Output file locations for x and y components"},false);

    g_parser.AddOption("vxyout","Provide an output filename for peak velocity components (meter per second)",2,{"STRING","STRING"},{"Output file locations for x and y components"},false);
    g_parser.AddOption("hydrograph","Provide an output filename for the hydrograph timeseries (cubic meter per second)",1,{"STRING"},{"Output file locations for timeseries, csv file"},false);
    g_parser.AddOption("hydrograph_p","Provide an point location and output filename for the hydrograph timeseries (cubic meter per second)",3,{"DOUBLE","DOUBLE","STRING"},{"Latitude location for hydrograph","longitude location for hydrograph","Output file locations for timeseries, csv file"},false,true);

    //g_parser.AddOption("durout","Provide an output filename for Peak Discharge (cubic meter per second)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("atout","Provide an output filename for flood arrival time (hour)",1,{"STRING"},{"Output file location"},false);
    //g_parser.AddOption("daout","Provide an output filename for Peak Discharge (cubic meter per second)",1,{"STRING"},{"Output file location"},false);
    //g_parser.AddOption("lddout","Provide an output filename for Peak Discharge (cubic meter per second)",1,{"STRING"},{"Output file location"},false);

    g_parser.AddOption("whinitial","Initial water height to be added for every location (Only in combination with dynamic)",1,{"DOUBLE"},{"Initial water height (m)"},false);
    g_parser.AddOption("wave","Use inland wave decay estimation (in alpha)",2,{"DOUBLE","DOUBLE"},{"The wave height aspect to add to the coastal boundary condition (m)","The frequency of the waves in (1/s), should be around 0.05-0.2 for wind driven coastal waves, and closer to 0.01 - 0.0001 for tsunami or tidal waves respectively"},false);
    g_parser.AddOption("ocean","Use an ocean boundary condition",1,{"DOUBLE"},{"The ocean boundary condition height (m)"},false);
    g_parser.AddOption("d_wave","Waves raised by the wind at the coast, estimated automatically: the wind of the return period of the storm (of -d_ocean, else of -autohazard; the 12 directions it can come from), over the fetch and depth of the sea from the global bathymetry (ETOPO 2022). The waves break on the depth where they enter the model, decay over the land and raise the sea (wave setup). -wave replaces them",0,{},{},false);
    g_parser.AddOption("wavewind","The wind speed over the sea for the waves (m/s at 10 m), instead of the downloaded wind of the return period; with -wavefetch nothing is downloaded",1,{"DOUBLE"},{"Wind speed (m/s)"},false);
    g_parser.AddOption("wavedir","The direction the wind of the waves comes from (degrees from north, clockwise), instead of the direction with the highest waves",1,{"DOUBLE"},{"Direction (degrees)"},false);
    g_parser.AddOption("wavefetch","The fetch of the waves: the distance over open sea the wind blows over (km), instead of the fetch measured on the bathymetry",1,{"DOUBLE"},{"Fetch (km)"},false);
    g_parser.AddOption("wavedepth","The mean depth of the sea over the fetch (m), instead of the depth of the bathymetry",1,{"DOUBLE"},{"Depth (m)"},false);
    g_parser.AddOption("bathyurl","Another copy of the global bathymetry (ETOPO 2022 15 arc second tiles) for the waves: an address with {NW} for the north-west corner of a tile (N45E000), or a folder with the tiles",1,{"STRING"},{"url template or folder"},false);
    g_parser.AddOption("d_ocean","Auto download an ocean boundary condition",1,{"INT"},{"The return period in years, must be >=2 and <= 1000"},false);
    g_parser.AddOption("dur","Event duration in hours",1,{"DOUBLE"},{"Duration in hours"},false);
    g_parser.AddOption("designdatadur","Event duration in hours",1,{"DOUBLE"},{"Duration in hours"},false);
    g_parser.AddOption("shape","Event shape (0 = flat, 1 = triangular, 2 = quadratic, etc..)",1,{"DOUBLE"},{"Shape parameter"},false);

    g_parser.AddOption("qin","Input discharge boundary condition",3,{"DOUBLE","DOUBLE","DOUBLE"},{"Latitude location for boundary condition","longitude location for boundary condition","Discharge (m3/s)"},false,true);
    g_parser.AddOption("dain","Input drainage area condition",3,{"DOUBLE","DOUBLE","DOUBLE"},{"Drainage Area (km2)","Latitude location for boundary condition","longitude location for boundary condition"},false,true);



    g_parser.AddOption("dyn_noopenmp","Avoid the usage of OpenMP and use a custom threadpool/multithreading implementation",0,{},{},false);
    g_parser.AddOption("dyn_noflow","Indicates no flow should be calculated, and the dynamic model only does hydrology and 1D flow",0,{},{},false);

    //json input
    g_parser.AddOption("channelout","Output channel shapes",1,{"STRING"},{"output file location for a geojson file to write to"},false);
    g_parser.AddOption("bcondout","Outputs the boundary conditions (normally present or automated boundary conditions) used in the simulation",1,{"STRING"},{"output file location for a geojson file to write to"},false);
    g_parser.AddOption("globalrivertestout","Global river data used for automated river boundary conditions, in addition to our search-and-match algorithms based on elevation data and stream orders.",1,{"STRING"},{"output file location for a geojson file to write to"},false);


    g_parser.AddOption("exposure", "output exposure calculation file ",1,{"STRING"},{"file name for a vector file to write the exposure data to "},false);

    g_parser.AddOption("d_culverts","Input stormwater drainage to be added",0,{},{},false);
    g_parser.AddOption("d_swd","Input stormwater drainage to be added",0,{},{},false);
    g_parser.AddOption("d_reservoir","Input reservoirs to be added",0,{},{},false);
    //g_parser.AddOption("d_watermanagement","Input water management objects to be added",0,{},{},false);
    g_parser.AddOption("culverts","Input stormwater drainage to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"inflow_ratio\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("swd","Input stormwater drainage to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incapacity\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("reservoirs","Input reservoirs to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3) and \"incap\" (m3/s) for the inlet capacity per square meters length."},false);
    //g_parser.AddOption("watermanagement","Input water management objects to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incap\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("culvertsout","Output stormwater drainage to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incapacity\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("swdout","Output stormwater drainage to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incapacity\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("reservoirout","Output reservoirs to be added",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incapacity\" (m3/s) for the inlet capacity per square meters length."},false);
    //g_parser.AddOption("watermanagementout","Output the used water management objects",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"capacity\" (m3/s) and \"incapacity\" (m3/s) for the inlet capacity per square meters length."},false);
    g_parser.AddOption("swdcaprasterout","Output stormwater drainage rasterized capacity to be added",1,{"STRING"},{"local file location."},false);
    g_parser.AddOption("smout","Output sm data",1,{"STRING"},{"Output file location"},false);

    g_parser.AddOption("osmout","Output osm data",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("osmwaterburn","Burn osm water polygons into the elevation data",1,{"DOUBLE"},{"Depth to subtract in meters (positive means it will lower elevation)"},false);
    g_parser.AddOption("osmbathfilter","Smoother bathymetry elevation data in the elevation data",1,{"DOUBLE"},{"window size in meters"},false);
    g_parser.AddOption("nourban","With -autohazard: no automatic urban detail (culverts, storm drains, stream routes from OpenStreetMap)",0,{},{},false);
    g_parser.AddOption("keepdetail","Keep the detailed urban data (culverts, storm drains, OpenStreetMap water and streams) also for coarse resolutions and large areas, where they are left out by default",0,{},{},false);
    g_parser.AddOption("nobathest","No bathymetry estimate of the permanent water (rivers wider than a few cells, from the water body polygons, the distance to the bank, the river width and SWOT reach data); by default the estimated bed is cut into the elevation model",0,{},{},false);
    g_parser.AddOption("bath_full","The bathymetry estimate on the full grid also for large grids (by default grids of more than 8 million cells are estimated on a 2 or 3 times coarser grid and interpolated back)",0,{},{},false);
    g_parser.AddOption("bath_surf","Largest part of the bankfull depth cut below the water surface of the elevation model by the bathymetry estimate (0.05 - 1, default 1.0)",1,{"DOUBLE"},{"The part (default 1.0)"},false);
    g_parser.AddOption("mult_bath","Multiplier of the estimated bathymetry depth",1,{"DOUBLE"},{"The value of the depth multiplier (default 1)"},false);
    g_parser.AddOption("predist_da","Water levels of the pre-distribution (-predist 2) only for streams and rivers draining at least this area, or on a mapped waterway (OpenStreetMap river or canal, permanent water); the flow over streets and fields keeps the cascade. Also the spreading of streams below 100 km2 stays closer to them; 0 = by discharge only (-predist_qmin)",1,{"DOUBLE"},{"Drainage area in km2 (default 10)"},false);
    g_parser.AddOption("slopemin_da","Large rivers (at least this drainage area) get the slope of the valley floor over 5 - 20 km, at least 0.0035 A^-0.35 (A in km2), instead of the slope of the water surface in the elevation data (still water over reservoirs and flattened lidar rivers gives far too deep water); 0 = off",1,{"DOUBLE"},{"Drainage area in km2 (default 1000)"},false);
    g_parser.AddOption("inflowsnap","Rivers entering the domain with at least this drainage area get their inflow on the centre line of the estimated river bed (the OpenStreetMap river) nearest to where they cross the edge, instead of the lowest cell nearby; 0 = off",1,{"DOUBLE"},{"Drainage area in km2 (default 1000)"},false);
    g_parser.AddOption("reachout","Write the river lines used for the bathymetry and the routing (geojson or shapefile): the OpenStreetMap river pieces (about 1.5 km, the lines also burned into the routing) and the SWOT reaches, with the drainage area, expected and SWOT width, match, final width, depth factor, shape, bankfull depth, burn depth, and whether a band was cut or the river is mapped as an area or a duplicate",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("bathout","Write the estimated bathymetry depth (meters below the original elevation)",1,{"STRING"},{"File name of the output raster"},false);
    g_parser.AddOption("bath","Bathymetry estimation for missing value cells based on coastal gradient and max distance",2,{"DOUBLE","DOUBLE"},{"Typical gradient for coastline (default = 0.15)","Maximum distance to extend along existing terrain data in meters (default = 300)"},false,false,{"0.15","300"});

    g_parser.AddOption("barriers","Input barriers or walls to be added",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polylines/polygons with an attribute \"height\" representing the barrier height in meters. A default height of 10.0 m is used when no attribute is found."},false);
    g_parser.AddOption("channels","Channel shapes used as strongly imposed hints (with condition that no infinite loops are created). Guide the channels to lower areas using the shapes, may optionally contain attribute \"width\" in meters, \"depth\" in meters, \"manning\" and \"angle\" the angle of the side wall between 0 and 90 degree (default 90). For all, negative value means ignore.",1,{"STRING"},{"Url or local file location to a geojson, containing polylines with an attribute \"height\", representing the height in meters of the barrier. A height of 10 is used when no attribute is found."},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter values of input data",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polygons or polylines with attributes: \"elev\"/\"elevation\" (meters), \"elev_add\"/\"elevation_add\" (additive meters), \"bh\"/\"buildingheight\" (building height in meters added to DEM obstacles), \"bh_add\"/\"buildingheight_add\" (additive building height in meters), \"ch\"/\"canopyheight\" (vegetation canopy height in meters, alters Manning roughness), \"ch_add\"/\"canopyheight_add\" (additive canopy height in meters), \"man\"/\"manning\" (surface roughness coefficient, unitless), \"man_add\"/\"manning_add\" (additive roughness), \"ksat\"/\"inf\" (soil infiltration capacity in mm/hour), \"ksat_add\"/\"inf_add\" (additive infiltration in mm/hour), \"rain\"/\"precipitation\" (rainfall intensity in mm/hour), \"rain_add\"/\"precipitation_add\" (additive rainfall in mm/hour). For all, negative value means ignore."},false);
    g_parser.AddOption("bcond","Points with boundary condition data",1,{"STRING"},{"Url or local file location to a geojson, containing polygons or polylines with an attribute \"discharge\" (m3/s) and \"area\" (drainage area in km2) and \"block_region\" between 0 and 1 to indicate wether or not to auto-block the surroungind incoming boundary conditions (default 1 if not detected)"},false);

    g_parser.AddOption("swd_eff","Set a global effectivity ratio for the storm water drainage systems",1,{"DOUBLE"},{"Ratio between 0 (completely ineffective) and 1 (fully effective), is used to multiply all storm water drainage system capacities"},false);
    g_parser.AddOption("swd_set","Override all storm water drainage system capacity",1,{"DOUBLE"},{"value in mm per hour"},false);

    g_parser.AddOption("ruout","Provide an output filename for runoff production, in avg mm/hour during event (mm/h)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("channelmv","Set channels with a certain number of square kilometers of drainage area as infiinite drains",1,{"DOUBLE"},{"Minimum size of drainage area, in km2, for the infinite draining to be applied, typically about 100 km2"},false);
    g_parser.AddOption("noarf","Do not apply area reduction factor to precipitation for auto-hazard",0,{},{},false);
    g_parser.AddOption("rainrp","Return period of the design rain (-designstorm) when it differs from the flood return period: -autohazard keeps its return period for the soil moisture, the river inflows and the protection levels and takes this one for the rain (a rare flood comes from a less rare rain on wet soils)",1,{"DOUBLE"},{"The return period of the rain in years (2 - 1000)"},false);
    g_parser.AddOption("sscomp_rref","Reference runoff rate (mm/h) for the velocity of the steady-state compensation: the contributing fraction no longer grows with the event size. 0 = the velocity of the event itself (former). Default 19.1",1,{"DOUBLE"},{"Runoff rate in mm/h"},false);
    g_parser.AddOption("sscomp_vexp","Exponent of the runoff in the velocity of the steady-state compensation (see -sscomp_rref). Default 0.25",1,{"DOUBLE"},{"Exponent"},false);
    g_parser.AddOption("critdur","Choose the design storm duration that gives the largest peak discharge (critical storm duration), from the IDF data, the areal reduction and the travel time over the given flow length",1,{"DOUBLE"},{"The longest flow length in the domain in km"},false);

    g_parser.AddOption("catchout","Carry out a catchment analysis and output catchment shapefile at file location",1,{"STRING"},{"File location for the catchment ouput shapefile"},false);

    g_parser.AddOption("noautoblock","Disable the automatic domain edge blocking placed because of boundary conditions",0,{},{},false);
    g_parser.AddOption("bn","Block Northern boundary",0,{},{},false);
    g_parser.AddOption("bs","Block Southern boundary",0,{},{},false);
    g_parser.AddOption("be","Block Eastern boundary",0,{},{},false);
    g_parser.AddOption("bw","Block Western boundary",0,{},{},false);

#if FF_HAS_VISUAL
    //g_parser.AddOption("visual","Open the visual software",0,{},{},false);
#endif

    //urban
    //g_parser.AddOption("d_urban","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);
    //g_parser.AddOption("impact","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);
    //g_parser.AddOption("buildings_out","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);
    //g_parser.AddOption("roads_out","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);

    //runfile in and output
    //g_parser.AddOption("runout","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);
    //g_parser.AddOption("runin","Input discharge boundary condition",2,{"DOUBLE","DOUBLE"},{""},false);

}


#endif // FFOPTIONS_H
