#ifndef FFPREPSTRUCTURES_H
#define FFPREPSTRUCTURES_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: culverts, reservoirs, storm drains and catchments.
 *
 * Culverts from both sources are collected separately in their worker threads, and added to the model input after the
 * threads are done (FFPrepMergeCulverts), automatic culverts first.
 */

//-d_culverts: culverts where streams cross roads and railways (OpenStreetMap) (worker thread, see FFPrepMergeCulverts)
inline void FFPrepWorkerAutoCulverts(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    std::mutex &osm_mutex = ctx.osm_mutex;
    ShapeFile* &data_globalosm = ctx.data_globalosm;
    double &dx = ctx.dx;
    FFPrepCulverts &culv = ctx.culverts_auto;

    //download osm data, and get subsurface waterways

    {
        std::lock_guard<std::mutex> lock(osm_mutex);
            if (!data_globalosm) {
                data_globalosm = FFFetchPMTiles(
                             g_input.DEM.get(),
                             "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt",
                             {15},
                             g_input.ff_input_token,1.0,1.0);


            }
    }
    if (data_globalosm && g_input.GradX1 &&g_input.GradX2 && g_input.GradY1 &&g_input.GradY2 ) {

            //SaveVector(data_globalosm,"osm.shp");
            //get all waterway polylines with level < 0
            //or with type classified as a culvert or alike
            //ShapeFile * waterways = GetVectorLayerByName(data_globalosm,"physical_line");
            ShapeFile * roads = GetVectorLayerByName(data_globalosm,"roads");
            ShapeFile * transit = GetVectorLayerByName(data_globalosm,"transit");


            //below is an old approach really, which didnt work so well,
            //as resulting culverts were not consistent with our drainage network
            //we want to deal directrly with the  drainage network
            //and any roads or transit lines in the osm data

            //1: walk the drainage network

            //2: if downstream an obstacle is detected
            //3: place culvert according to protection levels

            //4: put output after obstacle has passed


            std::shared_ptr<cTMapf> CULVPRES = g_input.GradX1->GetCopySP0();
            std::shared_ptr<cTMapf> road_transit_mask = g_input.DEM->GetCopySP0();

            std::cout << "dx for culvert detection "<< dx <<std::endl;
            if (roads) {
                Rasterize(road_transit_mask.get(), roads, "", true, 1.0f, false, false, false);
            }
            if (transit) {
                Rasterize(road_transit_mask.get(), transit, "", true, 1.0f, false, false, false);
            }


            spline cc_fpl({0,2,5,10,20,50,100,1000,10000,100000},
                {1,2,5,10,20,25,30,40,50,100},spline::cspline_hermite);



            //writeRaster(*road_transit_mask,"mask_transit.tif");
            //SaveVector(roads,"ww_roads.shp");
            //SaveVector(transit,"ww_transit.shp");

            auto get_downstream_neighbor = [&](int cr, int cc, int& next_r, int& next_c) -> bool {
                next_r = -1;
                next_c = -1;
                double max_grad = 0.0;

                if (OUTORMV(g_input.GradX1, cr, cc)) return false;

                // Left neighbor (cc - 1)
                if (cc > 0 && !OUTORMV(g_input.GradX1, cr, cc - 1)) {
                    float val = g_input.GradX1->data[cr][cc];
                    if (val < -1e-12) {
                        double abs_val = std::fabs(val);
                        if (abs_val > max_grad) {
                            max_grad = abs_val;
                            next_r = cr;
                            next_c = cc - 1;
                        }
                    }
                }
                // Right neighbor (cc + 1)
                if (cc < g_input.GradX1->nrCols() - 1 && !OUTORMV(g_input.GradX2, cr, cc + 1)) {
                    float val = g_input.GradX2->data[cr][cc];
                    if (val > 1e-12) {
                        double abs_val = std::fabs(val);
                        if (abs_val > max_grad) {
                            max_grad = abs_val;
                            next_r = cr;
                            next_c = cc + 1;
                        }
                    }
                }
                // Up neighbor (cr - 1)
                if (cr > 0 && !OUTORMV(g_input.GradY1, cr - 1, cc)) {
                    float val = g_input.GradY1->data[cr][cc];
                    if (val < -1e-12) {
                        double abs_val = std::fabs(val);
                        if (abs_val > max_grad) {
                            max_grad = abs_val;
                            next_r = cr - 1;
                            next_c = cc;
                        }
                    }
                }
                // Down neighbor (cr + 1)
                if (cr < g_input.GradX1->nrRows() - 1 && !OUTORMV(g_input.GradY2, cr + 1, cc)) {
                    float val = g_input.GradY2->data[cr][cc];
                    if (val > 1e-12) {
                        double abs_val = std::fabs(val);
                        if (abs_val > max_grad) {
                            max_grad = abs_val;
                            next_r = cr + 1;
                            next_c = cc;
                        }
                    }
                }

                return (next_r != -1 && next_c != -1);
            };

            int max_path_len = std::max(5, (int)(150.0f / dx));

            for (int r = 0; r < g_input.GradX1->nrRows(); r++) {
                for (int c = 0; c < g_input.GradX1->nrCols(); c++) {

                    // if there is not a culvert here yet
                    if (CULVPRES->data[r][c] > 0.5 || g_input.Q1->data[r][c] < 15 || g_input.Q1->data[r][c] < 250.0 * 250.0/(dx*dx)) {
                        continue;
                    }

                    // if the starting cell is already a road/transit, we don't start a culvert here
                    if (road_transit_mask->data[r][c] > 0.5) {
                        continue;
                    }

                    // get downstream direction according to Grad maps (careful of bounds or MV)
                    int next_r = -1;
                    int next_c = -1;
                    if (get_downstream_neighbor(r, c, next_r, next_c)) {
                        // check if we are passing over a road or transit line in doing so
                        if (road_transit_mask->data[next_r][next_c] > 0.5) {
                            // start a culvert at (r, c)
                            std::vector<std::pair<int, int>> culvert_path;
                            culvert_path.push_back({r, c});
                            culvert_path.push_back({next_r, next_c});

                            int curr_walk_r = next_r;
                            int curr_walk_c = next_c;
                            bool found_end = false;
                            int end_r = -1;
                            int end_c = -1;
                            int path_len = 1;

                            // walk downslope (within certain distance limit)
                            // by repeatedly finding downstream pixel (careful of bounds or MV)
                            // and attempt to find a non-road/transit gridcell
                             while (path_len < max_path_len) {
                                 if (road_transit_mask->data[curr_walk_r][curr_walk_c] <= 0.5) {
                                     int nr_down = -1;
                                     int nc_down = -1;
                                     if (get_downstream_neighbor(curr_walk_r, curr_walk_c, nr_down, nc_down)) {
                                         if (road_transit_mask->data[nr_down][nc_down] <= 0.5) {
                                             found_end = true;
                                             end_r = curr_walk_r;
                                             end_c = curr_walk_c;
                                             break;
                                         }
                                     }
                                 }

                                 int nr = -1;
                                 int nc = -1;
                                 if (!get_downstream_neighbor(curr_walk_r, curr_walk_c, nr, nc)) {
                                     break;
                                 }

                                 // avoid cycles
                                 bool cycle = false;
                                 for (const auto& p : culvert_path) {
                                     if (p.first == nr && p.second == nc) {
                                         cycle = true;
                                         break;
                                     }
                                 }
                                 if (cycle) {
                                     break;
                                 }

                                 curr_walk_r = nr;
                                 curr_walk_c = nc;
                                 culvert_path.push_back({curr_walk_r, curr_walk_c});
                                 path_len++;
                             }

                             // If we exited the loop and the last cell was non-road/transit, set it
                             if (!found_end && road_transit_mask->data[curr_walk_r][curr_walk_c] <= 0.5) {
                                 int nr_down = -1;
                                 int nc_down = -1;
                                 if (get_downstream_neighbor(curr_walk_r, curr_walk_c, nr_down, nc_down)) {
                                     if (road_transit_mask->data[nr_down][nc_down] <= 0.5) {
                                         found_end = true;
                                         end_r = curr_walk_r;
                                         end_c = curr_walk_c;
                                     }
                                 }
                             }

                            if (found_end && end_r != -1 && end_c != -1) {
                                // calculate capacity based on drainage area
                                double da_pixels = 0.0;
                                if (g_input.Q1 && !OUTORMV(g_input.Q1, r, c)) {
                                    da_pixels = g_input.Q1->data[r][c];
                                }
                                double da_km2 = da_pixels * dx * dx / 1000000.0;
                                double da = std::max(0.01, da_km2);
                                float Cc = 22.5;

                                if(g_input.FPL) {

                                    if (pcr::isMV(g_input.FPL->data[r][c])) {
                                        Cc = 5.0;
                                    }else {
                                        Cc = cc_fpl(g_input.FPL->data[r][c]);
                                    }
                                }

                                float q = 0.75 * Cc * std::pow(0.386*da,0.936*std::pow(da,-0.048)); // The Metric Creager Equation (Americas Standard)

                                //std::cout << "q culvert "<< q << " "<< Cc << " "<< da << " " << g_input.FPL->data[r][c] << std::endl;

                                culv.culvert_r1.push_back((float)r);
                                culv.culvert_c1.push_back((float)c);
                                culv.culvert_r2.push_back((float)end_r);
                                culv.culvert_c2.push_back((float)end_c);
                                culv.culvert_eff.push_back(100.0f);
                                culv.culvert_qmax.push_back(q);

                                // mark all cells on the path as having a culvert
                                for (const auto& p : culvert_path) {
                                    CULVPRES->data[p.first][p.second] = 1.0f;
                                }
                            }
                        }
                    }
                }
            }

            if (roads) {
                delete roads;
                roads = nullptr;
            }
            if (transit) {
                delete transit;
                transit = nullptr;
            }




            /*std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(waterways->GetProjection(),GeoProjection::FromString(g_input.DEM->projectionstring()));

            if (waterways && roads) {
                SaveVector(waterways,"culverts_ww.shp");
                SaveVector(roads,"culverts_ro.shp");

                int attrib_i_l = waterways->GetLayer(0)->GetAttributeIndex("layer");
                int attrib_i_w = waterways->GetLayer(0)->GetAttributeIndex("waterway");

                if (attrib_i_l >=0 && attrib_i_w >= 0)
                {
                    waterways->ForEachShape([&](ShapeLayer * l, Feature *f, int j, LSMShape* s) {
                        //get attribute values
                        std::string level = l->GetAttributeValue(attrib_i_l,j);
                        std::string waterway = l->GetAttributeValue(attrib_i_w,j);

                        if(level != "-1"){return;} //if we are at surface, its channel stuff
                        if(waterway.size() <= 2){return;} //if we dont have a good value for waterway, it might be another type of physical line

                        auto proc_line = [&](LSMShape*li) {
                            if (li->GetVertexCount() <2) {
                                return;
                            }
                            //std::cout << "process culvert "<< std::endl;
                            //get start and end point

                            LSMVector2 p1 = li->GetVertex(0);
                            LSMVector2 p2 = li->GetVertex(li->GetVertexCount()-1);
                            //convert to our model coordinate system
                            if (tr){
                                p1 = tr->Transform(p1);
                                p2 = tr->Transform(p2);
                            }
                            //get row and column
                            int rs = (p1.y - g_input.DEM->north())/g_input.DEM->cellSizeY();
                            int cs = (p1.x - g_input.DEM->west())/g_input.DEM->cellSizeX();
                            int rt = (p2.y - g_input.DEM->north())/g_input.DEM->cellSizeY();
                            int ct = (p2.x - g_input.DEM->west())/g_input.DEM->cellSizeX();
                            int rsn = rs;
                            int csn = cs;
                            int rtn = rt;
                            int ctn = ct;

                            float da = 2.5; //in km
                            //search optimal fit for discharge in small neighborhood
                            int size_window = std::min(5,std::max(2,(int)std::ceil(20/dx)));
                            for (int r2 = -size_window; r2 < size_window; r2++) {
                                for (int c2 = -size_window; c2 < size_window; c2++) {

                                    if (!OUTORMV(g_input.Q1,rs + r2,cs + c2))
                                    {
                                        if (da < g_input.Q1->data[rs + r2][cs + c2]) {
                                            rsn = rs + r2;
                                            csn = cs + c2;
                                        }
                                        da = std::max(da,g_input.Q1->data[rs + r2][cs + c2]);
                                    }
                                }
                            }

                            float da2 = 2.5; //in km
                            for (int r2 = -size_window; r2 < size_window; r2++) {
                                for (int c2 = -size_window; c2 < size_window; c2++) {

                                    if (!OUTORMV(g_input.Q1,rs + r2,cs + c2))
                                    {
                                        if (da2 < g_input.Q1->data[rs + r2][cs + c2]) {
                                            rtn = rt + r2;
                                            ctn = ct + c2;
                                        }
                                        da2 = std::max(da,g_input.Q1->data[rt + r2][ct + c2]);
                                    }
                                }
                            }

                            float q = 2.0 *  0.03 * std::pow(da,0.83); //drainage area based rough estimate of culvert capacity
                            //based on several literature relationships in the USA

                            //finally add a culvert to the model input data
                            if (da > da2)
                            {
                                culv.culvert_r1.push_back(rsn);
                                culv.culvert_c1.push_back(csn);
                                culv.culvert_r2.push_back(rtn);
                                culv.culvert_c2.push_back(ctn);
                            }else {
                                culv.culvert_r1.push_back(rtn);
                                culv.culvert_c1.push_back(ctn);
                                culv.culvert_r2.push_back(rsn);
                                culv.culvert_c2.push_back(csn);
                            }

                            culv.culvert_eff.push_back(1.0);
                            culv.culvert_qmax.push_back(q);
                        };

                        if (s->GetType() == LISEM_SHAPE_LINE) {
                            proc_line(s);
                        }
                        if (s->GetType() == LISEM_SHAPE_MULTILINE) {
                            LSMMultiLine * sm = (LSMMultiLine *)s;
                            for (int i = 0; i < sm->GetLineCount(); i++) {
                                proc_line(s);
                            }
                        }
                    }
                    );

                }

                delete waterways;
                waterways = nullptr;
            }*/

        }
}

