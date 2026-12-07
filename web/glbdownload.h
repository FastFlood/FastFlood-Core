#ifndef GLBDOWNLOAD_H
#define GLBDOWNLOAD_H


inline std::vector<GeoMapf*> DownloadAndParseGlobalTiledAlt(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area =1.0, std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={}, float min_km_size = 0.0, bool debug =false)
{

    std::vector<GeoMapf *> res = {};

    //convert to lat/long

    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(4326);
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
        return res;
    }


    //get the right tiles to download
    double x_degr_min = std::min(ul.x,br.x);
    double x_degr_max = std::max(ul.x,br.x);
    double y_degr_min = std::min(ul.y,br.y);
    double y_degr_max = std::max(ul.y,br.y);

    if (debug) {
        std::cout << "download alt: range degre: " << x_degr_min << " " << x_degr_max << " y: " << y_degr_min << " " << y_degr_max << std::endl;
    }


    if(ratio_area != 1.0)
    {
        //enlargen this area
        double x_mid = 0.5 * x_degr_min + 0.5 * x_degr_max;
        double y_mid = 0.5 * y_degr_min + 0.5 * y_degr_max;
        x_degr_min = x_mid + ((x_degr_min - x_mid)*ratio_area);
        x_degr_max = x_mid + ((x_degr_max - x_mid)*ratio_area);
        y_degr_min = y_mid + ((y_degr_min - y_mid)*ratio_area);
        y_degr_max = y_mid + ((y_degr_max - y_mid)*ratio_area);
    }

    // Check if a minimum size is specified
    if (min_km_size > 1e-12) {
        // --- Constants for conversion ---
        // Approx. kilometers per degree of latitude (relatively constant)
        const double KM_PER_DEGREE_LAT = 111.132;
        // Approx. kilometers per degree of longitude at the equator
        const double KM_PER_DEGREE_LON_EQUATOR = 111.320;
        const double PI = 3.14159265358979323846;

        // --- Calculate required span in degrees ---
        // The required latitude span is straightforward
        const double min_y_span_degr = min_km_size / KM_PER_DEGREE_LAT;

        // For longitude, the conversion depends on the latitude. We use the center of the box.
        const double center_lat_rad = (y_degr_min + y_degr_max) / 2.0 * PI / 180.0;
        const double km_per_degree_lon = KM_PER_DEGREE_LON_EQUATOR * std::cos(center_lat_rad);

        // Avoid division by zero near the poles
        const double min_x_span_degr = (km_per_degree_lon > 1e-6)
                                     ? min_km_size / km_per_degree_lon
                                     : 360.0; // At poles, any span is tiny, so use a large default

        // --- Get current span and expand if necessary ---
        // Check and expand latitude (y-axis)
        if (y_degr_max - y_degr_min < min_y_span_degr) {
            const double center_y = (y_degr_min + y_degr_max) / 2.0;
            const double half_y_span = min_y_span_degr / 2.0;
            y_degr_min = center_y - half_y_span;
            y_degr_max = center_y + half_y_span;
        }

        // Check and expand longitude (x-axis)
        if (x_degr_max - x_degr_min < min_x_span_degr) {
            const double center_x = (x_degr_min + x_degr_max) / 2.0;
            const double half_x_span = min_x_span_degr / 2.0;
            x_degr_min = center_x - half_x_span;
            x_degr_max = center_x + half_x_span;
        }
    }

    int n_tiles_dataset_x = n_tiles_global;
    int n_tiles_dataset_y = n_tiles_global;
    double degrees_tile_x = 360.0/n_tiles_dataset_x;
    double degrees_tile_y = 180.0/n_tiles_dataset_y;

    int tile_x_min = std::max(0,std::min(n_tiles_dataset_x-1,(int)std::floor( (180.0 + x_degr_min) / degrees_tile_x )));
    int tile_x_max = std::max(0,std::min(n_tiles_dataset_x-1,(int)std::floor( (180.0 + x_degr_max)/degrees_tile_x )));
    int tile_y_min = std::max(0,std::min(n_tiles_dataset_y-1,(int)std::floor( (90.0+ y_degr_min) /degrees_tile_y )));
    int tile_y_max = std::max(0,std::min(n_tiles_dataset_y-1,(int)std::floor( (90.0+ y_degr_max) /degrees_tile_y )));

    if(tile_y_min > tile_y_max){
        int temp = tile_y_max;
        tile_y_max = tile_y_min;
        tile_y_min = temp;
    }

    if (debug) {
        std::cout << "download alt: range tile: " << tile_x_min << " " << tile_x_max << " y: " << tile_y_min << " " << tile_y_max << std::endl;
    }

    //download all tiles
    int n_tiles_download = (tile_x_max + 1 - tile_x_min)*(tile_y_max + 1 - tile_y_min);

    std::vector<int> index_gb_x = {};
    std::vector<int> index_gb_y = {};

    std::vector<std::string> furls = {};
    std::vector<std::string> f_json_post = {};
    for(int j = tile_x_min; j < tile_x_max+1; j++)
    {
        for(int k = tile_y_min; k < tile_y_max+1; k++)
        {

            int x = j;
            int y = k;

            if(customurl.size() > 0)
            {
                std::pair<std::string,std::string> urlandpost =
                        GetCustomUrlAndPost(customurl,
                                            {"x","y","z","d"},
                                            {to_string<int>(x),to_string<int>(y),to_string<int>(0),name}
                                            ,add_props, add_vals);

                std::string url = urlandpost.first;
                std::string post = urlandpost.second;
                furls.push_back(url);
                f_json_post.push_back(post);
            }else
            {
                index_gb_x.push_back(x);
                index_gb_y.push_back(y);

                furls.push_back("https://data.fastflood.org/" + name);
                std::string jsonstring = "{\"token\":\"" + ff_input_token + "\",";

                for(size_t l = 0; l < add_props.size(); l++)
                {
                    jsonstring += "\"" + add_props[l] + "\": \"" + add_vals[l] + "\",\n";
                }


                jsonstring +="\"x\": \"" + std::to_string(x) + "\" , \"y\": \"" + std::to_string(y) + "\" }";
                FF::cout << name << " - " << jsonstring << std::endl;
                f_json_post.push_back(jsonstring);
            }

        }
    }


    //now try and wait for all of them to download
    std::vector<std::optional<std::vector<GeoMapf*>>> data = DownloadFilesGTIFFAndWait(furls,f_json_post,[](){});

    int band_count = 0;
    int width_tile_pix = 0;
    int height_tile_pix = 0;
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            if(data[i].value().size() > 0){
                band_count = data[i].value().size();
                height_tile_pix = data[i].value()[0]->nrRows();
                width_tile_pix = data[i].value()[0]->nrCols();
                break;
            }
        }
    }

    int width_tiles_pix = n_tiles_dataset_x * width_tile_pix;
    int height_tiles_pix = n_tiles_dataset_y * height_tile_pix;

    double degr_per_pix_x = 360.0/(n_tiles_dataset_x * width_tile_pix);
    double degr_per_pix_y = 180.0/(n_tiles_dataset_y * height_tile_pix);
    //now fill in the bands in the raster file

    int x_degr_pix_min = std::max(0,std::min(width_tiles_pix,(int)std::floor((180.0+x_degr_min)/degr_per_pix_x)));
    int x_degr_pix_max = std::max(0,std::min(width_tiles_pix,(int)std::ceil((180.0+x_degr_max)/degr_per_pix_x))) + 1;
    int y_degr_pix_max = std::max(0,std::min(height_tiles_pix,(int)std::floor((90.0+y_degr_max)/degr_per_pix_y)))+1;
    int y_degr_pix_min = std::max(0,std::min(height_tiles_pix,(int)std::ceil((90.0+y_degr_min)/degr_per_pix_y)));

    if (debug) {
        std::cout << "download alt: degr per pix: " << degr_per_pix_x << " " << degr_per_pix_y << std::endl;
        std::cout << "download alt: pxi test: " << (90.0+y_degr_max)/degr_per_pix_y << " " << (90.0+y_degr_min)/degr_per_pix_y << std::endl;
        std::cout << "download alt: tile size: " << width_tiles_pix << " " << height_tiles_pix << std::endl;
        std::cout << "download alt: pix range: " << x_degr_pix_min << " " << x_degr_pix_max << " " << y_degr_pix_min << " " << y_degr_pix_max << " "<<std::endl;
  }

    if(y_degr_pix_min >= y_degr_pix_max)
    {
        int temp = y_degr_pix_min;
        y_degr_pix_min = y_degr_pix_max;
        y_degr_pix_max = temp;

        if(y_degr_pix_max == y_degr_pix_min)
        {
            y_degr_pix_max += 1;
        }
    }
    int size_raindata_x = std::max(1,x_degr_pix_max - x_degr_pix_min);
    int size_raindata_y = std::max(1,y_degr_pix_max - y_degr_pix_min);


    if (debug) {

        std::cout << "download alt: tile size: " << width_tiles_pix << " " << height_tiles_pix << std::endl;
        std::cout << "download alt: pix range: " << x_degr_pix_min << " " << x_degr_pix_max << " " << y_degr_pix_min << " " << y_degr_pix_max << " "<<std::endl;

        std::cout << "download alt: pix size: " << size_raindata_x << " " << size_raindata_y << std::endl;
    }

    FF::cout << "GlobalTile Data Size: " << size_raindata_x << " " << size_raindata_y <<std::endl;
    FF::cout << "RangeD: " << x_degr_min << " " << x_degr_max << " " << y_degr_min << " " << y_degr_max << std::endl;
    FF::cout << "other: " << degr_per_pix_x << " " << degr_per_pix_y << " "<< std::endl;
    FF::cout << "Range: " << x_degr_pix_min << " " << x_degr_pix_max << " " << y_degr_pix_min << " " << y_degr_pix_max << std::endl;

    int data_gb_sizex = std::max(1,x_degr_pix_max - x_degr_pix_min);
    int data_gb_sizey = std::max(1,y_degr_pix_max - y_degr_pix_min);
    int data_gb_xindex_start = x_degr_pix_min;
    int data_gb_yindex_start = y_degr_pix_min;

    for(int i = 0; i < band_count; i++)
    {
        GeoMapf * res_i = new GeoMapf(0,size_raindata_x,size_raindata_y,y_degr_min,x_degr_min,degr_per_pix_x,degr_per_pix_y,"GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563,AUTHORITY[\"EPSG\",\"7030\"]],AUTHORITY[\"EPSG\",\"6326\"]],PRIMEM[\"Greenwich\",0,AUTHORITY[\"EPSG\",\"8901\"]],UNIT[\"degree\",0.0174532925199433,AUTHORITY[\"EPSG\",\"9122\"]],AUTHORITY[\"EPSG\",\"4326\"]]");
        res.push_back(res_i);
    }
    //FF::cout << " do stitch " << std::endl;
    //stich together
    for(int  i = x_degr_pix_min; i < x_degr_pix_max; i++)
    {
        for(int  j = y_degr_pix_min; j < y_degr_pix_max; j++)
        {
            //get degree coords
            double degr_x = -180.0 + i * degr_per_pix_x;
            double degr_y = -90.0 + j * degr_per_pix_y;

            //get tile index
            int tile_x = std::max(0,std::min(n_tiles_dataset_x -1,(int)std::floor( (180.0 + degr_x) / degrees_tile_x)));
            int tile_y = std::max(0,std::min(n_tiles_dataset_y -1,(int)std::floor( (90.0+ degr_y) /degrees_tile_y)));

            //get index within tile
            int subi_x = std::floor((degr_x -(-180.0+ tile_x * degrees_tile_x))/degr_per_pix_x);
            int subi_y = std::floor(((degr_y -(-90.0 + tile_y * degrees_tile_y))/degr_per_pix_y));

            //FF::cout << "get tile " << tile_x << " " << tile_y << " " << subi_x << " " << subi_y << std::endl;;
            if(subi_y >= height_tile_pix)
            {
                tile_y +=1;
                subi_y = 0;
            }
            if(subi_x >= width_tile_pix)
            {
                tile_x +=1;
                subi_x = 0;
            }
            //console.log("get tile " + tile_x + " " + tile_y + " " + subi_x + " " + subi_y);

            if(subi_x > -1 && subi_y > -1 && subi_x < width_tile_pix && subi_y < height_tile_pix)
            {
                //get relevant tile
                int index_tile = -1;
                for(int l = 0; l < data.size(); l++)
                {
                    if(index_gb_x[l] == tile_x && index_gb_y[l] == tile_y)
                    {
                        index_tile = l;
                        break;
                    }
                }

                if(index_tile > -1)
                {
                    //get value
                    for(int k = 0; k < band_count; k++)
                    {
                        //FF::cout << "k " << j-y_degr_pix_min << " " << i-x_degr_pix_min << std::endl;
                        if(j-y_degr_pix_min > -1 && i-x_degr_pix_min > -1 &&  j-y_degr_pix_min < res[k]->nrRows() && i-x_degr_pix_min <res[k]->nrCols())
                        {
                            //FF::cout << "set: " << subi_x <<" " << subi_y << " " << data[index_tile].value()[k]->data[subi_y][subi_x] << std::endl;
                            res[k]->data[j-y_degr_pix_min][i-x_degr_pix_min]= data[index_tile].value()[k]->data[subi_y][subi_x];

                        }
                    }
                }else
                {
                    //console.log("NOT FOUND!!! " + k + " " + (i-x_degr_pix_min) + " " + (j-y_degr_pix_min) + " " + 0);
                }
            }else
            {
                //console.log("OUTRANGE!!! " + k + " " + (i-x_degr_pix_min) + " " + (j-y_degr_pix_min) + " " + 0);
            }
        }
    }

    //FF::cout << "done stitch" << std::endl;
    //return band collection

    //clean up all the downloaded maps
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            std::vector<GeoMapf *> l = data[i].value();
            //FF::cout << l.size() << std::endl;

            for(int j = 0; j < l.size();j++)
            {
                FF::cout << l[j] << std::endl;
                if(l[j] != nullptr)
                {
                    delete l[j];
                    l[j] = nullptr;

                }
            }
        }
    }

    //FF::cout << " done delete " << std::endl;

    return res;

}

