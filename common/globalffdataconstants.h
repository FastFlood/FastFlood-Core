#ifndef GLOBALFFDATACONSTANTS_H
#define GLOBALFFDATACONSTANTS_H

#include <string>
#include <vector>
//GLOBAL argument parser object for the cli arguments

inline const std::vector<std::string> g_options_climate_rp = {"5","10","20","50"};
inline const std::vector<std::string> g_options_climate_quantile = {"15","50","85"};
inline const std::vector<std::string> g_options_climate_duration = {"1","3","7"};
inline const std::vector<std::string> g_options_climate_period = {"2030","2050","2080"};
inline const std::vector<std::string> g_options_climate_scenario = {"ssp124","ssp245", "ssp460", "ssp585"};

// FastWind CMIP6 Extreme Wind Climate Data Constants
inline const std::string g_wind_climate_cog_file = "cmip6/wind_proc/ratio_sfcWind_extremes_36b_cog.tif";
inline const std::string g_wind_climate_cog_base_url = "https://cogdata.fastflood.workers.dev/?path=";
inline const std::vector<std::string> g_options_wind_climate_scenario = {"ssp124","ssp245","ssp460","ssp585","ssp126","ssp370"};
inline const std::vector<std::string> g_options_wind_climate_quantile = {"15","50","85"};
inline const std::vector<std::string> g_options_wind_climate_quantile_labels = {"q15","q50","q85"};
inline const std::vector<std::string> g_options_wind_climate_periods = {"2041-2060", "2061-2080", "2081-2100"};
inline const std::vector<int> g_options_wind_climate_anchor_years = {2020, 2050, 2070, 2090};
inline const int g_wind_climate_year_min = 2020;
inline const int g_wind_climate_year_max = 2100;

// FastHeat ERA5-Land Temperature Climate Data Constants
inline const std::string g_temp_climate_cog_file = "era5l_temp/delta_t_mean_36b_cog_005deg.tif";
inline const std::string g_temp_climate_cog_base_url = "https://cogdata.fastflood.workers.dev/?path=";
inline const std::vector<std::string> g_options_temp_climate_scenario = {"ssp126","ssp245","ssp370","ssp585"};
inline const std::vector<std::string> g_options_temp_climate_quantile = {"15","50","85"};
inline const std::vector<std::string> g_options_temp_climate_quantile_labels = {"q15","q50","q85"};
inline const std::vector<std::string> g_options_temp_climate_periods = {"2041-2060", "2061-2080", "2081-2100"};
inline const std::vector<int> g_options_temp_climate_anchor_years = {2020, 2050, 2070, 2090};
inline const int g_temp_climate_year_min = 2020;
inline const int g_temp_climate_year_max = 2100;

// Reference global mean delta-T values (degrees C) from ERA5-L / CMIP6 multi-model ensemble
// 3 periods (2041-2060, 2061-2080, 2081-2100) x 4 scenarios (ssp126, ssp245, ssp370, ssp585) x 3 quantiles (q15, q50, q85)
// Used when cell has no data (missing value / ocean):
inline const double g_temp_climate_ref_values[3][4][3] = {
    // Period 1: 2041-2060 (~2050)
    {
        {0.262499, 0.159719, 0.285137}, // ssp126 (q15, q50, q85)
        {0.368889, 0.447222, 0.478058}, // ssp245 (q15, q50, q85)
        {0.441805, 0.454166, 0.661390}, // ssp370 (q15, q50, q85)
        {0.530277, 0.645832, 0.751806}  // ssp585 (q15, q50, q85)
    },
    // Period 2: 2061-2080 (~2070)
    {
        {0.299582, 0.274998, 0.418056}, // ssp126 (q15, q50, q85)
        {0.558332, 0.713888, 0.999445}, // ssp245 (q15, q50, q85)
        {0.930695, 0.858334, 1.371111}, // ssp370 (q15, q50, q85)
        {1.113890, 1.177776, 1.671667}  // ssp585 (q15, q50, q85)
    },
    // Period 3: 2081-2100 (~2090)
    {
        {0.260279, 0.229164, 0.515694}, // ssp126 (q15, q50, q85)
        {0.801111, 0.838888, 1.392223}, // ssp245 (q15, q50, q85)
        {1.369583, 1.501389, 2.119722}, // ssp370 (q15, q50, q85)
        {1.583889, 1.997221, 2.694445}  // ssp585 (q15, q50, q85)
    }
};

