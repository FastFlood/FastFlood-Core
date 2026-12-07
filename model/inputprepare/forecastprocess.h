#ifndef FORECASTPROCESS_H
#define FORECASTPROCESS_H

#include "map/map.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "iogdal.h"
#include "../geospatial/map/algorithms.h"
#include "../web/cogtif/cogtif.h"
#include "fferror.h"
#include "map/map.h"
#include "cl/clargparser.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../algorithms/rasteralgorithms/gridboundary.h"
#include "../geospatial/shape/shapefile.h"
#include "../util/datetime.h"
#include "projtools.h"
#include "../math/quantile.h"
#include "rasteralgorithms/datafill.h"
#include "rasteralgorithms/rasterblend.h"
#include "rasteralgorithms/catchments.h"
#include "rasteralgorithms/vectorize.h"
#include <mutex>
#include "../web/gendownload.h"
#include "../algorithms/soil/soilstats.h"
#include "listhelpers.h"
#include "spline.h"
inline std::vector<std::shared_ptr<GeoMapf>> GetLUManningMaps(std::shared_ptr<GeoMapf> DEM, std::string token, std::string customurl = "")
{
    std::shared_ptr<GeoMapf> lu_res;
    std::shared_ptr<GeoMapf> man_res;

    FF::coutI << "Download land use" << std::endl;
    std::vector<GeoMapf *> bands = GetAndWarpRTMap(DEM.get(),"lu",{12,11,10,9,8,7,6},token,"nearest",false, 1e-30, customurl,true);

    if(bands.size() == 0)
    {
        for(int i = 0; i < bands.size(); i++)
        {
            delete bands[i];
        }
        FF::coutE << "Error during land use download, no bands found " << std::endl;
        return {};
    }

    //reference table
    std::vector<int> classes = {0,10,20,30,40,50,60,70,80,90,95,100};
    std::vector<double> mannings = {0.06,0.12,0.1,
                                    0.03,0.05,0.02,
                                    0.01,0.01,0.01,
                                    0.09,0.11,0.07};

    //get first band
    GeoMapf * lu = bands[0];
    lu_res = std::shared_ptr<GeoMapf>(lu);

    man_res = std::shared_ptr<GeoMapf>(FillRasterClassValues(lu,classes, mannings,0.04));
    FF::coutI<< "Land use information set" << std::endl;

    return {lu_res, man_res};
}