inline std::vector<GeoMapf*> DownloadAndParseGlobalTiled(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area = 1.0,std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={})
{

    std::vector<GeoMapf *> res = {};

    //convert to lat/long

    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(4326);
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
        return res;
    }

    //get the right tiles to download
    double x_degr_min = std::min(ul.x,br.x);
    double x_degr_max = std::max(ul.x,br.x);
    double y_degr_min = std::min(ul.y,br.y);
    double y_degr_max = std::max(ul.y,br.y);

    if(ratio_area != 1.0)
    {
        //enlargen this area
        double x_mid = 0.5 * x_degr_min + 0.5 * x_degr_max;
        double y_mid = 0.5 * y_degr_min + 0.5 * y_degr_max;
        x_degr_min = x_mid + ((x_degr_min - x_mid)*ratio_area);
        x_degr_max = x_mid + ((x_degr_max - x_mid)*ratio_area);
        y_degr_min = y_mid + ((y_degr_min - y_mid)*ratio_area);
        y_degr_max = y_mid + ((y_degr_max - y_mid)*ratio_area);
    }

    int n_tiles_dataset_x = n_tiles_global;
    int n_tiles_dataset_y = n_tiles_global;
    double degrees_tile_x = 360.0/n_tiles_dataset_x;
    double degrees_tile_y = 180.0/n_tiles_dataset_y;

    int tile_x_min = std::max(0,std::min(n_tiles_dataset_x-1,(int)std::floor( (180.0 + x_degr_min) / degrees_tile_x )));
    int tile_x_max = std::max(0,std::min(n_tiles_dataset_x-1,(int)std::floor( (180.0 + x_degr_max)/degrees_tile_x )));
    int tile_y_min = std::max(0,std::min(n_tiles_dataset_y-1,n_tiles_dataset_y-1 - (int)std::floor( (90.0+ y_degr_min) /degrees_tile_y )));
    int tile_y_max = std::max(0,std::min(n_tiles_dataset_y-1,n_tiles_dataset_y-1 - (int)std::floor( (90.0+ y_degr_max) /degrees_tile_y )));

    if(tile_y_min > tile_y_max){
        int temp = tile_y_max;
        tile_y_max = tile_y_min;
        tile_y_min = temp;
    }

    //download all tiles
    int n_tiles_download = (tile_x_max + 1 - tile_x_min)*(tile_y_max + 1 - tile_y_min);

    std::vector<int> index_gb_x = {};
    std::vector<int> index_gb_y = {};

    std::vector<std::string> furls = {};
    std::vector<std::string> f_json_post = {};
    for(int j = tile_x_min; j < tile_x_max+1; j++)
    {
        for(int k = tile_y_min-1; k < tile_y_max+1; k++)
        {

            int x = j;
            int y = k;

            if(customurl.size() > 0)
            {

                index_gb_x.push_back(x);
                index_gb_y.push_back(y);

                std::pair<std::string,std::string> urlandpost =
                        GetCustomUrlAndPost(customurl,
                                            {"x","y","z","d"},
                                            {to_string<int>(x),to_string<int>(y),to_string<int>(0),name}
                                            ,add_props, add_vals);

                std::string url = urlandpost.first;
                std::string post = urlandpost.second;
                furls.push_back(url);
                f_json_post.push_back(post);
            }else
            {
                index_gb_x.push_back(x);
                index_gb_y.push_back(y);

                furls.push_back("https://data.fastflood.org/" + name);
                std::string jsonstring = "{\"token\":\"" + ff_input_token + "\",";

                for(size_t l = 0; l < add_props.size(); l++)
                {
                    jsonstring += "\"" + add_props[l] + "\": \"" + add_vals[l] + "\",\n";
                }


                jsonstring +="\"x\": \"" + std::to_string(x) + "\" , \"y\": \"" + std::to_string(y) + "\" }";
                FF::cout << name << " - " << jsonstring << std::endl;
                f_json_post.push_back(jsonstring);
            }

        }
    }


    //now try and wait for all of them to download
    std::vector<std::optional<std::vector<GeoMapf*>>> data = DownloadFilesGTIFFAndWait(furls,f_json_post,[](){});

    int band_count = 0;
    int width_tile_pix = 0;
    int height_tile_pix = 0;
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            if(data[i].value().size() > 0){
                band_count = data[i].value().size();
                height_tile_pix = data[i].value()[0]->nrRows();
                width_tile_pix = data[i].value()[0]->nrCols();
                break;
            }
        }
    }

    int width_tiles_pix = n_tiles_dataset_x * width_tile_pix;
    int height_tiles_pix = n_tiles_dataset_y * height_tile_pix;

    double degr_per_pix_x = 360.0/(n_tiles_dataset_x * width_tile_pix);
    double degr_per_pix_y = 180.0/(n_tiles_dataset_y * height_tile_pix);
    //now fill in the bands in the raster file

    int x_degr_pix_min = std::max(0,std::min(width_tiles_pix,(int)std::floor((180.0+x_degr_min)/degr_per_pix_x)));
    int x_degr_pix_max = std::max(0,std::min(width_tiles_pix,(int)std::ceil((180.0+x_degr_max)/degr_per_pix_x))) + 1;
    int y_degr_pix_max = std::max(0,std::min(height_tiles_pix,height_tiles_pix - 1 - (int)std::floor((90.0+y_degr_max)/degr_per_pix_y)))+1;
    int y_degr_pix_min = std::max(0,std::min(height_tiles_pix,height_tiles_pix - 1 - (int)std::ceil((90.0+y_degr_min)/degr_per_pix_y)));

    if(y_degr_pix_min >= y_degr_pix_max)
    {
        int temp = y_degr_pix_min;
        y_degr_pix_min = y_degr_pix_max;
        y_degr_pix_max = temp;

        if(y_degr_pix_max == y_degr_pix_min)
        {
            y_degr_pix_max += 1;
        }
    }
    int size_raindata_x = std::max(1,x_degr_pix_max - x_degr_pix_min);
    int size_raindata_y = std::max(1,y_degr_pix_max - y_degr_pix_min);

    FF::cout << "GlobalTile Data Size: " << size_raindata_x << " " << size_raindata_y <<std::endl;
    FF::cout << "RangeD: " << x_degr_min << " " << x_degr_max << " " << y_degr_min << " " << y_degr_max << std::endl;
    FF::cout << "other: " << degr_per_pix_x << " " << degr_per_pix_y << " "<< std::endl;
    FF::cout << "Range: " << x_degr_pix_min << " " << x_degr_pix_max << " " << y_degr_pix_min << " " << y_degr_pix_max << std::endl;

    int data_gb_sizex = std::max(1,x_degr_pix_max - x_degr_pix_min);
    int data_gb_sizey = std::max(1,y_degr_pix_max - y_degr_pix_min);
    int data_gb_xindex_start = x_degr_pix_min;
    int data_gb_yindex_start = y_degr_pix_min;

    for(int i = 0; i < band_count; i++)
    {
        GeoMapf * res_i = new GeoMapf(0,size_raindata_x,size_raindata_y,y_degr_max,x_degr_min,degr_per_pix_x,-degr_per_pix_y,"GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563,AUTHORITY[\"EPSG\",\"7030\"]],AUTHORITY[\"EPSG\",\"6326\"]],PRIMEM[\"Greenwich\",0,AUTHORITY[\"EPSG\",\"8901\"]],UNIT[\"degree\",0.0174532925199433,AUTHORITY[\"EPSG\",\"9122\"]],AUTHORITY[\"EPSG\",\"4326\"]]");
        res.push_back(res_i);
    }
    //FF::cout << " do stitch " << std::endl;
    //stich together
    for(int  i = x_degr_pix_min; i < x_degr_pix_max; i++)
    {
        for(int  j = y_degr_pix_min; j < y_degr_pix_max; j++)
        {
            //get degree coords
            double degr_x = -180.0 + i * degr_per_pix_x;
            double degr_y = 90.0 - j * degr_per_pix_y;

            //get tile index
            int tile_x = std::max(0,std::min(n_tiles_dataset_x -1,(int)std::floor( (180.0 + degr_x) / degrees_tile_x)));
            int tile_y = std::max(0,std::min(n_tiles_dataset_y -1,n_tiles_dataset_y -1-(int)std::floor( (90.0+ degr_y) /degrees_tile_y)));

            //get index within tile
            int subi_x = std::floor((degr_x -(-180.0+ tile_x * degrees_tile_x))/degr_per_pix_x);
            int subi_y = std::floor(- ((degr_y -(90.0 - tile_y * degrees_tile_y))/degr_per_pix_y));

            //console.log("get tile " + tile_x + " " + tile_y + " " + subi_x + " " + subi_y);
            if(subi_y >= height_tile_pix)
            {
                tile_y +=1;
                subi_y = 0;
            }
            if(subi_x >= width_tile_pix)
            {
                tile_x +=1;
                subi_x = 0;
            }
            //console.log("get tile " + tile_x + " " + tile_y + " " + subi_x + " " + subi_y);

            if(subi_x > -1 && subi_y > -1 && subi_x < width_tile_pix && subi_y < height_tile_pix)
            {
                //get relevant tile
                int index_tile = -1;
                for(int l = 0; l < data.size(); l++)
                {
                    if(index_gb_x[l] == tile_x && index_gb_y[l] == tile_y)
                    {
                        index_tile = l;
                        break;
                    }
                }

                if(index_tile > -1)
                {
                    //get value
                    for(int k = 0; k < band_count; k++)
                    {
                        //FF::cout << "k " << j-y_degr_pix_min << " " << i-x_degr_pix_min << std::endl;
                        if(j-y_degr_pix_min > -1 && i-x_degr_pix_min > -1 &&  j-y_degr_pix_min < res[k]->nrRows() && i-x_degr_pix_min <res[k]->nrCols())
                        {
                            //FF::cout << "set: " << subi_x <<" " << subi_y << " " << data[index_tile].value()[k]->data[subi_y][subi_x] << std::endl;
                            res[k]->data[j-y_degr_pix_min][i-x_degr_pix_min]= data[index_tile].value()[k]->data[subi_y][subi_x];

                        }
                    }
                }else
                {
                    //console.log("NOT FOUND!!! " + k + " " + (i-x_degr_pix_min) + " " + (j-y_degr_pix_min) + " " + 0);
                }
            }else
            {
                //console.log("OUTRANGE!!! " + k + " " + (i-x_degr_pix_min) + " " + (j-y_degr_pix_min) + " " + 0);
            }
        }
    }

    //FF::cout << "done stitch" << std::endl;
    //return band collection

    //clean up all the downloaded maps
    for(int i = 0; i < data.size(); i++)
    {
        if(data[i])
        {
            std::vector<GeoMapf *> l = data[i].value();
            //FF::cout << l.size() << std::endl;

            for(int j = 0; j < l.size();j++)
            {
                FF::cout << l[j] << std::endl;
                if(l[j] != nullptr)
                {
                    delete l[j];
                    l[j] = nullptr;

                }
            }
        }
    }

    //FF::cout << " done delete " << std::endl;

    return res;

}

