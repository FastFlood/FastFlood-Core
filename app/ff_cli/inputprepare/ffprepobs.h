#ifndef FFPREPOBS_H
#define FFPREPOBS_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: observations and calibration data.
 */

//-obs_flood, -obs_flood_shp, -obs_wh, -obs_q: observations for calibration
inline int FFPrepObservations(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("obs_flood"))
    {
        g_input.ff_cal_FE = g_input.ff_ret_WH->GetCopySP0();
        g_input.ff_cal_FE->setAllMV();

        std::shared_ptr<GeoMapf> temp = LoadFFInputMap(g_parser.GetValue("obs_flood",0));
        if(!temp)
        {
            FF::coutE << "Error while reading geotiff file for observed flood extent: " << g_parser.GetValue("obs_flood",0) << std::endl;
            ctx.workers.Join();
            return -1;
        }
        WarpMapToTarget({g_input.ff_cal_FE.get()},{temp.get()},"nearest");

    }

    if(g_parser.IsArgSet("obs_flood_shp"))
    {
        if(!g_input.ff_cal_FE)
        {
            g_input.ff_cal_FE = g_input.ff_ret_WH->GetCopySP0();
            g_input.ff_cal_FE->setAllMV();
        }
        //if we rasterize a shape, assume outside of shape is not flooded
        for(size_t r = 0; r < g_input.ff_cal_FE->nrRows(); r++)
        {
            for(size_t c = 0; c < g_input.ff_cal_FE->nrCols(); c++)
            {
                g_input.ff_cal_FE->data[r][c] = 0.0;
            }
        }

        ShapeFile * s = GetShapeFileFromFileURLorData(g_parser.GetValue("obs_flood_shp",0));
        if(s == nullptr)
        {
            FF::coutE << "error while reading vector file for observed water height: " + g_parser.GetValue("obs_wh",0);
            return -1;
        }
        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for wh observations, perhaps invalid formatting (continuing simulation)" << std::endl;
        }
        Rasterize(g_input.ff_cal_FE.get(),s, "",true,1.0,false,false,false);

        delete s;

    }

    if(g_parser.IsArgSet("obs_wh"))
    {
        //already done
        //g_input.ff_cal_WH = g_input.ff_ret_WH->GetCopySP0();
        g_input.ff_cal_WH->setAllMV();

        ShapeFile * s = GetShapeFileFromFileURLorData(g_parser.GetValue("obs_wh",0));
        if(s == nullptr)
        {
            FF::coutE << "error while reading vector file for observed water height: " + g_parser.GetValue("obs_wh",0);
            return -1;
        }
        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for wh observations, perhaps invalid formatting (continuing simulation)" << std::endl;
        }

        //writeRaster(*g_input.ff_cal_WH,"obs_wh_before.tif");
        Rasterize(g_input.ff_cal_WH.get(),s, "whpeak",false,0.0,false,false,false);

        //writeRaster(*g_input.ff_cal_WH,"obs_wh_test.tif");
        delete s;
    }
    if(g_parser.IsArgSet("obs_q"))
    {
        //already done
        //g_input.ff_cal_Q = g_input.ff_ret_WH->GetCopySP0();
        g_input.ff_cal_Q->setAllMV();

        ShapeFile * s = GetShapeFileFromFileURLorData(g_parser.GetValue("obs_q",0));
        if(s == nullptr)
        {
            FF::coutE << "error while reading vector file for observed discharge: " + g_parser.GetValue("obs_q",0);
            return -1;
        }
        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for q observations, perhaps invalid formatting (continuing simulation)" << std::endl;
        }
        Rasterize(g_input.ff_cal_Q.get(),s, "qpeak",false,0.0,false,false,false);

        //writeRaster(*g_input.ff_cal_Q,"obs_q_test.tif");
        delete s;

    }
    return FF_PREP_CONTINUE;
}

