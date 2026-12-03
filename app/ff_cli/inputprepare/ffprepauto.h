#ifndef FFPREPAUTO_H
#define FFPREPAUTO_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: automatic setups.
 *
 * These only translate an automatic setup (-autohazard, -autoforecast, -autodem) into the options that the other steps use.
 */

//-autohazard: options for an automatic hazard simulation for a region
inline int FFPrepAutoHazard(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("autohazard"))
    {
        double auto_ulx = g_parser.GetValueD("autohazard",0);
        double auto_uly = g_parser.GetValueD("autohazard",1);
        double auto_brx = g_parser.GetValueD("autohazard",2);
        double auto_bry = g_parser.GetValueD("autohazard",3);

        //for this region, get the width and height in meters
        //other options for the automated hazard setup
        bool auto_fluvialflood = g_parser.GetValue("autohazard",4).find("fluvialflood") != std::string::npos;
        bool auto_flashflood = g_parser.GetValue("autohazard",4).find("flashflood") != std::string::npos;
        bool auto_coastal = g_parser.GetValue("autohazard",4).find("coastal") != std::string::npos;
        bool auto_climate = g_parser.GetValue("autohazard",4).find("climate") != std::string::npos;
        bool auto_snow = g_parser.GetValue("autohazard",4).find("snow") != std::string::npos;
        bool auto_dambreak = g_parser.GetValue("autohazard",4).find("dambreak") != std::string::npos;

        if (!auto_flashflood && !g_parser.IsArgSet("rain")) {
            g_parser.Parse("-rain",{"0"});
        }

        if(g_parser.IsArgSet("autofeedprocessgrid"))
        {
            if(auto_flashflood)
            {
                auto_fluvialflood = false;
                auto_coastal = false;
                auto_dambreak = false;

            }else if(auto_fluvialflood )
            {
                auto_coastal = false;
                auto_dambreak = false;
            }else if(auto_coastal )
            {
                auto_dambreak = false;
            }
        }


        //default climate is y->2080, scen-> ssp245, median
        //see globalffconstants.h
        //inline const std::vector<std::string> g_options_climate_period = {"2030","2050","2080"};
        //inline const std::vector<std::string> g_options_climate_scenario = {"ssp124","ssp245", "ssp460", "ssp585"};

        bool has_clim_scenario =false;
        bool has_clim_period = false;
        bool has_clim_quantile = false;
        std::string auto_climate_scenario;
        std::string auto_climate_period = "2100";
        std::string auto_climate_quantile = "50";
        for(int i = 0; i < g_options_climate_scenario.size();i++)
        {
            if(g_parser.GetValue("autohazard",4).find(g_options_climate_scenario[i]) != std::string::npos)
            {
                has_clim_scenario = true;
                auto_climate_scenario = g_options_climate_scenario[i];
                break;
            }
        }
        for(int i = 0; i < g_options_climate_period.size();i++)
        {
            if(g_parser.GetValue("autohazard",4).find(g_options_climate_period[i]) != std::string::npos)
            {
                has_clim_period = true;
                auto_climate_period = g_options_climate_period[i];
                break;
            }
        }
        if(g_parser.GetValue("autohazard",4).find("q15") != std::string::npos)
        {
            has_clim_quantile = true;
            auto_climate_quantile = "15";
        }
        if(g_parser.GetValue("autohazard",4).find("q85") != std::string::npos)
        {
            has_clim_quantile = true;
            auto_climate_quantile = "85";
        }
        if(auto_climate && !has_clim_scenario)
        {
            has_clim_scenario = true;
            auto_climate_scenario = "ssp245";
        }
        int auto_returnperiod = g_parser.GetValueI("autohazard",5);

        if(auto_returnperiod < 2 || auto_returnperiod > 1000)
        {
            FF::coutE << "Unsupported return period for auto setup, must be >=2 and <= 1000 years" <<std::endl;
            return -1;
        }


        //download ensdem
        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = "cop30";
        double kmeters_size;
        if(!g_parser.IsArgSet("dem")){

            g_parser.Parse("-autodem",{g_parser.GetValue("autohazard",0),
                                        g_parser.GetValue("autohazard",1),
                           g_parser.GetValue("autohazard",2),
                           g_parser.GetValue("autohazard",3),
                           g_parser.GetValue("autohazard",6)});
        }else
        {
            if(g_input.DEM)
            {
                double est_dx = FFApproxCellSizeMeters(g_input.DEM.get());
                g_input.dx = est_dx;
                g_input.dxorg = est_dx;
                //(a given elevation model gets the conditioning of the automatic one (-autodem): gap filling, the river
                //filter and the OpenStreetMap stream routes; not the blending of national elevation data, which would
                //replace the given elevations)
                if(!g_parser.IsArgSet("fillgaps")) g_parser.Parse("-fillgaps",{"200"});
                if(!g_parser.IsArgSet("dfriver")) g_parser.Parse("-dfriver",{});
                if(est_dx <= 80.0 && !g_parser.IsArgSet("osmchanshape")) g_parser.Parse("-osmchanshape",{});
            }
        }



        //set channel
        g_parser.Parse("-channel",{"2.25","0.35","1.25","0.21","0.1"});

        //set autoriver
        //(not with own boundary conditions, or another return period of the rivers)
        if(auto_fluvialflood && !g_parser.IsArgSet("autoriver") && !g_parser.IsArgSet("noautoriver"))
        {
            g_parser.Parse("-autoriver",{g_parser.GetValue("autohazard",5)});
        }

        //set designstorm
        //(own rainfall: a value, map or time series, or a design storm of choice)
        if(auto_flashflood && g_parser.IsArgSet("designstorm") && !g_parser.IsArgSet("rain"))
        {
            //the area reduction of the design storm of choice
            double kmeters_size = FFDomainSizeKm(g_input.DEM.get(), auto_ulx, auto_uly, auto_brx, auto_bry) / 2.5;
            std::string duration_arg, duration_arg2;
            FFDesignStormDurationFromHours((int)(g_parser.GetValueD("designstorm",1)),duration_arg,duration_arg2);
            if(!g_parser.IsArgSet("designstormscale"))
            {
                g_parser.Parse("-designstormscale",{std::to_string(kmeters_size),duration_arg2});
            }
        }else if(auto_flashflood && !g_parser.IsArgSet("rain"))
        {
            //get domain size in meter
            double kmeters_size = FFDomainSizeKm(g_input.DEM.get(), auto_ulx, auto_uly, auto_brx, auto_bry);
            kmeters_size = kmeters_size / 2.5;
            double size = std::max(10.0,std::min(1000.0,kmeters_size));
            //estimate duration that is relevant here
            double duration = 0.35 * (0.016835 + 0.003148148*size+0.00001683502*size*size); // input in km, output in days

            std::cout << "selected ideal duration of event for this size area: " << duration << std::endl;
            std::string duration_arg;
            std::string duration_arg2;
            FFDesignStormDurationFromDays(duration,duration_arg,duration_arg2);

            if (g_parser.IsArgSet("designdatadur")) {
                FFDesignStormDurationFromHours(g_parser.GetValueI("designdatadur",0),duration_arg,duration_arg2);
            }

            //estimate

            if(auto_snow)
            {
                g_parser.Parse("-designsnowmelt",{g_parser.GetValue("autohazard",5),duration_arg});
            }

            g_parser.Parse("-designstorm",{g_parser.GetValue("autohazard",5),duration_arg});
            g_parser.Parse("-designstormscale",{std::to_string(kmeters_size),duration_arg2});
            //critical storm duration: the duration with the largest peak, chosen with the IDF data (FFPrepDesignStorm)
            //(flow length: the domain size)
            if(!g_parser.IsArgSet("designdatadur") && !g_parser.IsArgSet("critdur"))
            {
                g_parser.Parse("-critdur",{std::to_string(kmeters_size * 2.5)});
            }
            //rain only: base flow in the rivers (with fluvial floods the river inflows carry it)
            if(!auto_fluvialflood && !g_parser.IsArgSet("baseflow") && !g_parser.IsArgSet("d_baseflow"))
            {
                g_parser.Parse("-d_baseflow",{});
            }

            //designstormscale
        }else if(auto_snow)
        {
            //get domain size in meter
            double kmeters_size = FFDomainSizeKm(g_input.DEM.get(), auto_ulx, auto_uly, auto_brx, auto_bry);
            double size = std::max(10.0,std::min(1000.0,kmeters_size));
            //estimate duration that is relevant here
            double duration = 0.75*(0.016835 + 0.003148148*size+0.00001683502*size*size); // input in km, output in days

            std::string duration_arg;
            std::string duration_arg2;
            FFDesignSnowDurationFromDays(duration,duration_arg,duration_arg2);

            if (g_parser.IsArgSet("designdatadur")) {
                FFDesignSnowDurationFromHours(g_parser.GetValueI("designdatadur",0),duration_arg,duration_arg2);
            }

            g_parser.Parse("-designsnowmelt",{g_parser.GetValue("autohazard",5),duration_arg});

        }

        if(auto_coastal && !g_parser.IsArgSet("d_ocean"))
        {
            g_parser.Parse("-d_ocean",{g_parser.GetValue("autohazard",5)});
        }

        //set duration
        if(auto_fluvialflood && !auto_flashflood && !g_parser.IsArgSet("dur"))
        {
            g_parser.Parse("-dur",{"240"});
        }
        //set land use (not with own roughness, or without land use)
        if(!g_parser.IsArgSet("man") && !g_parser.IsArgSet("nolu"))
        {
            g_parser.Parse("-d_lu",{});
        }

        //set infiltration (not with own infiltration, or without)
        if(!g_parser.IsArgSet("inf") && !g_parser.IsArgSet("noinf"))
        {
            g_parser.Parse("-d_inf",{});
        }

        //set soil moisture
        //antecedent soil moisture consistent with the return period: a median state for frequent events, wetter for
        //rare events (quantile of the monthly soil moisture, 0.55 at 2 years, 0.8 at 100 years, 0.95 at 1000 years)
        {
            double rp_sm = 100.0;
            try { rp_sm = std::stod(g_parser.GetValue("autohazard",5)); } catch (...) {}
            double q_sm = std::max(0.5,std::min(0.95,0.55 + 0.15 * std::log10(std::max(1.0,rp_sm))));
            g_parser.Parse("-d_sm",{std::to_string(q_sm)});
        }

        //set climate
        if(has_clim_scenario && !g_parser.IsArgSet("climate"))
        {
            g_parser.Parse("-climate",{auto_climate_scenario, auto_climate_period,auto_climate_quantile,g_parser.GetValue("autohazard",5),"1"});
        }

        g_parser.Parse("-d_protectionlevels",{});
        //g_parser.Parse("-dfdtm",{"1.0","25"});
        g_parser.Parse("-dfhydrocut",{});
        g_parser.Parse("-ddepr",{});

        g_parser.Parse("-burncoast",{});
        //urban detail: culverts, storm drains and stream routes from OpenStreetMap (-nourban: none); for coarse or large
        //areas FFPrepDetailPolicy leaves the detailed ones out again
        if(!g_parser.IsArgSet("nourban"))
        {
            if(!g_parser.IsArgSet("d_culverts")) g_parser.Parse("-d_culverts",{});
            if(!g_parser.IsArgSet("d_swd")) g_parser.Parse("-d_swd",{});
            if(!g_parser.IsArgSet("osmchanshape")) g_parser.Parse("-osmchanshape",{});
        }
        if(!g_parser.IsArgSet("prepareonly"))
        {
            g_parser.Parse("-sim",{});
        }
    }
    return FF_PREP_CONTINUE;
}