//-d_reservoir: reservoirs from global dam data on the rivers of the domain, see FFReservoirsFromDams (worker thread, see FFPrepMergeReservoirs)
inline void FFPrepWorkerDownloadReservoirs(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;

    if(!g_input.Q1)
    {
        FF_INFO("No drainage network (routing maps), dams can not be placed, no automatic reservoirs");
        return;
    }
    ShapeFile* data_dams = FFFetchPMTiles(
                                   g_input.DEM.get(),
                                   "https://pmtiles.fastflood.org/dams.pmtiles/{z}/{x}/{y}.mvt",
                                   {13},
                                   g_input.ff_input_token,1.0,1.0);
    if (data_dams) {
        ctx.reservoirs_auto = FFReservoirsFromDams(data_dams,g_input.DEM.get(),g_input.Q1.get(),ctx.dx);
        delete data_dams;
        data_dams = nullptr;
    }else
    {
        FF_INFO("Could not download dam data, no automatic reservoirs");
    }
}

//-culverts: user culverts from lines (start and end point, capacity and inflow ratio) (worker thread, see FFPrepMergeCulverts)
inline void FFPrepWorkerCulverts(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    FFPrepCulverts &culv = ctx.culverts_user;

    std::string data_or_url = g_parser.GetValue("culverts",0);
    ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
    if(s == nullptr)
    {
        FF_ERROR("Could not read vector file for culverts, though continuing simulation without, file: " + data_or_url);
        return;
    }
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(s->GetProjection(),GeoProjection::FromString(g_input.DEM->projectionstring()));


    //expect shapefile with poylines, capacity
    //or alternatively width, height, shape, roughness




    /*std::vector<float> culvert_r1 = {};
    std::vector<float> culvert_c1 = {};
    std::vector<float> culvert_r2 = {};
    std::vector<float> culvert_c2 = {};
    std::vector<float> culvert_eff = {};
    std::vector<float> culvert_qmax = {};*/


         if (s) {
             //SaveVector(waterways,"culverts.shp");

             int attrib_i_c = s->GetLayer(0)->GetAttributeIndex("capacity");
             int attrib_i_eff = s->GetLayer(0)->GetAttributeIndex("inflow_ratio");

             if (attrib_i_c >=0 )
             {
                 s->ForEachShape([&](ShapeLayer * l, Feature *f, int j, LSMShape* s) {
                     //get attribute values
                     std::string qmax = l->GetAttributeValue(attrib_i_c,j);
                     std::string eff = "100.0";
                     if (attrib_i_eff >= 0) {
                         eff = l->GetAttributeValue(attrib_i_eff,j);
                     }

                     auto proc_line = [&](LSMShape*li) {
                         if (li->GetVertexCount() <2) {
                             return;
                         }
                         //std::cout << "process culvert "<< std::endl;
                         //get start and end point

                         LSMVector2 p1 = li->GetVertex(0);
                         LSMVector2 p2 = li->GetVertex(li->GetVertexCount()-1);
                         //convert to our model coordinate system
                         if (tr){
                             p1 = tr->Transform(p1);
                             p2 = tr->Transform(p2);
                         }
                         //get row and column
                         int rs = (p1.y - g_input.DEM->north())/g_input.DEM->cellSizeY();
                         int cs = (p1.x - g_input.DEM->west())/g_input.DEM->cellSizeX();
                         int rt = (p2.y - g_input.DEM->north())/g_input.DEM->cellSizeY();
                         int ct = (p2.x - g_input.DEM->west())/g_input.DEM->cellSizeX();
                         int rsn = rs;
                         int csn = cs;
                         int rtn = rt;
                         int ctn = ct;

                         float da = 2.5; //in km
                         //search optimal fit for discharge in small neighborhood
                        /*int size_window = std::min(5,std::max(2,(int)std::ceil(20/dx)));
                         for (int r2 = -size_window; r2 < size_window; r2++) {
                             for (int c2 = -size_window; c2 < size_window; c2++) {

                                 if (!OUTORMV(g_input.Q1,rs + r2,cs + c2))
                                 {
                                     if (da < g_input.Q1->data[rs + r2][cs + c2]) {
                                         rsn = rs + r2;
                                         csn = cs + c2;
                                     }
                                     da = std::max(da,g_input.Q1->data[rs + r2][cs + c2]);
                                 }
                             }
                         }

                         float da2 = 2.5; //in km
                         for (int r2 = -size_window; r2 < size_window; r2++) {
                             for (int c2 = -size_window; c2 < size_window; c2++) {

                                 if (!OUTORMV(g_input.Q1,rs + r2,cs + c2))
                                 {
                                     if (da2 < g_input.Q1->data[rs + r2][cs + c2]) {
                                         rtn = rt + r2;
                                         ctn = ct + c2;
                                     }
                                     da2 = std::max(da,g_input.Q1->data[rt + r2][ct + c2]);
                                 }
                             }
                         }

                         float q = 2.0 *  0.03 * std::pow(da,0.83); //drainage area based rough estimate of culvert capacity
                         //based on several literature relationships in the USA
    */
                         //finally add a culvert to the model input data
                         //if (da > da2)
                         {
                             culv.culvert_r1.push_back(rsn);
                             culv.culvert_c1.push_back(csn);
                             culv.culvert_r2.push_back(rtn);
                             culv.culvert_c2.push_back(ctn);
                         }/*else {
                             culv.culvert_r1.push_back(rtn);
                             culv.culvert_c1.push_back(ctn);
                             culv.culvert_r2.push_back(rsn);
                             culv.culvert_c2.push_back(csn);
                         }*/

                         culv.culvert_eff.push_back(std::stof(eff));
                         culv.culvert_qmax.push_back(std::stof(qmax));
                     };

                     if (s->GetType() == LISEM_SHAPE_LINE) {
                         proc_line(s);
                     }
                     if (s->GetType() == LISEM_SHAPE_MULTILINE) {
                         LSMMultiLine * sm = (LSMMultiLine *)s;
                         for (int i = 0; i < sm->GetLineCount(); i++) {
                             proc_line(sm->GetLine(i));
                         }
                     }
                 }
                 );

             }

         }

    delete s;
}

