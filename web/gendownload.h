#ifndef GENDOWNLOAD_H
#define GENDOWNLOAD_H


#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "globalffdataconstants.h"
#include "customurl.h"
#include "download.h"
#include "glbdownload.h"
#include "iogdalshape.h"

inline void FixWarpMissingValueLinesClass(GeoMapf * map, double crit)
{
    for(size_t r = 0; r < map->nrRows(); r++)
    {
        for(size_t c = 0; c < map->nrCols(); c++)
        {
            if(pcr::isMV(map->data[r][c]) || map->data[r][c] < crit || !std::isnormal(map->data[r][c]))
            {
                if(!OUTORMV(map,r,c-1) && !OUTORSMALLER(map,r,c-1,crit)){
                    map->data[r][c] = map->data[r][c-1];
                }
                if(!OUTORMV(map,r,c+1) && !OUTORSMALLER(map,r,c+1,crit)){
                    map->data[r][c] =  map->data[r][c+1];
                }
                if(!OUTORMV(map,r-1,c) && !OUTORSMALLER(map,r-1,c,crit)){
                    map->data[r][c] = map->data[r-1][c];
                }
                if(!OUTORMV(map,r+1,c) && !OUTORSMALLER(map,r+1,c,crit)){
                    map->data[r][c] =  map->data[r+1][c];

                }
            }
        }
    }
}
inline void FixWarpMissingValueLines(GeoMapf * map, double crit)
{
    for(size_t r = 0; r < map->nrRows(); r++)
    {
        for(size_t c = 0; c < map->nrCols(); c++)
        {
            if(pcr::isMV(map->data[r][c]) || map->data[r][c] < crit || !std::isnormal(map->data[r][c]))
            {
                float val_tot = 0.0;
                float count_tot = 0.0;
                if(!OUTORMV(map,r,c-1) && !OUTORSMALLER(map,r,c-1,crit)){
                    val_tot += map->data[r][c-1];
                    count_tot += 1.0;
                }
                if(!OUTORMV(map,r,c+1) && !OUTORSMALLER(map,r,c+1,crit)){
                    val_tot += map->data[r][c+1];
                    count_tot += 1.0;
                }
                if(!OUTORMV(map,r-1,c) && !OUTORSMALLER(map,r-1,c,crit)){
                    val_tot += map->data[r-1][c];
                    count_tot += 1.0;
                }
                if(!OUTORMV(map,r+1,c) && !OUTORSMALLER(map,r+1,c,crit)){
                    val_tot += map->data[r+1][c];
                    count_tot += 1.0;
                }
                if(count_tot > 0.5)
                {
                    map->data[r][c] = val_tot/count_tot;
                }
            }
        }
    }
}
inline void PMTileCoordinateToWorld(ShapeFile* shapes, double ulx, double uly, double sx, double sy, int stepsx =4096, int stepsy =4096)
{
    shapes->ForEachShape([&](ShapeLayer * l, Feature * f, int i, LSMShape * s)
    {
        if(s)
        {
            for(size_t i = 0; i < s->GetVertexCount(); i++)
            {
                LSMVector2 p = s->GetVertex(i);
                p.x = ulx + ((double)(p.x)/(double(stepsx))) * sx;
                p.y = uly + ((double)(p.y)/(double(stepsy))) * sy;
                s->SetVertex(i,p);
            }
        }
    });

    shapes->GetAndCalcBoundingBox();
}

inline ShapeFile * MergePMTiles(const std::vector<ShapeFile*> &resshapes)
{

    // (a tile that could not be read is no tile: nullptr is skipped)
    ShapeFile * reta = nullptr;
    for(ShapeFile * s : resshapes)
    {
        if(s == nullptr) continue;
        if(reta == nullptr) reta = s->GetCopy();
        else AddShapeFileInTo(reta,s);
    }
    return reta != nullptr? reta : new ShapeFile();

}