inline std::shared_ptr<GeoMapf> GetGlobalWGSTiledMapWarped(GeoMapf * GlobalTile, std::shared_ptr<GeoMapf> ref, float backupval = 0.0)
{
    std::shared_ptr<GeoMapf> ret = ref->GetCopySP0();

    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(4326);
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
        FF::cout << "Warning: Projection for reference raster is invalid, can not convert tiles" <<std::endl;
        return nullptr;
    }

    //get the right tiles to download
    double x_degr_min = std::min(ul.x,br.x);
    double x_degr_max = std::max(ul.x,br.x);
    double y_degr_min = std::min(ul.y,br.y);
    double y_degr_max = std::max(ul.y,br.y);

    for(int i = 0; i < ref->nrCols(); i++)
    {
        for(int j = 0; j < ref->nrRows(); j++)
        {
            ret->data[j][i]=GlobalTile->SampleLinear(x_degr_min + (x_degr_max-x_degr_min)*((float)(i))/((float)(ref->nrCols())),
                                     y_degr_min + (y_degr_max-y_degr_min)*((float)(j))/((float)(ref->nrRows())));
            if(pcr::isMV(ret->data[j][i]) || !std::isnormal(ret->data[j][i]))
            {
                ret->data[j][i] = backupval;
            }
        }
    }

    return ret;

}