inline std::vector<std::shared_ptr<GeoMapf>> GetSoilMaps(std::shared_ptr<GeoMapf> DEM, std::string token, std::string customurl = "")
{

    std::cout << "do infil "<< std::endl;
    std::vector<GeoMapf *> d_silt = GetAndWarpRTMap(DEM.get(),"soilprop_l2_silt",{9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_sand = GetAndWarpRTMap(DEM.get(),"soilprop_l2_sand",{9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    //std::vector<GeoMapf *> d_clay = GetAndWarpRTMap(DEM.get(),"soilprop_clay",{10,9,8,7,6,5},g_input.ff_input_token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_gravel = GetAndWarpRTMap(DEM.get(),"soilprop_l2_gravel",{9,8,7,6,5},token,"bicubic",true,1e-30,customurl);
    std::vector<GeoMapf *> d_organic = GetAndWarpRTMap(DEM.get(),"soilprop_l2_organic",{9,8,7,6,5},token,"bicubic",true,1e-30,customurl);

    std::vector<GeoMapf *> d_ksat = GetAndWarpRTMap(DEM.get(),"ksat",{9,8,7,6,5},token,"bicubic",true,1e-30,customurl);

    if(d_silt.size() == 0 || d_sand.size() == 0 || d_gravel.size() == 0  || d_organic.size() == 0 || d_ksat.size() == 0)
    {
        Safe_Delete_MapVector(d_silt);
        Safe_Delete_MapVector(d_sand);
        Safe_Delete_MapVector(d_gravel);
        Safe_Delete_MapVector(d_organic);
        FF::coutE << "Error during infiltration download, no bands found for soil properties" << std::endl;
        return {};
    }

    std::shared_ptr<GeoMapf> in_clay = DEM->GetCopySP0();
    for(int r = 0; r < DEM->nrRows();r++)
    {
        for(int c = 0; c < DEM->nrCols();c++)
        {
            if (pcr::isMV(d_ksat[0]->data[r][c])) {
                d_ksat[0]->data[r][c] = 5.0;
            }
            in_clay->data[r][c] = std::max(0.0f,std::min(100.0f,(100.0f - d_silt[0]->data[r][c] - d_sand[0]->data[r][c])));
            if(in_clay->data[r][c] == 100.0f)
            {
                in_clay->data[r][c] = 30.0;
                d_sand[0]->data[r][c] = 30.0;
                d_silt[0]->data[r][c] = 40.0;
            }

        }
    }

    std::shared_ptr<GeoMapf> ret_ksat = DEM->GetCopySP0();
    std::shared_ptr<GeoMapf> ret_theta = DEM->GetCopySP0();

    SaxtonKSat_corrected( ret_ksat->data[0],ret_theta->data[0], d_silt[0]->data[0], in_clay->data[0], d_organic[0]->data[0],DEM->nrCols(), DEM->nrRows(), DEM->cellSizeX(), 1.0 );


    return {std::shared_ptr<GeoMapf>(d_ksat[0])/*ret_ksat*/,ret_theta,in_clay,std::shared_ptr<GeoMapf>(d_silt[0]),std::shared_ptr<GeoMapf>(d_sand[0]),std::shared_ptr<GeoMapf>(d_organic[0]),std::shared_ptr<GeoMapf>(d_gravel[0])};
}


inline std::vector<std::vector<float>> GetClimateData(std::shared_ptr<GeoMapf> DEM,std::string token, std::vector<std::string> &prefixes, std::string customurl = "")
{
    std::vector<GeoMapf *> clim_q50 = DownloadAndParseGlobalTiled("CMIP_median",20,DEM.get(),token,1.0,customurl);
    std::vector<GeoMapf *> clim_q85 = DownloadAndParseGlobalTiled("CMIP_q85",20,DEM.get(),token,1.0,customurl);
    std::vector<GeoMapf *> clim_q15 = DownloadAndParseGlobalTiled("CMIP_q15",20,DEM.get(),token,1.0,customurl);

    if(!(clim_q50.size() == 144 && clim_q85.size() == 144 && clim_q15.size() == 144))
    {
        FF::coutE << "fatal download error for climate data, closing" << std::endl;
        return {};
    }
    if(AnyNullPtr(clim_q50) || AnyNullPtr(clim_q50) || AnyNullPtr(clim_q50))
    {
        SafeDeleteList(clim_q50);
        SafeDeleteList(clim_q15);
        SafeDeleteList(clim_q85);
        FF::coutE << "fatal download error for climate data, closing" << std::endl;
        return {};
    }

    std::vector<int> periods_int = {2030,2040,2050,2065,2080};
    std::vector<float> data_q15;
    std::vector<float> data_q50;
    std::vector<float> data_q85;


    for(int i = 0; i < 4; i++) // scenario
    {
        for(int j = 0; j < 3; j++) //g_input.duration
        {
            for(int k = 0; k < 4; k++) // return period
            {
                int index_2030 = i * 3*4*3 + j * 4 * 3 + k * 3 + 0;
                int index_2050 = i * 3*4*3 + j * 4 * 3 + k * 3 + 1;
                int index_2080 = i * 3*4*3 + j * 4 * 3 + k * 3 + 2;

                std::vector<double> x = {2030.0,2050.0,2080.0};
                std::vector<double> yq15 = {GetGlobalWGSTiledMapAverage(clim_q15[index_2030],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q15[index_2050],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q15[index_2080],DEM)};
                std::vector<double> yq50 = {GetGlobalWGSTiledMapAverage(clim_q50[index_2030],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q50[index_2050],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q50[index_2080],DEM)};
                std::vector<double> yq85 = {GetGlobalWGSTiledMapAverage(clim_q85[index_2030],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q85[index_2050],DEM),
                                        GetGlobalWGSTiledMapAverage(clim_q85[index_2080],DEM)};

                spline sq15(x,yq15);
                spline sq50(x,yq50);
                spline sq85(x,yq85);
                for(int l = 0; l < 5; l++) // period
                {
                    int index = i * 3*4*3 + j * 4 * 3 + k * 3 + l;
                    double val_q15 = sq15((double)(periods_int[l]));
                    double val_q50 = sq50((double)(periods_int[l]));
                    double val_q85 = sq85((double)(periods_int[l]));

                    data_q15.push_back(val_q15);
                    data_q50.push_back(val_q50);
                    data_q85.push_back(val_q85);

                    std::string pref= g_options_climate_scenario[i] + ","+g_options_climate_duration[j] +","+ g_options_climate_rp[k] + "," + to_string<int>(periods_int[l]) + ",";
                    prefixes.push_back(pref);

                }
            }
        }
    }

    SafeDeleteList(clim_q50);
    SafeDeleteList(clim_q15);
    SafeDeleteList(clim_q85);

    return {data_q15,data_q50, data_q85};
}


inline std::vector<std::vector<float>> GetIDFData(std::shared_ptr<GeoMapf> DEM,std::string token, std::vector<std::string> &prefixes, std::vector<std::string> & columns,std::string customurl = "")
{
    std::vector<GeoMapf *> idf = DownloadAndParseGlobalTiled("RPGEVNEW",40,DEM.get(),token, 1.0,customurl);
    std::vector<std::vector<float>> data_idf_all;
    for(int i = 0; i < g_options_designstorm_rp.size(); i++)
    {
        prefixes.push_back( g_options_designstorm_rp[i] + "y");
        data_idf_all.push_back(std::vector<float>());
    }
    for(int i = 0; i < g_options_designstorm_dur.size(); i++)
    {
        columns.push_back(g_options_designstorm_dur[i]+"h,");
    }
    for(int i = 0; i < g_options_designstorm_rp.size(); i++)
    {
        for(int j = 0; j < g_options_designstorm_dur.size(); j++)
        {
            unsigned int index = i * g_options_designstorm_dur.size() + j;
            GeoMapf * target = idf[index];
            double avg = GetGlobalWGSTiledMapAverage(target,DEM) / std::stod(g_options_designstorm_dur[j]);
            data_idf_all[i].push_back(avg);
        }
    }
    SafeDeleteList(idf);

    return data_idf_all;
}


#endif // FORECASTPROCESS_H
