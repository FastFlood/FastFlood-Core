//
// Created for FastDrought CLI
//

#ifndef FDOPTIONS_H
#define FDOPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLDroughtOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version", "Prints the version and compilation date", 0, {}, {}, false);
    g_parser.AddOption("verbose", "Output extra debug info", 0, {}, {}, false);
    g_parser.AddOption("help", "Prints the command line options", 0, {}, {}, false);
    g_parser.AddOption("helpfull", "Prints the command line options, and descriptions of all other parameters", 0, {}, {}, false);

    // DEM and Domain Setup
    g_parser.AddOption("autodem", "Automatic setup of an elevation model, with all best practices applied", 5, {"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING"}, {"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","resolution (e.g. 50m, 100m, 200m)"}, false);
    g_parser.AddOption("d_dem", "Provide an area for which the elevation model is automatically obtained", 5, {"STRING","STRING","DOUBLE","DOUBLE","DOUBLE","DOUBLE"}, {"Dataset (cop30)","Resolution","Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry"}, false);
    g_parser.AddOption("dem", "Provide an elevation model as a geotiff file to define domain", 1, {"STRING"}, {"Geotiff file path"}, false);
    g_parser.AddOption("res", "Target grid resolution (default 100m)", 1, {"STRING"}, {"Resolution string (e.g. 50m, 100m, 200m, 500m)"}, false);
    g_parser.AddOption("burncoast", "Adjust DEM by forcing ocean areas to 0 elevation using global land polygons", 0, {}, {}, false);

    // Filter Options
    g_parser.AddOption("fillgaps", "Fill gaps in DEM", 1, {"INT"}, {"Max pixel size to fill"}, false);
    g_parser.AddOption("dfhydro", "Hydrocorrection filter", 1, {}, {}, false);
    g_parser.AddOption("dfdtm", "Terrain model filter", 2, {"DOUBLE","DOUBLE"}, {"Sensitivity","Iterations"}, false);

    // Execution & Authentication
    g_parser.AddOption("customurl", "Custom url template to use when fetching data", 1, {"STRING"}, {"URL template"}, false);
    g_parser.AddOption("key", "API access token", 1, {"STRING"}, {"The API Access token"}, false);
    g_parser.AddOption("use_key_cache", "Use cached API access token", 0, {}, {}, false);
    g_parser.AddOption("token", "API data access token", 1, {"STRING"}, {"Token"}, false);
    g_parser.AddOption("cores", "Number of CPU cores to use", 1, {"INT"}, {"Core count"}, false);
    g_parser.AddOption("sim", "Simulate drought hazard model", 0, {}, {}, false);

    // Automated Hazard and Scenario
    g_parser.AddOption("autohazard", "Runs the drought model for automated hazard evaluation", 7, {"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING", "STRING", "STRING"}, {"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","Processes (e.g. drought, or climate scenario ssp2452050q50)","Return Period in years","Resolution (e.g. 100m)"}, false);
    g_parser.AddOption("autoscenario", "Runs a single drought scenario for a given return period or date", 7, {"DOUBLE","DOUBLE","DOUBLE","DOUBLE","STRING", "STRING", "STRING"}, {"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","Return period","Scenario (e.g. baseline, ssp245, ssp585)","Resolution"}, false);

    // Drought Data & Top Events
    g_parser.AddOption("events", "Number of top historical multi-month drought events to process (1 to 20, default 20)", 1, {"INT"}, {"Event count (1..20)"}, false);
    g_parser.AddOption("season", "Only count drought in these calendar months, e.g. a cropping season (wraps over the year end, e.g. 10 3 is October to March). The water balance still runs over all months", 2, {"INT","INT"}, {"First month (1..12)","Last month (1..12)"}, false);
    g_parser.AddOption("spei", "Provide baseline SPEI as a value or geotiff", 1, {"DOUBLE|STRING"}, {"Value or geotiff path"}, false);
    g_parser.AddOption("d_spei", "Download SPEI distribution and events automatically", 0, {}, {}, false);
    g_parser.AddOption("precip", "Provide baseline precipitation value or geotiff", 1, {"DOUBLE|STRING"}, {"Value in mm/month or geotiff path"}, false);
    g_parser.AddOption("pet", "Provide baseline PET value or geotiff", 1, {"DOUBLE|STRING"}, {"Value in mm/month or geotiff path"}, false);
    g_parser.AddOption("alpha", "Provide Log-Logistic alpha scale parameter raster or value", 1, {"DOUBLE|STRING"}, {"Value or geotiff path"}, false);
    g_parser.AddOption("beta", "Provide Log-Logistic beta shape parameter raster or value", 1, {"DOUBLE|STRING"}, {"Value or geotiff path"}, false);
    g_parser.AddOption("gamma", "Provide Log-Logistic gamma origin parameter raster or value", 1, {"DOUBLE|STRING"}, {"Value or geotiff path"}, false);
    g_parser.AddOption("dist_cog", "Provide 3-band Log-Logistic distribution GeoTIFF (alpha, beta, gamma)", 1, {"STRING"}, {"Geotiff file path"}, false);
    g_parser.AddOption("events_dir", "Directory containing local event_01_cog.tif .. event_20_cog.tif files", 1, {"STRING"}, {"Directory path"}, false);
    g_parser.AddOption("d_lu", "Download land use information", 0, {}, {}, false);

    g_parser.AddOption("climate", "Auto-sets climate change factors from CMIP6 / ERA5-Land projections", 1, {"STRING"}, {"The climate change scenario, target year (2020..2100), and quantile (q15, q50, q85) as a contiguous string (e.g. ssp2452050q50 or ssp585)"}, false);
    g_parser.AddOption("legacy", "Reproduce the original return-period mapping (p = 1/RP, rank = 101/RP) and fixed-sigma scenario scaling", 0, {}, {}, false);
    g_parser.AddOption("speineff", "Effective number of independent months per year used to convert annual return periods to monthly SPEI probabilities (default: 6; 1 = original p = 1/RP)", 1, {"DOUBLE"}, {"Months 1 - 12"}, false);
    g_parser.AddOption("recordyears", "Record length in years from which the top-20 historical events were ranked (default: 75, ERA5-Land 1950-2024)", 1, {"DOUBLE"}, {"Years"}, false);
    g_parser.AddOption("rainmult", "Direct precipitation multiplier for scenario (e.g. 0.90 for -10% rain)", 1, {"DOUBLE"}, {"Rainfall multiplier"}, false);
    g_parser.AddOption("deltatt", "Direct temperature warming offset in deg C (e.g. +2.0)", 1, {"DOUBLE"}, {"Temperature warming in deg C"}, false);
    g_parser.AddOption("gammawind", "Direct wind speed scaling multiplier (e.g. 1.05)", 1, {"DOUBLE"}, {"Wind speed multiplier"}, false);

    // Physical Adaptation Options
    g_parser.AddOption("irrigation", "Uniform agricultural irrigation addition in mm/month", 1, {"DOUBLE"}, {"Irrigation water supply [mm/month]"}, false);
    g_parser.AddOption("evapreduction", "Evapotranspiration reduction fraction from mulching, shade nets, or shelterbelts (0.0 - 0.50)", 1, {"DOUBLE"}, {"PET reduction fraction [0.0 - 0.50]"}, false);
    g_parser.AddOption("et_reduction", "Alias for -evapreduction", 1, {"DOUBLE"}, {"PET reduction fraction"}, false);
    g_parser.AddOption("retention", "Soil water retention and rainwater harvesting buffer in mm/month", 1, {"DOUBLE"}, {"Retention buffer [mm/month]"}, false);
    g_parser.AddOption("adaptations", "Polygons or polylines that alter drought values (irrigation, evap_reduction, retention)", 1, {"STRING"}, {"Url, local file location, or inline GeoJSON with attributes: \"irrigation\" [mm/month], \"evap_reduction\" [0..0.5], \"retention\" [mm/month]"}, false);

    // Soil Moisture & Agricultural Drought Inputs
    g_parser.AddOption("sm", "Provide baseline volumetric soil moisture as a value or geotiff (m3/m3)", 1, {"DOUBLE|STRING"}, {"Value or geotiff path"}, false);
    g_parser.AddOption("d_sm", "Download soil moisture statistics and monthly bands automatically", 0, {}, {}, false);

    // Output Rasters
    g_parser.AddOption("dout", "Output file for elevation model", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("droughtout", "Base output file name for drought hazard maps. Suffixes like _spei.tif, _spei_scen.tif, _spei_delta.tif, _deficit.tif, _severity.tif, _agri_spei.tif, _agri_deficit.tif, _sm.tif, _benefit.tif will be added", 1, {"STRING"}, {"file_path_base"}, false);
    g_parser.AddOption("speiout", "Output file for baseline peak drought intensity (SPEI)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("speiscenout", "Output file for scenario peak drought intensity (SPEI)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("speideltaout", "Output file for relative SPEI change (Delta SPEI = SPEI_scen - SPEI_base)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("relspeiout", "Alias for -speideltaout", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("defout", "Output file for cumulative water deficit map [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("defscenout", "Output file for scenario cumulative water deficit map [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("defdeltaout", "Output file for relative water deficit change [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("sevout", "Output file for baseline drought severity map", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("sevscenout", "Output file for scenario drought severity map", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("sevdeltaout", "Output file for relative drought severity change map", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("durout", "Output file for mean drought duration map [months]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("durscenout", "Output file for scenario drought duration map [months]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("benefitout", "Output file for adaptation benefit raster in SPEI units (SPEI_adapted - SPEI_unadapted)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("benefitspeiout", "Alias for -benefitout", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("benefitdefout", "Output file for water deficit preserved / avoided via adaptation [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("defbenefitout", "Alias for -benefitdefout", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("sevpctout", "Output file for percentage change in drought severity [%]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("rpspeiout", "Output file for target return period drought SPEI", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("rpdefout", "Output file for target return period water deficit [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("eventout", "Output file for Event 1 (worst historical event) peak SPEI map", 1, {"STRING"}, {"file path"}, false);

    // Agricultural Drought Outputs
    g_parser.AddOption("smout", "Output file for volumetric soil moisture map [m3/m3]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agrispeiout", "Output file for baseline peak agricultural drought intensity (Agri-SPEI)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agrispeiscenout", "Output file for scenario peak agricultural drought intensity (Agri-SPEI)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agrideltaout", "Output file for relative agricultural SPEI change (Agri-SPEI_scen - Agri-SPEI_base)", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agridefout", "Output file for cumulative agricultural water deficit map [mm]", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agrisevout", "Output file for baseline agricultural drought severity map", 1, {"STRING"}, {"file path"}, false);
    g_parser.AddOption("agridurout", "Output file for mean agricultural drought duration map [months]", 1, {"STRING"}, {"file path"}, false);

    g_parser.AddOption("tableout", "Output CSV file for the Top 20 historical drought events summary table", 1, {"STRING"}, {"file path (.csv)"}, false);
    g_parser.AddOption("csvout", "Alias for -tableout", 1, {"STRING"}, {"file path (.csv)"}, false);

    // General Formats
    g_parser.AddOption("cog", "Output all files in cloud optimized geotiff, despite extension used", 0, {}, {}, false);
    g_parser.AddOption("pseudomercator", "Output all files in pseudo-mercator projection, if not already", 0, {}, {}, false);
    g_parser.AddOption("outdir", "Output directory", 1, {"STRING"}, {"directory path"}, false);
}

#endif // FDOPTIONS_H
