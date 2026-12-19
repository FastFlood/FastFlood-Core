#ifndef DEMDOWNLOAD_H
#define DEMDOWNLOAD_H


#include "download.h"
#include "../geospatial/map/map.h"
#include "customurl.h"
#include "rasteralgorithms/gridresample.h"

inline std::shared_ptr<GeoMapf> DownloadAndParseDEM(const std::string &name, std::string res, double ulx, double uly, double brx, double bry, std::string ff_input_token, std::string customurl = "")
{
    GeoMapf * ret = nullptr;
    /*{name:"copernicus",
    crs:"EPSG:3857",
    levels: [12,11,10,9,8,7,6],
    coord_min: -20037508.342789,
    coord_max: 20037508.342789,
    coord_range: 40075016.6856,
    valid_range_minx: -20037508.342789,
    vaid_range_maxx: 20037508.342789,
    valid_range_miny: -20037508.342789,
    vaiid_range_maxy: 20037508.342789,
    tile_ntiles:[4096,2048,1024,512,256,128,64],
    ,
    res_names: ["20 meters","40 meters", "80 meters","150 meters", "300 meters", "600 meters","1.2 kilometer"],
    tile_res: 512,
    post: true,
    image_type: "tif",
    tile_size_kb: 600,
    url: "https://data.fastflood.org/cop30"}*/


    if(uly < bry)
    {
        int temp = uly;
        uly = bry;
        bry = temp;
    }
    if(ulx > brx)
    {
        int temp = ulx;
        ulx = brx;
        brx = temp;
    }

    std::string res_org = res;
    bool has_todo_resample = false;
    float scale_resample = 1.0;
    bool found = false;
    //verify resolution choice for download
    for(int i = 0; i < g_dem_list.size(); i++)
    {
        if(g_dem_list[i].name ==name)
        {
            found = true;
            float res_now = 20.0;
            float res_min = 20.0;
            float res_max = 20.0;
            bool found_res_now = false;
            bool found_dem_min = false;
            bool found_dem_max = false;
            std::string res_text_min = "";
            std::string res_text_max = "";

            for(int j = 0; j < g_pixel_size_string.size(); j++)
            {
                if(g_dem_list[i].available_res[0] == g_pixel_size_string[j])
                {
                    found_dem_min = true;
                    res_min =  g_pixel_size[j];
                    res_text_min = g_pixel_size_string[j];
                }
                if(g_dem_list[i].available_res[g_dem_list[i].available_res.size()-1] == g_pixel_size_string[j])
                {
                    found_dem_max = true;
                    res_max=  g_pixel_size[j];
                    res_text_max = g_pixel_size_string[j];
                }
                if(res == g_pixel_size_string[j])
                {
                    found_res_now = true;
                    res_now = g_pixel_size[j];
                }
            }

            if(found_res_now && found_dem_min && found_dem_max)
            {
                if(res_now < res_min)
                {
                    res_org = res;
                    res = res_text_min;
                    has_todo_resample = true;
                    scale_resample = 1.0/(res_now/res_min);
                }else if (res_now > res_max)
                {
                    res_org = res;
                    res = res_text_max;
                    has_todo_resample = true;
                    scale_resample = 1.0/(res_now/res_min);
                }else
                {

                }
            }
            break;
        }
    }
    if(!found){
        FF_INFO("Could not recognize DEM name, trying to continue download");
    }

    if(std::fabs(ulx) < 180 && std::fabs(uly) < 180  && std::fabs(brx) < 180 && std::fabs(bry) < 180)
    {
        FF::cout << "Download domain in WGS84 lat/lng, convert"<< std::endl;
        //now rasterize it
        GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
        //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
        GeoProjection p2 = GeoProjection::GetFromEPSG(3857);
        GeoCoordTransformer *tr = nullptr;

        if(p2.IsValid())
        {
            //conver to local coordinates and then pixel row/col
            tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);

            LSMVector2 puln = tr->Transform(LSMVector2(ulx,uly));
            LSMVector2 pbrn = tr->Transform(LSMVector2(brx,bry));
            ulx = puln.x;
            uly = puln.y;
            brx = pbrn.x;
            bry = pbrn.y;

        }

        if(tr != nullptr)
        {
            delete tr;
        }

    }

    std::vector<std::string> levels_txt = g_pixel_size_string;
    std::vector<int> levels_ints = g_levels_ints;
    std::vector<double> pixel_size = g_pixel_size;
    double coord_min= -20037508.342789;
    double coord_max= 20037508.342789;
    double coord_range= 40075016.6856;
    int tile_res = 512;
    std::vector<int> tile_ntiles = {65536,32768,16384,8192,4096,2048,1024,512,256,128,64};

    bool res_found = false;
    int res_level = -1;
    for(int i = 0; i < levels_txt.size();i++)
    {
        if(levels_txt[i] == res)
        {
            res_level = i;
            res_found = true;
            break;
        }
    }
    int i_chosen = res_level;

    if(!res_found){
        FFLastError() = "Specified resolution for dem download is not recognized, pick any of {\"2.5m\",\"5m\",\"10m\",\"20m\",\"40m\",\"80m\",\"150m\",\"300m\",\"600m\",\"1200m\"}";
        return std::shared_ptr<GeoMapf>(ret);
    }

    double xmin_demd = std::min(ulx,brx);
    double ymin_demd = std::min(uly,bry);
    double xmax_demd = std::max(ulx,brx);
    double ymax_demd = std::max(uly,bry);

    double sizex = xmax_demd-xmin_demd;
    double sizey = ymax_demd-ymin_demd;

    double pixelWidth_demd = pixel_size[res_level];
    double pixelHeight_demd = pixel_size[res_level];

    int pixelsx = std::round(sizex/pixel_size[i_chosen]);
    int pixelsy = std::round(sizey/pixel_size[i_chosen]);

    FF::cout << "Download DEM dimensions: x " << pixelsx << " y " << pixelsy << std::endl;
    int tile_tl_xi;
    int tile_tl_yi;
    int tile_br_xi;
    int tile_br_yi;

    tile_tl_xi = std::max(0,(int)std::floor((ulx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_tl_yi = std::max(0,(int)(tile_ntiles[i_chosen] - 1 - std::floor((uly - coord_min)/(coord_range/tile_ntiles[i_chosen]))));
    tile_br_xi = std::max(0,(int)std::floor((brx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_br_yi = std::max(0,(int)(tile_ntiles[i_chosen] -1 - std::floor((bry - coord_min)/(coord_range/tile_ntiles[i_chosen]))));

    tile_br_xi += 2;
    //tile_tl_yi += 1;
    //tile_br_xi += 1;
    tile_br_yi += 2;

    int nr_tiles = std::max(1,1+std::abs(tile_tl_xi - tile_br_xi))*std::max(1,1+std::abs(tile_tl_yi - tile_br_yi));

    FF::cout << "Number of tiles to download: " << nr_tiles << "  x: " << tile_tl_xi << " " <<  tile_br_xi << " y: " << tile_tl_yi << " " << tile_br_yi << std::endl;


    //first get all url's
    std::vector<std::string> furls = {};
    std::vector<std::string> f_json_post = {};
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            int x = j;
            int y = k;
            int z = g_levels_ints[i_chosen];
            if(customurl.size() > 0)
            {
                std::pair<std::string,std::string> urlandpost =
                        GetCustomUrlAndPost(customurl,
                                            {"x","y","z","d"},
                                            {to_string<int>(x),to_string<int>(y),to_string<int>(z),name}
                                            );

                std::string url = urlandpost.first;
                std::string post = urlandpost.second;
                furls.push_back(url);
                f_json_post.push_back(post);
            }else
            {

                furls.push_back("https://data.fastflood.org/" + name);
                std::string jsonstring = "{\"token\":\"" + ff_input_token + "\", \"x\": \"" + std::to_string(x) + "\" , \"y\": \"" + std::to_string(y) + "\" , \"z\":\""+std::to_string(z) + "\" }";
                FF::cout << jsonstring << std::endl;
                f_json_post.push_back(jsonstring);
            }




        }
    }

    //now try and wait for all of them to download
    std::vector<std::optional<std::vector<GeoMapf*>>> data = DownloadFilesGTIFFAndWait(furls,f_json_post,[](){});

    //create target map
    GeoMapf * target = new GeoMapf(nullptr,pixelsx,pixelsy,uly,ulx,pixelWidth_demd,-pixelHeight_demd,R"(PROJCS["WGS 84 / Pseudo-Mercator",GEOGCS["WGS 84",DATUM["WGS_1984",SPHEROID["WGS 84",6378137,298.257223563,AUTHORITY["EPSG","7030"]],AUTHORITY["EPSG","6326"]],PRIMEM["Greenwich",0,AUTHORITY["EPSG","8901"]],UNIT["degree",0.0174532925199433,AUTHORITY["EPSG","9122"]],AUTHORITY["EPSG","4326"]],PROJECTION["Mercator_1SP"],PARAMETER["central_meridian",0],PARAMETER["scale_factor",1],PARAMETER["false_easting",0],PARAMETER["false_northing",0],UNIT["metre",1,AUTHORITY["EPSG","9001"]],AXIS["Easting",EAST],AXIS["Northing",NORTH],EXTENSION["PROJ4","+proj=merc +a=6378137 +b=6378137 +lat_ts=0 +lon_0=0 +x_0=0 +y_0=0 +k=1 +units=m +nadgrids=@null +wktext +no_defs"],AUTHORITY["EPSG","3857"]])");
    for(int r = 0; r < pixelsy; r++)
    {
        for(int c = 0; c < pixelsx; c++)
        {
            pcr::setMV(target->data[r][c]);
        }
    }

    //test, output all tiles and count them
    /*int count = 0;
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            if(data[i].value().size() > 0)
            {
                if(data[i].value()[0] != nullptr){
                    writeRaster(*(data[i].value()[0]),"test"+to_string<int>(count)+".tif");
                    count += 1;
                }
            }
        }
    }

    FF::cout << "Patch together tiles " << furls.size() << " " << data.size() << " " << count<< std::endl;*/

    int i_tile = 0;
    //collect all pixels
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            if(i_tile > data.size())
            {
                break;
            }
            if(!data[i_tile])
            {
                i_tile +=1;
                continue;
            }
            if(data[i_tile].value().size() < 1)
            {
                i_tile +=1;
                continue;
            }
            if(data[i_tile].value()[0]  == nullptr)
            {
                i_tile +=1;
                continue;
            }
            FF::cout << " i " <<  i_tile << " " << data[i_tile].value().size() << " " << j << " " << k << " coords " << data[i_tile].value()[0]->north() << " " << data[i_tile].value()[0]->west() << std::endl;

            int j_thisl = j;
            int k_thisl = k;

            double tile_sizex = coord_range/tile_ntiles[i_chosen];
            double tile_sizey = coord_range/tile_ntiles[i_chosen];
            double tile_offsetx = coord_min + j_thisl * coord_range/((double)(tile_ntiles[i_chosen]));
            double tile_offsety = coord_max - k_thisl * coord_range/((double)(tile_ntiles[i_chosen]));
            double cellsize = pixel_size[i_chosen];

            int pixs_set = 0;
            for(int l =0; l < tile_res; l++)
            {
                for(int h =0; h < tile_res; h++)
                {
                    if(l < data[i_tile].value()[0]->nrCols() && h <  data[i_tile].value()[0]->nrRows())
                    {
                        if(data[i_tile].value().size() > 0)
                        {
                            double elevation = data[i_tile].value()[0]->data[h][l];

                            double x_coord = tile_offsetx + (l) * cellsize;
                            double y_coord = tile_offsety - (std::floor(h))*cellsize;

                            int x_index = std::floor(pixelsx * (x_coord - ulx)/(sizex));
                            int y_index = std::floor(pixelsy * (y_coord - uly)/(-sizey));

                            if(x_index > -1 && x_index < pixelsx && y_index > -1 && y_index < pixelsy)
                            {
                                target->data[y_index][x_index] = elevation;
                                pixs_set = pixs_set + 1;
                            }
                        }
                    }
                }
            }
            i_tile += 1;
        }
    }

    GeoMapf * target2 = target->GetCopy();
    for(int r = 0; r < pixelsy; r++)
    {
        for(int c = 0; c < pixelsx; c++)
        {
            if(pcr::isMV(target2->data[r][c]))
            {
                double avg = 0.0;
                double avg_w = 0.0;
                if(r > 0)
                {
                    if(!pcr::isMV(target2->data[r-1][c]))
                    {
                        avg += target2->data[r-1][c];
                        avg_w += 1.0;
                    }
                }
                if(r < pixelsy-1)
                {
                    if(!pcr::isMV(target2->data[r+1][c]))
                    {
                        avg += target2->data[r+1][c];
                        avg_w += 1.0;
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(target2->data[r][c-1]))
                    {
                        avg += target2->data[r][c-1];
                        avg_w += 1.0;
                    }
                }
                if(c < pixelsx-1)
                {
                    if(!pcr::isMV(target2->data[r][c+1]))
                    {
                        avg += target2->data[r][c+1];
                        avg_w += 1.0;
                    }
                }
                if(avg_w > 1e-12)
                {
                   target->data[r][c] = avg/avg_w;
                }
            }
        }
    }

    delete target2;

    for(int r = 0; r < pixelsy; r++)
    {
        for(int c = 0; c < pixelsx; c++)
        {
            if(!pcr::isMV(target->data[r][c]))
            {
                if(target->data[r][c] < 0.000001 && r > 0 && r < pixelsy-1 && c > 0 && c < pixelsx-1)
                {
                   if(
                        ((std::fabs(target->data[r][c])) < 0.000001 || target->data[r][c] < -1e30)
                     && ((std::fabs(target->data[r+1][c])) < 0.000001  || target->data[r+1][c] < -1e30|| pcr::isMV(target->data[r+1][c]))
                     && ((std::fabs(target->data[r-1][c])) < 0.000001  || target->data[r-1][c] < -1e30|| pcr::isMV(target->data[r-1][c]))
                     && ((std::fabs(target->data[r][c+1])) < 0.000001  || target->data[r][c+1] < -1e30|| pcr::isMV(target->data[r][c+1]))
                     && ((std::fabs(target->data[r][c-1])) < 0.000001  || target->data[r][c-1] < -1e30|| pcr::isMV(target->data[r][c-1]))
                     )
                   {
                      pcr::setMV(target->data[r][c]);
                   }
                }else{
                  if(std::fabs(target->data[r][c]) < 0.0001)
                  {
                      pcr::setMV(target->data[r][c]);
                  }
                }
            }
        }
    }

    FF::cout << "Set downloaded DEM as input " << std::endl;

    ret = target;

    //clean up all the downloaded maps
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            for(int j = 0; j < data[i].value().size();j++)
            {
                if(data[i].value()[j] != nullptr)
                {
                    delete data[i].value()[j];

                }
            }
        }
    }


    if(has_todo_resample)
    {
        FF_INFO("Resample download DEM to match desired resolution: " + res + " to " + res_org + " scale: " + to_string<float>(scale_resample));

        GeoMapf * resampled = ReSampleCubic(ret,scale_resample);
        delete ret;
        ret = resampled;
    }

    return std::shared_ptr<GeoMapf>(ret);

}





#endif // DEMDOWNLOAD_H