//-swd, -d_swd: storm drain capacity map from user lines or roads (worker thread)
inline void FFPrepWorkerStormDrains(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::mutex &osm_mutex = ctx.osm_mutex;
    ShapeFile* &data_globalosm = ctx.data_globalosm;
    double &dx = ctx.dx;

    ShapeFile * s = nullptr;


    float fpl_av = 15.0;
    if(g_input.FPL) {
        fpl_av = MapAverageRed(g_input.FPL);
        if (!std::isnormal(fpl_av)) {
            fpl_av = 10.0;
        }
        if (fpl_av < 10.0) {
            fpl_av = 10.0;
        }

    }

    if(g_parser.IsArgSet("swd") ) {
        std::string data_or_url = g_parser.GetValue("swd",0);
        s = GetShapeFileFromFileURLorData(data_or_url);
    }

    //expect shapefile with poylines, and property capacity
    //alternatively with width, height, shape, roughness
    //in_spacing in_width, in_height, in_shape, in_eff

    if(g_parser.IsArgSet("d_swd") )
    {
        std::lock_guard<std::mutex> lock(osm_mutex);
        if (!data_globalosm)
        {
            data_globalosm = FFFetchPMTiles(
                         g_input.DEM.get(),
                         "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt",
                         {15},
                         g_input.ff_input_token,1.0,1.0);
            //SaveVector(data_globalosm,"allosmdata.shp");
        }
        if (data_globalosm)
        {
        //generate temporary low-res raster for capacity per road block

            ShapeFile * roads = GetVectorLayerByName(data_globalosm,"roads");
            if (roads)
            {
                roads->SetProjection(GeoProjection::GetFromEPSG(3857));
                s = roads;
                //const float cap = 20.0 * 15.0 *(1.0 + std::pow(std::log10(fpl_av),0.75))/3600000.0;
                float ds_5 = 0.80 * g_input.ds_5;
                //increase to simulate subsurface stormwater drainage
                float fac = g_input.swd_eff *std::max(1.0f,std::log10(0.25f*std::max(10.0f,fpl_av-15.0f)));
                float cap = ds_5 * fac;

                if(g_input.swd_set) {
                    cap = /*infil +*/ g_input.swd_eff * g_input.swd_setval;
                }
                //estimate capacity per square meter length
                //set the right attributes
                //then get the actual storm water drainage capacity rates rasterized from there.
                ShapeLayer * ls = s->GetLayer(0);
                int idx = ls->GetAttributeIndex("cap");
                if (idx < 0) {
                    idx = ls->AddAttribute("cap",ATTRIBUTE_TYPE_FLOAT64);
                }
                for (int i = 0; i < ls->GetFeatureCount(); i++) {
                    ls->SetFeatureAttribute(i,idx, (double)cap);
                }
            }
        }
    }


    if (s) {
        g_input.SWDCAP = g_input.DEM->GetCopySP0();
        g_input.SWDCAP->setAllMV();
        if (g_parser.IsArgSet("swdout")) {

            ShapeFile * s_warp = VectorWarp(s,GeoProjection::GetFromEPSG(4326));
            SaveVector(s_warp,g_parser.GetValue("swdout",0));
            s_warp->Destroy();
            delete s_warp;
            s_warp = nullptr;
        }

        //now we rasterize and make sure spatially we are doing
        //capacity well, we just do our data fill algorithm here to
        // do it quickly
        Rasterize(g_input.SWDCAP.get(),s,"cap",false,1.0,false,false,false,true);

        //use this as the Capacity layer
        MapDataFill(g_input.SWDCAP.get(),std::max(1.0,40.0/dx),10,false,true);

        if (g_parser.IsArgSet("swdcaprasterout")) {
            writeRaster(*g_input.SWDCAP.get(),g_parser.GetValue("swdcaprasterout",0));
        }
        delete s;
        s = nullptr;
    }
}

