#ifndef FLOODMODELCALLS_H
#define FLOODMODELCALLS_H

#include "map/map.h"
#include "shape/shapefile.h"
#include "../web/download.h"
#include "../web/gendownload.h"
#include "../web/demdownload.h"
#include "shape/boundingbox.h"

inline GeoMapf * GetFastFloodDEM(BoundingBox b, float res, std::string dem_name = "cop30")
{

    std::string customurl = "";
    std::string token = "";
    //check dem_name

    float ulx = b.GetMinX();
    float uly = b.GetMaxY();
    float brx = b.GetMaxX();
    float bry = b.GetMinY();

    std::string select_res = "20m";
    //check resolution, find closest one
    std::shared_ptr<GeoMapf> demh =  DownloadAndParseDEM(dem_name,select_res,
                                ulx,
                                uly,
                                brx,
                                bry,token, customurl);

    if(demh == nullptr)
    {
        FF_ERROR("Could not download the elevation data for the provided region and dataset name");
        return nullptr;
    }
    //(the caller, the script, owns the map)
    return demh->GetCopy();
}


inline GeoMapf * GetFastFloodManning(GeoMapf* DEM)
{
    std::string customurl = "";
    std::string token = "";
    std::vector<GeoMapf *> bands = GetAndWarpRTMap(DEM,"lu",{12,11,10,9,8,7,6},token,"nearest",false, 1e-30, customurl);

    if(bands.size() == 0)
    {
        FF::coutE << "Error during land use download, no bands found " << std::endl;
        throw 1;
    }

    //reference table
    std::vector<int> classes = {0,10,20,30,40,50,60,70,80,90,95,100};
    std::vector<double> mannings = {0.06,0.12,0.1,
                                    0.03,0.05,0.02,
                                    0.01,0.01,0.01,
                                    0.09,0.11,0.07};

    //get first band
    GeoMapf * lu = bands[0];
    GeoMapf *MANNING = FillRasterClassValues(lu,classes, mannings,0.04);


    delete lu;
    return MANNING;
}
inline GeoMapf * GetFastFloodKSat(GeoMapf* DEM)
{
    std::string customurl = "";
    std::string token = "";
    std::vector<GeoMapf *> d_silt = GetAndWarpRTMap(DEM,"soilprop_l2_silt",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_sand = GetAndWarpRTMap(DEM,"soilprop_l2_sand",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    //std::vector<GeoMapf *> d_clay = GetAndWarpRTMap(DEM.get(),"soilprop_clay",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_gravel = GetAndWarpRTMap(DEM,"soilprop_l2_gravel",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_organic = GetAndWarpRTMap(DEM,"soilprop_l2_organic",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);

    if(d_silt.size() == 0 || d_sand.size() == 0 || d_gravel.size() == 0  || d_organic.size() == 0)
    {
        Safe_Delete_MapVector(d_silt);
        Safe_Delete_MapVector(d_sand);
        Safe_Delete_MapVector(d_gravel);
        Safe_Delete_MapVector(d_organic);
        FF::coutE << "Error during infiltration download, no bands found for soil properties" << std::endl;
        throw 1;
    }

    std::shared_ptr<GeoMapf> in_clay = DEM->GetCopySP0();
    for(int r = 0; r < DEM->nrRows();r++)
    {
        for(int c = 0; c < DEM->nrCols();c++)
        {
            in_clay->data[r][c] = std::max(0.0f,std::min(100.0f,(100.0f - d_silt[0]->data[r][c] - d_sand[0]->data[r][c])));
        }
    }

    GeoMapf* ret_ksat = DEM->GetCopy0();
    GeoMapf* ret_theta = DEM->GetCopy0();

    SaxtonKSat_corrected( ret_ksat->data[0],ret_theta->data[0], d_silt[0]->data[0], in_clay->data[0], d_organic[0]->data[0],DEM->nrCols(), DEM->nrRows(), DEM->CellSizeXApproximateMeters(), 1.0 );

    delete ret_theta;

    Safe_Delete_MapVector(d_silt);
    Safe_Delete_MapVector(d_sand);
    Safe_Delete_MapVector(d_gravel);
    Safe_Delete_MapVector(d_organic);


    /*
    g_input.INFILTRATION = ret_ksat;
    g_input.THETAS = ret_theta;

    g_input.SOILCLAY = std::shared_ptr<GeoMapf>(in_clay);
    g_input.SOILSILT = std::shared_ptr<GeoMapf>(d_silt[0]);
    g_input.SOILSAND = std::shared_ptr<GeoMapf>(d_sand[0]);
    g_input.SOILORGANIC = std::shared_ptr<GeoMapf>(d_organic[0]);
    g_input.SOILGRAVEL = std::shared_ptr<GeoMapf>(d_gravel[0]);*/

    return ret_ksat;
}
/*
inline GeoMapf * GetFastFloodSoilMoisture(GeoMapf* DEM, int month)
{

    return nullptr;
}
inline ShapeFile* GetFastFloodChannels(GeoMapf * DEM, float a, float b, float c, float d, float mincs)
{



    return nullptr;
}
inline ShapeFile* GetFastFloodDischargeConditionsDam(GeoMapf * DEM, float quantile)
{


    return nullptr;
}

inline ShapeFile* GetFastFloodDischargeConditions(GeoMapf * DEM)
{


    return nullptr;
}

inline GeoMapf *GetFastFloodCalibrationFloodExtent(GeoMapf * DEM)
{


    return nullptr;
}
inline GeoMapf *GetFastFloodCalibrationDischarge(GeoMapf * DEM, ShapeFile * channels)
{


    return nullptr;
}

inline std::vector<GeoMapf*> GetFastFloodRainfallCharacteristics(std::vector<GeoMapf*> maps, float dt, float peakperc = 0.8)
{

    return nullptr;
}

inline std::vector<GeoMapf*> GetFastFloodRainfallForecast(std::string date, float t_start, float t_end)
{

    return nullptr;
}


inline GeoMapf*GetFastFloodDesignStorm()
{

    return nullptr;
}


inline GeoMapf*GetFastFloodDesignSurge()
{

    return nullptr;
}

inline GeoMapf*GetFastFloodClimateTrend()
{

    return nullptr;
}

inline GeoMapf* GetFastFloodExposureData()
{

    return nullptr;
}

inline std::vector<GeoMapf*> FastFloodModelRun(
inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM, float Rain, float manning = 0.06, float ksat = 0.0)
{


    return {nullptr};
}
inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM, GeoMapf * Rain, float manning = 0.06, float ksat = 0.0)
{

    return {nullptr};
}
inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM, float Rain,  GeoMapf* Manning, GeoMapf *Ksat)
{

    return {nullptr};
}

inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM,  GeoMapf * Rain, float manning, float Ksat,ShapeFile * DischargeConditions)
{

    return {nullptr};
}
inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM,  GeoMapf * Rain, GeoMapf* Manning, GeoMapf *Ksat,ShapeFile * DischargeConditions)
{
    return {nullptr};
}
inline std::vector<GeoMapf*> FastFlood(GeoMapf * DEM, GeoMapf * Rain,  GeoMapf* Manning, GeoMapf *Ksat,ShapeFile * DischargeConditions, ShapeFile * Channels, ShapeFile * barriers, ShapeFile * adaptations)
{

    return {nullptr};
}
inline std::vector<GeoMapf*> FastFloodForecast(BoundingBox b, float res)
{

    return {nullptr};

}
inline std::vector<GeoMapf*> FastFloodDamBreak(BoundingBox b, float res, float quantile)
{

    return {nullptr};
}
inline std::vector<GeoMapf*> FastFloodHazard(BoundingBox b, float res, float rp)
{

    return {nullptr};
}
inline std::vector<GeoMapf*> FastFloodHazardClimate(BoundingBox b, float res, float rp, float year, std::string scenario)
{

    return {nullptr};
}


inline std::vector<float> CalibrateFastFlood(GeoMapf * DEM, GeoMapf* Manning, GeoMapf *Ksat,ShapeFile * DischargeConditions, ShapeFile * Channels, ShapeFile * barriers, Shapefile * adaptations, GeoMapf * fe, GeoMapf * q)
{

    return {nullptr};
}

inline GeoMapf* FastFloodRefine(GeoMap * flood_lr, GeoMap * dem_hr)
{

    return {nullptr};
}*/


#endif // FLOODMODELCALLS_H
