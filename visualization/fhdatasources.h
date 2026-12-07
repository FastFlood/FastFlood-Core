#ifndef FHDATASOURCES_H
#define FHDATASOURCES_H

/*
 * The datasets of FastHazard (the ones the models and the website use): searchable by name and category, with units and
 * a description. A dataset can be fetched for an area (into the data catalog, shown on the map), its values at a point
 * can be read (all bands, for charts of return periods, scenarios or epochs), and cloud optimized geotiffs can be
 * downloaded whole for local use.
 *
 * Two kinds of sources:
 *  - tiles: the tiled datasets of data.fastflood.org (elevation, land use, soils, population, ...),
 *  - cog: cloud optimized geotiffs on a url (read in parts with GDAL, only the area that is asked for).
 */

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <memory>
#include <map>
#include <mutex>
#include "gdal_priv.h"
#include "gdal_utils.h"
#include "cpl_vsi.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/boundingbox.h"
#include "../io/iogdal.h"
#include "../common/globalffdataconstants.h"
#include "../model/fastmodeldata/fastmodelclimate.h"
#include "../geospatial/map/algorithms.h"
#include "../web/demdownload.h"
#include "../web/gendownload.h"
#include "../common/registry/clitools.h"
#include "../util/session.h"
#include "../web/cogtif/cogtif.h"
#include "fhdatatoken.h"

struct FHDataSource
{
    std::string id;           // short name, used in scripts
    std::string title;
    std::string category;
    std::string kind;         // tiles, dem or cog
    std::string source;       // name of the tiled dataset, or url of the geotiff
    std::string unit;
    std::string description;  // what it is, epochs, scenarios
    std::vector<std::string> band_labels;  // meaning of the bands (empty: the band descriptions of the file)
};