inline std::vector<ShapeFile*> DownloadAndParsePMShapes(const std::string &url, int level, double ulx, double uly, double brx, double bry, std::string ff_input_token, double ratio_area =1.0)
{

    std::vector<std::string> levels_txt = {"2.5m","5m","10m","20m","40m","80m","150m","300m","600m","1200m"};
     double coord_min= -20037508.342789;
    double coord_max= 20037508.342789;
    double coord_range= 40075016.6856;
    int tile_res = 512;
    std::vector<int> tile_ntiles = {65536,32768,16384,8192,4096,2048,1024,512,256,128,64};

    int i_chosen = level;
    int res_level = level;


    if(ratio_area != 1.0)
    {
        //enlargen this area
        double x_mid = 0.5 * ulx + 0.5 * brx;
        double y_mid = 0.5 * uly + 0.5 * bry;
        ulx = x_mid + ((ulx - x_mid)*ratio_area);
        brx = x_mid + ((brx - x_mid)*ratio_area);
        uly = y_mid + ((uly - y_mid)*ratio_area);
        bry = y_mid + ((bry - y_mid)*ratio_area);
    }



    double xmin_demd = std::min(ulx,brx);
    double ymin_demd = std::min(uly,bry);
    double xmax_demd = std::max(ulx,brx);
    double ymax_demd = std::max(uly,bry);



    double sizex = xmax_demd-xmin_demd;
    double sizey = ymax_demd-ymin_demd;

    FF::cout << "download global dataset " << url << " " << level << " " << ulx << " " << uly << " " << brx << " " << bry << "  ps: " << g_pixel_size[i_chosen] << std::endl;
    FF::cout << sizex << " " << sizey << std::endl;
    double pixelWidth_demd = g_pixel_size[res_level];
    double pixelHeight_demd = g_pixel_size[res_level];

    int pixelsx = std::round(sizex/g_pixel_size[i_chosen]);
    int pixelsy = std::round(sizey/g_pixel_size[i_chosen]);

    FF::cout << "Download DEM dimensions: x " << pixelsx << " y " << pixelsy << std::endl;
    int tile_tl_xi;
    int tile_tl_yi;
    int tile_br_xi;
    int tile_br_yi;

    tile_tl_xi = std::max(0,(int)std::floor((ulx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_tl_yi = std::max(0,(int)(tile_ntiles[i_chosen] - 1 - std::floor((uly - coord_min)/(coord_range/tile_ntiles[i_chosen]))));
    tile_br_xi = std::max(0,(int)std::floor((brx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_br_yi = std::max(0,(int)(tile_ntiles[i_chosen] -1 - std::floor((bry - coord_min)/(coord_range/tile_ntiles[i_chosen]))));

    // the tiles that contain the corners are the last ones: no extra column and row of tiles beyond the area, which
    //added up to half of the tiles of small areas; the features inside the area are the same, vector tiles are cut
    //at their edges with a buffer and every tile holds its part of a feature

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

            std::string url_i = url;
            url_i = string_replace(url_i,"{x}",to_string<int>(x));
            url_i = string_replace(url_i,"{y}",to_string<int>(y));
            url_i = string_replace(url_i,"{z}",to_string<int>(z));

            furls.push_back(url_i);
            FF::cout << url_i << std::endl;
            std::string jsonstring = "{\"token\":\"" + ff_input_token + "\", \"x\": \"" + std::to_string(x) + "\" , \"y\": \"" + std::to_string(y) + "\" , \"z\":\""+std::to_string(z) + "\" }";
            FF::cout << jsonstring << std::endl;
            f_json_post.push_back(jsonstring);
        }
    }

    std::vector<std::optional<ShapeFile*>> data = DownloadFilesPMShapesAndWait(furls,f_json_post,[](){});
    FF::cout << "Patch together tiles " << std::endl;

    int i_tile = 0;
    //collect all pixels
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            if(!data[i_tile] || data[i_tile].value() == nullptr)   // (not downloaded, or not read: the tile is left out)
            {
                i_tile +=1;
                continue;
            }

            int z = g_levels_ints[i_chosen];
            int x = j;
            int y = k;
            double size_x = coord_range/((double)(tile_ntiles[i_chosen]));
            double size_y = coord_range/((double)(tile_ntiles[i_chosen]));
            double ulx = coord_min + ((double)(x)) * size_x;
            double uly = coord_max - ((double)(y+1)) * size_y;

            PMTileCoordinateToWorld(data[i_tile].value(),ulx, uly,size_x,size_y,4096,4096);


            i_tile +=1;
        }
    }

    std::vector<ShapeFile*> res = {};

    i_tile = 0;
    //collect all pixels
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            if(!data[i_tile] || data[i_tile].value() == nullptr)   // (not downloaded, or not read: the tile is left out)
            {
                i_tile +=1;
                continue;
            }
            res.push_back(data[i_tile].value());

            i_tile +=1;
        }
    }

    return res;
}
inline ShapeFile* DownloadAndParseGlobalPMTiles(GeoMapf * ref,std::string url, std::vector<int> available_levels,std::string ff_input_token ="", double area_ratio = 2.0, double ratio_zl = 1.0)
{

    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(3857);
    //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
    GeoProjection p1 = GeoProjection::GetFromWKT(ref->projectionstring());

    LSMVector2 ul;
    LSMVector2 br;

    if(p2.IsValid())
    {
        //conver to local coordinates and then pixel row/col
        GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
        //add this to the rainfall map
        ul = tr->Transform(LSMVector2(ref->west(),ref->north()));
        br = tr->Transform(LSMVector2(ref->west() + ref->cellSizeX() * ((float)ref->nrCols()),ref->north()+ ref->cellSizeY() * ((float)ref->nrRows())));
        delete tr;
    }else
    {
        FF::cout << "Warning: Projection for reference raster is invalid, can not download tiles" <<std::endl;
        return {};
    }

    //get the right tiles to download
    double x_pm_min = std::min(ul.x,br.x);
    double x_pm_max = std::max(ul.x,br.x);
    double y_pm_min = std::min(ul.y,br.y);
    double y_pm_max = std::max(ul.y,br.y);

    //choose a resolution

    float res_x = std::fabs((x_pm_max - x_pm_min)/((float)ref->nrCols()));
    float res_y = std::fabs((y_pm_max - y_pm_min)/((float)ref->nrRows()));

    float res_target =std::min(res_x,res_y);
    FF::cout << "target range: " << x_pm_min << " " << x_pm_max << " " << y_pm_min << " " << y_pm_max << std::endl;
    FF::cout << "target res: " << res_target << std::endl;

    int level_select = -1;
    float ratio_smallest = 1e30;
    for(int i = 0; i < g_levels_ints.size(); i++)
    {
        bool found = false;
        for(int j = 0; j < available_levels.size(); j++)
        {
            if(g_levels_ints[i] == available_levels[j])
            {
                found = true;
                break;
            }
        }
        if(found)
        {
            float ratio = std::max(res_target/(ratio_zl*g_pixel_size[i]),(ratio_zl*g_pixel_size[i])/res_target);
            if(ratio < ratio_smallest)
            {
                ratio_smallest = ratio;
                level_select = i;
            }
        }
    }
    if(level_select < 0)
    {
        FF::cout << "Not appropriate zoom level found" << std::endl;
        return {};
    }

    FF::cout << "Zoom level for pmtiles file " << level_select  << " area ratio: "  << area_ratio << std::endl;
    //DownloadAndParseRTMap(...);
    std::vector<ShapeFile*> resshapes = DownloadAndParsePMShapes(url, level_select, x_pm_min, y_pm_max, x_pm_max, y_pm_min, ff_input_token,area_ratio);

    //SaveVector(resshapes[0],"changlobal1.gpkg");
    ShapeFile * fone = MergePMTiles(resshapes);

    //SaveVector(fone,"changlobal2.gpkg");
    ShapeFile*ret = fone;
    for(int i = 0; i < ret->GetLayerCount(); i++)
    {
        for(int j = 0; j < ret->GetLayer(i)->GetFeatureCount(); j++)
        {
            for(int k = 0; k < ret->GetLayer(i)->GetFeature(j)->GetShapeCount(); k++)
            {
                if(ret->GetLayer(i)->GetFeature(j)->GetShape(k)->GetType() < 0)
                {
                    FF::coutI << "download has fautlty mem shape " << std::endl;
                }
            }
        }
    }

    //GeoProjection p2 = GeoProjection::GetFromEPSG(3857);

    fone->SetProjection(p2);
    ShapeFile * res;

    {
            std::lock_guard<std::mutex> lock(vsimem_mutex);
            res = VectorWarp(fone,p1);
    }

    for(int i = 0; i < ret->GetLayerCount(); i++)
    {
        for(int j = 0; j < ret->GetLayer(i)->GetFeatureCount(); j++)
        {
            for(int k = 0; k < ret->GetLayer(i)->GetFeature(j)->GetShapeCount(); k++)
            {
                if(ret->GetLayer(i)->GetFeature(j)->GetShape(k)->GetType() < 0)
                {
                    FF::coutI << "download has fautlty mem shape post warp " << std::endl;
                }
            }
        }
    }

    for(size_t i = 0; i < resshapes.size(); i++)
    {
        delete resshapes[i];
    }
    delete fone;

    return res;
}