//-reservoirs: reservoirs from points (capacity, inflow capacity) (worker thread, see FFPrepMergeReservoirs)
inline void FFPrepWorkerReservoirs(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    FFReservoirList &resv = ctx.reservoirs_user;

    //these are supposed to be points
    std::string data_or_url = g_parser.GetValue("reservoirs",0);
    ShapeFile * sres = GetShapeFileFromFileURLorData(data_or_url);
    if (sres  == nullptr) {
            FF_ERROR("Could not read vector file for reservoirs, though continuing simulation without, file: " + data_or_url);
            return;
    }
    std::shared_ptr<cTMapf> demptr = g_input.DEM;
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(sres->GetProjection(),GeoProjection::FromString(g_input.DEM->projectionstring()));

    std::cout << "reservoir layers " << sres->GetLayerCount() << std::endl;

    for(size_t l = 0; l < sres->GetLayerCount(); l++) {
        ShapeLayer * lay = sres->GetLayer(l);
        int id_cap = lay->GetAttributeIndex("capacity");
        int id_incap = lay->GetAttributeIndex("incap");
        if (id_cap < 0){ FF_INFO("Could not find capacity attribute in reservoir shape");};
        if (id_incap < 0){ FF_INFO("Could not find incap attribute in reservoir shape");};

         for(size_t i = 0; i < lay->GetFeatureCount(); i++) {
             Feature* f = lay->GetFeature(i);
              for(size_t k = 0; k < f->GetShapeCount(); k++) {
                  LSMShape * s = f->GetShape(k);
                  if (s->GetType() == LISEM_SHAPE_POINT) {
                      //get location
                      LSMVector2 p1 = s->GetVertex(0);
                      //warp it
                      if (tr) {
                          p1 = tr->Transform(p1);
                      }
                      //now to pixel coordinates
                      int r0 = std::floor((p1.y - demptr->north())/demptr->cellSizeY());
                      int c0 = std::floor((p1.x - demptr->west())/demptr->cellSizeX());

                      FF::coutI << "Add reservoir at y: " << p1.y  << " " << p1.x << " r " << r0 << " c " << c0 << std::endl;

                      //add if inside grid
                      if (r0 >= 0 && r0 < demptr->nrRows() && c0 >= 0 && c0 < demptr->nrCols()) {


                          resv.reservoir_qmax.push_back(0);
                          resv.reservoir_points.push_back(c0);
                          resv.reservoir_points.push_back(r0);
                          resv.reservoir_slengths.push_back(1);
                          resv.reservoir_ptype.push_back(0);
                          if (id_incap >= 0) {
                              std::string val_incap = lay->GetAttributeValue(id_incap,f);

                              FF::coutI << "inflow capacity: " << std::stof(val_incap) <<  std::endl;
                              resv.reservoir_incap.push_back(std::stof(val_incap));
                          }else {

                              resv.reservoir_incap.push_back(0);
                          }
                          if (id_cap >= 0) {
                              std::string val_cap = lay->GetAttributeValue(id_cap,f);

                              FF::coutI << "capacity: " << std::stof(val_cap) <<  std::endl;
                              resv.reservoir_capacity.push_back(std::stof(val_cap));
                          }else {

                              resv.reservoir_capacity.push_back(0);
                          }

                      }
                  }
              }
         }
    }

    sres->Destroy();
    delete sres;
}

