#ifndef FFPREPBCOND_H
#define FFPREPBCOND_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: boundary conditions and flood protection.
 *
 * The boundary condition steps run in one worker thread (FFPrepWorkerBoundary), in this order.
 */

//-protectionlevels, -d_protectionlevels: flood protection levels
inline int FFPrepProtectionLevels(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    if(g_parser.IsArgSet("protectionlevels"))
    {
        //workers.push_back(FFRunThread([&]()
        {
            float val_fpl = g_parser.GetValueD("protectionlevels",0);

            if (g_parser.IsArgSet("mult_fpl"))
            {
                val_fpl *= g_parser.GetValueD("mult_fpl",0);
            }

            g_input.FPL = g_input.DEM->GetCopySP0();
            for(int r = 0; r < g_input.DEM->Rows(); r++)
            {
                for(int c = 0; c < g_input.DEM->Cols(); c++)
                {
                    g_input.FPL->data[r][c] = val_fpl;
                }
            }


        }//));

    }else if(g_parser.IsArgSet("d_protectionlevels"))
    {
        //workers.push_back(FFRunThread([&]()
        {

            //get the bias-corrected glofas return periods
            std::vector<GeoMapf *> qda = FFFetchGlobalTiledAlt("calib_q",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

            if(qda.size() > 0)
            {

                g_input.FPL = GetGlobalWGSTiledMapWarped(qda[0],g_input.DEM,0);
                if (g_parser.IsArgSet("mult_fpl")) {
                    for (int r = 0; r < g_input.FPL->Rows();r++) {
                        for (int c = 0; c < g_input.FPL->Cols();c++) {
                            if (!pcr::isMV(g_input.FPL->data[r][c])) {
                                g_input.FPL->data[r][c] *= g_parser.GetValueD("mult_fpl",0);
                            }
                        }
                    }
                }
                Safe_Delete_MapVector(qda);
            }else
            {
                FF::coutE << "Error, could not download flood protection levels." <<std::endl;
                clear_maps();
                return -1;
            }
            //first band is flood protection levels

        }//));
    }
    if(g_parser.IsArgSet("autoprocessgridfeed"))
    {
        g_input.BCONDWHMAP = g_input.DEM->GetCopySP();
    }
    return FF_PREP_CONTINUE;
}

//-bcond: user boundary conditions (discharge, drainage area) from points
inline int FFPrepBoundaryUser(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("bcond"))
    {
        //get the data
        std::string data_or_url = g_parser.GetValue("bcond",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s == nullptr)
        {
            clear_maps();
            return -1;
        }

        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for adaptation, perhaps invalid formatting (continuing simulation)" << std::endl;
        }

        //now rasterize it
        GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
        //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
        GeoProjection p2 = GeoProjection::GetFromWKT(g_input.DEM->projectionstring());
        GeoCoordTransformer *tr = nullptr;

        if(p2.IsValid())
        {

            //conver to local coordinates and then pixel row/col
            tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
        }else
        {
            FF::coutE << "bcond input shapes can not be transfered to unknown coordinate system of model domain, assuming same coordinate system as model domain" <<std::endl;
        }


        s->ForEachShape([&](ShapeLayer * l, Feature *f, int j, LSMShape* s)
        {

            if(s->GetType() == FH_SHAPE_POINT)
            {
                int i_di = l->GetAttributeIndex("discharge");
                int i_da = l->GetAttributeIndex("area");

                std::string value_di = l->GetAttributeValue(i_di, j);
                std::string value_da = l->GetAttributeValue(i_da, j);

                LSMVector2 pnew = s->GetVertex(0);
                LSMVector2 porg = pnew;
                //convert coordinates
                if(p2.IsValid())
                {
                    pnew = tr->Transform(pnew);
                }

                //convert to pixel index
                pnew = LSMVector2((pnew.x-g_input.DEM->west())/g_input.DEM->cellSizeX(),(pnew.y-g_input.DEM->north())/g_input.DEM->cellSizeY());

                //emplace into the rainfall data
                if(is_number(value_di))
                {
                    g_input.vals_discharge_cond.push_back(std::stod(value_di));
                    g_input.r_discharge_cond.push_back(pnew.y);
                    g_input.c_discharge_cond.push_back(pnew.x);
                }
                if(is_number(value_da))
                {
                    g_input.vals_da_cond.push_back(std::stod(value_da));
                    g_input.r_da_cond.push_back(pnew.y);
                    g_input.c_da_cond.push_back(pnew.x);
                }else {
                    FF_INFO("Drainage area is not found for q: " + value_di + " da: " + value_da);
                }
                //add to list
                BoundaryCondition bcp;
                LSMVector2 ltlng = LSMVector2(porg.y,porg.x);
                bcp.lat = ltlng.y;
                bcp.lng = ltlng.x;
                bcp.r = pnew.y;
                bcp.c = pnew.x;
                if(is_number(value_da))
                {
                    bcp.drainage_area = std::stod(value_da);
                }
                if(is_number(value_di))
                {
                    bcp.discharge = std::stod(value_di);
                }

                g_input.list_bcond.push_back(bcp);
            }

        });

        /*for(int i = 0; i < g_input.vals_discharge_cond.size(); i++)
        {
            int r = g_input.r_discharge_cond[i];
            int c = g_input.c_discharge_cond[i];
            if(r >-1 && r < g_input.DEM->nrRows() && c> -1 && c < g_input.DEM->nrCols())
            {
                g_input.RAIN->data[r][c] +=g_input.vals_discharge_cond[i]  * 3600.0 * 1000.0/(std::fabs(g_input.dx)*std::fabs(g_input.dx));
            }
        }*/

        if(p2.IsValid())
        {
            delete tr;
        }
        //Rasterize(in_maps[0],s, "height",true,1.0,false,false,true);
        //custom processing so we can enter the polyline data into the algorithms

        delete s;

    }

    //run hydrology and infiltration
    //pre-calculate what its going to be!
    return FF_PREP_CONTINUE;
}

