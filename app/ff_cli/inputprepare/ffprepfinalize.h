#ifndef FFPREPFINALIZE_H
#define FFPREPFINALIZE_H

#include "ffprepcontext.h"
#include "ffprepbcond.h"

/*
 * Flood model input preparation: final steps.
 */

//final steps: precalibration, exports, boundary conditions into rainfall, adaptations of rainfall, roughness and infiltration, inflow, bathymetry
inline int FFPrepFinalize(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::shared_ptr<ShapeFile> &items_ch = ctx.items_ch;
    std::shared_ptr<ShapeFile> &items_ch_add = ctx.items_ch_add;
    std::shared_ptr<ShapeFile> &items_man = ctx.items_man;
    std::shared_ptr<ShapeFile> &items_man_add = ctx.items_man_add;
    std::shared_ptr<ShapeFile> &items_ksat = ctx.items_ksat;
    std::shared_ptr<ShapeFile> &items_ksat_add = ctx.items_ksat_add;
    std::shared_ptr<ShapeFile> &items_rain = ctx.items_rain;
    std::shared_ptr<ShapeFile> &items_rain_add = ctx.items_rain_add;
    ShapeFile* &data_globalriver = ctx.data_globalriver;
    ShapeFile* &data_globalriver_osm = ctx.data_globalriver_osm;
    ShapeFile* &data_globalosm = ctx.data_globalosm;
    double &dx = ctx.dx;

    // the pre-calibration of the Manning roughness is applied to the rivers below, after their roughness is set

    if (g_input.ff_precalib_INF) {

        //adjust infiltration (ksat) and soil moisture (by 1/..)
       /* if (g_input.INFILTRATION) {

            FF::coutI << "apply precalibration for hydrology" << std::endl;
            for(int r = 0; r < g_input.INFILTRATION->nrRows();r++)
            {
                for(int c = 0; c < g_input.INFILTRATION->nrCols();c++)
                {
                    float mult = std::min(10.0f,std::max(0.1f,g_input.ff_precalib_INF->data[r][c]));
                    g_input.INFILTRATION->data[r][c] *= mult;
                }
            }
        }
        if (g_input.SM) {
            for(int r = 0; r < g_input.SM->nrRows();r++)
            {
                for(int c = 0; c < g_input.SM->nrCols();c++)
                {
                    float mult = 1.0/std::min(10.0f,std::max(0.1f,g_input.ff_precalib_INF->data[r][c]));
                    g_input.SM->data[r][c] = std::min(1.0f,g_input.SM->data[r][c] * mult);
                }
            }

        }*/
    }


    if (g_parser.IsArgSet("wave")) {

        g_input.do_wave = true;
        g_input.wave_h = g_parser.GetValueD("wave",0);
        g_input.wave_freq = g_parser.GetValueD("wave",1);
    }

    if(g_parser.IsArgSet("drainageareaout"))
    {
        if(g_input.ff_ret_CHDA)
        {
            writeRaster(*g_input.ff_ret_CHDA, g_parser.GetValue("drainageareaout",0));
        }
    }

    if (g_parser.IsArgSet("channelmv")) {
        if (g_input.ff_ret_CHDA) {

            float drain_crit= 100.0;
            for (int r = 0; r < g_input.ff_ret_CHDA->nrRows(); r++) {
                for (int c = 0; c < g_input.ff_ret_CHDA->nrCols(); c++) {
                    if (g_input.ff_ret_CHDA->data[r][c] > drain_crit) {
                        pcr::setMV(g_input.DEM->data[r][c]);
                        if (g_input.CHDEM)
                        {
                            pcr::setMV(g_input.CHDEM->data[r][c]);
                        }
                    }
                }
            }
        }
    }

    //the discharge boundary conditions as rain in their cell (mm/h), for the steady model; what is added is kept, so the
    //map of -rainout can leave it out (OutputInput)
    const float scale_bcond = (float)(FFPrepBoundaryDischargeScale(g_parser));
    for(int i = 0; i < g_input.list_bcond.size(); i++)
    {
        int rt_final =  g_input.list_bcond[i].r;
        int ct_final =  g_input.list_bcond[i].c;
        if(rt_final < 0 || ct_final < 0 || rt_final >= g_input.RAIN->nrRows() || ct_final >= g_input.RAIN->nrCols())
        {
            FF::coutE << "Boundary condition outside of the domain, skipped (row " << rt_final << ", column " << ct_final << ")" << std::endl;
            continue;
        }
        float rain_old = g_input.RAIN->data[rt_final][ct_final];
        const float added = (float)(scale_bcond* g_input.list_bcond[i].discharge * 3600.0 * 1000.0/(std::fabs(g_input.dx)*std::fabs(g_input.dx)));
        g_input.RAIN->data[rt_final][ct_final] = rain_old + added;
        g_input.list_bcond[i].rain_added += added;
    }


    if(g_parser.IsArgSet("dur") && g_parser.IsNumber("dur",0))
    {
        g_input.duration = g_parser.GetValueD("dur",0);

        FF::coutI << "duration override : " << g_input.duration << " hours "<< std::endl;
    }


    if(g_input.RAIN)
    {
        if(FFHasFeatures(items_rain)) FFRasterizeAttributeAlias(g_input.RAIN.get(), items_rain.get(), "rain", "precipitation", false);
        if(FFHasFeatures(items_rain_add)) FFRasterizeAttributeAlias(g_input.RAIN.get(), items_rain_add.get(), "rain_add", "precipitation_add", true);
    }
    // Manning estimation based on drainage area A for channel pixels
    if (g_input.MANNING && g_input.ff_ret_CHW && g_input.Q1)
    {
        bool do_set_chan_man = g_parser.IsArgSet("man_chan");
        float do_set_chan_man_val = g_parser.GetValueD("man_chan",0);
        for (int r = 0; r < g_input.MANNING->nrRows(); r++)
        {
            for (int c = 0; c < g_input.MANNING->nrCols(); c++)
            {
                if (g_input.ff_ret_CHW->data[r][c] > 0.0 && !pcr::isMV(g_input.Q1->data[r][c]))
                {
                    double A = g_input.Q1->data[r][c] * dx * dx / 1000000.0; // drainage area in km2
                    if (A > 1.0)
                    {
                        double nmax = 0.1;
                        double nmin = 0.05;
                        double k = 0.0035;
                        double n = nmin + (nmax - nmin) * std::exp(-k * A);
                        // times the Manning multiplier -mult_man: it is applied to the land roughness before
                        //this step, and without it here the rivers would not respond to it
                        g_input.MANNING->data[r][c] = (do_set_chan_man?  do_set_chan_man_val : n) * (float)(g_input.mult_man);
                    }
                }
            }
        }
    }

    //pre-calibration (-precalib, calib_pre_1_17_man): the calibrated Manning multiplier (flood extent calibration, burnt
    //in at the calibration sites), on the river area only: the channel cells of the rivers (the roughness set above),
    //the carved river beds and the mapped waterways. Not on the land: a hillslope roughness calibrated on river floods
    //would make the flash floods unrealistic. The 1D channel roughness follows in the models (FastFloodOptions::precalib_man).
    //User roughness polygons below still override.
    if(g_input.ff_precalib_MAN && g_input.MANNING)
    {
        GeoMapf * PM = g_input.ff_precalib_MAN.get();
        long long n_river = 0;
        for(int r = 0; r < g_input.MANNING->nrRows() && r < PM->nrRows(); r++)
        {
            for(int c = 0; c < g_input.MANNING->nrCols() && c < PM->nrCols(); c++)
            {
                if(pcr::isMV(g_input.MANNING->data[r][c]) || pcr::isMV(PM->data[r][c]) || !std::isfinite(PM->data[r][c]))
                {
                    continue;
                }
                bool river = false;
                if(g_input.ff_ret_CHW && g_input.Q1 && g_input.ff_ret_CHW->data[r][c] > 0.0 && !pcr::isMV(g_input.Q1->data[r][c]))
                {
                    river = g_input.Q1->data[r][c] * dx * dx / 1000000.0 > 1.0;
                }
                if(!river && g_input.BATHAREA && !pcr::isMV(g_input.BATHAREA->data[r][c]) && g_input.BATHAREA->data[r][c] > 0.0f)
                {
                    river = true;
                }
                if(!river && g_input.WATERWAY && !pcr::isMV(g_input.WATERWAY->data[r][c]) && g_input.WATERWAY->data[r][c] > 0.0f)
                {
                    river = true;
                }
                if(river)
                {
                    g_input.MANNING->data[r][c] *= std::min(10.0f,std::max(0.1f,PM->data[r][c]));
                    n_river++;
                }
            }
        }
        FF::coutI << "Pre-calibration: Manning multiplier on " << n_river << " river cells" << std::endl;
    }

    if(g_input.MANNING)
    {
        if(FFHasFeatures(items_man)) FFRasterizeAttributeAlias(g_input.MANNING.get(), items_man.get(), "man", "manning", false);  // Modify Manning's roughness
        if(FFHasFeatures(items_man_add)) FFRasterizeAttributeAlias(g_input.MANNING.get(), items_man_add.get(), "man_add", "manning_add", true);
        if(items_ch && items_ch->GetFeatureCount() > 0)
        {
            std::string att = items_ch->GetLayer(0)->GetAttributeIndex("ch") >= 0 ? "ch" : "canopyheight";
            GeoMapf* ch_tmp = g_input.MANNING->GetCopy0();
            Rasterize(ch_tmp, items_ch.get(), att, false, 0.0f, false, false, false);

            for(int r = 0; r < g_input.MANNING->nrRows(); ++r)
            {
                for(int c = 0; c < g_input.MANNING->nrCols(); ++c)
                {
                    if(!pcr::isMV(ch_tmp->data[r][c]) && ch_tmp->data[r][c] > 0.0f)
                    {
                        float chVal = ch_tmp->data[r][c];
                        float n_veg = std::clamp(0.04f + 0.008f * chVal, 0.04f, 0.18f);
                        g_input.MANNING->data[r][c] =  std::max(g_input.MANNING->data[r][c], n_veg);
                    }
                }
            }
            delete ch_tmp;
        }
        if(items_ch_add && items_ch_add->GetFeatureCount() > 0)
        {
            std::string att = items_ch_add->GetLayer(0)->GetAttributeIndex("ch_add") >= 0 ? "ch_add" : "canopyheight_add";
            GeoMapf* ch_tmp = g_input.MANNING->GetCopy0();
            Rasterize(ch_tmp, items_ch_add.get(), att, false, 0.0f, false, false, false);
            for(int r = 0; r < g_input.MANNING->nrRows(); ++r)
            {
                for(int c = 0; c < g_input.MANNING->nrCols(); ++c)
                {
                    if(!pcr::isMV(ch_tmp->data[r][c]) && ch_tmp->data[r][c] > 0.0f)
                    {
                        g_input.MANNING->data[r][c] += 0.005f * ch_tmp->data[r][c];
                    }
                }
            }
            delete ch_tmp;
        }
    }
    if(g_input.INFILTRATION)
    {
        g_input.KSATORG = nullptr;
        if(items_ksat && items_ksat->GetFeatureCount() > 0)
        {
            g_input.KSATORG = g_input.INFILTRATION->GetCopySP();
            FFRasterizeAttributeAlias(g_input.INFILTRATION.get(), items_ksat.get(), "ksat", "inf", false);  // Modify Infiltration
        }
        if(items_ksat_add && items_ksat_add->GetFeatureCount() > 0)
        {
            if (!g_input.KSATORG) {
                g_input.KSATORG = g_input.INFILTRATION->GetCopySP();
            }
            FFRasterizeAttributeAlias(g_input.INFILTRATION.get(), items_ksat_add.get(), "ksat_add", "inf_add", true);  // Modify Infiltration
        }
    }



    if(g_parser.IsArgSet("qin"))
    {
        if(ParseAndPutQin(g_parser.GetValue("qin",0),g_parser.GetValue("qin",1),g_parser.GetValue("qin",2),g_input.RAIN.get(), g_input.dx) < 0)
        {
            clear_maps();
            return -1;
        }

    }

    if (g_parser.IsArgSet("ksattopout")) {

        g_input.do_ksattopout =true;
        g_input.filename_ksattop = g_parser.GetValue("ksattopout",0);

    }
    if (data_globalriver)
    {
        delete data_globalriver;
        data_globalriver = nullptr;
    }
    if (data_globalriver_osm)
    {
        delete data_globalriver_osm;
        data_globalriver_osm = nullptr;
    }
    if (g_parser.IsArgSet("osmout")) {
        if (!data_globalosm) {
            data_globalosm = FFFetchPMTiles(
                                             g_input.DEM.get(),
                                             "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt",
                                             {15},
                                             g_input.ff_input_token,1.0,1.0);
        }

        SaveVector(data_globalosm,g_parser.GetValue("osmout",0));
    }
    if (data_globalosm) {

        delete data_globalosm;
    }

    if (g_input.do_bath)
    {
        FF_INFO("Running final DEM processing: bathymetry estimation in MV cells (gradient=" + 
                to_string<double>(g_input.bath_gradient) + ", max_dist=" + 
                to_string<double>(g_input.bath_distance) + "m)...");
        if (g_input.DEMREFINE)
        {
            EstimateBathymetry(g_input.DEMREFINE.get(), (float)g_input.bath_gradient, (float)g_input.bath_distance);
        }
        if (g_input.DEM)
        {
            EstimateBathymetry(g_input.DEM.get(), (float)g_input.bath_gradient, (float)g_input.bath_distance);
        }
        if (g_input.CHDEM)
        {
            EstimateBathymetry(g_input.CHDEM.get(), (float)g_input.bath_gradient, (float)g_input.bath_distance);
        }
    }
    return FF_PREP_CONTINUE;
}

#endif // FFPREPFINALIZE_H