inline std::vector<GeoMapf *> DownloadAndParseRTMap(const std::string &name, int level, double ulx, double uly, double brx, double bry, std::string ff_input_token, std::string customurl)
{
    std::vector<std::string> levels_txt = {"1m","2.5m","5m","10m","20m","40m","80m","150m","300m","600m","1200m"};
     double coord_min= -20037508.342789;
    double coord_max= 20037508.342789;
    double coord_range= 40075016.6856;
    int tile_res = 512;
    std::vector<int> tile_ntiles = {65536,32768,16384,8192,4096,2048,1024,512,256,128,64};

    int i_chosen = level;
    int res_level = level;

    double xmin_demd = std::min(ulx,brx);
    double ymin_demd = std::min(uly,bry);
    double xmax_demd = std::max(ulx,brx);
    double ymax_demd = std::max(uly,bry);

    double sizex = xmax_demd-xmin_demd;
    double sizey = ymax_demd-ymin_demd;

    FF::cout << "download global dataset " << name << " " << level << " " << ulx << " " << uly << " " << brx << " " << bry << "  ps: " << g_pixel_size[i_chosen] << std::endl;
    FF::cout << sizex << " " << sizey << std::endl;
    double pixelWidth_demd = g_pixel_size[res_level];
    double pixelHeight_demd = g_pixel_size[res_level];

    int pixelsx = std::round(sizex/g_pixel_size[i_chosen]);
    int pixelsy = std::round(sizey/g_pixel_size[i_chosen]);

    FF::cout << "Download DEM dimensions: x " << pixelsx << " y " << pixelsy << std::endl;
    int tile_tl_xi;
    int tile_tl_yi;
    int tile_br_xi;
    int tile_br_yi;

    tile_tl_xi = std::max(0,(int)std::floor((ulx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_tl_yi = std::max(0,(int)(tile_ntiles[i_chosen] - 1 - std::floor((uly - coord_min)/(coord_range/tile_ntiles[i_chosen]))));
    tile_br_xi = std::max(0,(int)std::floor((brx - coord_min)/(coord_range/tile_ntiles[i_chosen])));
    tile_br_yi = std::max(0,(int)(tile_ntiles[i_chosen] -1 - std::floor((bry - coord_min)/(coord_range/tile_ntiles[i_chosen]))));

    tile_br_xi += 1;
    //tile_tl_yi += 1;
    //tile_br_xi += 1;
    tile_br_yi += 1;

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
                                            ,{},{});

                std::string url = urlandpost.first;
                std::string post = urlandpost.second;
                furls.push_back(url);
                FF::cout << "custom:" << post << std::endl;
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

    //get the number of bands
    int band_count = 0;
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            if(data[i].value().size() > 0)
            {
                band_count = data[i].value().size();
                break;
            }
        }
    }

    if(band_count == 0)
    {
        FF::cout << "No bands found after downloading tiles, returning empty maps" <<std::endl;
        return {};
     }
    //create target map

    std::vector<GeoMapf *> targets = {};
    for(int i = 0; i < band_count; i++)
    {
        GeoMapf * target = new GeoMapf(nullptr,pixelsx,pixelsy,uly,ulx,pixelWidth_demd,-pixelHeight_demd,R"(PROJCS["WGS 84 / Pseudo-Mercator",GEOGCS["WGS 84",DATUM["WGS_1984",SPHEROID["WGS 84",6378137,298.257223563,AUTHORITY["EPSG","7030"]],AUTHORITY["EPSG","6326"]],PRIMEM["Greenwich",0,AUTHORITY["EPSG","8901"]],UNIT["degree",0.0174532925199433,AUTHORITY["EPSG","9122"]],AUTHORITY["EPSG","4326"]],PROJECTION["Mercator_1SP"],PARAMETER["central_meridian",0],PARAMETER["scale_factor",1],PARAMETER["false_easting",0],PARAMETER["false_northing",0],UNIT["metre",1,AUTHORITY["EPSG","9001"]],AXIS["Easting",EAST],AXIS["Northing",NORTH],EXTENSION["PROJ4","+proj=merc +a=6378137 +b=6378137 +lat_ts=0 +lon_0=0 +x_0=0 +y_0=0 +k=1 +units=m +nadgrids=@null +wktext +no_defs"],AUTHORITY["EPSG","3857"]])");
        for(int r = 0; r < pixelsy; r++)
        {
            for(int c = 0; c < pixelsx; c++)
            {
                pcr::setMV(target->data[r][c]);
            }
        }
        targets.push_back(target);
    }


    FF::cout << "Patch together tiles " << std::endl;
    int i_tile = 0;
    //collect all pixels
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            if(!data[i_tile])
            {
                i_tile +=1;
                continue;
            }

            int j_thisl = j;
            int k_thisl = k;

            double tile_sizex = coord_range/tile_ntiles[i_chosen];
            double tile_sizey = coord_range/tile_ntiles[i_chosen];
            double tile_offsetx = coord_min + j_thisl * coord_range/((double)(tile_ntiles[i_chosen]));
            double tile_offsety = coord_max - k_thisl * coord_range/((double)(tile_ntiles[i_chosen]));
            double cellsize = g_pixel_size[i_chosen];

            int pixs_set = 0;
            for(int l =0; l < tile_res; l++)
            {
                for(int h =0; h < tile_res; h++)
                {
                    if(l < data[i_tile].value()[0]->nrCols() && h <  data[i_tile].value()[0]->nrRows())
                    {
                        double elevation = data[i_tile].value()[0]->data[h][l];

                        double x_coord = tile_offsetx + (l) * cellsize;
                        double y_coord = tile_offsety - (std::floor(h))*cellsize;

                        int x_index = std::floor(pixelsx * (x_coord - ulx)/(sizex));
                        int y_index = std::floor(pixelsy * (y_coord - uly)/(-sizey));

                        if(x_index > -1 && x_index < pixelsx && y_index > -1 && y_index < pixelsy)
                        {
                            for(int k = 0; k < band_count; k++)
                            {
                                targets[k]->data[y_index][x_index] = data[i_tile].value()[k]->data[h][l];
                            }
                            pixs_set = pixs_set + 1;
                        }
                    }
                }
            }
            i_tile += 1;
        }
    }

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

    return targets;

}