//-d_cal: calibration multipliers for roughness and infiltration for the domain size (worker thread)
inline int FFPrepWorkerCalibration(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    if(g_parser.IsArgSet("d_cal"))
    {
        //fetch all the pre-calibration data, and set the right multiplier

        std::vector<GeoMapf *> data_calib = FFFetchGlobalTiled("PRECALIB",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
        //bands are: calib_hr_man, calib_hr_ksat,calib_mr_man, calib_mr_ksat,calib_lr_man, calib_lr_ksat,

        if(data_calib.size() < 6) //check if we have enough bands, should always  be 6, but detects if download succeeds
        {
            //give error message, and return -1 to indicate error above in the call stack
            FF::coutE << "fatal download error for climate data, closing" << std::endl;
            return -1;
        }
        if(AnyNullPtr(data_calib)) //check if any of the downloads failed in a way that produced a nullptr
        {
            //give error message, and return -1 to indicate error above in the call stack
            FF::coutE << "fatal download error for climate data, closing" << std::endl;
            return -1;
        }

        //average spatially
        std::vector<double> calib_values;
        for(int i = 0; i < data_calib.size(); i++)
        {
            //get the average, use a reference map (ret_WH) as the reference domain
            calib_values.push_back(GetGlobalWGSTiledMapAverage(data_calib[i],g_input.ff_ret_WH));
        }

        //what is our domain size?
        double domainsize = 0.5*((((double)g_input.ff_ret_WH->nrRows()) * std::fabs(g_input.ff_ret_WH->cellSizeY()))+(((double)g_input.ff_ret_WH->nrCols()) * std::fabs(g_input.ff_ret_WH->cellSizeX())));
        if(std::fabs(g_input.ff_ret_WH->cellSizeX()) < 0.5 && std::fabs(g_input.ff_ret_WH->north()) <= 90.0)
        {
            //geographic grid, cell size in degrees
            domainsize = 0.5*(((double)g_input.ff_ret_WH->nrRows()) + ((double)g_input.ff_ret_WH->nrCols())) * std::fabs(g_input.dx);
        }

        //make a spline interp object
        spline spliner_man({50,500,5000},{calib_values[0],calib_values[2],calib_values[4]});
        spline spliner_inf({50,500,5000},{calib_values[1],calib_values[3],calib_values[5]});

        //do a spline interpolation with the needed values
        //but limit within spline range
        double val_man = spliner_man(std::max(50.0,std::min(domainsize/1000.0,5000.0)));
        double val_inf = spliner_inf(std::max(50.0,std::min(domainsize/1000.0,5000.0)));

        //set for ksat:  g_input.mult_inf
        //set for manning: g_input.mult_man
        g_input.mult_inf = val_inf;
        g_input.mult_man = val_man;
    }
    return 0;
}

//-precalib: precalibrated roughness and infiltration multipliers (worker thread)
inline int FFPrepWorkerPrecalibration(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    FF::coutI << "Download flood observations" << std::endl;
    std::vector<GeoMapf *> bands1 = FFFetchRTMap(g_input.ff_ret_WH.get(),"calib_pre_1_20_inf",{6,7},g_input.ff_input_token,"bilinear",true,1e-30,customurl);
    std::vector<GeoMapf *> bands2 = FFFetchRTMap(g_input.ff_ret_WH.get(),"calib_pre_1_20_man",{6,7},g_input.ff_input_token,"bilinear",true,1e-30,customurl);

    //take those values and store them
    if(bands1.size() == 0)
    {
        for(int i = 0; i < bands1.size(); i++)
        {
            delete bands1[i];
        }
        for(int i = 0; i < bands2.size(); i++)
        {
            delete bands2[i];
        }
        FF::coutE << "Error during flood observation download, no bands found " << std::endl;
        return -1;
    }
    if(bands2.size() == 0)
    {
        for(int i = 0; i < bands1.size(); i++)
        {
            delete bands1[i];
        }
        for(int i = 0; i < bands2.size(); i++)
        {
            delete bands2[i];
        }
        FF::coutE << "Error during flood observation download, no bands found " << std::endl;
        return -1;
    }
    //later we will apply to model parameters: calib_pre_1_20_inf is the multiplier on the infiltrated amount (applyhydrology.h),
    //calib_pre_1_20_man the Manning multiplier of the rivers and channels (ffprepfinalize.h, fastflood.h)
    g_input.ff_precalib_INF = std::shared_ptr<GeoMapf>(bands1[0]);
    g_input.ff_precalib_MAN = std::shared_ptr<GeoMapf>(bands2[0]);

    //writeRaster(*g_input.ff_precalib_MAN,"precalib_man.tif");
    //writeRaster(*g_input.ff_precalib_INF,"precalib_inf.tif");
    std::cout << "downloaded precalibration data";
    for(int i = 1; i < bands1.size(); i++)
    {
        delete bands1[i];
    }
    for(int i = 1; i < bands2.size(); i++)
    {
        delete bands2[i];
    }
    return 0;
}

//-d_obs_flood: observed flood extent for calibration (worker thread)
inline int FFPrepWorkerFloodObservations(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    double &dx = ctx.dx;

    FF::coutI << "Download flood observations" << std::endl;
    std::vector<GeoMapf *> bands = FFFetchRTMap(g_input.ff_ret_WH.get(),"calib_gswe",{10,11},g_input.ff_input_token,"nearest",true,1e-30,customurl);
    if(bands.size() == 0)
    {
        for(int i = 0; i < bands.size(); i++)
        {
            delete bands[i];
        }
        FF::coutE << "Error during flood observation download, no bands found " << std::endl;
        return -1;
    }
    FF::coutI << "Download done" << bands.size() << std::endl;

    g_input.ff_cal_FE = std::shared_ptr<GeoMapf>(bands[0]);

    //now we need a map with the validity of this data
    //we need our drainage map
    //above 12500 km starts to count
    //and then, around 500000 km we want a 50 km of range left and right

    std::shared_ptr<GeoMapf> points = g_input.ff_cal_FE->GetCopySP0();
    std::shared_ptr<GeoMapf> fricin = g_input.ff_cal_FE->GetCopySP0();
    int n_points = 0;
    for(int r = 0; r < fricin->nrRows();r++)
    {
        for(int c = 0; c < fricin->nrCols();c++)
        {
            fricin->data[r][c] = std::min(0.0,-50.0 * (g_input.ff_ret_CHDA->data[r][c]-12500.0)/(500000.0-12500.0));
            if(fricin->data[r][c] < 0.0)
            {
                n_points += 1;
                points->data[r][c] = 1.0;
                fricin->data[r][c] = std::min(-1.0f,fricin->data[r][c]);
            }else
            {
                points->data[r][c] = 0.0;
            }
        }
    }


    if(n_points == 0)
    {
        for(int r = 0; r < fricin->nrRows();r++)
        {
            for(int c = 0; c < fricin->nrCols();c++)
            {
                if(g_input.ff_cal_FE->data[r][c] < 0.5f)
                {
                    pcr::setMV(g_input.ff_cal_FE->data[r][c]);
                }
            }
        }
    }else
    {
        std::shared_ptr<GeoMapf> df = MapSpread(points,fricin,dx/1000.0);
        for(int r = 0; r < fricin->nrRows();r++)
        {
            for(int c = 0; c < fricin->nrCols();c++)
            {
                if(g_input.ff_cal_FE->data[r][c] < 0.5f)
                {
                    if(df->data[r][c] < 0.0)
                    {
                        pcr::setMV(g_input.ff_cal_FE->data[r][c]);
                    }
                }
            }
        }
        //writeRaster(*df,g_input.ff_input_out_dir + "test.tif");
    }

    //writeRaster(*fricin,g_input.ff_input_out_dir + "test2.tif");

    return 0;
}

//-d_obs_q: observed peak discharge for calibration from global data (worker thread)
inline int FFPrepWorkerDischargeObservations(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    //get the bias-corrected glofas return periods
    std::vector<GeoMapf *> qda = FFFetchGlobalTiledAlt("calib_q",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

    //For each pixel in the global bias corrected data, add one point, for the location that matches most closely (and is closest)
    //in terms of drainage area.
    if(qda.size() == 11) //download should have 11 bands
    {
        GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
        GeoProjection p2 = GeoProjection::GetFromWKT(g_input.ff_ret_WH->projectionstring());;
        std::shared_ptr<GeoCoordTransformer> tr = std::shared_ptr<GeoCoordTransformer>(GeoCoordTransformer::GetCoordTransformer(p1,p2));

        if(tr)
        {
            for(int r= 0; r < qda[0]->nrRows(); r++)
            {
                for(int c= 0; c < qda[0]->nrCols(); c++)
                {
                    //the observed discharge is there for multiple return periods, so we need to know which one

                    float da_gf = qda[2]->data[r][c]/1000000.0;
                    if(pcr::isMV(da_gf) || std::isnan(da_gf))
                    {
                        continue;
                    }
                    float uly = qda[0]->north() + qda[0]->cellSizeY()* ((float)(r-1));
                    float ulx= qda[0]->west() + qda[0]->cellSizeX()*((float)(c-1));
                    float bry = qda[0]->north() + qda[0]->cellSizeY()*((float)(r+2));
                    float brx= qda[0]->west() + qda[0]->cellSizeX()*((float)(c+2));

                    LSMVector2 ul = tr->Transform(LSMVector2(ulx,uly));
                    LSMVector2 br = tr->Transform(LSMVector2(brx,bry));
                    LSMVector2 ul2 = tr->Transform(LSMVector2(ulx,bry));
                    LSMVector2 br2 = tr->Transform(LSMVector2(brx,uly));

                    float xmin = std::min(ul.x,std::min(br.x,std::min(ul2.x,br2.x)));
                    float xmax = std::max(ul.x,std::max(br.x,std::max(ul2.x,br2.x)));
                    float ymin = std::min(ul.y,std::min(br.y,std::min(ul2.y,br2.y)));
                    float ymax = std::max(ul.y,std::max(br.y,std::max(ul2.y,br2.y)));

                    float rmin = std::max(0, std::min(g_input.ff_ret_WH->nrRows()-1,(int)((ymin - g_input.ff_ret_WH->north())/g_input.ff_ret_WH->cellSizeY())));
                    float cmin = std::max(0, std::min(g_input.ff_ret_WH->nrCols()-1,(int)((xmin - g_input.ff_ret_WH->west())/g_input.ff_ret_WH->cellSizeX())));
                    float rmax = std::max(0, std::min(g_input.ff_ret_WH->nrRows()-1,(int)((ymax - g_input.ff_ret_WH->north())/g_input.ff_ret_WH->cellSizeY())));
                    float cmax = std::max(0, std::min(g_input.ff_ret_WH->nrCols()-1,(int)((xmax - g_input.ff_ret_WH->west())/g_input.ff_ret_WH->cellSizeX())));

                    if(rmin > rmax){
                        auto temp = rmin;
                        rmin = rmax;
                        rmax = temp;
                    }
                    float drainage_closest = 0.0;
                    float dif = 0.0;
                    int r_closest = -1;
                    int c_closest = -1;
                    bool first= true;
                    //check the domain range in rows and colunmns for our model domain
                    for(int r2 = rmin; r2 < rmax; r2++)
                    {
                        for(int c2 = cmin; c2 < cmax; c2++)
                        {
                            if(!pcr::isMV(g_input.DEM->data[r2][c2]))
                            {
                                float da = g_input.ff_ret_CHDA->data[r2][c2];
                                if(first){
                                    drainage_closest = da;
                                    dif = std::fabs(da-da_gf);
                                    r_closest =r2;
                                    c_closest= c2;
                                    first = false;
                                }else if(std::fabs(da-da_gf) < dif)
                                {
                                    drainage_closest = da;
                                    dif = std::fabs(da-da_gf);
                                    r_closest =r2;
                                    c_closest= c2;
                                }
                            }
                            //then, check the closest pixel in terms of drainage area
                        }
                    }

                    //apply here the calibration condition
                    if(r_closest > -1 && c_closest > -1)
                    {
                        //get q for 10 year return period
                        g_input.ff_cal_Q->data[r_closest][c_closest] = qda[6]->data[r][c] * drainage_closest/da_gf;
                        FF::coutI << "put calibration Q from global bias-corrected data to: "<< qda[6]->data[r][c] * drainage_closest/da_gf << " " << r_closest << " "<< c_closest <<  " da: " << drainage_closest << " " << da_gf << std::endl;
                    }
                }
            }
        }
    }else
    {
        FF::coutE << "download error for discharge values for calibration" <<std::endl;
        return -1;
    }
    return 0;
}

#endif // FFPREPOBS_H