inline const std::vector<FHDataSource> & FHDataSources()
{
    static std::vector<FHDataSource> s = {
        {"elevation","Elevation (Copernicus 30 m)","Elevation and terrain","dem","cop30","m","Copernicus GLO-30 digital surface model, the elevation the models use.",{}},
        {"landuse","Land use (ESA WorldCover)","Land use and soils","tiles","lu","class","ESA WorldCover land use classes (10 tree cover, 20 shrubland, 30 grassland, 40 cropland, 50 built-up, 60 bare, 70 snow and ice, 80 water, 90 wetland, 95 mangroves, 100 moss).",{}},
        {"building_height","Building height","Land use and soils","tiles","lu_bh","m","Height of the buildings.",{}},
        {"canopy_height","Canopy height","Land use and soils","tiles","lu_ch","m","Height of the vegetation.",{}},
        {"ksat","Infiltration capacity (saturated conductivity)","Land use and soils","tiles","ksat","mm/h","Saturated hydraulic conductivity of the soil, used for infiltration.",{}},
        {"sand","Soil sand fraction","Land use and soils","tiles","soilprop_l2_sand","%","Sand content of the soil (second layer).",{}},
        {"clay","Soil clay fraction","Land use and soils","tiles","soilprop_clay","%","Clay content of the soil.",{}},
        {"silt","Soil silt fraction","Land use and soils","tiles","soilprop_l2_silt","%","Silt content of the soil (second layer).",{}},
        {"gravel","Soil gravel fraction","Land use and soils","tiles","soilprop_l2_gravel","%","Gravel content of the soil (second layer).",{}},
        {"organic","Soil organic matter","Land use and soils","tiles","soilprop_l2_organic","%","Organic matter of the soil (second layer).",{}},
        {"landslide_rain","Landslide susceptibility (rainfall)","Hazard","tiles","lssus_rain","index","Susceptibility to landslides triggered by rainfall.",{}},
        {"landslide_seismic","Landslide susceptibility (earthquakes)","Hazard","tiles","lssus_seismic","index","Susceptibility to landslides triggered by earthquakes.",{}},
        {"population","Population 2025 (100 m)","Population and exposure","cog","https://cogtif.fastflood.org/worldpop_2025_100m.tif","people per cell","WorldPop population estimate for 2025 at 100 m.",{}},
        {"population_tiles","Population 2025 (tiles)","Population and exposure","tiles","wpop_2025","people per cell","WorldPop population estimate for 2025, as tiles.",{}},
        {"glofas_rp","River discharge return periods (GloFAS)","Hydrology","cog","https://cogtif.fastflood.workers.dev/glofas_rp_v5.tif","m3/s","Discharge of the rivers for return periods (one band per return period), from GloFAS.",{}},
        {"rain_rl10","Rainfall return level, 10 years","Climate and rainfall","cog","https://cogtif.fastflood.workers.dev/rl_10y_ppc_3857_tiled.tif","mm","Rainfall return level of 10 years (bands: durations).",{}},
        {"wind_extremes_cmip6","Change in extreme wind (CMIP6)","Climate change","cog","cogdata:cmip6/wind_proc/ratio_sfcWind_extremes_36b_cog.tif","ratio","Ratio of future to present extreme wind speed from CMIP6: 3 periods x 4 scenarios x 15/50/85% quantiles.",{"2041-2060 SSP1-2.6 15%","2041-2060 SSP1-2.6 50%","2041-2060 SSP1-2.6 85%","2041-2060 SSP2-4.5 15%","2041-2060 SSP2-4.5 50%","2041-2060 SSP2-4.5 85%","2041-2060 SSP3-7.0 15%","2041-2060 SSP3-7.0 50%","2041-2060 SSP3-7.0 85%","2041-2060 SSP5-8.5 15%","2041-2060 SSP5-8.5 50%","2041-2060 SSP5-8.5 85%","2061-2080 SSP1-2.6 15%","2061-2080 SSP1-2.6 50%","2061-2080 SSP1-2.6 85%","2061-2080 SSP2-4.5 15%","2061-2080 SSP2-4.5 50%","2061-2080 SSP2-4.5 85%","2061-2080 SSP3-7.0 15%","2061-2080 SSP3-7.0 50%","2061-2080 SSP3-7.0 85%","2061-2080 SSP5-8.5 15%","2061-2080 SSP5-8.5 50%","2061-2080 SSP5-8.5 85%","2081-2100 SSP1-2.6 15%","2081-2100 SSP1-2.6 50%","2081-2100 SSP1-2.6 85%","2081-2100 SSP2-4.5 15%","2081-2100 SSP2-4.5 50%","2081-2100 SSP2-4.5 85%","2081-2100 SSP3-7.0 15%","2081-2100 SSP3-7.0 50%","2081-2100 SSP3-7.0 85%","2081-2100 SSP5-8.5 15%","2081-2100 SSP5-8.5 50%","2081-2100 SSP5-8.5 85%"}},
        {"temperature_change_cmip6","Change in mean temperature (CMIP6)","Climate change","cog","cogdata:era5l_temp/delta_t_mean_36b_cog_005deg.tif","C","Change of the mean temperature from CMIP6: 3 periods x 4 scenarios x 15/50/85% quantiles.",{"2041-2060 SSP1-2.6 15%","2041-2060 SSP1-2.6 50%","2041-2060 SSP1-2.6 85%","2041-2060 SSP2-4.5 15%","2041-2060 SSP2-4.5 50%","2041-2060 SSP2-4.5 85%","2041-2060 SSP3-7.0 15%","2041-2060 SSP3-7.0 50%","2041-2060 SSP3-7.0 85%","2041-2060 SSP5-8.5 15%","2041-2060 SSP5-8.5 50%","2041-2060 SSP5-8.5 85%","2061-2080 SSP1-2.6 15%","2061-2080 SSP1-2.6 50%","2061-2080 SSP1-2.6 85%","2061-2080 SSP2-4.5 15%","2061-2080 SSP2-4.5 50%","2061-2080 SSP2-4.5 85%","2061-2080 SSP3-7.0 15%","2061-2080 SSP3-7.0 50%","2061-2080 SSP3-7.0 85%","2061-2080 SSP5-8.5 15%","2061-2080 SSP5-8.5 50%","2061-2080 SSP5-8.5 85%","2081-2100 SSP1-2.6 15%","2081-2100 SSP1-2.6 50%","2081-2100 SSP1-2.6 85%","2081-2100 SSP2-4.5 15%","2081-2100 SSP2-4.5 50%","2081-2100 SSP2-4.5 85%","2081-2100 SSP3-7.0 15%","2081-2100 SSP3-7.0 50%","2081-2100 SSP3-7.0 85%","2081-2100 SSP5-8.5 15%","2081-2100 SSP5-8.5 50%","2081-2100 SSP5-8.5 85%"}},
        {"hail_size_change_cmip6","Change in hail size (CMIP6)","Climate change","cog","cogdata:era5l_hail/pointstats/hail_climate_relchange_size_48b.tif","fraction","Relative change of the hail size: 4 horizons x 4 scenarios x 15/50/85% quantiles.",{"2040 SSP1-2.6 15%","2040 SSP1-2.6 50%","2040 SSP1-2.6 85%","2040 SSP2-4.5 15%","2040 SSP2-4.5 50%","2040 SSP2-4.5 85%","2040 SSP3-7.0 15%","2040 SSP3-7.0 50%","2040 SSP3-7.0 85%","2040 SSP5-8.5 15%","2040 SSP5-8.5 50%","2040 SSP5-8.5 85%","2060 SSP1-2.6 15%","2060 SSP1-2.6 50%","2060 SSP1-2.6 85%","2060 SSP2-4.5 15%","2060 SSP2-4.5 50%","2060 SSP2-4.5 85%","2060 SSP3-7.0 15%","2060 SSP3-7.0 50%","2060 SSP3-7.0 85%","2060 SSP5-8.5 15%","2060 SSP5-8.5 50%","2060 SSP5-8.5 85%","2080 SSP1-2.6 15%","2080 SSP1-2.6 50%","2080 SSP1-2.6 85%","2080 SSP2-4.5 15%","2080 SSP2-4.5 50%","2080 SSP2-4.5 85%","2080 SSP3-7.0 15%","2080 SSP3-7.0 50%","2080 SSP3-7.0 85%","2080 SSP5-8.5 15%","2080 SSP5-8.5 50%","2080 SSP5-8.5 85%","2100 SSP1-2.6 15%","2100 SSP1-2.6 50%","2100 SSP1-2.6 85%","2100 SSP2-4.5 15%","2100 SSP2-4.5 50%","2100 SSP2-4.5 85%","2100 SSP3-7.0 15%","2100 SSP3-7.0 50%","2100 SSP3-7.0 85%","2100 SSP5-8.5 15%","2100 SSP5-8.5 50%","2100 SSP5-8.5 85%"}},
        {"hail_occurrence_change_cmip6","Change in hail occurrence (CMIP6)","Climate change","cog","cogdata:era5l_hail/pointstats/hail_climate_relchange_occurrence_48b.tif","fraction","Relative change of the hail occurrence: 4 horizons x 4 scenarios x 15/50/85% quantiles.",{"2040 SSP1-2.6 15%","2040 SSP1-2.6 50%","2040 SSP1-2.6 85%","2040 SSP2-4.5 15%","2040 SSP2-4.5 50%","2040 SSP2-4.5 85%","2040 SSP3-7.0 15%","2040 SSP3-7.0 50%","2040 SSP3-7.0 85%","2040 SSP5-8.5 15%","2040 SSP5-8.5 50%","2040 SSP5-8.5 85%","2060 SSP1-2.6 15%","2060 SSP1-2.6 50%","2060 SSP1-2.6 85%","2060 SSP2-4.5 15%","2060 SSP2-4.5 50%","2060 SSP2-4.5 85%","2060 SSP3-7.0 15%","2060 SSP3-7.0 50%","2060 SSP3-7.0 85%","2060 SSP5-8.5 15%","2060 SSP5-8.5 50%","2060 SSP5-8.5 85%","2080 SSP1-2.6 15%","2080 SSP1-2.6 50%","2080 SSP1-2.6 85%","2080 SSP2-4.5 15%","2080 SSP2-4.5 50%","2080 SSP2-4.5 85%","2080 SSP3-7.0 15%","2080 SSP3-7.0 50%","2080 SSP3-7.0 85%","2080 SSP5-8.5 15%","2080 SSP5-8.5 50%","2080 SSP5-8.5 85%","2100 SSP1-2.6 15%","2100 SSP1-2.6 50%","2100 SSP1-2.6 85%","2100 SSP2-4.5 15%","2100 SSP2-4.5 50%","2100 SSP2-4.5 85%","2100 SSP3-7.0 15%","2100 SSP3-7.0 50%","2100 SSP3-7.0 85%","2100 SSP5-8.5 15%","2100 SSP5-8.5 50%","2100 SSP5-8.5 85%"}},
        {"wind_gev_location","Extreme wind: GEV location","Extremes","cog","cogdata:era5l_wind/corr_omnidirectional_gev_xi.tif","m/s","Location of the GEV of the yearly maximum wind (all directions); per direction in era5l_wind/corr_dir_*.",{}},
        {"wind_gev_scale","Extreme wind: GEV scale","Extremes","cog","cogdata:era5l_wind/corr_omnidirectional_gev_alpha.tif","m/s","Scale of the GEV of the yearly maximum wind (all directions).",{}},
        {"wind_gev_shape","Extreme wind: GEV shape","Extremes","cog","cogdata:era5l_wind/corr_omnidirectional_gev_k.tif","-","Shape (k, Hosking) of the GEV of the yearly maximum wind (all directions).",{}},
        {"temperature_rl50","Maximum temperature, 50 years","Extremes","cog","cogdata:era5l_temp/gev_return_50yr.tif","C","Yearly maximum temperature with a return period of 50 years.",{}},
        {"temperature_rl10","Maximum temperature, 10 years","Extremes","cog","cogdata:era5l_temp/gev_return_10yr.tif","C","Yearly maximum temperature with a return period of 10 years.",{}},
        {"hail_exceedance","Hail: chance in a year","Extremes","cog","cogdata:era5l_hail/pointstats/hail_annual_exceedance_probability.tif","probability","Annual exceedance probability of hail at a point.",{}},
        {"hail_gev","Hail size: GEV parameters","Extremes","cog","cogdata:era5l_hail/pointstats/hail_size_gev_parameters.tif","cm","GEV parameters of the hail size at a point.",{}},
        {"drought_params","Drought: log-logistic parameters","Extremes","cog","cogdata:era5l_drought/log_logistic_params_cog.tif","-","Parameters of the log-logistic distribution of the drought index.",{}},
        {"precipitation_monthly","Precipitation per month (WorldClim)","Climate","cog","cogdata:worldclim/wc2.1_30s_prec_12m_cog.tif","mm","Average precipitation per month (WorldClim 2.1).",{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}},
        {"temperature_monthly","Temperature per month (WorldClim)","Climate","cog","cogdata:worldclim/wc2.1_30s_tavg_12m_cog.tif","C","Average temperature per month (WorldClim 2.1).",{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}},
        {"radiation_monthly","Solar radiation per month (WorldClim)","Climate","cog","cogdata:worldclim/wc2.1_30s_srad_12m_cog.tif","kJ/m2/day","Average solar radiation per month (WorldClim 2.1).",{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}},
        {"vapour_monthly","Water vapour pressure per month (WorldClim)","Climate","cog","cogdata:worldclim/wc2.1_30s_vapr_12m_cog.tif","kPa","Average water vapour pressure per month (WorldClim 2.1).",{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}},
        {"wind_monthly","Wind speed per month (WorldClim)","Climate","cog","cogdata:worldclim/wc2.1_30s_wind_12m_cog.tif","m/s","Average wind speed per month (WorldClim 2.1).",{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}},
        {"glofas_rp_bands","River discharge return periods (bands)","Hydrology","cog","https://cogtif.fastflood.workers.dev/glofas_rp_v5.tif","m3/s","GloFAS discharge: bands 4-11 15%, 12-19 median, 20-27 85% for 1.5, 2, 5, 10, 20, 50, 100, 200 years.",{}}
    };
    return s;
}