//-catchout: export sub-catchments (worker thread)
inline void FFPrepWorkerCatchments(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    //do a catchment clump on the drainage networ
    std::shared_ptr<cTMapf> catchments = SubCatchmentsFromDInfDrainage(
        g_input.DEM.get(),
    g_input.GradX1.get(),
     g_input.GradX2.get(),
     g_input.GradY1.get(),
     g_input.GradY2.get(),
     g_input.Q1.get(),5000);
    //writeRaster(*(catchments.get()),g_parser.GetValue("catchout",0));

    //filter out catchments that are too small, they will be merged later
    cTMapf * area = MapAreaArea(catchments.get());

    for (int r = 0; r < area->nrRows();r++) {
        for (int c = 0; c < area->nrCols();c++)
        {
            if (!pcr::isMV(area->data[r][c])) {
                float areah = area->data[r][c]/(std::fabs(area->cellSizeX()*area->cellSizeY()));
                if (areah < 150) {
                    catchments->data[r][c] = -1;
                }
            }
        }
    }
    ShapeFile * catchmentsshape = Vectorize(catchments.get(),"id",true);

    //set the right coordinate system
    //convert to pseudo mercator?

    //save it
    catchmentsshape->SetProjection(GeoProjection::FromString(g_input.DEM->projectionstring()));
    SaveVector(catchmentsshape,g_parser.GetValue("catchout",0),true);
    catchmentsshape->Destroy();
    delete catchmentsshape;
    delete area;
}

