#ifndef FASTMODELDATA_H
#define FASTMODELDATA_H

#include <memory>
#include <vector>
#include <string>
#include "map/map.h"


struct FastModelLandUseData {
    std::shared_ptr<GeoMapf> lu;
    std::shared_ptr<GeoMapf> manning;
    bool isLUDef = false;
};

struct FastModelSoilData {
    std::shared_ptr<GeoMapf> infiltration;
    std::shared_ptr<GeoMapf> thetas;
    std::shared_ptr<GeoMapf> soilclay;
    std::shared_ptr<GeoMapf> soilsilt;
    std::shared_ptr<GeoMapf> soilsand;
    std::shared_ptr<GeoMapf> soilorganic;
    std::shared_ptr<GeoMapf> soilgravel;
};

struct FastModelSoilMoistureStats {
    std::shared_ptr<GeoMapf> sm_mean = nullptr;       // Annual mean volumetric soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> sm_min = nullptr;        // Annual minimum (driest month) soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> sm_max = nullptr;        // Annual maximum (wettest month) soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> sm_var = nullptr;        // Seasonal range (max - min) [m3/m3]
    std::shared_ptr<GeoMapf> sm_quantile = nullptr;   // Target quantile soil moisture (e.g. q_sm) [m3/m3]
    std::vector<std::shared_ptr<GeoMapf>> sm_monthly; // 12 monthly soil moisture rasters (Jan-Dec) [m3/m3]
};

// Functions to fetch data
std::shared_ptr<FastModelLandUseData> FetchFastModelLandUseData(std::shared_ptr<GeoMapf> ref_map, const std::string& token, const std::string& customurl);
std::shared_ptr<FastModelSoilData> FetchFastModelSoilData(std::shared_ptr<GeoMapf> ref_map, const std::string& token, const std::string& customurl);
std::shared_ptr<GeoMapf> FetchFastModelSoilMoistureData(std::shared_ptr<GeoMapf> ref_map, std::shared_ptr<GeoMapf> dem, double q_sm, const std::string& token, const std::string& customurl);
std::shared_ptr<FastModelSoilMoistureStats> FetchFastModelSoilMoistureMonthlyStats(std::shared_ptr<GeoMapf> ref_map, std::shared_ptr<GeoMapf> dem, double q_sm, const std::string& token, const std::string& customurl);
std::shared_ptr<GeoMapf> FetchFastModelSoilDepthData(std::shared_ptr<GeoMapf> ref_map, const std::string& token, const std::string& customurl);

#endif // FASTMODELDATA_H