inline const FHDataSource * FHFindDataSource(const std::string & id)
{
    for(const FHDataSource & d : FHDataSources())
    {
        if(d.id == id || d.title == id || d.source == id)
        {
            return &d;
        }
    }
    return nullptr;
}

// the gdal path of a geotiff on a url; cogdata:path is a file of the FastHazard climate data (with the session token)
inline std::string FHVsiPath(const std::string & url)
{
    if(url.rfind("cogdata:",0) == 0)
    {
        return "/vsicurl/" + FFCogUrl(g_cog_base_url,"",url.substr(8),FHDataToken());
    }
    return url.rfind("/vsi",0) == 0? url : "/vsicurl/" + url;
}

// the url and the token of a cloud optimized geotiff (cogdata:path files of FastHazard need the token of the account)
inline void FHCogUrl(const std::string & source, std::string & url, std::string & token)
{
    token = FHDataToken();
    if(source.rfind("cogdata:",0) == 0)
    {
        url = FFCogUrl(g_cog_base_url,"",source.substr(8),token);
    }else
    {
        url = source.rfind("/vsicurl/",0) == 0? source.substr(9) : source;
    }
}

// a cloud optimized geotiff, opened once and kept (the header is read once)
inline std::shared_ptr<COG::COGTiff> FHOpenCog(const std::string & source, std::string & err)
{
    static std::mutex mtx;
    static std::map<std::string,std::shared_ptr<COG::COGTiff>> cache;
    std::string url, token;
    FHCogUrl(source,url,token);
    std::lock_guard<std::mutex> lock(mtx);
    auto it = cache.find(url);
    if(it != cache.end())
    {
        return it->second;
    }
    auto cog = std::make_shared<COG::COGTiff>(url,token);
    if(!cog->Initialize())
    {
        err = "Could not open " + source + " (check the connection and that you are signed in)";
        return nullptr;
    }
    cache[url] = cog;
    return cog;
}