// FastDrought SPEI / Theory of Runs Drought Hazard Constants
inline const std::string g_drought_cog_base_url = "https://cogdata.fastflood.workers.dev/?path=";
inline const std::string g_drought_params_cog_file = "era5l_drought/log_logistic_params_cog.tif";
inline const std::string g_drought_params_cog_file_alt = "drought/log_logistic_params_cog.tif";
inline const std::string g_drought_params_cog_fallback = "log_logistic_params_cog.tif";
inline const std::string g_drought_event_cog_template = "era5l_drought/event_%02d_cog.tif";
inline const std::string g_drought_event_cog_template_alt = "drought/event_%02d_cog.tif";
inline const std::string g_drought_event_cog_fallback = "event_%02d_cog.tif";
inline const int g_drought_num_events = 20;
inline const int g_drought_max_event_months = 12;
inline const int g_drought_vars_per_month = 4; // Precipitation, PET, Deficit, SPEI
inline const int g_drought_total_bands_per_event = 48;

inline const std::vector<std::string> g_options_designstormscale_scale = {"3","9","27","81"};
inline const std::vector<std::string> g_options_designstormscale_dur = {"1","3","7","14"};

inline const std::vector<std::string> g_options_designsnow_rp = {"2","5","10","20","50","100"};
inline const std::vector<std::string> g_options_designsnow_dur = {"24","168","336"};

inline const std::vector<std::string> g_options_designstorm_rp = {"2","5","10","20","50","100","200","500","1000"};
inline const std::vector<std::string> g_options_designstorm_dur = {"1","3","6","12","24","48","72","120","240"};
inline const std::vector<int> g_levels_ints = {16,15,14,13,12,11,10,9,8,7,6};
inline const std::vector<double> g_pixel_size = {1.19432856688,2.38865713375,4.7773142675,9.554628535,19.10925707,38.21851414,76.43702828, 152.87405,305.7481,611.49622,1222.89};

inline const std::vector<int> g_ecmwf_era5h_timesteps = {3,6,13, 24,48,72,96,120,144,168,192,216,240};
inline const std::vector<int> g_ecmwf_timesteps = {0,3,6,9,12,15,18,21,24,27,30,33,36,39,42,45,48,51,54,57,60,63,66,69,72,75,78,81,84,87,90,93,96,99,102,105,108,111,114,117,120,123,126,129,132,135,138,141,144,150,156,162,168,174,180,192,204,210,216,222,228,234,240};
inline const std::vector<int> g_glofas_timesteps = {24, 48, 72, 96, 120, 144, 168, 192, 216,240, 264, 288,312, 336, 360,384, 408, 432,456, 480, 504,528, 552, 576,600, 624, 648,672, 696, 720};

inline const int g_ecmwf_min = 0;
inline const int g_ecmwf_max = 240;
inline const int g_glofas_min = 0;
inline const int g_glofas_max = 720;

inline const std::vector<std::string> g_floodprocesses_ordered = {"flashflood","fluvialflood","coastalflood","dambreak"};

inline const std::vector<std::string> g_pixel_size_string = {"1m","2.5m","5m","10m","20m","40m","80m","150m","300m","600m","1200m","2400m"};

enum class NDEMSourceType {
    Tiles = 0,
    COGTiles = 1
};

typedef struct NDEM {
    std::string name = "cop30";
    std::string fullname = "copernicu30";
    int country_id = -1;
    float highest_res = 20.0f;
    std::vector<std::string> available_res = {"20m"};
    std::vector<int> available_levels = {13};
    NDEMSourceType source_type = NDEMSourceType::Tiles;
    std::string cog_url_template = "";
} NDEM;