//-autoriver, -forecast_q, -bcondgrid: inflow boundary conditions where rivers enter the domain
inline int FFPrepBoundaryRivers(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    float &min_da_bcon = ctx.min_da_bcon;
    float &ff_zl_ratio_globalrivers = ctx.ff_zl_ratio_globalrivers;
    ShapeFile* &data_globalriver = ctx.data_globalriver;

    if((g_parser.IsArgSet("autoriver") || g_parser.IsArgSet("forecast_q") || g_parser.IsArgSet("bcondgrid")) && !g_parser.IsArgSet("noautobcond"))
    {

        if (!data_globalriver) {

            data_globalriver =
                    FFFetchPMTiles(
                        g_input.ff_ret_WH.get(),
                        FF_URL_RIVERS,
                        FFRiverLevels(g_input.ff_ret_WH.get()),
                        g_input.ff_input_token,1.25,ff_zl_ratio_globalrivers);
            if(data_globalriver == nullptr)
            {
                FF::coutE << "Could not download global river data, no automatic river boundary conditions" << std::endl;
                return -1;
            }
            FF::coutI << "globalglobal river data" <<  data_globalriver->GetShapeCount() << std::endl;

        }

        if(data_globalriver == nullptr)
        {
            FF::coutE << "No global river data, no automatic river boundary conditions" << std::endl;
            return -1;
        }
        FF::coutI << "global rivers shapecount in region: " <<  data_globalriver->GetShapeCount() << std::endl;

        //writeRaster(*data_qda[2],"test.tif");
        if(g_parser.IsArgSet("globalrivertestout"))
        {
            SaveVector(data_globalriver,g_parser.GetValue("globalrivertestout",0));
        }

        std::vector<int> rqpoint_r = {};
        std::vector<int> rqpoint_c = {};
        std::vector<double> rqpoint_da = {};
        std::vector<bool> rqpoint_isdetailed = {};

        double area_model = g_input.dx * g_input.dx * ((double)(g_input.ff_ret_WH.get()->nrRows())) * ((double)(g_input.ff_ret_WH.get()->nrCols()))/1000000.0;

        //SaveVector(data_globalriver,"rivers.shp","ESRI Shapefile");
        //download shapetiles of the global rivers
        WalkPolyLinesOnRaster(g_input.ff_ret_WH.get(), data_globalriver, [&](int r,int c,ShapeLayer * l, Feature * f, LSMShape* s)
                              {
                                //get drainage area from shape attributes
                                int id = l->GetAttributeIndex("UPLAND_SKM");
                                if(id >= 0)
                                {
                                    std::string val_da =  l->GetAttributeValue(id,f);

                                    bool ok = true;
                                    double da = StringToDouble(val_da,&ok);
                                    bool found_already =false;

                                    for(int adp = 0; adp < rqpoint_r.size(); adp++)
                                    {
                                        if(rqpoint_r[adp] == r && rqpoint_c[adp] == c)
                                        {
                                            found_already = true;
                                        }
                                    }
                                    //we only add points that have a drainage area greater than 25 percent of the model area
                                    if((ok && da > min_da_bcon * area_model) && !found_already)
                                    {
                                        FF::coutI << "found river point entering model domain " << r << " " << c <<std::endl;
                                        rqpoint_da.push_back(da);
                                        rqpoint_r.push_back(r);
                                        rqpoint_c.push_back(c);

                                        int id2 = l->GetAttributeIndex("is_detaile");
                                        if(id2 >= 0)
                                        {
                                            std::string val_isd =  l->GetAttributeValue(id2,f);

                                            FF::coutI << " is detailed river? " << val_isd<<std::endl;
                                            ok = true;
                                            double isdetailed = StringToDouble(val_isd,&ok);
                                            if(ok && isdetailed > 0.5)
                                            {
                                                rqpoint_isdetailed.push_back(true);
                                            }else
                                            {
                                                rqpoint_isdetailed.push_back(false);
                                            }
                                        }else
                                        {
                                            rqpoint_isdetailed.push_back(false);
                                        }
                                    }
                                }

                              },true,true);


        //One river, one inflow. A river that crosses the domain edge more than once (a border river, or a river
        //meandering along the edge) gives several "entering" points with (nearly) the same upstream area. That is
        //the same water: adding the discharge at every crossing multiplies the inflow. Within such a group only the
        //crossing farthest from the point where the river leaves the domain (the upstream entry) is kept, so no
        //inflow of that river is placed next to its own outflow either. A single inflow is never removed (a river
        //that cuts a corner of the domain enters close to where it leaves and still needs its discharge).
        if(rqpoint_r.size() > 1)
        {
            std::vector<int> out_r;
            std::vector<int> out_c;
            std::vector<double> out_da;
            WalkPolyLinesOnRaster(g_input.ff_ret_WH.get(), data_globalriver, [&](int r,int c,ShapeLayer * l, Feature * f, LSMShape* s)
                                  {
                                    int id = l->GetAttributeIndex("UPLAND_SKM");
                                    if(id >= 0)
                                    {
                                        bool ok = true;
                                        double da = StringToDouble(l->GetAttributeValue(id,f),&ok);
                                        if(ok && da > min_da_bcon * area_model)
                                        {
                                            out_r.push_back(r);
                                            out_c.push_back(c);
                                            out_da.push_back(da);
                                        }
                                    }
                                  },true,true,true);

            const double same_river_tolerance = 0.02;
            auto same_river = [&](double a, double b)
            {
                return std::fabs(a - b) <= same_river_tolerance * std::max(a, b);
            };
            //distance in cells to the nearest outflow point of the same river (-1: none found)
            auto distance_to_outflow = [&](size_t i)
            {
                double best = -1.0;
                for(size_t k = 0; k < out_r.size(); k++)
                {
                    if(same_river(rqpoint_da[i], out_da[k]))
                    {
                        double d = (double)(std::max(std::abs(rqpoint_r[i] - out_r[k]), std::abs(rqpoint_c[i] - out_c[k])));
                        if(best < 0.0 || d < best)
                        {
                            best = d;
                        }
                    }
                }
                return best;
            };

            std::vector<bool> keep(rqpoint_r.size(), true);
            for(size_t i = 0; i < rqpoint_r.size(); i++)
            {
                if(!keep[i])
                {
                    continue;
                }
                for(size_t j = i + 1; j < rqpoint_r.size(); j++)
                {
                    if(!keep[j] || !same_river(rqpoint_da[i], rqpoint_da[j]))
                    {
                        continue;
                    }
                    double di = distance_to_outflow(i);
                    double dj = distance_to_outflow(j);
                    size_t drop = (dj > di) ? i : j;
                    keep[drop] = false;
                    FF::coutI << "Inflow not added: same river as another inflow (upstream area " << rqpoint_da[drop]
                              << " km2) at " << rqpoint_r[drop] << " " << rqpoint_c[drop]
                              << ((distance_to_outflow(drop) >= 0.0)? ", closer to where this river leaves the domain" : "") << std::endl;
                    if(drop == i)
                    {
                        break;
                    }
                }
            }
            std::vector<int> nr, nc;
            std::vector<double> nda;
            std::vector<bool> nisd;
            for(size_t i = 0; i < rqpoint_r.size(); i++)
            {
                if(keep[i])
                {
                    nr.push_back(rqpoint_r[i]);
                    nc.push_back(rqpoint_c[i]);
                    nda.push_back(rqpoint_da[i]);
                    nisd.push_back(i < rqpoint_isdetailed.size() ? (bool)(rqpoint_isdetailed[i]) : false);
                }
            }
            rqpoint_r = nr;
            rqpoint_c = nc;
            rqpoint_da = nda;
            rqpoint_isdetailed = nisd;
        }

        bool use_bcondgrid = g_parser.IsArgSet("bcondgrid");
        std::vector<GeoMapf*> data_qda;
        GeoMapf * data_da = nullptr;
        GeoMapf * data_q = nullptr;
        int bias_fc = 0;

        if(use_bcondgrid)
        {
            std::string q_file = g_parser.GetValue("bcondgrid", 0);
            std::string da_file = g_parser.GetValue("bcondgrid", 1);

            FF::coutI << "Loading river boundary condition grids: Q=" << q_file << ", DA=" << da_file << std::endl;

            data_q = readRaster(q_file);
            if(!data_q)
            {
                FF_ERROR("Could not load boundary condition discharge raster from: " + q_file);
                clear_maps();
                return -1;
            }

            data_da = readRaster(da_file);
            if(!data_da)
            {
                delete data_q;
                FF_ERROR("Could not load boundary condition drainage area raster from: " + da_file);
                clear_maps();
                return -1;
            }
        }
        else if(g_parser.IsArgSet("autoriver"))
        {
            data_qda = FFFetchGlobalTiledAlt("calib_q",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,2.0,customurl,{},{},50);
            if(data_qda.size() >= 10)
            {
                data_da = data_qda[2];
            }
            else
            {
                Safe_Delete_MapVector(data_qda);
                FF_ERROR("Could not download calib_q river data");
                clear_maps();
                return -1;
            }
        }else
        {

            std::vector<std::string> options_extra;
            std::vector<std::string> vals_extra;

            int ensemble_member = g_parser.GetValueI("forecast_q",1);
            int start_time = g_parser.GetValueI("forecast_q",2);

            if(!LSMInterval(g_glofas_min,g_glofas_max).Contains(start_time))
            {
                FF_ERROR("The discharge forecast time should be between 0 and 240 hours");
            }

            options_extra.push_back("date");
            std::string date = g_parser.GetValue("forecast_q",0);
            if(date == "latest")
            {
                date = GetCurrentTimeGMT().hours < 12 ? GetCurrentDateStringFCCode(-1):GetCurrentDateStringFCCode(0);
                FF::coutI << "Latest date is: " << date << std::endl;
            }
            vals_extra.push_back(date);

            //download the forecast data
            data_qda = FFFetchGlobalTiledAlt("glofasfc",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 2.0, customurl,
                                                                         options_extra, vals_extra,50);

            bool errorfc = false;
            if(data_qda.size() <10){ errorfc = true; }
            else if(data_qda[0] == nullptr){ errorfc = true;  }

            //if the user wants the latest, try one day earlier, but do set the bias accordingly.
            //Note: This tries 24 hours earlier, not 1 moment earlier
            if(g_parser.GetValue("forecast_q",0) == "latest" && errorfc )
            {
                errorfc = false;
                Safe_Delete_MapVector(data_qda);

                bias_fc = 24;
                date = GetCurrentTimeGMT().hours < 12 ? GetCurrentDateStringFCCode(-2):GetCurrentDateStringFCCode(-1);
                vals_extra[0] = date;
                data_qda = FFFetchGlobalTiledAlt("glofasfc",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 2.0, customurl,
                                                                             options_extra, vals_extra,50);

                if(data_qda.size() < 10){ errorfc = true; }
                else if(data_qda[0] == nullptr){ errorfc = true;  }
            }

            if(errorfc)
            {
                // no forecast of the rivers for this date, or none here: the GloFAS tiles cover the larger rivers. The
                //run goes on with the forecast rain alone; an error here made a finished run end as failed, and the
                //steps of the boundaries after this one were skipped
                Safe_Delete_MapVector(data_qda);
                FF::coutI << "Warning: could not download the forecast river discharge (GloFAS) of " << date
                          << ": no river inflow from the forecast, the forecast rain only" << std::endl;
                return FF_PREP_CONTINUE;
            }
            if(data_qda.size() >= 31)
            {
                data_da = data_qda[30];
            }

        }

        GeoProjection p1 = GeoProjection::GetFromWKT(g_input.ff_ret_WH.get()->projectionstring());
        GeoProjection p2;
        if(data_da)
        {
            p2 = GeoProjection::GetFromWKT(data_da->projectionstring());
            if(!p2.IsValid())
            {
                if(std::fabs(data_da->north()) <= 90.0 && std::fabs(data_da->north() + data_da->cellSizeY() * ((double)data_da->nrRows())) <= 90.0 && std::fabs(data_da->west()) <= 180.0)
                {
                    p2 = GeoProjection::GetFromEPSG(4326);
                }
                else if(p1.IsValid())
                {
                    p2 = p1;
                }
            }
        }
        else
        {
            p2 = GeoProjection::GetFromEPSG(4326);
        }
        std::shared_ptr<GeoCoordTransformer> tr = std::shared_ptr<GeoCoordTransformer>(GeoCoordTransformer::GetCoordTransformer(p1,p2));

        if(data_da)
        {
            //for each input point
            for(size_t i = 0; i <rqpoint_r.size(); i++)
            {
                //get location in target data map
                LSMVector2 p_target = tr ? tr->Transform(LSMVector2(g_input.ff_ret_WH.get()->west() + ((double)rqpoint_c[i])*g_input.ff_ret_WH.get()->cellSizeX(),g_input.ff_ret_WH.get()->north()+ ((double)rqpoint_r[i])*g_input.ff_ret_WH.get()->cellSizeY())) : LSMVector2(g_input.ff_ret_WH.get()->west() + ((double)rqpoint_c[i])*g_input.ff_ret_WH.get()->cellSizeX(),g_input.ff_ret_WH.get()->north()+ ((double)rqpoint_r[i])*g_input.ff_ret_WH.get()->cellSizeY());

                double da_real = std::max(1e-12,rqpoint_da[i]);
                bool found = false;
                double da_best = 0.0;
                int r_globd_best = -1;
                int c_globd_best = -1;
                double q_val = 0.0;

                if(use_bcondgrid)
                {
                    RiverGridMatchResult match = FindBestRiverGridMatch(data_da, data_q, p_target.x, p_target.y, da_real, 0.0);
                    if(match.found)
                    {
                        found = true;
                        da_best = match.da_best;
                        r_globd_best = match.best_r;
                        c_globd_best = match.best_c;
                        q_val = match.q_val;
                    }
                }
                else if(g_parser.IsArgSet("autoriver"))
                {
                    RiverGridMatchResult match = FindBestRiverGridMatch(data_da, nullptr, p_target.x, p_target.y, da_real, 1.0 / 1000000.0);

                    // return period of the river discharge; above 100 y (the largest return level in the data)
                    // the discharge is extrapolated with a Gumbel distribution (see below), up to 1000 y
                    int rp_q = std::max(2,std::min(1000,g_parser.GetValueI("autoriver",0)));
                    FF::coutI << "autoriver search: "  << data_da->nrRows() << "  " << data_da->nrCols() << " "  << match.r_center << "  " << match.c_center <<std::endl;

                    if(match.found)
                    {
                        found = true;
                        da_best = match.da_best;
                        r_globd_best = match.best_r;
                        c_globd_best = match.best_c;

                        //spline interpolate for return period
                        const std::vector<double> rl_rp = {2,5,10,20,50,100};
                        std::vector<double> rl_q = {
                                       data_qda[4]->data[r_globd_best][c_globd_best],
                                       data_qda[5]->data[r_globd_best][c_globd_best],
                                       data_qda[6]->data[r_globd_best][c_globd_best],
                                       data_qda[7]->data[r_globd_best][c_globd_best],
                                       data_qda[8]->data[r_globd_best][c_globd_best],
                                       data_qda[9]->data[r_globd_best][c_globd_best],
                                   };
                        if(rp_q <= 100)
                        {
                            spline srf(rl_rp,rl_q);
                            q_val = srf((double)rp_q);
                        }else
                        {
                            // Gumbel (EV1) extrapolation beyond 100 y: Q(T) = Q100 + b (y(T) - y(100)),
                            // with the reduced variate y(T) = -ln(-ln(1 - 1/T)) and b the least-squares slope
                            // of Q against y over the 10 - 100 y return levels (never negative).
                            // (Before, the return period was capped at 200 y and the spline extrapolated beyond
                            // 100 y, so 200, 500 and 1000 y all got the same discharge.)
                            auto gumbel_y = [](double T){ return -std::log(-std::log(1.0 - 1.0/T)); };
                            double sy = 0.0, sq = 0.0, syy = 0.0, syq = 0.0; int n = 0;
                            for(size_t k = 2; k < rl_rp.size(); k++)
                            {
                                double y = gumbel_y(rl_rp[k]);
                                double q = rl_q[k];
                                if(!std::isfinite(q)) continue;
                                sy += y; sq += q; syy += y*y; syq += y*q; n++;
                            }
                            double b = 0.0;
                            if(n >= 2)
                            {
                                double den = n*syy - sy*sy;
                                if(std::fabs(den) > 1e-12) b = (n*syq - sy*sq)/den;
                            }
                            b = std::max(0.0,b);
                            q_val = rl_q[5] + b*(gumbel_y((double)rp_q) - gumbel_y(100.0));
                        }
                    }

                }else
                {
                    RiverGridMatchResult match = FindBestRiverGridMatch(data_da, nullptr, p_target.x, p_target.y, da_real, 1.0 / 1000000.0);

                    if(match.found)
                    {
                        found = true;
                        da_best = match.da_best;
                        r_globd_best = match.best_r;
                        c_globd_best = match.best_c;
                        q_val = data_qda[0]->data[r_globd_best][c_globd_best];

                        //now get for this location the peak discharge forecast
                        int t_start = g_parser.GetValueI("forecast_q",2);
                        int time_max_gl = 0;
                        for(int ti = 0; ti < g_glofas_timesteps.size(); ti++)
                        {
                            if(g_glofas_timesteps[ti] > t_start)
                            {
                                //check this one and next one
                                //note that last band is drainage area (band 31)
                                if(data_qda.size() > ti+2)
                                {
                                    float q_valn = std::max(data_qda[ti]->data[r_globd_best][c_globd_best],
                                            data_qda[ti+1]->data[r_globd_best][c_globd_best]);
                                    if(q_valn > q_val)
                                    {
                                        time_max_gl = ti;
                                    }

                                    q_val = q_valn;
                                }else if(data_qda.size() > ti+1)
                                {
                                    q_val = data_qda[ti]->data[r_globd_best][c_globd_best];
                                }else
                                {
                                    found =false;
                                    FF::coutE << "Incorrect start time for glofas forecast, not found: " << t_start << std::endl;
                                }
                                //then break
                                break;
                            }
                        }

                        FF::coutI << "max q: "  << q_val << " at time (hours): " << g_glofas_timesteps[time_max_gl] - bias_fc << std::endl;

                        //apply bias correction to this:
                        std::vector<GeoMapf*> data_qbiascor = FFFetchGlobalTiledAlt("GLOFAS_BIARCOR",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 1.0, customurl);

                        if(data_qbiascor.size() > 0)
                        {
                            float bcfac =1.0;
                            if(!OUTORMV(data_qbiascor[0],r_globd_best,c_globd_best))
                            {
                                bcfac = data_qbiascor[0]->data[r_globd_best][c_globd_best];
                            }
                            FF::coutI<< "Apply bias correction to discharge forecast: "<< bcfac<< std::endl;

                            q_val = q_val * bcfac;
                        }

                        Safe_Delete_MapVector(data_qbiascor);

                    }
                }

                if(found)
                {
                    FF::coutI << "add automatic river input condition " << q_val << " " << da_real << " " << da_best << " " << rqpoint_r[i] << " " << rqpoint_c[i] << std::endl;

                    q_val = CorrectDischargeForDrainageArea(q_val, da_real, da_best);
                    FF::coutI << "Corrected q: " << q_val <<std::endl;
                    double dem = 0;
                    bool found_dem = false;
                    //find lowest, non-edge pixel
                    int windowsi = std::min(std::max(g_input.DEM->nrRows(),g_input.DEM->nrCols()),std::max(5,((int)(std::max(1.0,std::log(da_real)))) + ((int)(350.0/g_input.dx))));
                    if(rqpoint_isdetailed[i])
                    {
                        windowsi = 3;
                    }
                    //FF::cout << "windowsi " << windowsi << std::endl;
                    int rt_final = 0;
                    int ct_final = 0;
                    // large rivers, -inflowsnap km2, default 1000: the inflow on the centre line of the estimated river
                    //bed nearest to where the river crosses the edge (the OpenStreetMap river with its matched width, the
                    //deepest cut across the bed), not the lowest cell, which in a detailed elevation model can be a pond,
                    //a side arm or a ditch next to the river; without a bed nearby the lowest cell as before
                    double snap_da = 1000.0;
                    if(g_parser.IsArgSet("inflowsnap")) snap_da = g_parser.GetValueD("inflowsnap",0);
                    GeoMapf * BD = g_input.BATHDEPTH? g_input.BATHDEPTH.get() : nullptr;
                    if(snap_da > 0.0 && da_real >= snap_da && BD != nullptr && BD->nrRows() == g_input.DEM->nrRows() && BD->nrCols() == g_input.DEM->nrCols())
                    {
                        const int R0 = g_input.DEM->nrRows(), C0 = g_input.DEM->nrCols();
                        const int ws = std::max(windowsi,(int)(std::ceil(600.0/std::max(1e-6,std::fabs((double)g_input.dx)))));
                        auto bd = [&](int r, int c) -> float
                        {
                            if(r < 0 || c < 0 || r >= R0 || c >= C0) return 0.0f;
                            float v = BD->data[r][c];
                            return (pcr::isMV(v) || !std::isfinite(v))? 0.0f : v;
                        };
                        double best_d = 1e30;
                        for(int rt = rqpoint_r[i] - ws; rt <= rqpoint_r[i] + ws; rt++)
                        {
                            for(int ct = rqpoint_c[i] - ws; ct <= rqpoint_c[i] + ws; ct++)
                            {
                                if(!(rt > 0 && rt < R0 - 1 && ct > 0 && ct < C0 - 1)) continue;
                                if(pcr::isMV(g_input.DEM->data[rt][ct]) || g_input.DEM->CheckIsEdgeOfMaskedDomain(rt,ct)) continue;
                                float b = bd(rt,ct);
                                if(!(b > 0.25f)) continue;
                                // the centre of the bed: the deepest across it, in one of the four directions
                                bool ridge = (b >= bd(rt,ct-1) && b >= bd(rt,ct+1)) || (b >= bd(rt-1,ct) && b >= bd(rt+1,ct)) ||
                                             (b >= bd(rt-1,ct-1) && b >= bd(rt+1,ct+1)) || (b >= bd(rt-1,ct+1) && b >= bd(rt+1,ct-1));
                                if(!ridge) continue;
                                double d = std::hypot((double)(rt - rqpoint_r[i]),(double)(ct - rqpoint_c[i])) - 0.25 * b;
                                if(d < best_d)
                                {
                                    best_d = d;
                                    rt_final = rt;
                                    ct_final = ct;
                                    dem = g_input.DEM->data[rt][ct];
                                    found_dem = true;
                                }
                            }
                        }
                        if(found_dem)
                        {
                            FF::coutI << "Inflow on the river centre line: " << rt_final << " " << ct_final << " ("
                                      << std::lround(std::hypot((double)(rt_final - rqpoint_r[i]),(double)(ct_final - rqpoint_c[i])) * std::fabs((double)g_input.dx))
                                      << " m from where the river crosses the edge, bed " << bd(rt_final,ct_final) << " m deep)" << std::endl;
                        }
                    }
                    if(!found_dem)
                    for(int rt = rqpoint_r[i]-windowsi; rt < rqpoint_r[i] + windowsi; rt ++ )
                    {
                        for(int ct = rqpoint_c[i]-windowsi; ct < rqpoint_c[i] + windowsi; ct ++ )
                        {
                            if(rt > 0 && rt < g_input.DEM->nrRows() -1 && ct > 0 && ct < g_input.DEM->nrCols()-1)
                            {
                                if(!pcr::isMV(g_input.DEM->data[rt][ct]))
                                {
                                    if(!g_input.DEM->CheckIsEdgeOfMaskedDomain(rt,ct))
                                    {
                                        if(!found_dem)
                                        {
                                            dem = g_input.DEM->data[rt][ct];
                                            rt_final = rt;
                                            ct_final = ct;

                                        }else if(g_input.DEM->data[rt][ct] < dem)
                                        {
                                            dem = g_input.DEM->data[rt][ct];
                                            rt_final = rt;
                                            ct_final = ct;
                                        }
                                        found_dem = true;
                                    }
                                }
                            }
                        }
                    }

                    if(found_dem)
                    {
                        //place boundary condition, with drainage area

                        FF::cout <<"Add Boundary condition to model "<<std::endl;
                        g_input.vals_da_cond.push_back(da_real);
                        g_input.r_da_cond.push_back(rt_final);
                        g_input.c_da_cond.push_back(ct_final);

                        BoundaryCondition bcp;
                        LSMVector2 ltlng = g_input.DEM->GetPixelLngLat(rt_final,ct_final);
                        bcp.lat = ltlng.y;
                        bcp.lng = ltlng.x;
                        bcp.r = rt_final;
                        bcp.c = ct_final;
                        bcp.drainage_area = da_real;
                        bcp.discharge = q_val;

                        g_input.list_bcond.push_back(bcp);

                        //g_input.RAIN->data[rt_final][ct_final] += q_val * 3600.0 * 1000.0/(std::fabs(g_input.dx)*std::fabs(g_input.dx));


                    }
                }
            }
        }

        if(use_bcondgrid)
        {
            if(data_da) delete data_da;
            if(data_q) delete data_q;
        }
        else
        {
            for(size_t i = 0; i < data_qda.size(); i++)
            {
                delete data_qda[i];
            }
        }
    }
    return FF_PREP_CONTINUE;
}