// a point or box in longitude and latitude (or web mercator) in the coordinates of a file
inline void FHToCogCrs(const std::string & wkt, int from_epsg, double & x, double & y)
{
    OGRSpatialReference a, b;
    a.importFromEPSG(from_epsg);
    a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    if(wkt.empty() || b.importFromWkt(wkt.c_str()) != OGRERR_NONE)
    {
        return;
    }
    b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    OGRCoordinateTransformation * ct = OGRCreateCoordinateTransformation(&a,&b);
    if(ct != nullptr)
    {
        ct->Transform(1,&x,&y);
        OGRCoordinateTransformation::DestroyCT(ct);
    }
}

// a point in the coordinates of a file to longitude and latitude (or another epsg)
inline void FHFromCogCrs(const std::string & wkt, int to_epsg, double & x, double & y)
{
    OGRSpatialReference a, b;
    b.importFromEPSG(to_epsg);
    b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    if(wkt.empty() || a.importFromWkt(wkt.c_str()) != OGRERR_NONE)
    {
        return;
    }
    a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    OGRCoordinateTransformation * ct = OGRCreateCoordinateTransformation(&a,&b);
    if(ct != nullptr)
    {
        ct->Transform(1,&x,&y);
        OGRCoordinateTransformation::DestroyCT(ct);
    }
}