inline const std::vector<NDEM> g_ndem_list = {
    {"nld","Actueel Hoogtebestand Nederland", 203,1.25,{"1m","20m"},{12,13,14,15,16}},
    {"bel","Belgium national elevation", 187,1.25,{"1m","20m"},{12,13,14,15,16}},
    {"usned","United Stated National Elevation Map", 14,10,{"20m","40m"},{11,12}},
    {"usa","United Stated National Elevation Map 1m", 14,1,{"1m","20m"},{11,12,13,14,15,16}},
    {"lux","Luxemburough national elevation", 186,1.25,{"1m","40m"},{16,11}},
    {"deu","Germany national elevation", 180,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"dma","Dominica national elevation", 30,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"gb-eng","Great Brittain England national elevation", 256,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"gb-wal","Great Brittain Wales national elevation", 259,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"nz","New-Zeeland national elevation", 228,2.5,{"2.5m","20m"},{12,13,14,15}},

    {"gb-nir","Great Brittain northern Ireland national elevation", 257,10.0,{"10m","40m"},{11,12,13}},
    {"gb-sct","Great Brittain Scottland national elevation", 258,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"italy","Italy national elevation", 201,10.0,{"10m","20m"},{12,13}},
    {"portugal","Portugal national elevation", 214,2.5,{"2.5m","20m"},{12,13,14,15}},
    {"romania","Romania national elevation", 193,5.0,{"5m","20m"},{12,13,14,15}},
    {"spain","Spain national elevation", 191,20.0,{"20m","20m"},{12}},
    {"dnk","Denmark national elevation", 192,1.25,{"1m","40m"},{11,12,13,14,15,16}},

    {"france","France national elevation", 174,5.0,{"5m","40m"},{11,12,13,14}},
    {"autas","Australia Tasmania national elevation",260,5.0,{"2.5m","20m"},{12,13,14,15}},
{"aunsw","Australia New South Wales national elevation",264,5.0,{"5m","20m"},{12,13,14}},
{"aunsw","Australia New South Wales national elevation",264,5.0,{"5m","20m"},{12,13,14}},
{"auqld","Australia Queensland national elevation",262,5.0,{"5m","20m"},{11,12,13,14}},
{"aunt","Australia Northern Territories national elevation",265,5.0,{"5m","20m"},{11,12,13,14}},
    {"swe","Sweden national elevation",184,1.0,{"1m","80m"},{10,11,12,13,14,15,16}},
{"fin","Finland national elevation",185,2.0,{"2m","80m"},{10,11,12,13,14,15}},

    {"ausa","South Australia national elevation",261,10.0,{"10m","20m"},{12,13,14,15,16}},
    {"stl","Saint Lucia national elevation data",29,5.0,{"5m","40m"},{11,12,13,14}},
    {"stv","Saint Vincent national elevation",27,5.0,{"5m","40m"},{11,12,13,14,15}},
    {"che","Switzerland national elevation dataset",202,1.0,{"1m","50m"},{11,12,13,14,15,16}},
    {"canary","Canary Islands",268,1.0,{"2.5m","20m"},{12,13,14,15}},
    {"lie","Liechtenstein national elevation dataset",204,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"mhl","Marshall Islands national elevation dataset",233,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"hti","Haiti national elevation dataset",7,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"can","Canada national elevation dataset",15,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"pri","Puerto Rico national elevation data",37,1.0,{"1m","40m"},{9,10,11,12,13,14,15,16}},
    {"nor","Norway national elevation data",183,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14,15,16}},
    {"rwa","Rwanda national elevation dataset",155,1.0,{"1m","40m"},{7,8,9,10,11,12,13}},
    {"cze","Czechia national elevation dataset",179,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14}},
    {"and","Andorra national elevation dataset",191,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14}}

    //italy 12/13
    // GB-SCT
    //GB-NIR
    //DNK 7-16
    //Romania 12-14
    //tjech republic
    //rowanda
    //nordic countries
    //
};

