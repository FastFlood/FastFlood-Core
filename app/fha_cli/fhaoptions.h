//
// Created for FastHail CLI
//

#ifndef FHAOPTIONS_H
#define FHAOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLHailOptions(ArgParser &g_parser)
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
    g_parser.AddOption("cores","The number of CPU cores to use when running the model",1,{"INT"},{"Core count"},false);

    g_parser.AddOption("autohazard","Runs the hail model for automated hazard evaluation",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","processes (e.g. hail, or climate scenario ssp126, ssp245, ssp370, ssp585)","Return Period in years (between 2 and 1000)","resolution, low medium or high"},false);
    g_parser.AddOption("autoscenario","Runs a single hail scenario for a given return period or climate scenario",7,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","return period in years","scenario (e.g. baseline, ssp126, ssp245, ssp370, ssp585)","resolution, low medium or high"},false);

    g_parser.AddOption("dem","Provide an elevation model as a geotiff file, will also determine the model domain (extent and resolution)",1,{"STRING"},{"The location of the geotiff file to load for the elevation model"},false);
    g_parser.AddOption("demfill","Provide an elevation model as a geotiff file to be seamlessly blended into the automatic DEM",1,{"STRING"},{"The location of the geotiff file to load and blend into the elevation model"},false);

    // FastHail specific inputs
    g_parser.AddOption("hail","Provide hailstone diameter as a scalar value (cm) or path to a geotiff file",1,{"DOUBLE|STRING"},{"Hailstone diameter in cm or path to geotiff file"},false);
    g_parser.AddOption("size","Alias for -hail: provide hailstone diameter in cm or path to a geotiff file",1,{"DOUBLE|STRING"},{"Hailstone diameter in cm or path to geotiff file"},false);
    g_parser.AddOption("d_hail","Download ERA5-Land AI-bias-corrected GEV extreme hailstone diameter data automatically",0,{},{},false);
    g_parser.AddOption("direct","Prefer Direct Poisson-Mixture return level band (Band 2) when matching standard return periods",0,{},{},false);
    g_parser.AddOption("rp","Return period in years for extreme hailstone diameter calculation (default: 50)",1,{"DOUBLE"},{"Return period in years (e.g. 2, 5, 10, 20, 50, 100, 200, 500, 1000)"},false);

    // Co-occurring storm wind inputs (default 2-year return period during hailstorms)
    g_parser.AddOption("wind","Provide co-occurring storm wind speed v10 in m/s (scalar) or path to a geotiff file",1,{"DOUBLE|STRING"},{"Wind velocity in m/s or path to geotiff file"},false);
    g_parser.AddOption("d_wind","Download ERA5-Land GEV storm wind speed data automatically",0,{},{},false);
    g_parser.AddOption("wind_rp","Return period in years for co-occurring storm wind speed during hailstorms (default: 2.0)",1,{"DOUBLE"},{"Wind return period in years (default 2.0)"},false);

    // Threshold & Canopy protection parameters
    g_parser.AddOption("thresh","Hailstone diameter threshold in cm (2, 3, 4, 5, 6, 7, 8, or 10) for AEP / Event Rate outputs (default: 5.0)",1,{"DOUBLE"},{"Diameter threshold in cm"},false);
    g_parser.AddOption("canopyprot","Maximum tree canopy hail interception factor between 0.0 and 1.0 (default: 0.65)",1,{"DOUBLE"},{"Interception factor [0.0 - 1.0]"},false);

    g_parser.AddOption("d_lu","Activates an automatic download of land use information, to be used in the hail simulation",0,{},{},false);
    g_parser.AddOption("d_bh","Activates an automatic download of building height information, to be used in the hail simulation",0,{},{},false);

    g_parser.AddOption("climate","Auto-sets climate change factors from FastFlood's global CMIP6 datasets",5,{"STRING","INT","INT","INT","INT"},{"The climate scenario (valid options: ssp126, ssp245, ssp370, ssp585)","the period (between 2020 and 2100, e.g. 2040, 2060, 2080, 2100)","the quantile (valid options: 15,50,85)","the return period in years, must be >=2 and <= 1000", "Event duration"},false);

    // FastHail output options
    g_parser.AddOption("dout","Output file for elevation model",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("chout","Output file for canopy / forest height raster",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("bhout","Output file for building height raster",1,{"STRING"},{"file path"},false);

    g_parser.AddOption("hout","Base output file name for hail hazard and impact energy. Suffixes like _size.tif, _ke.tif, _impact.tif, _damage.tif will be added.",1,{"STRING"},{"file_path_base"},false);
    g_parser.AddOption("sizeout","Output file for effective hailstone diameter raster [cm] (adjusted for wind & protection)",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("diamout","Alias for -sizeout: output file for effective hailstone diameter raster [cm]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("rawsizeout","Output file for raw meteorological GEV hailstone diameter raster [cm]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("keout","Output file for protected single-stone kinetic impact energy raster [J]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("rawkeout","Output file for unprotected single-stone kinetic impact energy raster [J]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("impactout","Output file for protected cumulative storm impact energy density raster [J/m2]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("ieout","Alias for -impactout: output file for protected cumulative storm impact energy density raster [J/m2]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("rawimpactout","Output file for unprotected cumulative storm impact energy density raster [J/m2]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vimpactout","Output file for resultant 3D hailstone impact velocity raster [m/s]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("velout","Alias for -vimpactout: output file for resultant 3D hailstone impact velocity raster [m/s]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vtout","Output file for vertical terminal fall velocity raster [m/s]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("windout","Output file for local storm wind speed raster [m/s]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("protout","Output file for combined adaptation and canopy protection factor raster [0.0 - 1.0]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("torroout","Output file for TORRO hailstorm intensity scale raster [0 - 10]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("damageout","Output file for standardized building/roof hail damage ratio proxy raster [0.0 - 1.0]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("vulnout","Alias for -damageout: output file for standardized building/roof hail damage ratio proxy raster [0.0 - 1.0]",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("aepout","Output file for Annual Exceedance Probability raster for threshold size",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("rateout","Output file for Mean Annual Event Rate [events/yr] raster for threshold size",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("climout","Output file for climate change relative change ratio in hailstone diameter",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("relchangeout","Alias for -climout: output file for climate change relative change ratio in hailstone diameter",1,{"STRING"},{"file path"},false);
    g_parser.AddOption("climoccout","Output file for climate change relative change ratio in >=5cm hail occurrence",1,{"STRING"},{"file path"},false);

    // FastHail model overrides & adaptations
    g_parser.AddOption("bh","Provide building height as a geotiff file",1,{"STRING"},{"The location of the geotiff file for building heights"},false);
    g_parser.AddOption("ch","Provide canopy / vegetation height as a geotiff file",1,{"STRING"},{"The location of the geotiff file for canopy heights"},false);
    g_parser.AddOption("forcebhvec","Force vector-based building heights download and rasterization",0,{},{},false);
    g_parser.AddOption("forcebhgrid","Force gridded building heights download",0,{},{},false);
    g_parser.AddOption("barriers","Provide barriers as a vector file, web URL, or GeoJSON string",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polylines/polygons with attribute \"height\" representing barrier height in meters."},false);
    g_parser.AddOption("adaptations","Polygons or polylines that alter hail protection, roof covering, or surface elevation/canopy",1,{"STRING"},{"Url, local file location, or inline GeoJSON containing polygons or polylines with attributes: \"protection\"/\"prot\"/\"roof_protection\"/\"impact_reduction\" (0.0 to 1.0 or 0 to 100%), \"hail_class\"/\"ul2218\"/\"impact_class\" (UL 2218 Class 1-4), \"threshold_j\" (impact energy threshold in Joules), \"roof_cover\"/\"roof\"/\"covering\"/\"adaptation\"/\"surface\" (keywords: hail_net, netting, mesh, carport, green_roof, class4, class3, class2, class1, metal_roof, shutter, trees), \"ch\"/\"canopyheight\", \"bh\"/\"buildingheight\", or \"elev\"/\"elevation\". Polygons without explicit attributes default to a 0.65 roof covering protection factor."},false);

    g_parser.AddOption("sim","Simulate hail model",0,{},{},false);

    g_parser.AddOption("cog","Output all files in cloud optimized geotiff, despite extension used",0,{},{},false);
    g_parser.AddOption("pseudomercator","Output all files in pseudo-mercator projection, if not already",0,{},{},false);
    g_parser.AddOption("outdir","Output directory",1,{"STRING"},{"directory path"},false);
}

#endif // FHAOPTIONS_H