// the dataset for an area (web mercator meters), with about pixels cells across; bands as maps (caller owns them)
inline std::vector<GeoMapf *> FHFetchDataSource(const FHDataSource & d, const BoundingBox & area3857, int pixels, std::string & err)
{
    std::vector<GeoMapf *> out;
    std::string key = FHDataToken();
    double w = std::max(1.0,area3857.GetSizeX());
    double cell = w/std::max(16,pixels);
    try
    {
        if(d.kind == "dem" || d.kind == "tiles")
        {
            //the level of the tiles closest to the cell size (1 m to 1200 m)
            static const double res[] = {1,2.5,5,10,20,40,80,150,300,600,1200};
            int level = 0;
            for(int i = 0; i < 11; i++)
            {
                if(res[i] <= cell * 1.5)
                {
                    level = i;
                }
            }
            if(d.kind == "dem")
            {
                static const char * dres[] = {"10m","10m","10m","10m","20m","40m","80m","150m","300m","600m","1200m"};
                std::shared_ptr<GeoMapf> m = DownloadAndParseDEM(d.source,dres[level],area3857.GetMinX(),area3857.GetMaxY(),area3857.GetMaxX(),area3857.GetMinY(),key,"");
                if(m)
                {
                    out.push_back(m->GetCopy());
                }
            }else
            {
                out = DownloadAndParseRTMap(d.source,level,area3857.GetMinX(),area3857.GetMaxY(),area3857.GetMaxX(),area3857.GetMinY(),key,"");
            }
        }else
        {
            //a window of the cloud optimized geotiff (only the tiles of the area are downloaded)
            std::shared_ptr<COG::COGTiff> cog = FHOpenCog(d.source,err);
            if(!cog)
            {
                return out;
            }
            double x0 = area3857.GetMinX(), y0 = area3857.GetMaxY(), x1 = area3857.GetMaxX(), y1 = area3857.GetMinY();
            double cx[4] = {x0,x1,x0,x1}, cy[4] = {y0,y0,y1,y1};
            double mnx = 1e300, mxx = -1e300, mny = 1e300, mxy = -1e300;
            for(int k = 0; k < 4; k++)
            {
                FHToCogCrs(cog->GetProjection(),3857,cx[k],cy[k]);
                mnx = std::min(mnx,cx[k]); mxx = std::max(mxx,cx[k]);
                mny = std::min(mny,cy[k]); mxy = std::max(mxy,cy[k]);
            }
            int nx = std::max(16,pixels);
            int ny = std::max(16,(int)(nx * (mxy - mny)/std::max(1e-12,mxx - mnx)));
            for(int band = 1; band <= std::max(1,cog->GetBands()); band++)
            {
                std::shared_ptr<GeoMapf> m = cog->GetRegion(mnx,mxy,mxx,mny,nx,ny,-1,band);
                if(m)
                {
                    out.push_back(m->GetCopy());
                }
            }
        }
    }catch(...)
    {
        err = "Could not get " + d.title + " (check the connection and the key)";
    }
    if(out.empty() && err.empty())
    {
        err = "No data of " + d.title + " for the area";
    }
    return out;
}