//add the reservoirs of both worker threads to the model input, in a fixed order (dams first)
inline void FFPrepMergeReservoirs(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    for(FFReservoirList * resv : {&ctx.reservoirs_auto, &ctx.reservoirs_user})
    {
        g_input.reservoir_qmax.insert(g_input.reservoir_qmax.end(),resv->reservoir_qmax.begin(),resv->reservoir_qmax.end());
        g_input.reservoir_points.insert(g_input.reservoir_points.end(),resv->reservoir_points.begin(),resv->reservoir_points.end());
        g_input.reservoir_slengths.insert(g_input.reservoir_slengths.end(),resv->reservoir_slengths.begin(),resv->reservoir_slengths.end());
        g_input.reservoir_ptype.insert(g_input.reservoir_ptype.end(),resv->reservoir_ptype.begin(),resv->reservoir_ptype.end());
        g_input.reservoir_incap.insert(g_input.reservoir_incap.end(),resv->reservoir_incap.begin(),resv->reservoir_incap.end());
        g_input.reservoir_capacity.insert(g_input.reservoir_capacity.end(),resv->reservoir_capacity.begin(),resv->reservoir_capacity.end());
        *resv = FFReservoirList();
    }
}

//add the culverts of both worker threads to the model input, in a fixed order (automatic culverts first)
inline void FFPrepMergeCulverts(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    for(FFPrepCulverts * culv : {&ctx.culverts_auto, &ctx.culverts_user})
    {
        g_input.culvert_r1.insert(g_input.culvert_r1.end(),culv->culvert_r1.begin(),culv->culvert_r1.end());
        g_input.culvert_c1.insert(g_input.culvert_c1.end(),culv->culvert_c1.begin(),culv->culvert_c1.end());
        g_input.culvert_r2.insert(g_input.culvert_r2.end(),culv->culvert_r2.begin(),culv->culvert_r2.end());
        g_input.culvert_c2.insert(g_input.culvert_c2.end(),culv->culvert_c2.begin(),culv->culvert_c2.end());
        g_input.culvert_eff.insert(g_input.culvert_eff.end(),culv->culvert_eff.begin(),culv->culvert_eff.end());
        g_input.culvert_qmax.insert(g_input.culvert_qmax.end(),culv->culvert_qmax.begin(),culv->culvert_qmax.end());
        *culv = FFPrepCulverts();
    }
}

#endif // FFPREPSTRUCTURES_H