//block the domain edges for outflow, except where rivers leave the domain and at inflow points
inline int FFPrepBoundaryBlockEdges(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    float &min_da_bcon = ctx.min_da_bcon;
    float &ff_zl_ratio_globalrivers = ctx.ff_zl_ratio_globalrivers;
    ShapeFile* &data_globalriver = ctx.data_globalriver;

    if((g_parser.IsArgSet("autoriver") || g_parser.IsArgSet("forecast_q") || g_parser.IsArgSet("bcond") || g_parser.IsArgSet("bcondgrid")) && ! g_parser.IsArgSet("noautoblock"))
    {
        std::shared_ptr<GeoMapf> MASK_NOBLOCK = g_input.DEM->GetCopySP0();
        float dem_max =MapMaximumRed(g_input.DEM.get());

        if (!data_globalriver) {
            data_globalriver =
                    FFFetchPMTiles(
                        g_input.ff_ret_WH.get(),
                        FF_URL_RIVERS,
                        // at least zoom 9 here; on most grids the same request as the river filter, so shared
                        std::vector<int>{std::max(9,FFRiverLevels(g_input.ff_ret_WH.get())[0])},
                        g_input.ff_input_token,1.25,ff_zl_ratio_globalrivers);
        }
        std::vector<int> rqpoint_r = {};
        std::vector<int> rqpoint_c = {};
        std::vector<double> rqpoint_da = {};


        double area_model = g_input.dx * g_input.dx * ((double)(g_input.ff_ret_WH.get()->nrRows())) * ((double)(g_input.ff_ret_WH.get()->nrCols()))/1000000.0;


        //download shapetiles of the global rivers
        WalkPolyLinesOnRaster(g_input.ff_ret_WH.get(), data_globalriver, [&](int r,int c,ShapeLayer * l, Feature * f, LSMShape* s)
                              {
                                //get drainage area from shape attributes
                                int id = l->GetAttributeIndex("UPLAND_SKM");
                                if(id >= 0)
                                {
                                    std::string val_da =  l->GetAttributeValue(id,f);

                                    bool ok = true;
                                    double da = StringToDouble(val_da,&ok);
                                    //we only add points that have a drainage area greater than 25 percent of the model area
                                    if(ok && da > min_da_bcon * area_model)
                                    {
                                        FF::coutI << "found river point leaving model domain " << r << " " << c <<std::endl;
                                        rqpoint_da.push_back(da);
                                        rqpoint_r.push_back(r);
                                        rqpoint_c.push_back(c);
                                    }
                                }

                              },true,true,true);

        for(int i = 0; i < rqpoint_da.size(); i++)
        {
            int rt_final = rqpoint_r[i];
            int ct_final = rqpoint_c[i];
            double da_real= rqpoint_da[i];

            //now, determin the direction of flow, by looking at the location where we come into the model, based on the actual
            //model domain block of immediate outflow to wrong side
            int windowsi_block = std::min(3.0,std::max(1.0,0.15 * std::min(((int)(0.25*std::max(g_input.DEM->nrRows(),g_input.DEM->nrCols()))),
                                          std::min(std::max(g_input.DEM->nrRows(),g_input.DEM->nrCols()),
                                          ((int)(std::max(1.0,std::log(da_real)))) * std::max(10,((int)(500.0/g_input.dx)))))));

            FF::coutI << "block block region size: " << rt_final << " " <<ct_final << " " << windowsi_block << " " << da_real << std::endl;
            for(int rt = rt_final-windowsi_block; rt < rt_final+windowsi_block; rt ++ )
            {
                for(int ct = ct_final-windowsi_block; ct < ct_final+windowsi_block; ct ++ )
                {
                    if(rt > -1 && rt < g_input.DEM->nrRows() && ct > -1 && ct < g_input.DEM->nrCols())
                    {
                        if(!pcr::isMV(g_input.DEM->data[rt][ct]))
                        {
                            if(g_input.DEM->CheckIsEdgeOfMaskedDomain(rt,ct) )
                            {
                                MASK_NOBLOCK->data[rt][ct] = 1.0;
                            }
                        }
                    }

                }
            }
        }

        for(int i = 0; i < g_input.list_bcond.size(); i++)
        {
            int rt_final = g_input.list_bcond[i].r;
            int ct_final = g_input.list_bcond[i].c;
            double da_real= g_input.list_bcond[i].drainage_area;

            //now, determin the direction of flow, by looking at the location where we come into the model, based on the actual
            //model domain block of immediate outflow to wrong side
            int windowsi_block = std::min(((int)(0.25*std::max(g_input.DEM->nrRows(),g_input.DEM->nrCols()))),
                                          std::min(std::max(g_input.DEM->nrRows(),g_input.DEM->nrCols()),
                                          ((int)(std::max(1.0,std::log(da_real)))) * std::max(10,((int)(500.0/g_input.dx)))));
            FF::coutI << "block region size: " << rt_final << " " << ct_final << " " << windowsi_block << " " << da_real << std::endl;
            for(int rt = rt_final-windowsi_block; rt < rt_final+windowsi_block; rt ++ )
            {
                for(int ct = ct_final-windowsi_block; ct < ct_final+windowsi_block; ct ++ )
                {
                    if(rt > -1 && rt < g_input.DEM->nrRows() && ct > -1 && ct < g_input.DEM->nrCols())
                    {
                        if(!pcr::isMV(g_input.DEM->data[rt][ct]))
                        {
                            if(g_input.DEM->CheckIsEdgeOfMaskedDomain(rt,ct) )
                            {
                                if(MASK_NOBLOCK->data[rt][ct] < 0.5)
                                {
                                    g_input.DEM->data[rt][ct] = dem_max + 100.0;
                                    if(g_input.CHDEM)
                                    {
                                        g_input.CHDEM->data[rt][ct] = dem_max + 100.0;
                                    }

                                }
                            }
                        }
                    }

                }
            }
        }

    }
    return FF_PREP_CONTINUE;
}

