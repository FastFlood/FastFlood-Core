//
// Created for FastNoise CLI
//

#ifndef FNMODELINPUT_H
#define FNMODELINPUT_H

#include <memory>
#include <optional>
#include <string>

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../geospatial/shape/shapefile.h"

struct FNInputs
{
    // Input rasters
    std::shared_ptr<GeoMapf> DEM = nullptr;          // Digital Elevation Model (bare ground)
    std::shared_ptr<GeoMapf> BH = nullptr;           // Building Height [m]
    std::shared_ptr<GeoMapf> CH = nullptr;           // Canopy / Forest Height [m]
    std::shared_ptr<GeoMapf> LU = nullptr;           // Land Use (ESA WorldCover)
    std::shared_ptr<GeoMapf> ROADS = nullptr;        // Road emission or intensity map
    std::shared_ptr<GeoMapf> ROAD_SPEED = nullptr;   // Road traffic speed map [km/h]
    std::shared_ptr<GeoMapf> TRANSIT = nullptr;      // Rail / transit emission map
    std::shared_ptr<GeoMapf> COMMERCIAL = nullptr;   // Commercial / retail noise map
    std::shared_ptr<GeoMapf> INDUSTRY = nullptr;     // Industrial / port noise map
    std::shared_ptr<GeoMapf> AIRPORTS = nullptr;     // Airport / aeroway noise map
    std::shared_ptr<GeoMapf> BARRIERS = nullptr;     // Noise barriers / screens height [m]
    std::shared_ptr<GeoMapf> GROUND_ABS = nullptr;   // Ground acoustic absorption [0.0 - 1.0]

    // Model parameters
    double traffic_flow = 10000.0;                  // Default 24h traffic volume (veh/day)
    double traffic_speed = 50.0;                    // Default reference speed (km/h)
    double heavy_vehicle_pct = 10.0;                // Heavy vehicle fraction [%] for kruispunt optrektoeslag
    double temp_c = 20.0;                           // Air temperature [deg C]
    double rh_pct = 70.0;                           // Relative humidity [%]
    double wind_speed = 0.0;                        // Wind speed [m/s]
    double wind_dir = 0.0;                          // Wind direction [deg]
    double receiver_height = 4.0;                   // Receiver height above ground [m] (default 4m)
    double background_noise = 35.0;                 // Background noise level [dBA]
    double max_distance = 2500.0;                    // Max calculation distance [m] (doubled from 400.0 m)
    std::string road_surface = "dab";               // Road surface type ("dab", "zoab", "klinkers")
    bool kruispunt_detection = true;                // Enable kruispunt detection
    int bounces = 2;                                // Number of facade reflection bounces (default 2)

    // Output rasters
    std::shared_ptr<GeoMapf> fn_ret_LDEN = nullptr;        // Day-Evening-Night noise level [dBA]
    std::shared_ptr<GeoMapf> fn_ret_LDAY = nullptr;        // Day period (07:00-19:00) noise level [dBA]
    std::shared_ptr<GeoMapf> fn_ret_LEVENING = nullptr;    // Evening period (19:00-23:00) noise level [dBA]
    std::shared_ptr<GeoMapf> fn_ret_LNIGHT = nullptr;      // Night period (23:00-07:00) noise level [dBA]
    std::shared_ptr<GeoMapf> fn_ret_SOURCES = nullptr;     // Noise source emission map [dBA]
    std::shared_ptr<GeoMapf> fn_ret_KRUISPUNTEN = nullptr; // Kruispunt acceleration correction [dBA]
    std::shared_ptr<GeoMapf> fn_ret_AIRPORTS = nullptr;    // Airport noise emission map [dBA]
    std::shared_ptr<GeoMapf> fn_ret_INDUSTRY = nullptr;    // Industrial noise emission map [dBA]
    std::shared_ptr<GeoMapf> fn_ret_BARRIERS = nullptr;    // Barriers map [m]
    std::shared_ptr<GeoMapf> fn_ret_REFLECTIONS = nullptr; // Facade reflection boost [dBA]
    std::shared_ptr<ShapeFile> fn_ret_STREETS = nullptr;  // Classified road network vector (for -streetout)

    std::string ff_input_token = "";
    std::string ff_input_out_dir = "";

    FNInputs() = default;

    FNInputs(const FNInputs& other)
    {
        this->operator=(other);
    }

    FNInputs& operator=(const FNInputs& other)
    {
        if (this != &other)
        {
            DEM = other.DEM;
            BH = other.BH;
            CH = other.CH;
            LU = other.LU;
            ROADS = other.ROADS;
            ROAD_SPEED = other.ROAD_SPEED;
            TRANSIT = other.TRANSIT;
            COMMERCIAL = other.COMMERCIAL;
            INDUSTRY = other.INDUSTRY;
            AIRPORTS = other.AIRPORTS;
            BARRIERS = other.BARRIERS;
            GROUND_ABS = other.GROUND_ABS;

            traffic_flow = other.traffic_flow;
            traffic_speed = other.traffic_speed;
            heavy_vehicle_pct = other.heavy_vehicle_pct;
            temp_c = other.temp_c;
            rh_pct = other.rh_pct;
            wind_speed = other.wind_speed;
            wind_dir = other.wind_dir;
            receiver_height = other.receiver_height;
            background_noise = other.background_noise;
            max_distance = other.max_distance;
            road_surface = other.road_surface;
            kruispunt_detection = other.kruispunt_detection;
            bounces = other.bounces;

            fn_ret_LDEN = other.fn_ret_LDEN;
            fn_ret_LDAY = other.fn_ret_LDAY;
            fn_ret_LEVENING = other.fn_ret_LEVENING;
            fn_ret_LNIGHT = other.fn_ret_LNIGHT;
            fn_ret_SOURCES = other.fn_ret_SOURCES;
            fn_ret_KRUISPUNTEN = other.fn_ret_KRUISPUNTEN;
            fn_ret_AIRPORTS = other.fn_ret_AIRPORTS;
            fn_ret_INDUSTRY = other.fn_ret_INDUSTRY;
            fn_ret_BARRIERS = other.fn_ret_BARRIERS;
            fn_ret_REFLECTIONS = other.fn_ret_REFLECTIONS;
            fn_ret_STREETS = other.fn_ret_STREETS;

            ff_input_token = other.ff_input_token;
            ff_input_out_dir = other.ff_input_out_dir;
        }
        return *this;
    }
};

#endif // FNMODELINPUT_H
