#ifndef FLOODMODELCALLS_H
#define FLOODMODELCALLS_H

#include "map/map.h"
#include "shape/shapefile.h"
#include "../web/download.h"
#include "../web/gendownload.h"
#include "../web/demdownload.h"
#include "shape/boundingbox.h"

inline cTMapf * GetFastFloodDEM(BoundingBox b, float res, std::string dem_name = "cop30")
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
    std::shared_ptr<cTMapf> demh =  DownloadAndParseDEM(dem_name,select_res,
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


inline cTMapf * GetFastFloodManning(cTMapf* DEM)
{
    std::string customurl = "";
    std::string token = "";
    std::vector<cTMapf *> bands = GetAndWarpRTMap(DEM,"lu",{12,11,10,9,8,7,6},token,"nearest",false, 1e-30, customurl);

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
    cTMapf * lu = bands[0];
    cTMapf *MANNING = FillRasterClassValues(lu,classes, mannings,0.04);


    delete lu;
    return MANNING;
}
inline cTMapf * GetFastFloodKSat(cTMapf* DEM)
{
    std::string customurl = "";
    std::string token = "";
    std::vector<cTMapf *> d_silt = GetAndWarpRTMap(DEM,"soilprop_l2_silt",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<cTMapf *> d_sand = GetAndWarpRTMap(DEM,"soilprop_l2_sand",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    //std::vector<cTMapf *> d_clay = GetAndWarpRTMap(DEM.get(),"soilprop_clay",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<cTMapf *> d_gravel = GetAndWarpRTMap(DEM,"soilprop_l2_gravel",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<cTMapf *> d_organic = GetAndWarpRTMap(DEM,"soilprop_l2_organic",{10,9,8,7,6,5},token,"bicubic",true,1e-30,customurl);

    if(d_silt.size() == 0 || d_sand.size() == 0 || d_gravel.size() == 0  || d_organic.size() == 0)
    {
        Safe_Delete_MapVector(d_silt);
        Safe_Delete_MapVector(d_sand);
        Safe_Delete_MapVector(d_gravel);
        Safe_Delete_MapVector(d_organic);
        FF::coutE << "Error during infiltration download, no bands found for soil properties" << std::endl;
        throw 1;
    }

    std::shared_ptr<cTMapf> in_clay = DEM->GetCopySP0();
    for(int r = 0; r < DEM->nrRows();r++)
    {
        for(int c = 0; c < DEM->nrCols();c++)
        {
            in_clay->data[r][c] = std::max(0.0f,std::min(100.0f,(100.0f - d_silt[0]->data[r][c] - d_sand[0]->data[r][c])));
        }
    }

    cTMapf* ret_ksat = DEM->GetCopy0();
    cTMapf* ret_theta = DEM->GetCopy0();

    SaxtonKSat_corrected( ret_ksat->data[0],ret_theta->data[0], d_silt[0]->data[0], in_clay->data[0], d_organic[0]->data[0],DEM->nrCols(), DEM->nrRows(), DEM->CellSizeXApproximateMeters(), 1.0 );

    delete ret_theta;

    Safe_Delete_MapVector(d_silt);
    Safe_Delete_MapVector(d_sand);
    Safe_Delete_MapVector(d_gravel);
    Safe_Delete_MapVector(d_organic);


    /*
    g_input.INFILTRATION = ret_ksat;
    g_input.THETAS = ret_theta;

    g_input.SOILCLAY = std::shared_ptr<cTMapf>(in_clay);
    g_input.SOILSILT = std::shared_ptr<cTMapf>(d_silt[0]);
    g_input.SOILSAND = std::shared_ptr<cTMapf>(d_sand[0]);
    g_input.SOILORGANIC = std::shared_ptr<cTMapf>(d_organic[0]);
    g_input.SOILGRAVEL = std::shared_ptr<cTMapf>(d_gravel[0]);*/

    return ret_ksat;
}
/*
inline cTMapf * GetFastFloodSoilMoisture(cTMapf* DEM, int month)
{

    return nullptr;
}
inline ShapeFile* GetFastFloodChannels(cTMapf * DEM, float a, float b, float c, float d, float mincs)
{



    return nullptr;
}
inline ShapeFile* GetFastFloodDischargeConditionsDam(cTMapf * DEM, float quantile)
{


    return nullptr;
}

inline ShapeFile* GetFastFloodDischargeConditions(cTMapf * DEM)
{


    return nullptr;
}

inline cTMapf *GetFastFloodCalibrationFloodExtent(cTMapf * DEM)
{


    return nullptr;
}
inline cTMapf *GetFastFloodCalibrationDischarge(cTMapf * DEM, ShapeFile * channels)
{


    return nullptr;
}

inline std::vector<cTMapf*> GetFastFloodRainfallCharacteristics(std::vector<cTMapf*> maps, float dt, float peakperc = 0.8)
{

    return nullptr;
}

inline std::vector<cTMapf*> GetFastFloodRainfallForecast(std::string date, float t_start, float t_end)
{

    return nullptr;
}


inline cTMapf*GetFastFloodDesignStorm()
{

    return nullptr;
}


inline cTMapf*GetFastFloodDesignSurge()
{

    return nullptr;
}

inline cTMapf*GetFastFloodClimateTrend()
{

    return nullptr;
}

inline cTMapf* GetFastFloodExposureData()
{

    return nullptr;
}

inline std::vector<cTMapf*> FastFloodModelRun(
inline std::vector<cTMapf*> FastFlood(cTMapf * DEM, float Rain, float manning = 0.06, float ksat = 0.0)
{


    return {nullptr};
}
inline std::vector<cTMapf*> FastFlood(cTMapf * DEM, cTMapf * Rain, float manning = 0.06, float ksat = 0.0)
{

    return {nullptr};
}
inline std::vector<cTMapf*> FastFlood(cTMapf * DEM, float Rain,  cTMapf* Manning, cTMapf *Ksat)
{

    return {nullptr};
}

inline std::vector<cTMapf*> FastFlood(cTMapf * DEM,  cTMapf * Rain, float manning, float Ksat,ShapeFile * DischargeConditions)
{

    return {nullptr};
}
inline std::vector<cTMapf*> FastFlood(cTMapf * DEM,  cTMapf * Rain, cTMapf* Manning, cTMapf *Ksat,ShapeFile * DischargeConditions)
{
    return {nullptr};
}
inline std::vector<cTMapf*> FastFlood(cTMapf * DEM, cTMapf * Rain,  cTMapf* Manning, cTMapf *Ksat,ShapeFile * DischargeConditions, ShapeFile * Channels, ShapeFile * barriers, ShapeFile * adaptations)
{

    return {nullptr};
}
inline std::vector<cTMapf*> FastFloodForecast(BoundingBox b, float res)
{

    return {nullptr};

}
inline std::vector<cTMapf*> FastFloodDamBreak(BoundingBox b, float res, float quantile)
{

    return {nullptr};
}
inline std::vector<cTMapf*> FastFloodHazard(BoundingBox b, float res, float rp)
{

    return {nullptr};
}
inline std::vector<cTMapf*> FastFloodHazardClimate(BoundingBox b, float res, float rp, float year, std::string scenario)
{

    return {nullptr};
}


inline std::vector<float> CalibrateFastFlood(cTMapf * DEM, cTMapf* Manning, cTMapf *Ksat,ShapeFile * DischargeConditions, ShapeFile * Channels, ShapeFile * barriers, Shapefile * adaptations, cTMapf * fe, cTMapf * q)
{

    return {nullptr};
}

inline cTMapf* FastFloodRefine(cTMap * flood_lr, cTMap * dem_hr)
{

    return {nullptr};
}*/


#endif // FLOODMODELCALLS_H