// the values of all bands at a point (longitude, latitude), with their labels (cog sources)
inline bool FHDataSourceValues(const FHDataSource & d, double lon, double lat, std::vector<double> & values, std::vector<std::string> & labels, std::string & err)
{
    values.clear();
    labels.clear();
    if(d.kind != "cog")
    {
        //tiled data: a small window around the point
        double x = lon * 20037508.342789/180.0;
        double y = std::log(std::tan((90.0 + lat) * M_PI/360.0)) * 6378137.0;
        std::vector<GeoMapf *> m = FHFetchDataSource(d,BoundingBox(x - 200.0,x + 200.0,y - 200.0,y + 200.0),16,err);
        for(size_t i = 0; i < m.size(); i++)
        {
            values.push_back(m[i]->data[m[i]->nrRows()/2][m[i]->nrCols()/2]);
            labels.push_back("band " + std::to_string(i + 1));
            delete m[i];
        }
        return !values.empty();
    }
    std::shared_ptr<COG::COGTiff> cog = FHOpenCog(d.source,err);
    if(!cog)
    {
        return false;
    }
    double x = lon, y = lat;
    FHToCogCrs(cog->GetProjection(),4326,x,y);
    for(int b = 1; b <= std::max(1,cog->GetBands()); b++)
    {
        std::shared_ptr<GeoMapf> m = cog->GetPixel(x,y,b);
        double v = std::nan("");
        if(m && m->nrRows() > 0 && m->nrCols() > 0 && !pcr::isMV(m->data[0][0]))
        {
            v = m->data[0][0];
        }
        values.push_back(v);
        std::string label = (size_t)(b - 1) < d.band_labels.size()? d.band_labels[b - 1] : std::string();
        labels.push_back(label.empty()? "band " + std::to_string(b) : label);
    }
    bool any = false;
    for(double v : values)
    {
        any = any || std::isfinite(v);
    }
    if(!any)
    {
        err = "No values of " + d.title + " here";
    }
    return any;
}

// downloads the whole geotiff (cog sources) to a file
inline bool FHDownloadDataSource(const FHDataSource & d, const std::string & path, std::string & err)
{
    if(d.kind != "cog")
    {
        err = d.title + " is tiled data: fetch it for an area and save it from the data catalog";
        return false;
    }
    std::string url, token;
    FHCogUrl(d.source,url,token);
    if(CPLCopyFile(path.c_str(),("/vsicurl/" + url).c_str()) != 0)
    {
        err = "Could not download " + d.source;
        return false;
    }
    return true;
}

#endif // FHDATASOURCES_H