inline const std::vector<NDEM> g_dem_list = {
    {"ensdem","Ensemble DEM", -1,5,{"20m","40m"},{12,11}},
    {"cop30","Copernicus 30",-1,5,{"20m","40m","80m","150m","300m","600m","1200m"},{12,11,10,9,8,7,6}},
    {"gem15","Google Elevation Model 15m",-1,15.0f,{"15m","20m","40m"},{},NDEMSourceType::COGTiles,"https://cogdata.fastflood.workers.dev/GEM15/dtm/GEM15_DTM_{lat_sign}{lat10}_{lon_sign}{lon10}_w{lon1}s{lat1}_zall.tif"},
    {"nld","Actueel Hoogtebestand Nederland", 203,1.25,{"1m","20m"},{12,13,14,15,16}},
    {"bel","Belgium national elevation", 187,1.25,{"1m","20m"},{12,13,14,15,16}},
    {"usned","United Stated National Elevation Map", 14,10,{"20m","40m"},{11,12}},
    {"usa","United Stated National Elevation Map 1m", 14,1,{"1m","20m"},{11,12,13,14,15,16}},
    {"lux","Luxemburough national elevation", 186,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"deu","Germany national elevation", 180,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"dma","Dominica national elevation", 30,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"gb-eng","Great Brittain England national elevation", 256,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"gb-wal","Great Brittain Wales national elevation", 259,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"nz","New-Zeeland national elevation", 228,2.5,{"2.5m","20m"},{12,13,14,15}},

    {"gb-nir","Great Brittain northern Ireland national elevation", 257,10.0,{"10m","40m"},{11,12,13}},
    {"gb-sct","Great Brittain Scottland national elevation", 258,1.25,{"1m","40m"},{11,12,13,14,15,16}},
    {"italy","Italy national elevation", 201,10.0,{"10m","20m"},{12,13}},
    {"portugal","Portugal national elevation", 214,2.5,{"2.5m","20m"},{12,13,14,15}},
    {"romania","Romania national elevation", 193,5.0,{"5m","20m"},{12,13,14,15}},
    {"spain","Spain national elevation", 191,20.0,{"20m","20m"},{12}},
    {"dnk","Denmark national elevation", 192,1.25,{"1m","40m"},{11,12,13,14,15,16}},

    {"france","France national elevation", 174,5.0,{"5m","40m"},{11,12,13,14}},
    {"autas","Australia Tasmania national elevation", 260,5.0,{"2.5m","20m"},{12,13,14,15}},
{"aunsw","Australia New South Wales national elevation",264,5.0,{"5m","20m"},{12,13,14}},
{"auqld","Australia Queensland national elevation",262,5.0,{"5m","20m"},{11,12,13,14}},
{"aunt","Australia Northern Territories national elevation",265,5.0,{"5m","20m"},{11,12,13,14}},
  {"auwa","Australia West Australia national elevation",266,5.0,{"5m","20m"},{11,12,13,14}},
  {"swe","Sweden national elevation",184,1.0,{"1m","80m"},{10,11,12,13,14,15,16}},
{"fin","Finland national elevation",185,2.0,{"2m","80m"},{10,11,12,13,14,15}},

    {"ausa","South Australia national elevation",261,10.0,{"10m","20m"},{12,13,14,15,16}},
    {"stl","Saint Lucia national elevation data",29,5.0,{"5m","40m"},{11,12,13,14}},
    {"stv","Saint Vincent national elevation",27,5.0,{"5m","40m"},{11,12,13,14,15}},
    {"che","Switzerland national elevation dataset",202,1.0,{"1m","50m"},{11,12,13,14,15,16}},
    {"canary","Canary Islands",268,1.0,{"2.5m","20m"},{12,13,14,15}},
    {"lie","Liechtenstein national elevation dataset",204,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"mhl","Marshall Islands national elevation dataset",233,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"hti","Haiti national elevation dataset",7,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"can","Canada national elevation dataset",15,1.0,{"1m","40m"},{11,12,13,14,15,16}},
    {"pri","Puerto Rico national elevation data",37,1.0,{"1m","40m"},{9,10,11,12,13,14,15}},
    {"nor","Norway national elevation data",183,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14,15,16}},
    {"rwa","Rwanda national elevation dataset",155,1.0,{"1m","40m"},{7,8,9,10,11,12,13}},
    {"cze","Czechia national elevation dataset",179,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14}},
    {"and","Andorra national elevation dataset",191,1.0,{"1m","40m"},{7,8,9,10,11,12,13,14}}


};

// the COG proxy of FastFlood (a path follows)
inline const std::string g_cog_base_url = "https://cogdata.fastflood.workers.dev/?path=";

#endif // GLOBALFFDATACONSTANTS_H