//the multiplier of the discharge of the boundary conditions (-mult_qbcond, 1 by default)
inline double FFPrepBoundaryDischargeScale(ArgParser &g_parser)
{
    return g_parser.IsArgSet("mult_qbcond")? g_parser.GetValueD("mult_qbcond",0) : 1.0;
}

//-bcondout: export the boundary conditions, with the discharge the model applies (-mult_qbcond included): the map of
//-rainout holds the rain without them, so a model that takes both gets every discharge once

inline int FFPrepBoundaryOutput(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("bcondout"))
    {

        //collect all boundary conditions and put in a geojson
        ShapeFile * bconds = new ShapeFile();
        bconds->SetProjection(GeoProjection::GetFromEPSG(4326));
        ShapeLayer * bcondsl = new ShapeLayer();
        bconds->AddLayer(bcondsl);

        bcondsl->AddAttribute("discharge",ATTRIBUTE_TYPE_FLOAT64);
        bcondsl->AddAttribute("area",ATTRIBUTE_TYPE_FLOAT64);
        bcondsl->AddAttribute("block",ATTRIBUTE_TYPE_FLOAT64);
        for(int i = 0; i < g_input.list_bcond.size(); i++)
        {
            Feature * feature = new Feature();
            LSMPoint * point = new LSMPoint(g_input.list_bcond[i].lng,g_input.list_bcond[i].lat );
            feature->AddShape(point);
            int id = bcondsl->AddFeature(feature);
            bcondsl->SetFeatureAttribute(id,"discharge",FFPrepBoundaryDischargeScale(g_parser) * g_input.list_bcond[i].discharge);
            bcondsl->SetFeatureAttribute(id,"area",g_input.list_bcond[i].drainage_area);
            bcondsl->SetFeatureAttribute(id,"block",g_input.list_bcond[i].factor_block);
        }

        SaveVector(bconds,g_parser.GetValue("bcondout",0));
    }
    return FF_PREP_CONTINUE;
}

