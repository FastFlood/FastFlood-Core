#ifndef FF_NATIONALDEM_H
#define FF_NATIONALDEM_H

#include <filesystem>
#include <string>
#include <vector>
#include <memory>
#include "map/map.h"

/*
 * National elevation models: the countries a domain can overlap with, and the finest national elevation model for them.
 */

// the country map (data/country), empty when it is nowhere: next to the program (the official builds), in the working
// folder, else data/country of a folder above one of those (a package, a build folder; in the browser and the Android
// app /data/country, where wasm/CMakeLists.txt and wasm/app/models.js put it). Only a file that is there is returned:
// opening a missing one logs an error, and a logged error makes the run end as failed
inline std::string FFCountryMapFile()
{
    const std::string name = "country_compress_byte_v3.tif";
    std::error_code ec;
    const std::vector<std::filesystem::path> starts = {std::filesystem::path(getExecutableDirectory()),std::filesystem::current_path(ec)};
    for(const std::filesystem::path & s : starts)
    {
        if(!s.empty() && std::filesystem::exists(s / name,ec)) return (s / name).string();
    }
    for(const std::filesystem::path & s : starts)
    {
        std::filesystem::path p = s;
        for(int i = 0; i < 8 && !p.empty(); i++)
        {
            const std::filesystem::path f = p / "data" / "country" / name;
            if(std::filesystem::exists(f,ec)) return f.string();
            if(p.parent_path() == p) break;
            p = p.parent_path();
        }
    }
    // (a run folder deeper than that: the root of the file system of the browser)
#ifdef __EMSCRIPTEN__
    if(std::filesystem::exists("/data/country/" + name,ec)) return "/data/country/" + name;
#endif
    return "";
}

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
    {
        const std::string found = FFCountryMapFile();
        if(found.empty())
        {
            FF::coutI << "Could not find the country map (country_compress_byte_v3.tif) next to the program, in the working folder or in data/country: no national elevation" << std::endl;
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