inline double GetGlobalWGSTiledMapAverage(GeoMapf * GlobalTile, std::shared_ptr<GeoMapf> ref)
{
    //input should be lat/lon
    GeoProjection p2 = GeoProjection::GetFromEPSG(4326);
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
        FF::cout << "Warning: Projection for reference raster is invalid, can not convert tiles" <<std::endl;
        return 0.0;
    }

    //get the right tiles to download
    double x_degr_min = std::min(ul.x,br.x);
    double x_degr_max = std::max(ul.x,br.x);
    double y_degr_min = std::min(ul.y,br.y);
    double y_degr_max = std::max(ul.y,br.y);

    double data_rain_avg = 0.0;
    double data_rain_avg_w = 0.0;
    for(int i = 0; i < GlobalTile->nrCols(); i++)
    {
        for(int j = 0; j < GlobalTile->nrRows(); j++)
        {
            double xc_start = GlobalTile->west() + ((float)(i)) * GlobalTile->cellSizeX();
            double xc_end = GlobalTile->west() + ((float)(i+1)) * GlobalTile->cellSizeX();
            double yc_start = GlobalTile->north() + ((float)(j)) * GlobalTile->cellSizeY();
            double yc_end = GlobalTile->north() + ((float)(j+1)) * GlobalTile->cellSizeY();

            if(yc_end < yc_start)
            {
                swapf(yc_end,yc_start);
                //frac_y = std::max(0.0,std::min(0.1,(std::min(yc_end ,y_degr_max)-std::max(y_degr_min,yc_start))))/0.1;

            }
            if(xc_end < xc_start)
            {
                swapf(xc_end,xc_start);
                //frac_x = std::max(0.0,std::min(0.1,std::min(xc_end ,x_degr_max)-std::max(x_degr_min,xc_start)))/0.1;

            }

            float frac_y = std::max(0.0,std::min(0.1,(std::min(yc_end ,y_degr_max)-std::max(y_degr_min,yc_start))))/0.1;
            float frac_x = std::max(0.0,std::min(0.1,std::min(xc_end ,x_degr_max)-std::max(x_degr_min,xc_start)))/0.1;

            float frac =frac_x * frac_y;

            if(!pcr::isMV(GlobalTile->data[j][i]) && std::isnormal(
                        GlobalTile->data[j][i]))
            {

                data_rain_avg += frac * GlobalTile->data[j][i];
                data_rain_avg_w += frac;
            }

        }
    }

    double avg = 0.0;
    if(data_rain_avg_w > 1e-10)
    {
        avg = data_rain_avg/data_rain_avg_w;
    }
    return avg;
}


#endif // GLBDOWNLOAD_H