//-dain: drainage area boundary condition at a point
inline int FFPrepBoundaryDrainageArea(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("dain"))
    {

        float value_da = g_parser.GetValueD("dain",2);
        float lats = g_parser.GetValueD("dain",0);
        float lngs =  g_parser.GetValueD("dain",1);


        size_t n_proc = 0;
        double qin_lat = lats;
        double qin_lng = lngs;

        LSMVector2 pnew = LSMVector2(qin_lat,qin_lng);

        if(g_input.RAIN->projectionstring().size() == 0)
        {
            FF::coutE << "Warning: Target projection for dain point empty, assuming input is in local coordinates" <<std::endl;
        }
        //input should be lat/lon
        GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
        //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
        GeoProjection p2 = GeoProjection::GetFromWKT(g_input.RAIN->projectionstring());
        if(p2.IsValid())
        {
            //conver to local coordinates and then pixel row/col
            GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
            //add this to the rainfall map
            pnew = tr->Transform(LSMVector2(qin_lat,qin_lng));
            delete tr;
        }else
        {
            FF::coutE << "Warning: Target projection for dain point invalid, assuming input is in local coordinates" <<std::endl;
        }

        int r = (pnew.y - g_input.RAIN->north())/g_input.RAIN->cellSizeY();
        int c = (pnew.x - g_input.RAIN->west())/g_input.RAIN->cellSizeX();

        FF::coutI << "add drainage area boundary condition: " << r << " " << c << " " << value_da << std::endl;
        g_input.vals_da_cond.push_back(value_da);
        g_input.r_da_cond.push_back(r);
        g_input.c_da_cond.push_back(c);
    }
    return FF_PREP_CONTINUE;
}

//all boundary condition steps, in this order (worker thread)
inline int FFPrepWorkerBoundary(FFPrepContext &ctx)
{
    int res = FF_PREP_CONTINUE;
    if((res = FFPrepBoundaryUser(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepBoundaryRivers(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepBoundaryBlockEdges(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepBoundaryOutput(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepBoundaryDrainageArea(ctx)) != FF_PREP_CONTINUE) return res;
    return 0;
}

#endif // FFPREPBCOND_H
