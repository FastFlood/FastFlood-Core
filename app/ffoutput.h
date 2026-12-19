#ifndef FFOUTPUT_H
#define FFOUTPUT_H

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../util/stringutil.h"
#include <memory>


inline int writeRasterProjected(
    GeoMapf & raster,
    std::string const& pathName,
    std::string format = "GTIFF",
    int bandn = -1,
        bool compress = true,
        bool reproj = false,
        GeoProjection p = GeoProjection::GetGeneric())
{
    if(raster.nrRows() == 0 || raster.nrCols() == 0) {
        return -1;
    }

    if(pathName == "") {

        return -1;
    }

    if(reproj)
    {
        GeoMapf* mproj = RasterProject(&raster,&p,"bicubic");
        if(mproj)
        {
            int res =  writeRasterProjected(*mproj,pathName, format,bandn, compress,false);

            delete mproj; mproj =nullptr;
            return res;
        }
        return -1;
    }


    if(format == "COG")
    {
        return writeRasterCOG(raster,pathName,bandn);
    }
    //FH_DEBUG_MSG(std::string("report file ") + pathName);


    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName(
        format.data());

    if(!driver) {

        FFLastError() = "Raster driver does not exist " + format;
        return -1;
    }

    CSLConstList metadata{driver->GetMetadata()};
    bool driverSupportsCreate{CSLFetchBoolean(metadata, GDAL_DCAP_CREATE,
        FALSE) != FALSE};


    /*if(format == "PCRaster") {

            writePCRasterRaster(raster, pathName);
    }else */
    if(driverSupportsCreate) {
    // All is well, write using GDAL.
    return writeGDALRaster(raster, pathName, *driver,bandn,compress);
    }else {
        FFLastError() = "Raster driver can not be used to create dataset " + format;
        return -1;
    }

    return 0;
}
inline int CLIFFOutputWrite(ArgParser &g_parser,FFInputs & g_input)
{

    std::string format = g_parser.IsArgSet("cog")? "COG":"GTIFF";

    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if(g_parser.IsArgSet("pseudomercator"))
    {
        do_proj =true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    //write output maps

    if(g_parser.IsArgSet("sim"))
    {
        if(g_parser.IsArgSet("whout"))
        {
            if(g_parser.IsArgSet("refine") ||!g_parser.IsArgSet("noautorefine") )
            {
                writeRasterProjected(*g_input.ff_ret_WHREF,g_input.ff_input_out_dir +g_parser.GetValue("whout",0),format,-1,true,do_proj,p);
            }else{
                if(g_parser.IsArgSet("dynamic"))
                {
                    writeRasterProjected(*g_input.ff_ret_WHMAX,g_input.ff_input_out_dir +g_parser.GetValue("whout",0),format,-1,true,do_proj,p);
                }else
                {
                    FF::cout << "write to:  "<< g_input.ff_input_out_dir +g_parser.GetValue("whout",0) << std::endl;
                    writeRasterProjected(*g_input.ff_ret_WH,g_input.ff_input_out_dir +g_parser.GetValue("whout",0),format,-1,true,do_proj,p);
                }
            }

        }
        if(g_parser.IsArgSet("slopeout"))
        {
            if(g_input.ff_options->slope_used)
            {
                //the slope map is on the model grid in meters without the geo-reference: write it on the discharge
                //output grid (the same rows and columns) so it has the right cell size and projection
                if(g_input.ff_ret_Q && g_input.ff_ret_Q->nrRows() == g_input.ff_options->slope_used->nrRows() && g_input.ff_ret_Q->nrCols() == g_input.ff_options->slope_used->nrCols())
                {
                    GeoMapf * so = g_input.ff_ret_Q->GetCopy0();
                    for(int r = 0; r < so->nrRows(); r++)
                    {
                        for(int c = 0; c < so->nrCols(); c++)
                        {
                            so->data[r][c] = g_input.ff_options->slope_used->data[r][c];
                        }
                    }
                    writeRasterProjected(*so,g_input.ff_input_out_dir +g_parser.GetValue("slopeout",0),format,-1,true,do_proj,p);
                    delete so;
                }else
                {
                    writeRasterProjected(*g_input.ff_options->slope_used,g_input.ff_input_out_dir +g_parser.GetValue("slopeout",0),format,-1,true,do_proj,p);
                }
            }else
            {
                FF::cout << "-slopeout: no cross-section slope (the static FastFlood cross sections did not run)" << std::endl;
            }
        }
        if(g_parser.IsArgSet("qout"))
        {
            writeRasterProjected(*g_input.ff_ret_Q,g_input.ff_input_out_dir +g_parser.GetValue("qout",0),format,-1,true,do_proj,p);
        }


        if(g_parser.IsArgSet("ruout")) {
            writeRasterProjected(*g_input.ff_ret_RUNOFF,g_input.ff_input_out_dir +g_parser.GetValue("ruout",0),format,-1,true,do_proj,p);

        }


        if(g_parser.IsArgSet("ssout"))
        {
            writeRasterProjected(*g_input.ff_ret_SS ,g_input.ff_input_out_dir + g_parser.GetValue("ssout",0),format,-1,true,do_proj,p);
        }
        if(g_parser.IsArgSet("clout"))
        {
            writeRasterProjected(*g_input.ff_ret_L ,g_input.ff_input_out_dir + g_parser.GetValue("clout",0),format,-1,true,do_proj,p);
        }
        if(g_parser.IsArgSet("cbout"))
        {
            writeRasterProjected(*g_input.ff_ret_B ,g_input.ff_input_out_dir + g_parser.GetValue("cbout",0),format,-1,true,do_proj,p);
        }
        if(g_parser.IsArgSet("vout"))
        {
            writeRasterProjected(*g_input.ff_ret_VMAX ,g_input.ff_input_out_dir + g_parser.GetValue("vout",0),format,-1,true,do_proj,p);
        }
        if(g_parser.IsArgSet("vxyout"))
        {
            writeRasterProjected(*g_input.ff_ret_VX ,g_input.ff_input_out_dir + g_parser.GetValue("vxyout",0),format,-1,true,do_proj,p);
            writeRasterProjected(*g_input.ff_ret_VY ,g_input.ff_input_out_dir + g_parser.GetValue("vxyout",1),format,-1,true,do_proj,p);

        }
        if(g_parser.IsArgSet("vxout"))
        {
            writeRasterProjected(*g_input.ff_ret_VX ,g_input.ff_input_out_dir + g_parser.GetValue("vxout",0),format,-1,true,do_proj,p);

        }
        if(g_parser.IsArgSet("vyout"))
        {
            writeRasterProjected(*g_input.ff_ret_VY ,g_input.ff_input_out_dir + g_parser.GetValue("vyout",0),format,-1,true,do_proj,p);

        }
        if(g_parser.IsArgSet("vupout"))
        {
            writeRasterProjected(*g_input.ff_ret_VAVG,g_input.ff_input_out_dir + g_parser.GetValue("vupout",0),format,-1,true,do_proj,p);
        }
        if(g_parser.IsArgSet("atout"))
        {
            writeRasterProjected(*g_input.ff_ret_AT,g_input.ff_input_out_dir + g_parser.GetValue("atout",0),format,-1,true,do_proj,p);
        }


        if (g_parser.IsArgSet("culvertsout")) {

            //convert culvert data to shapefile of lines
            //and then export

            ShapeFile * s = new ShapeFile();
            s->SetProjection(GeoProjection::FromString(g_input.DEM->projectionstring()));
            ShapeLayer * l = new ShapeLayer();
            l->SetType(FH_SHAPE_LINE);
            l->SetName("culverts");
            int attr_i_q = l->AddAttribute("q",ATTRIBUTE_TYPE_FLOAT64);
            int attr_i_eff = l->AddAttribute("eff",ATTRIBUTE_TYPE_FLOAT64);
            int attr_i_qsim = -1;
            bool has_qsim = g_input.culvert_qtot.size() == g_input.culvert_qmax.size();
            if (has_qsim) {
                attr_i_qsim = l->AddAttribute("qsim", ATTRIBUTE_TYPE_FLOAT64);
            }
            int attr_i_qmax = -1;
            bool has_qmax = g_input.culvert_qmaxmodel.size() == g_input.culvert_qmax.size();
            if (has_qmax) {
                attr_i_qmax = l->AddAttribute("qmax", ATTRIBUTE_TYPE_FLOAT64);
            }
            for (int i = 0; i < g_input.culvert_qmax.size(); i++) {
                Feature * f = new Feature();
                LSMLine * s = new LSMLine();
                double start_x = g_input.DEM->west() + g_input.DEM->cellSizeX() * ((double)(g_input.culvert_c1[i]) + 0.25);
                double start_y = g_input.DEM->north() + g_input.DEM->cellSizeY() * ((double)(g_input.culvert_r1[i]) + 0.25);
                double end_x = g_input.DEM->west() + g_input.DEM->cellSizeX() * ((double)(g_input.culvert_c2[i]) + 0.25);
                double end_y = g_input.DEM->north() + g_input.DEM->cellSizeY() * ((double)(g_input.culvert_r2[i]) + 0.25);
                s->AddVertex(start_x, start_y);
                s->AddVertex(end_x, end_y);
                f->AddShape(s);
                int index_f = l->AddFeature(f);
                l->SetFeatureAttribute(index_f,attr_i_q,g_input.culvert_qmax[i]);
                l->SetFeatureAttribute(index_f,attr_i_eff,g_input.culvert_eff[i]);
                if (has_qsim) {
                    l->SetFeatureAttribute(index_f,attr_i_qsim,g_input.culvert_qtot[i]);
                }
                if (has_qmax) {
                    l->SetFeatureAttribute(index_f,attr_i_qmax,g_input.culvert_qmaxmodel[i]);
                }
            }

            s->AddLayer(l);
            SaveVector(s,g_input.ff_input_out_dir +g_parser.GetValue("culvertsout",0));
            s->Destroy();
            delete s;
        }

        if (g_parser.IsArgSet("reservoirout")) {
            ShapeFile * s = new ShapeFile();
            s->SetProjection(GeoProjection::FromString(g_input.DEM->projectionstring()));
            ShapeLayer * l = new ShapeLayer();
            l->SetType(FH_SHAPE_POINT);
            l->SetName("reservoirs");
            int attr_i_cap = l->AddAttribute("capacity", ATTRIBUTE_TYPE_FLOAT64);
            int attr_i_incap = l->AddAttribute("incap", ATTRIBUTE_TYPE_FLOAT64);
            int attr_i_qtot = -1;
            bool has_qtot = g_input.reservoir_qtot.size() == g_input.reservoir_capacity.size();
            if (has_qtot) {
                attr_i_qtot = l->AddAttribute("qtot", ATTRIBUTE_TYPE_FLOAT64);
            }
            int attr_i_stored = -1;
            bool has_stored = g_input.reservoir_volume_out.size() == g_input.reservoir_capacity.size();
            if (has_stored) {
                attr_i_stored = l->AddAttribute("stored", ATTRIBUTE_TYPE_FLOAT64);
            }
            for (int i = 0; i < g_input.reservoir_capacity.size(); i++) {
                Feature * f = new Feature();
                double x = g_input.DEM->west() + g_input.DEM->cellSizeX() * ((double)(g_input.reservoir_points[2 * i]) + 0.5);
                double y = g_input.DEM->north() + g_input.DEM->cellSizeY() * ((double)(g_input.reservoir_points[2 * i + 1]) + 0.5);
                LSMPoint * pt = new LSMPoint(x, y);
                f->AddShape(pt);
                int index_f = l->AddFeature(f);
                l->SetFeatureAttribute(index_f, attr_i_cap, g_input.reservoir_capacity[i]);
                l->SetFeatureAttribute(index_f, attr_i_incap, g_input.reservoir_incap[i]);
                if (has_qtot) {
                    l->SetFeatureAttribute(index_f, attr_i_qtot, g_input.reservoir_qtot[i]);
                }
                if (has_stored) {
                    l->SetFeatureAttribute(index_f, attr_i_stored, g_input.reservoir_volume_out[i]);
                }
            }

            s->AddLayer(l);
            SaveVector(s, g_input.ff_input_out_dir + g_parser.GetValue("reservoirout", 0));
            s->Destroy();
            delete s;
        }



        if(g_parser.IsArgSet("hydrograph_p"))
        {

            int count_hg = g_parser.GetArgSetCount("hydrograph_p");
            for(int i = 0; i < count_hg; i++)
            {

                float lat = g_parser.GetValueD("hydrograph_p",0,i);
                float lng = g_parser.GetValueD("hydrograph_p",1,i);

                LSMVector2 pnew = LSMVector2(lat,lng);

                if(g_input.DEM->projectionstring().size() == 0)
                {
                    FF::cout << "Warning: Target projection for qin point empty, assuming input is in local coordinates" <<std::endl;
                }
                //input should be lat/lon
                GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
                //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
                GeoProjection p2 = GeoProjection::GetFromWKT(g_input.DEM->projectionstring());
                if(p2.IsValid())
                {
                    //conver to local coordinates and then pixel row/col
                    GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
                    //add this to the rainfall map
                    pnew = tr->Transform(LSMVector2(lat,lng));
                    delete tr;
                }else
                {
                    FF::cout << "Warning: Target projection for qin point invalid, assuming input is in local coordinates" <<std::endl;
                }

                int r = (pnew.y - g_input.DEM->north())/g_input.DEM->cellSizeY();
                int c = (pnew.x - g_input.DEM->west())/g_input.DEM->cellSizeX();
                if(!g_parser.IsArgSet("dynamic"))
                {
                    auto ts = GetDischargeCurve(g_input.ff_ret_Q,g_input.ff_ret_SS,g_input.ff_ret_L,g_input.ff_ret_VAVG,g_input.ff_ret_B,g_input.ff_ret_QB,g_input.duration, r, c);
                    ExportCSV(ts,g_parser.GetValue("hydrograph_p",2,i),{"time (hour)","discharge (m3/s)"});
                }
            }

        }
        if(g_parser.IsArgSet("hydrograph"))
        {
            if(!g_parser.IsArgSet("dynamic"))
            {
                int rm = 0;
                int cm = 0;
                int qm = 0;

                //get location of maximum discharge
                for(int r = 0; r < g_input.ff_ret_Q->nrRows(); r++)
                {
                    for(int c = 0; c < g_input.ff_ret_Q->nrCols(); c++)
                    {
                        if(g_input.ff_ret_Q->data[r][c] > qm)
                        {
                            qm = g_input.ff_ret_Q->data[r][c];
                            rm = r;
                            cm = c;
                        }
                    }
                }
                FF::cout << "Maximum observed q: " << qm << std::endl;
                g_input.TimeSeries = GetDischargeCurve(g_input.ff_ret_Q,g_input.ff_ret_SS,g_input.ff_ret_L,g_input.ff_ret_VAVG,g_input.ff_ret_B,g_input.ff_ret_QB,g_input.duration, rm, cm);
                ExportCSV(g_input.TimeSeries,g_parser.GetValue("hydrograph",0),{"time (hour)","discharge (m3/s)"});
            }else
            {
                g_input.TimeSeries = {g_input.TimeSeries_t,g_input.TimeSeries_q};
                ExportCSV(g_input.TimeSeries,g_parser.GetValue("hydrograph",0),{"time (hour)","discharge (m3/s)"});
            }
        }

    }else if(g_parser.IsArgSet("refine") || !g_parser.IsArgSet("noautorefine"))
    {
        if(g_parser.IsArgSet("whout") && g_input.ff_ret_WHREF)
        {

            {
                writeRaster(*g_input.ff_ret_WHREF.get(),g_input.ff_input_out_dir +g_parser.GetValue("whout",0),format);
            }
        }
    }

    if(g_parser.IsArgSet("channelout"))
        {

            //output current routing network,
            //directly take input if any was given

            FF::coutI << "channelout " << g_input.csc << std::endl;
            {

                GeoMapf * demptr = g_input.DEM.get();
                //create memory buffers
                std::shared_ptr<GeoMapf> POINTLISTSIZE = demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTX = demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTY = demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTDA = demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTQ = 0;//demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTSS = 0;//demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTV = 0;//demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTCL = 0;//demptr->GetCopySP0();
                std::shared_ptr<GeoMapf> POINTLISTB = 0;//demptr->GetCopySP0();
                if(g_parser.IsArgSet("sim")) {

                    POINTLISTQ = demptr->GetCopySP0();
                    POINTLISTSS = demptr->GetCopySP0();
                    POINTLISTV = demptr->GetCopySP0();
                    POINTLISTCL = demptr->GetCopySP0();
                    POINTLISTB = demptr->GetCopySP0();
                }
                if(g_input.GradX1 && g_input.GradX2 && g_input.GradY1 && g_input.GradY2 && g_input.Q1)
                {
                    double min_drainchancor = 50; // we want at least 25 pixels to accumulate before showing channel

                    if(g_parser.IsArgSet("sim")) {
                        do_algo_channelshape_grads(
                                         demptr->data[0],
                                         g_input.DEM->nrCols(),
                                         g_input.DEM->Rows(),
                                         g_input.dxorg,
                                         g_input.delta,
                                         70 + 10 * g_input.accuracy_setting,
                                         1,
                                         min_drainchancor,
                                         POINTLISTSIZE.get()->data[0],
                                         POINTLISTX.get()->data[0],
                                         POINTLISTY.get()->data[0],
                                         POINTLISTDA.get()->data[0],
                                         POINTLISTQ.get()->data[0],
                                         POINTLISTSS.get()->data[0],
                                         POINTLISTV.get()->data[0],
                                         POINTLISTCL.get()->data[0],
                                         POINTLISTB.get()->data[0],
                                         g_input.vals_da_cond.size(),
                                         g_input.vals_da_cond.size() == 0? 0: g_input.vals_da_cond.data(),
                                         g_input.vals_da_cond.size() == 0? 0: g_input.r_da_cond.data(),
                                         g_input.vals_da_cond.size() == 0? 0: g_input.c_da_cond.data(),

                                         g_input.GradX1.get()->data[0],
                                         g_input.GradX2.get()->data[0],
                                         g_input.GradY1.get()->data[0],
                                         g_input.GradY2.get()->data[0],
                                         g_input.Q1.get()->data[0],
                                         g_input.ff_ret_Q.get()->data[0],
                                         g_input.ff_ret_SS.get()->data[0],
                                         g_input.ff_ret_VAVG.get()->data[0],
                                         g_input.ff_ret_L.get()->data[0],
                                         g_input.ff_ret_B.get()->data[0],
                                         g_input.csc
                                );
                    }else {
                        do_algo_channelshape_grads(
                                             demptr->data[0],
                                             g_input.DEM->nrCols(),
                                             g_input.DEM->Rows(),
                                             g_input.dxorg,
                                             g_input.delta,
                                             70 + 10 * g_input.accuracy_setting,
                                             1,
                                             min_drainchancor,
                                             POINTLISTSIZE.get()->data[0],
                                             POINTLISTX.get()->data[0],
                                             POINTLISTY.get()->data[0],
                                             POINTLISTDA.get()->data[0],
                                             0,0,0,0,0,
                                             g_input.vals_da_cond.size(),
                                             g_input.vals_da_cond.size() == 0? 0: g_input.vals_da_cond.data(),
                                             g_input.vals_da_cond.size() == 0? 0: g_input.r_da_cond.data(),
                                             g_input.vals_da_cond.size() == 0? 0: g_input.c_da_cond.data(),

                                             g_input.GradX1.get()->data[0],
                                             g_input.GradX2.get()->data[0],
                                             g_input.GradY1.get()->data[0],
                                             g_input.GradY2.get()->data[0],
                                             g_input.Q1.get()->data[0],
                                             0,0,0,0,0,
                                             g_input.csc
                                    );
                    }



                    //convert output to shapefile
                    ShapeFile * bconds = new ShapeFile();
                    bconds->SetProjection(GeoProjection::GetFromEPSG(4326));
                    ShapeLayer * bcondsl = new ShapeLayer();
                    bconds->AddLayer(bcondsl);

                    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::FromString(g_input.DEM->projectionstring()),GeoProjection::GetFromEPSG(4326));
                    int index_attrib_da = bcondsl->AddAttribute("drainage",ATTRIBUTE_TYPE_FLOAT64);
                    int index_attrib_q = -1;
                    int index_attrib_ss = -1;
                    int index_attrib_cl = -1;
                    int index_attrib_b = -1;
                    int index_attrib_vel = -1;
                    if(g_parser.IsArgSet("sim")) {

                        index_attrib_q = bcondsl->AddAttribute("q",ATTRIBUTE_TYPE_FLOAT64);
                        index_attrib_ss = bcondsl->AddAttribute("ss",ATTRIBUTE_TYPE_FLOAT64);
                        index_attrib_cl = bcondsl->AddAttribute("cl",ATTRIBUTE_TYPE_FLOAT64);
                        index_attrib_b = bcondsl->AddAttribute("b",ATTRIBUTE_TYPE_FLOAT64);
                        index_attrib_vel = bcondsl->AddAttribute("upvel",ATTRIBUTE_TYPE_FLOAT64);
                    }
                    //the duration of the event (hours), with q, ss, cl and the velocity enough to construct the hydrograph
                    int index_attrib_dur = g_parser.IsArgSet("sim")? bcondsl->AddAttribute("duration",ATTRIBUTE_TYPE_FLOAT64) : -1;
                    bool dosim = g_parser.IsArgSet("sim");
                    float * pl = POINTLISTSIZE.get()->data[0];
                    float * px = POINTLISTX.get()->data[0];
                    float * py = POINTLISTY.get()->data[0];
                    float * pda = POINTLISTDA.get()->data[0];
                    int count_coord = 0;

                    for(int i =0; i < POINTLISTSIZE->nrRows() * POINTLISTSIZE->nrCols(); i++)
                    {
                        int le = pl[i];
                        if(le == 0.0)
                        {
                            break;
                        }else
                        {
                            Feature * feature = new Feature();
                            LSMLine * line = new LSMLine();

                            for(int j = 0; j < le; j++)
                            {
                                if(count_coord >= POINTLISTSIZE->nrRows() * POINTLISTSIZE->nrCols())
                                {
                                    break;
                                }
                                double pxi = demptr->west()+ px[count_coord] + 0.5 * demptr->cellSizeX()/g_input.csc;
                                double pyi = demptr->north() +py[count_coord] + 0.5 * demptr->cellSizeY()/g_input.csc;

                                //convert to WGS84?
                                if(tr)
                                {
                                    LSMVector2 res = tr->Transform(LSMVector2(pxi,pyi));
                                    pxi = res.x;
                                    pyi = res.y;
                                }

                                line->AddVertex(pxi,pyi);

                                count_coord+=1;
                            }
                            feature->AddShape(line);
                            int id = bcondsl->AddFeature(feature);
                            bcondsl->SetFeatureAttribute(id,index_attrib_da,pda[i]);


                            if (dosim) {
                                bcondsl->SetFeatureAttribute(id,index_attrib_ss,(POINTLISTSS.get()->data[0])[i]);
                                bcondsl->SetFeatureAttribute(id,index_attrib_q,(POINTLISTQ.get()->data[0])[i]);
                                bcondsl->SetFeatureAttribute(id,index_attrib_cl,(POINTLISTCL.get()->data[0])[i]);
                                bcondsl->SetFeatureAttribute(id,index_attrib_b,(POINTLISTV.get()->data[0])[i]);
                                bcondsl->SetFeatureAttribute(id,index_attrib_vel,(POINTLISTB.get()->data[0])[i]);
                                bcondsl->SetFeatureAttribute(id,index_attrib_dur,(double)(g_input.duration));
                            }
                            //if we have the channel option activated, add also width and depth as attributes

                            //if we have the channel option activated, add also a manning property
                        }
                    }


                    //then save it

                    SaveVector(bconds,g_parser.GetValue("channelout",0),true);

                //remove buffers
                }

            }
        }

    //exposure out?
    if(g_parser.IsArgSet("sim"))
    {

        if(g_parser.IsArgSet("exposure"))
        {
            FF::coutI << "exposure analysis"<<std::endl;

            ShapeFile* data_globalosm =
                    DownloadAndParseGlobalPMTiles(
                        g_input.ff_ret_WH.get(),
                        "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt",
                        {15},
                        g_input.ff_input_token,1.0,2.0);

            FF::coutI << "osm shapecount in region: " <<  data_globalosm->GetShapeCount() << std::endl;

            GeoMapf * wh;

            {
                if(g_parser.IsArgSet("refine") ||!g_parser.IsArgSet("noautorefine") )
                {
                    wh = g_input.ff_ret_WHREF.get();
                }else{
                    if(g_parser.IsArgSet("dynamic"))
                    {
                        wh = g_input.ff_ret_WHMAX.get();
                    }else
                    {
                        wh = g_input.ff_ret_WH.get();
                    }
                }
            }

            ShapeFile * build = GetVectorLayerByName(data_globalosm,"buildings");
            ShapeFile * roads = GetVectorLayerByName(data_globalosm,"roads");


            if(build)
            {
                if(roads)
                {
                    AddShapeFileInTo(build,roads);
                    delete roads;
                }

                build->SetProjection(GeoProjection::GetFromEPSG(3857));

                RasterizeGetShapeProps(build,"flood",wh);
                SaveVector(build,g_parser.GetValue("exposure",0));


                delete build;
            }
            if(data_globalosm)
            {
                delete data_globalosm;
            }
        }
    }


    return 0;

}

#endif // FFOUTPUT_H