//-autoforecast: options for an automatic forecast simulation for a region
inline int FFPrepAutoForecast(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("autoforecast"))
    {
        double auto_ulx = g_parser.GetValueD("autoforecast",0);
        double auto_uly = g_parser.GetValueD("autoforecast",1);
        double auto_brx = g_parser.GetValueD("autoforecast",2);
        double auto_bry = g_parser.GetValueD("autoforecast",3);
        bool auto_flashflood = g_parser.GetValue("autoforecast",4).find("flashflood") != std::string::npos;
        bool auto_fluvialflood = g_parser.GetValue("autoforecast",4).find("fluvialflood") != std::string::npos;
        int t_start = g_parser.GetValueI("autoforecast",6);
        //download ensdem
        //download
        if(g_parser.IsArgSet("autofeedprocessgrid"))
        {
            if(auto_flashflood && auto_fluvialflood)
            {
                //remove fluvial flood here
                auto_fluvialflood = false;

            }
        }

        //download ensdem
        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = "cop30";
        double kmeters_size;

        g_parser.Parse("-burncoast",{});
        if(!g_parser.IsArgSet("dem")){

            g_parser.Parse("-autodem",{g_parser.GetValue("autoforecast",0),
                                        g_parser.GetValue("autoforecast",1),
                           g_parser.GetValue("autoforecast",2),
                           g_parser.GetValue("autoforecast",3),
                           g_parser.GetValue("autoforecast",8)});
        }else
        {
            if(g_input.DEM)
            {
                double est_dx = FFApproxCellSizeMeters(g_input.DEM.get());
                g_input.dx = est_dx;
                g_input.dxorg = est_dx;
                //(a given elevation model gets the conditioning of the automatic one (-autodem): gap filling, the river
                //filter and the OpenStreetMap stream routes; not the blending of national elevation data, which would
                //replace the given elevations)
                if(!g_parser.IsArgSet("fillgaps")) g_parser.Parse("-fillgaps",{"200"});
                if(!g_parser.IsArgSet("dfriver")) g_parser.Parse("-dfriver",{});
                if(est_dx <= 80.0 && !g_parser.IsArgSet("osmchanshape")) g_parser.Parse("-osmchanshape",{});
            }
        }


        //set channel
        g_parser.Parse("-channel",{"2.25","0.35","1.25","0.21","0.1"});


        if (!auto_flashflood) {
            g_parser.Parse("-rain",{"0"});
        }

        //set autoriver
        if(auto_fluvialflood)
        {
            g_parser.Parse("-forecast_q",{g_parser.GetValue("autoforecast",5),"0",g_parser.GetValue("autoforecast",6)});
        }
        if(auto_flashflood)
        {
            g_parser.Parse("-forecast",{g_parser.GetValue("autoforecast",5),"-1","0",g_parser.GetValue("autoforecast",6),g_parser.GetValue("autoforecast",7)});
        }

        //set duration
        if(auto_fluvialflood && !auto_flashflood)
        {
            g_parser.Parse("-dur",{"240"});
        }
        //set land use
        g_parser.Parse("-d_lu",{});

        //set infiltration
        g_parser.Parse("-d_inf",{});

        //set soil moisture
        //done by forecast option
        //g_parser.Parse("-d_sm_fc",{"latest"});


        g_parser.Parse("-d_protectionlevels",{});
        //g_parser.Parse("-dfdtm",{"1.0","25"});
        g_parser.Parse("-dfhydrocut",{});
        g_parser.Parse("-dfriver",{});
        g_parser.Parse("-ddepr",{});
        if(!g_parser.IsArgSet("prepareonly"))
        {
            g_parser.Parse("-sim",{});
        }

    }
    return FF_PREP_CONTINUE;
}

