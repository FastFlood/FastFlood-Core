#ifndef FF_NATIONALDEM_H
#define FF_NATIONALDEM_H

#include <filesystem>
#include <vector>
#include <memory>
#include "map/map.h"

/*
 * National elevation models: the countries a domain can overlap with, and the finest national elevation model for them.
 */

inline std::vector<int> GetPossibleCountryIDS(std::shared_ptr<GeoMapf> m)
{
    float ulx = m->west();
    float uly = m->north();
    float brx = ulx + ((float)m->nrCols()) * m->cellSizeX();
    float bry = uly + ((float)m->nrRows()) * m->cellSizeY();

    std::vector<int> countries;
    // Check if inputs look like geographic degrees (|coord| <= 360)

    // Variables for projected corners (meters)
   double x_ul_m = 0.0, y_ul_m = 0.0;
   double x_br_m = 0.0, y_br_m = 0.0;


   if (true) {

        GeoProjection from = m->GetProjection();
        GeoProjection to = GeoProjection::GetFromEPSG(4326);

        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);

        if(tr )
        {
            LSMVector2 p1 = tr->Transform(LSMVector2(ulx,uly));
            LSMVector2 p2 = tr->Transform(LSMVector2(brx,bry));
            x_ul_m = p1.x;
            y_ul_m = p1.y;
            x_br_m = p2.x;
            y_br_m = p2.y;

        }else
        {

            x_ul_m = ulx;
            y_ul_m = uly;
            x_br_m = brx;
            y_br_m = bry;
        }
    }else
    {
       x_ul_m = ulx;
       y_ul_m = uly;
       x_br_m = brx;
       y_br_m = bry;
    }

    //Get Nationality shapefile

    //try to read 3x3 pixels based on corner coordinates

    float x = 0.5 *(x_ul_m + x_br_m);
    float y = 0.5 *(y_ul_m + y_br_m);

    int r = 1800 - 1 - (900 + y/0.1);
    int c = 1800 + x/0.1;

    if( r < 0 || c < 0 || r >= 1800 || c >= 3600)
    {
        return countries;
    }
    r = std::max(1,std::min(r,1798));
    c = std::max(1,std::min(c,3598));

    std::shared_ptr<GeoMapf> pixels;
    pixels = std::shared_ptr<GeoMapf>(new GeoMapf(0,3,3,0,0,1.0,1.0));
    //the country map: next to the program (as installed, and in the build), else in the working folder. Only a file
    //that is there is opened: opening a missing one logs an error, and a logged error makes the run end as failed
    //(also when the other place had the map)
    {
        std::string found;
        for(const std::string & candidate : {getExecutableDirectory() + "/country_compress_byte_v3.tif",std::string("country_compress_byte_v3.tif")})
        {
            std::error_code ec;
            if(std::filesystem::exists(candidate,ec))
            {
                found = candidate;
                break;
            }
        }
        if(found.empty())
        {
            FF::coutI << "Could not find the country map (country_compress_byte_v3.tif) next to the program or in the working folder: no national elevation" << std::endl;
            return countries;
        }
        readRasterPixels(found,pixels,c,r,3,3,0);
    }



    //now find out if we overlap with countries that have a special dem


    for(int r = 0; r < 3; r++)
    {
        for(int c= 0; c < 3; c++)
        {
            if(!pcr::isMV(pixels->data[r][c]))
            {

                int val = pixels->data[r][c];
               //check val
                bool found =false;
                for(int i = 0; i< countries.size(); i++)
                {
                    if(countries[i] == val)
                    {
                        found = true;
                        break;
                    }
                }
                if(!found)
                {
                    countries.push_back(val);
                }
            }
        }
    }

    return countries;

}

inline float GetDomainHighestNDEMDetail(std::vector<int> countries)
{

    float res_max = 20;
    for(int i = 0; i < g_ndem_list.size() ; i++)
    {
        bool contains = std::any_of(countries.begin(), countries.end(),
                                        [i](int n) { return n == g_ndem_list[i].country_id; });

        if(contains)
        {
            res_max = std::min(res_max,g_ndem_list[i].highest_res);
        }
    }

    return res_max;
}

#endif // FF_NATIONALDEM_H