//carefull, this function should stay thread-safe
inline std::vector<GeoMapf *> GetAndWarpRTMap(GeoMapf * ref, const std::string &name, std::vector<int> available_levels, std::string ff_input_token,std::string resample = "cubic", bool do_linefix = true, double crit = 1e-30, std::string customurl ="", bool do_linefixclass = false)
{
    //get pseudo-mercator extent
    //convert to lat/long

    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(3857);
    //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
    GeoProjection p1 = GeoProjection::GetFromWKT(ref->projectionstring());

    LSMVector2 ul;
    LSMVector2 br;

    if(p2.IsValid())
    {
        //conver to local coordinates and then pixel row/col
        GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
        //add this to the rainfall map
        ul = tr->Transform(LSMVector2(ref->west(),ref->north()));
        br = tr->Transform(LSMVector2(ref->west() + ref->cellSizeX() * ((float)ref->nrCols()),ref->north()+ ref->cellSizeY() * ((float)ref->nrRows())));
        delete tr;
    }else
    {
        FF::cout << "Warning: Projection for reference raster is invalid, can not download tiles" <<std::endl;
        return {};
    }

    //get the right tiles to download
    double x_pm_min = std::min(ul.x,br.x);
    double x_pm_max = std::max(ul.x,br.x);
    double y_pm_min = std::min(ul.y,br.y);
    double y_pm_max = std::max(ul.y,br.y);

    //choose a resolution

    float res_x = std::fabs((x_pm_max - x_pm_min)/((float)ref->nrCols()));
    float res_y = std::fabs((y_pm_max - y_pm_min)/((float)ref->nrRows()));

    float res_target =std::min(res_x,res_y);
    FF::cout << "target range: " << x_pm_min << " " << x_pm_max << " " << y_pm_min << " " << y_pm_max << std::endl;
    FF::cout << "target res: " << res_target << std::endl;

    int level_select = -1;
    float ratio_smallest = 1e30;
    for(int i = 0; i < g_levels_ints.size(); i++)
    {
        bool found = false;
        for(int j = 0; j < available_levels.size(); j++)
        {
            if(g_levels_ints[i] == available_levels[j])
            {
                found = true;
                break;
            }
        }
        if(found)
        {
            float ratio = std::max(res_target/g_pixel_size[i],g_pixel_size[i]/res_target);
            if(ratio < ratio_smallest)
            {
                ratio_smallest = ratio;
                level_select = i;
            }
        }
    }
    if(level_select < 0)
    {
        FF::cout << "Not appropriate zoom level found" << std::endl;
        return {};
    }

    //DownloadAndParseRTMap(...);
    std::vector<GeoMapf *> resmaps = DownloadAndParseRTMap(name, level_select, x_pm_min, y_pm_max, x_pm_max, y_pm_min, ff_input_token,customurl);

    //create copy of ref to fill in
    std::vector<GeoMapf *> res;
    for(int i = 0; i < resmaps.size(); i++)
    {

        GeoMapf * resi = ref->GetCopy0();
        resi->setAllMV();
        res.push_back(resi);
    }


    //bicubic sampling
    {

        std::lock_guard<std::mutex> lock(vsimem_mutex);
        WarpMapToTarget(res,resmaps,resample);
    }


    if(do_linefix)
    {
        for(int i = 0; i < res.size(); i++){

            FixWarpMissingValueLines(res[i],crit);

            FixWarpMissingValueLines(res[i],crit);
        }
    }
    if(do_linefixclass)
    {
        for(int i = 0; i < res.size(); i++){

            FixWarpMissingValueLinesClass(res[i],crit);
        }
    }
    FF::cout << "Done downloading global tile server layer"<<std::endl;
    return res;
}



#endif // GENDOWNLOAD_H