//-autodem: elevation model download with a resolution that fits the size of the region
inline int FFPrepAutoDem(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;

    if(g_parser.IsArgSet("autodem"))
    {

        double auto_ulx = g_parser.GetValueD("autodem",0);
        double auto_uly = g_parser.GetValueD("autodem",1);
        double auto_brx = g_parser.GetValueD("autodem",2);
        double auto_bry = g_parser.GetValueD("autodem",3);

        FF::cout << "Autodem input " << auto_ulx << " " << auto_uly << " " << auto_brx << " " << auto_bry << "  res: "  <<g_parser.GetValueD("autodem",4) << std::endl;
        //download ensdem
        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = "cop30";
        double kmeters_size;
        {
            float kmeters_size = 100;
            try
            {
                kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(auto_ulx, auto_uly, auto_brx, auto_bry));

                //get max resolution based on national DEM's
                //std::vector<int> countries = GetPossibleCountryIDS(auto_ulx, auto_uly, auto_brx, auto_bry);
                //float pixelsize_min_ndems = GetDomainHighestNDEMDetail(countries);


            }catch(...)
            {
                kmeters_size = 100;
            }

            std::cout << "kmeters_size " << kmeters_size <<std::endl;
            if(g_parser.GetValue("autodem",4) == "veryhigh")
            {
                FFSelectDemResolution(kmeters_size,4.0,resolution,resolution_size);
            }else if(g_parser.GetValue("autodem",4) == "high")
            {
                FFSelectDemResolution(kmeters_size,1.5,resolution,resolution_size);
            }else if(g_parser.GetValue("autodem",4) == "medium")
            {
                FFSelectDemResolution(kmeters_size,0.6,resolution,resolution_size);
            }else if(g_parser.GetValue("autodem",4) == "low")
            {
                FFSelectDemResolution(kmeters_size,0.3,resolution,resolution_size);
            }else
            {
                resolution = g_parser.GetValue("autodem",4);
                FFResolutionSizeFromString(resolution,resolution_size);
            }

            if(!(resolution == "20m" || resolution == "40m"))
            {
                dem_source = "cop30";
            }
        }

        FF_INFO("Autodem resolution: " + to_string<float>(resolution_size));
        if(!g_parser.IsArgSet("dem"))
        {
            g_parser.Parse("-d_dem",{dem_source,resolution,g_parser.GetValue("autodem",0),g_parser.GetValue("autodem",1),g_parser.GetValue("autodem",2),g_parser.GetValue("autodem",3)});
        }
        if(resolution_size < 35.0)
        {
            g_parser.Parse("-d_demfillnational",{});
        }
        if (resolution_size <= 80.0) {
            g_parser.Parse("-osmchanshape",{});
        }


        g_parser.Parse("-fillgaps",{"200"});

        g_parser.Parse("-dfriver",{});
        g_parser.Parse("-dfhydrocut",{});

    }
    return FF_PREP_CONTINUE;
}

#endif // FFPREPAUTO_H
