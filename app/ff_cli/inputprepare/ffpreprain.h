#ifndef FFPREPRAIN_H
#define FFPREPRAIN_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: rainfall and ocean boundary.
 *
 * The rainfall steps run in one worker thread (FFPrepWorkerRain), in this order. An error in any of them stops the model
 * setup (rain_worker_error). The elevation model is only read through FFPrepGetDEM, as the main thread can replace it.
 */

//-climout, -idfout: export climate change and rainfall statistics (worker thread)
inline int FFPrepWorkerClimateOut(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    if(g_parser.IsArgSet("climout"))
    {
        std::vector<std::string> prefixes;

        std::vector<std::vector<float>> data_clim_all = GetClimateData(g_input.ff_ret_WH,g_input.ff_input_token,prefixes,customurl);

        if(data_clim_all.size() == 0)
        {
            return -1;
        }
        ExportCSV(data_clim_all,g_parser.GetValue("climout",0),{"scenario","duration","return period","period","ratio_q15","ratio_q50","ratio_q85"},prefixes);

    }

    //FF::cout << " DEM Average: "  << MapAverageRed(in_maps[0]) << std::endl;
    if(g_parser.IsArgSet("idfout"))
    {
        std::vector<std::string> prefixes;
        std::vector<std::string> columns;
        std::vector<std::vector<float>> data_idf_all = GetIDFData(g_input.ff_ret_WH,g_input.ff_input_token,columns,prefixes,customurl);
        if(data_idf_all.size() == 0)
        {
            return -1;
        }
        ExportCSV(data_idf_all,g_parser.GetValue("idfout",0),columns,prefixes);
    }
    return 0;
}

//-rain: rainfall map, multi-band raster or time series
inline int FFPrepRainInput(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    bool &rain_worker_error = ctx.rain_worker_error;

    if(g_parser.IsArgSet("rain"))
    {
        std::vector<GeoMapf *> rainmap = {};
        std::vector<float> times = {};
        std::vector<float> rainvals = {};

        if(!g_parser.IsNumber("rain",0)){

            FF::coutI << "Trying to check for temporal rain input, rain was not a number" << std::endl;
            //was it a map?

            if(!g_input.rain_was_not_map)
            {
                //check if it was really 1 band
                int nbands = readRasterBandCount(g_parser.GetValue("rain",0));

                FF::coutI << "The raster file linked to features " << nbands <<  " bands, interpret as rainfall timesteps " << std::endl;


                //otherwise, load all of them
                if(nbands > 1){

                    std::string rain_path = g_parser.GetValue("rain",0);
                    rainmap = readRasterList(rain_path);

                    bool warp_failed = false;
                    for(int i = 0; i < rainmap.size(); i++)
                    {
                        std::string band_label = rain_path + " [band " + std::to_string(i + 1) + "]";
                        RainfallWarpResult warp_res = WarpRainfallMapToDomain(
                            g_input.ff_ret_WH.get(),
                            rainmap[i],
                            band_label,
                            &vsimem_mutex,
                            FFPrepGetDEM(ctx).get());
                        delete rainmap[i];
                        rainmap[i] = warp_res.map;
                        if(!warp_res.success || rainmap[i] == nullptr)
                        {
                            warp_failed = true;
                            break;
                        }
                    }

                    if(warp_failed)
                    {
                        for(int i = 0; i < rainmap.size(); i++)
                        {
                            SAFE_DELETE(rainmap[i]);
                        }
                        rainmap.clear();
                        rain_worker_error = true;
                        return -1;
                    }
                }

                if(g_parser.IsArgSet("rain_dt"))
                {
                    for(int i = 0; i < rainmap.size(); i++)
                    {
                        times.push_back(g_parser.GetValueD("rain_dt",0) * ((float)(i)));
                    }
                }

            }else
            {
                FF::cout << "Try to read csv file " << g_parser.GetValue("rain",0) << std::endl;

                //load the csv file
                std::vector<std::string> vals_time_string = {};
                std::vector<std::string> vals_rain_string = {};
                std::string line;
                bool is_first_line = true;
                std::ifstream file(g_parser.GetValue("rain",0));
                    if (file.is_open()) {
                        while (getline(file, line)) {
                            std::vector<std::string> parts = string_split(line,',');
                            if(parts.size() > 1)
                            {
                                if(is_first_line)
                                {
                                    is_first_line = false;
                                    if(is_number(parts[0]))
                                    {
                                        vals_time_string.push_back(trimc(parts[0]));
                                        vals_rain_string.push_back(trimc(parts[1]));
                                    }
                                }else
                                {
                                    vals_time_string.push_back(trimc(parts[0]));
                                    vals_rain_string.push_back(trimc(parts[1]));
                                }
                            }
                        }
                        file.close();
                    }
                FF::cout << "rainfall csv has: " << vals_time_string.size() << " records" <<std::endl;
                if(vals_time_string.size() > 2)
                {
                    bool time_is_numbers = true;
                    bool rain_is_numbers = true;
                    //does it contain all numbers?
                    for(int i = 0; i < vals_time_string.size();i++)
                    {
                        //FF::cout << vals_time_string[i] << "|  |"  << vals_rain_string[i] <<std::endl;
                        time_is_numbers = time_is_numbers && is_number(vals_time_string[i]);
                        rain_is_numbers = rain_is_numbers && is_number(vals_rain_string[i]);
                    }

                    //otherwise try to read all the values as a geotiff file
                    if(time_is_numbers)
                    {
                        for(int i = 0; i < vals_time_string.size(); i++)
                        {
                            try
                            {
                                double time = std::stod(vals_time_string[i]);
                                times.push_back(time);
                            }catch(...)
                            {
                                 FF::coutE << "Can not parse string to number " << vals_time_string[i] << std::endl;
                                for(int i = 0; i < rainmap.size(); i++)
                                {
                                    SAFE_DELETE(rainmap[i]);
                                }
                                rain_worker_error = true;
                                return -1;
                            }
                        }
                        if(!rain_is_numbers)
                        {
                            bool do_stop =false;
                            FF::coutI << "Read raster rain maps " << std::endl;
                            for(int i = 0; i < vals_rain_string.size(); i++)
                            {
                                FF::coutI << "read " << vals_rain_string[i] << std::endl;
                                GeoMapf * rainband =load_map(vals_rain_string[i]);
                                FF::coutI << "done reading" << std::endl;
                                if(rainband == nullptr)
                                {
                                    FF::coutE << "rain timeseries band " << i << " can not be opened at: " << vals_rain_string[i] << std::endl;
                                    do_stop =true;
                                    break;
                                }

                                RainfallWarpResult warp_res = WarpRainfallMapToDomain(
                                    g_input.ff_ret_WH.get(),
                                    rainband,
                                    vals_rain_string[i],
                                    &vsimem_mutex,
                                    FFPrepGetDEM(ctx).get());
                                delete rainband;
                                rainband = warp_res.map;
                                if(!warp_res.success || rainband == nullptr)
                                {
                                    do_stop =true;
                                    break;
                                }

                                rainmap.push_back(rainband);
                            }

                            if(do_stop)
                            {
                                for(int i = 0; i < rainmap.size(); i++)
                                {
                                    SAFE_DELETE(rainmap[i]);
                                }
                                rainmap.clear();
                                rain_worker_error = true;
                                return -1;
                            }
                        }else
                        {
                            for(int i = 0; i < vals_rain_string.size(); i++)
                            {
                                try
                                {
                                    double raini = std::stod(vals_rain_string[i]);
                                    rainvals.push_back(raini);
                                }catch(...)
                                {
                                    FF::coutE << "Can not parse string to number " << vals_time_string[i] << std::endl;
                                    for(int i = 0; i < rainmap.size(); i++)
                                    {
                                        SAFE_DELETE(rainmap[i]);
                                    }
                                    rain_worker_error = true;
                                    return -1;
                                }
                            }
                        }
                    }else
                    {
                        FF::coutE << "Not all time records are numbers " << std::endl;
                        rain_worker_error = true;
                        return -1;
                    }
                }
            }
            if(rainmap.size() > 1 || rainvals.size() >  1)
            {
                FF::coutI << "Rainfall timeseries detected as input, loading " << std::endl;

                int list_size = std::max(rainmap.size(), rainvals.size());
                if(times.size() != list_size)
                {
                    FF::coutE << "Number of time records not equal to rainfall records, filling using -rain_dt argument" << std::endl;
                    times = {};
                    if(g_parser.IsArgSet("rain_dt"))
                    {
                        for(int i = 0; i < rainmap.size(); i++)
                        {
                            times.push_back(g_parser.GetValueD("rain_dt",0) * ((float)(i)));
                        }
                    }else
                    {
                        FF::coutE << "No value provided to use for rain_dt" << std::endl;
                        for(int i = 0; i < rainmap.size(); i++)
                        {
                            delete rainmap[i];
                        }
                        rain_worker_error = true;
                        return -1;
                    }
                }

                FF::coutI<< "Rainfall record size: " << times.size() << " " << rainvals.size() << " " << rainmap.size() << std::endl;
                if(rainmap.size() > 1)
                {
                    //create averages

                    //GeoMapf * totalr = rainmap[0]->GetCopy0();
                    for(int i = 0; i < rainmap.size(); i++)
                    {
                        float avg= MapAverageRedRP(rainmap[i]);
                        rainvals.push_back(avg);
                    }

                    //parse g_input.duration and g_input.shape

                    std::tuple<float,float,float> rainprops = GetRainShape(times,rainvals,g_input.raf);
                    g_input.shape = std::get<2>(rainprops);
                    g_input.duration = std::get<1>(rainprops);


                    //create average intensity map
                    for(int r = 0; r < g_input.RAIN->nrRows();r++)
                    {
                        for(int c = 0; c < g_input.RAIN->nrCols();c++)
                        {
                            float value_rainh = 0.0;
                            float dur_total = 0.0;

                            for(int i = 0; i < times.size(); i++)
                            {
                                float dur_her =  (times[std::min((int)(times.size()-1),i+1)]- times[i]);
                                value_rainh += dur_her * rainmap[i]->data[r][c];
                            }
                            value_rainh = 0.85*value_rainh/std::max(1e-12f,g_input.duration);
                            g_input.RAIN->data[r][c] = value_rainh;
                        }
                    }
                    float avg_ints = MapAverageRed(g_input.RAIN);
                    FF::coutI << "Timeseries analysis, intensity: " << avg_ints << " shape: " << g_input.shape << "duration: " << g_input.duration << std::endl;


                }else
                {
                    //parse average g_input.duration and g_input.shape
                    std::tuple<float,float,float> rainprops = GetRainShape(times,rainvals,g_input.raf);
                    g_input.shape = std::get<2>(rainprops);
                    g_input.duration = std::get<1>(rainprops);
                    float intensity = std::get<0>(rainprops);

                    FF::coutI << "Timeseries analysis (non-spatial), intensity: " << intensity << " shape: " << g_input.shape << " duration: " << g_input.duration << std::endl;

                    g_input.value_rainfall = intensity;
                    for(int r = 0; r < g_input.RAIN->nrRows();r++)
                    {
                        for(int c = 0; c < g_input.RAIN->nrCols();c++)
                        {
                            g_input.RAIN->data[r][c] = g_input.value_rainfall;
                        }
                    }
                }
            }
        }

        //remove temporary time-slices
        for(int i = 0; i < rainmap.size(); i++)
        {
            delete rainmap[i];
        }
    }
    return FF_PREP_CONTINUE;
}

//-forecast: rainfall forecast (or ERA5 for past dates)
inline int FFPrepRainForecast(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    bool &rain_worker_error = ctx.rain_worker_error;
    double &dx = ctx.dx;

    if(g_parser.IsArgSet("forecast"))
    {
        //parse the forecast input


        std::vector<std::string> options_extra;
        std::vector<std::string> vals_extra;

        int ensemble_member = g_parser.GetValueI("forecast",2);
        int start_time = g_parser.GetValueI("forecast",3);
        int end_time = g_parser.GetValueI("forecast",4);

        if(!LSMInterval(g_ecmwf_min,g_ecmwf_max).Contains(start_time)
         ||!LSMInterval(g_ecmwf_min,g_ecmwf_max).Contains(end_time))
        {
            FF_ERROR("The forecast time should be between 0 and 240 hours");
        }

        options_extra.push_back("date");
        options_extra.push_back("moment");
        std::string date = g_parser.GetValue("forecast",0);
        std::string moment = g_parser.GetValueI("forecast",1) > 12? "2":"1";
        if(date == "latest")
        {
            date = GetCurrentTimeGMT().hours < 12 ? GetCurrentDateStringFCCode(-1):GetCurrentDateStringFCCode(0);
            moment = GetCurrentTimeGMT().hours < 12 ? "2":"1";
            FF::coutI << "Latest date is: " << date << std::endl;
        }
        vals_extra.push_back(date);
        vals_extra.push_back(moment);

        //get year from first 4 digits
        bool do_era5 = false;
        if(date.size() > 4)
        {
            std::string yearstring = date.substr(0,4);
            try
            {
                if(std::stoi(yearstring) < 2025)
                {
                    do_era5 = true;
                }
            }catch (const std::invalid_argument & e) {}
            catch (const std::out_of_range & e) {}
        }
        //now see, is it in the ecmwf data range, or do we need to use era5


        std::vector<float> list_time = {};
        std::vector<std::shared_ptr<GeoMapf>> list_rain = {};
        std::vector<float> list_avg = {};

        int time_max_avg = 0;

        bool has_done_p24h = false;
        if (!do_era5) {

            bool do_p24h = g_parser.IsArgSet("p24h"); // Custom trigger for 24h deterministic forecast
            std::vector<std::shared_ptr<GeoMapf>> p24h_forecast_bands;

            if(do_p24h) {
                // Build timestamp string using standard C++ UTC time functions
                std::time_t t = std::time(nullptr);
                std::tm* now = std::gmtime(&t);
                if (now->tm_min < 30) {
                    t -= 3600; // Subtract 1 hour (3600 seconds) if minutes are < 30
                    now = std::gmtime(&t);
                }
                char url_buffer[256];
                std::strftime(url_buffer, sizeof(url_buffer), "https://rp-cogtif.fastflood.org/p24hall_%d_%m_%Y_%H.tif", now);
                std::string url = url_buffer;

                FF::coutI << "Downloading 24h deterministic forecast from: " << url << std::endl;

                // Request from the Cloud Optimized GeoTiff
                COG::COGTiff cog(url);
                if(cog.Initialize()) {
                    double ulx = g_input.ff_ret_WH->west();
                    double uly = g_input.ff_ret_WH->north();
                    double brx = ulx + g_input.ff_ret_WH->nrCols() * g_input.ff_ret_WH->cellSizeX();
                    double bry = uly + g_input.ff_ret_WH->nrRows() * g_input.ff_ret_WH->cellSizeY();

                    double dx = std::abs(cog.GetDx());
                    double dy = std::abs(cog.GetDy());

                    if (dx > 0 && dy > 0) {
                        int out_w = std::ceil(std::abs(brx - ulx) / dx);
                        int out_h = std::ceil(std::abs(bry - uly) / dy);

                        has_done_p24h = true;
                        double avg_prev = 0.0;
                        bool firstrainav = true;
                        float max_avg_track=0.0;
                        std::shared_ptr<GeoMapf> acc_prev;
                        int bands = cog.GetBands();
                        for (int b = 1; b <= 18; ++b) {
                            auto region = cog.GetRegion(ulx, uly, brx, bry, out_w, out_h, 0, b);
                            if (region) {
                                //p24h_forecast_bands.push_back(region);
                                std::shared_ptr<GeoMapf> rainm = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(FFPrepGetDEM(ctx).get(),region.get(),"bilinear"));
                                //rainfall (mm) since the previous band, the bands are accumulated rainfall in mm
                                std::shared_ptr<GeoMapf> rain_incr = FFRainIncrementMap(rainm,acc_prev,1.0);
                                acc_prev = rainm;
                                double avg = MapAverageRed(region);
                                double temp = std::max(0.0,(avg-avg_prev));
                                avg_prev = avg;
                                avg = temp;
                                if(firstrainav)
                                {
                                    firstrainav = false;
                                    avg =0.0;
                                }

                                if(avg>max_avg_track)
                                {
                                    max_avg_track = avg;
                                    time_max_avg = b;
                                }

                                FF_INFO("Forecast rainfall for t: " + to_string<int>(b) + " avg: " + to_string<double>(avg));
                                list_time.push_back(b);
                                list_rain.push_back(rain_incr);
                                list_avg.push_back(avg);
                            }
                        }
                    }
                } else {
                    FF::coutE << "Failed to initialize COGTiff from url: " << url << std::endl;
                }
            }





            //download the forecast data
            std::vector<GeoMapf *> forecastdata = FFFetchGlobalTiledAlt("ECMWF",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 1.0, customurl,
                                                                         options_extra, vals_extra);


            int bias_fc = 0;
            bool errorfc = false;
            if(forecastdata.size() <10){ errorfc = true; }
            else if(forecastdata[0] == nullptr){ errorfc = true;  }

            //if the user wants the latest, try one day earlier, but do set the bias accordingly.
            //Note: This tries 24 hours earlier, not 1 moment earlier
            if(g_parser.GetValue("forecast",0) == "latest" && errorfc )
            {
                errorfc = false;
                Safe_Delete_MapVector(forecastdata);

                bias_fc = 24;
                date = GetCurrentTimeGMT().hours < 12 ? GetCurrentDateStringFCCode(-2):GetCurrentDateStringFCCode(-1);
                moment = GetCurrentTimeGMT().hours < 12 ? "1":"2";
                vals_extra[0] = date;
                vals_extra[1] = moment;
                forecastdata = FFFetchGlobalTiledAlt("ECMWF",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 1.0,customurl,
                                                                                     options_extra, vals_extra);
                if(forecastdata.size() < 10){ errorfc = true; }
                else if(forecastdata[0] == nullptr){ errorfc = true;  }
            }

            if(errorfc)
            {
                Safe_Delete_MapVector(forecastdata);
                FF_ERROR("Could not download forecast data ");
                clear_maps();
                rain_worker_error = true;
                return -1;
            }

            //get the relevant maps for our region/period
            //sm
            std::shared_ptr<GeoMapf> soilm = GetGlobalWGSTiledMapWarped(forecastdata[4],FFPrepGetDEM(ctx),0);
            g_input.SM = soilm;



            double avg_prev = 0.0;
            bool firstrainav = true;
            float max_avg_track=0.0;
            std::shared_ptr<GeoMapf> acc_prev;
            //rain
            for(int i = 6; i < forecastdata.size(); i++)
            {
                if(i-6 >= g_ecmwf_timesteps.size())
                {
                    break;
                }
                int hours = g_ecmwf_timesteps[i-6]-bias_fc;
                if(hours >= start_time && hours <= end_time)
                {
                    std::shared_ptr<GeoMapf> rainm = GetGlobalWGSTiledMapWarped(forecastdata[i],FFPrepGetDEM(ctx));
                    if(rainm)
                    {
                        //rainfall (mm) since the previous time step, the forecast is accumulated rainfall in m
                        std::shared_ptr<GeoMapf> rain_incr = FFRainIncrementMap(rainm,acc_prev,1000.0);
                        acc_prev = rainm;
                        double avg = GetGlobalWGSTiledMapAverage(forecastdata[i],FFPrepGetDEM(ctx));
                        double temp = std::max(0.0,(avg-avg_prev)*1000.0);
                        if (!std::isnormal(temp)) {
                            temp = 0.0;
                        }
                        avg_prev = avg;
                        avg = temp;
                        if(firstrainav)
                        {
                            firstrainav = false;
                            avg =0.0;
                        }

                        if(avg>max_avg_track)
                        {
                            max_avg_track = avg;
                            time_max_avg = hours - bias_fc;
                        }

                        FF_INFO("Forecast rainfall for t: " + to_string<int>(hours) + " avg: " + to_string<double>(avg));
                        if ( !has_done_p24h ||(has_done_p24h && hours > 18.5)) {
                            list_time.push_back(hours);
                            list_rain.push_back(rain_incr);
                            list_avg.push_back(avg);
                        }

                    }
                }
            }

            if(list_rain.size() < 1)
            {
                FF_ERROR("Rainfall forecast has no data");
                Safe_Delete_MapVector(forecastdata);
                rain_worker_error = true;
                return -1;
            }
            Safe_Delete_MapVector(forecastdata);

        }else
        {


            //download and process era5, which is stored in different time intervals
            //and different target url
            //download the forecast data
            std::vector<GeoMapf *> forecastdata = FFFetchGlobalTiled("ECMWF_ERA5H",20,g_input.ff_ret_WH.get(),g_input.ff_input_token, 1.0, customurl,
                                                                         options_extra, vals_extra);


            int bias_fc = 0;
            bool errorfc = false;
            if(forecastdata.size() <10){ errorfc = true; }
            else if(forecastdata[0] == nullptr){ errorfc = true;  }

            if(errorfc)
            {
                Safe_Delete_MapVector(forecastdata);
                FF_ERROR("Could not download forecast data ");
                clear_maps();
                rain_worker_error = true;
                return -1;
            }

            //get the relevant maps for our region/period
            //historic-> use appropriate monthly average

            {
                std::vector<GeoMapf *> soilmdata = FFFetchGlobalTiled("SOILM",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
                int m_index = 0; //month index

                if(date.length() > 7)
                {
                    std::string monthstring = date.substr(5,2);
                    try
                    {
                        {
                            m_index = std::max(0,std::min(11,std::stoi(monthstring)));
                        }
                    }catch (const std::invalid_argument & e) {}
                    catch (const std::out_of_range & e) {}
                }

                if(soilmdata.size() > 6)
                {

                    std::shared_ptr<GeoMapf> temp = soilmdata[0]->GetCopySP0();
                    for(int r = 0; r < temp->nrRows(); r++)
                    {
                        for(int c = 0; c < temp->nrCols(); c++)
                        {
                            temp->data[r][c] = soilmdata[6+12+m_index]->data[r][c];
                        }
                    }

                    std::shared_ptr<GeoMapf> soilm = GetGlobalWGSTiledMapWarped(temp.get(),FFPrepGetDEM(ctx),0);
                    g_input.SM = soilm;
                    SafeDeleteList(soilmdata);
                }

            }



            double avg_prev = 0.0;
            bool firstrainav = true;
            float max_avg_track=0.0;
            std::shared_ptr<GeoMapf> acc_prev;
            //rain
            for(int i = 0; i < forecastdata.size(); i++)
            {
                if(i >= g_ecmwf_era5h_timesteps.size())
                {
                    break;
                }
                int hours = g_ecmwf_era5h_timesteps[i]-bias_fc;
                if(hours >= start_time && hours <= end_time)
                {
                    std::shared_ptr<GeoMapf> rainm = GetGlobalWGSTiledMapWarped(forecastdata[i],FFPrepGetDEM(ctx),0.0);
                    if(rainm)
                    {
                        //rainfall (mm) since the previous time step, the reanalysis is accumulated rainfall in mm
                        std::shared_ptr<GeoMapf> rain_incr = FFRainIncrementMap(rainm,acc_prev,1.0);
                        acc_prev = rainm;
                        double avg = GetGlobalWGSTiledMapAverage(forecastdata[i],FFPrepGetDEM(ctx));
                        double temp = (avg-avg_prev); //already in mm
                        avg_prev = avg;
                        avg = temp;
                        if(firstrainav)
                        {
                            firstrainav = false;
                            avg =0.0;
                        }

                        if(avg>max_avg_track)
                        {
                            max_avg_track = avg;
                            time_max_avg = hours - bias_fc;
                        }

                        FF_INFO("Forecast rainfall for t: " + to_string<int>(hours) + " avg: " + to_string<double>(avg));
                        list_time.push_back(hours);
                        list_rain.push_back(rain_incr);
                        list_avg.push_back(avg);
                    }
                }
            }

            if(list_rain.size() < 1)
            {
                FF_ERROR("Rainfall forecast has no data");
                Safe_Delete_MapVector(forecastdata);
                rain_worker_error = true;
                return -1;
            }
            Safe_Delete_MapVector(forecastdata);
        }

        FF::coutI << "max rain expected around (hours) " << time_max_avg << std::endl;

        //now try to do snowmelt, if activated
        if(g_parser.IsArgSet("snowmelt"))
        {

        }


        std::tuple<float,float,float> rainprops = GetRainShape(list_time,list_avg,g_input.raf);
        std::cout << "rain shape : " << std::get<2>(rainprops) << " duration: "  << std::get<1>(rainprops) << " mean: "  << std::get<0>(rainprops) << std::endl;
        float rain_mean = std::get<0>(rainprops);
        g_input.shape = std::get<2>(rainprops);
        g_input.duration = std::get<1>(rainprops);

        float fraction_rain_shape_curve = 1.0;

        if(g_parser.IsArgSet("dur"))
        {
            if(g_parser.IsArgSet("forecast" ))
            {
                //get new intensity, and a new shape should be
                if(g_input.duration > g_parser.GetValueD("dur",0))
                {
                    //we want the centre of the rainfall curve
                    //given the shape parameter, and the old mean,
                    //what does this mean for us now
                    std::tuple<float,float,float> rainprops2 = GetRainShapeDur(list_time,list_avg,g_input.raf,g_parser.GetValueD("dur",0) );

                    //our rainfall out of the total that we have within our shorter duration
                    fraction_rain_shape_curve = std::min(1.0f,std::max(0.01f,std::get<1>(rainprops2)/std::max(1e-12f,std::get<1>(rainprops))));

                    //is set later
                    rain_mean =std::get<0>(rainprops2);
                    g_input.shape = std::get<2>(rainprops2);
                    g_input.duration = g_parser.GetValueD("dur",0);
                }
            }
        }
        double avg_value_rainh = 0.0;
        double w_value_rainh = 0.0;
        //spatial pattern: the total forecast rainfall (mm) of each cell, the sum of the rainfall of all time steps
        //(list_rain holds the rainfall per time step, in mm for every source), scaled to the mean intensity below
        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                float value_rainh = 0.0;

                for(int i = 0; i < list_rain.size(); i++)
                {
                    value_rainh += list_rain[i]->data[r][c];
                }
               // value_rainh = value_rainh/std::max(1e-12f,g_input.duration);
                g_input.RAIN->data[r][c] = value_rainh;//fraction_rain_shape_curve * value_rainh;
                w_value_rainh +=1.0;
                avg_value_rainh +=value_rainh;
            }
        }

        avg_value_rainh /= std::max(w_value_rainh,1.0);
        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                if(avg_value_rainh > 1e-12)
                {
                    g_input.RAIN->data[r][c] *=  rain_mean/avg_value_rainh;
                }else
                {
                    //no rainfall at all in the forecast, uniform mean intensity
                    g_input.RAIN->data[r][c] = rain_mean;
                }
            }
        }



    }
    return FF_PREP_CONTINUE;
}

//empirical areal reduction factor (FSR-type curve) for a catchment area (km2) and a storm duration (h); used for the
//critical storm duration and to confine and extend (below one day) the areal reduction of the IMERG data
inline double FFArealReductionEmpirical(double A_km2, double D_h)
{
    return std::max(0.3,std::min(1.0,1.0 - 0.0394 * std::pow(std::max(0.0,A_km2),0.354) * std::pow(std::max(0.25,D_h),-0.40)));
}

//-designstorm: design storm from the global rainfall statistics
inline int FFPrepDesignStorm(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    bool &rain_worker_error = ctx.rain_worker_error;

    if(g_parser.IsArgSet("designstorm"))
    {
        FF::coutI << "Downloading design storm" << std::endl;

        //get average value for selected return period and g_input.duration
        std::string rp = g_parser.GetValue("designstorm",0);
        int rpint = g_parser.GetValueI("designstorm",0);
        int durint = g_parser.GetValueI("designstorm",1);
        std::string dur = g_parser.GetValue("designstorm",1);
        std::string dur_closest = dur;
        //the return period of the rain (-rainrp): -autohazard keeps the flood return period for the soil moisture, the
        //river inflows and the protection levels
        double rain_rp = (double)rpint;
        if(g_parser.IsArgSet("rainrp"))
        {
            rain_rp = std::max(2.0,std::min(1000.0,g_parser.GetValueD("rainrp",0)));
            FF::coutI << "Design rain return period " << rain_rp << " years (flood return period " << rpint << " years)" << std::endl;
        }
        int index_rp = BestIndexOfInt((int)std::lround(rain_rp),g_options_designstorm_rp);
        int index_dur = BestIndexOfInt(durint,g_options_designstorm_dur);


        if(durint < 1 || durint > 240 || rpint < 2 || rpint > 1000 )
        {
            FF::coutE << "Error, return period and duration option for design storm not recognized." <<std::endl;
            FF::coutE << "use -helpfull for an explenation on usage" <<std::endl;
            clear_maps();
            rain_worker_error = true;
            return -1;
        }
        bool do_1hcorr =false;
        if(index_dur == -1)
            //for 1 hour,pick 3 hour, and do correctio
        {
            do_1hcorr=true;
            index_dur = 0;
            dur_closest= "1";
        }
        int val_dur_closest = std::stoi(g_options_designstorm_dur[index_dur]);

        std::vector<GeoMapf *> idf = FFFetchGlobalTiled("RPGEVNEW",40,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

        if(idf.size()== 0)
        {
            FF::coutE << "Error while downloading design storm data" <<std::endl;
            clear_maps();
            rain_worker_error = true;
            return -1;
        }
        //critical storm duration (-critdur, set by -autohazard): the duration of the IDF data that gives the largest peak
        //discharge, rain intensity x areal reduction x contributing fraction. Chosen once per domain, at the 10-year rain
        //(so every return period gets the same storm), with the contributing fraction from the time of concentration:
        //1 - (1 - D/tc)^2, tc = L / V, L = 1.27 A^0.6 (Hack, km; A about 60% of the domain), the slope from the relief of
        //the domain over L and V = 0.57 (S/0.005)^0.25 m/s (0.3 - 3), fitted on ~1200 catchments (CAMELS, HydroBASINS).
        //All durations of the data (up to 240 h). Longer storms have less intense rain but the whole catchment contributes;
        //short storms are intense but only part of a large catchment contributes.
        if(g_parser.IsArgSet("critdur"))
        {
            double size_km = std::max(0.5,g_parser.GetValueD("critdur",0));
            double A_km2 = 0.6 * size_km * size_km;           //catchment area, about 60% of the domain
            double L_km = std::max(0.5,1.27 * std::pow(A_km2,0.6)); //longest flow path (Hack)
            double relief = ctx.dem_relief_m > 0.0 ? ctx.dem_relief_m : 0.005 * L_km * 1000.0;
            double S = std::max(5e-4,relief / (L_km * 1000.0));
            double V = std::max(0.3,std::min(3.0,0.57 * std::pow(S / 0.005,0.25)));
            double tc_h = L_km * 1000.0 / V / 3600.0;
            size_t n_dur = g_options_designstorm_dur.size();
            int index_rp10 = BestIndexOfInt(10,g_options_designstorm_rp);
            if(index_rp10 < 0) index_rp10 = index_rp;
            FF::coutI << "Time of concentration: " << tc_h << " h (flow length " << L_km << " km, slope " << S << ", velocity " << V << " m/s)" << std::endl;
            double q_best = -1.0;
            int j_best = index_dur;
            for(size_t j = 0; j < n_dur; j++)
            {
                double dj = std::stod(g_options_designstorm_dur[j]);
                size_t band = (size_t)index_rp10 * n_dur + j;
                if(band >= idf.size() || idf[band] == nullptr)
                {
                    continue;
                }
                double depth = GetGlobalWGSTiledMapAverage(idf[band],g_input.ff_ret_WH);
                if(!std::isnormal(depth) || depth <= 0.0)
                {
                    continue;
                }
                double intensity = depth / dj;
                double x = dj / std::max(1e-3,tc_h);
                double contrib = x >= 1.0 ? 1.0 : 1.0 - std::pow(1.0 - x,2.0);
                double arf = FFArealReductionEmpirical(A_km2,dj);
                double q = intensity * contrib * arf;
                FF::coutI << "Critical duration: " << dj << " h intensity " << intensity << " mm/h, contributing " << contrib << ", ARF " << arf << ", peak index " << q << std::endl;
                if(q > q_best)
                {
                    q_best = q;
                    j_best = (int)j;
                }
            }
            if(q_best > 0.0 && j_best >= 0)
            {
                index_dur = j_best;
                val_dur_closest = std::stoi(g_options_designstorm_dur[index_dur]);
                dur = g_options_designstorm_dur[index_dur];
                durint = val_dur_closest;
                FF::coutI << "Critical storm duration for a time of concentration of " << tc_h << " h: " << dur << " h" << std::endl;
            }
        }
        GeoMapf * target = idf[index_rp * g_options_designstorm_dur.size() + index_dur];

        FF::coutI << "dims of design data " << idf[0]->nrRows() << " " << idf[0]->nrCols() << std::endl;
        double target_sd = GetGlobalWGSTiledMapAverage(idf[index_rp * g_options_designstorm_dur.size() + 0],g_input.ff_ret_WH) / float(1.0);

        double target2 = GetGlobalWGSTiledMapAverage(idf[0 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target5 = GetGlobalWGSTiledMapAverage(idf[1 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target10 = GetGlobalWGSTiledMapAverage(idf[2 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target20 = GetGlobalWGSTiledMapAverage(idf[3 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target50 = GetGlobalWGSTiledMapAverage(idf[4 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target100 = GetGlobalWGSTiledMapAverage(idf[5 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target200 = GetGlobalWGSTiledMapAverage(idf[6 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target500 = GetGlobalWGSTiledMapAverage(idf[7 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);
        double  target1000 = GetGlobalWGSTiledMapAverage(idf[8 * g_options_designstorm_dur.size() + index_dur],g_input.ff_ret_WH) / float(val_dur_closest);


        FF::coutI << "Obtained design storm intensity for 5 year return period: " << target5 << std::endl;
        FF::coutI << "Obtained design storm intensity for 10 year return period: " << target10 << std::endl;
        FF::coutI << "Obtained design storm intensity for 20 year return period: " << target20 << std::endl;
        FF::coutI << "Obtained design storm intensity for 50 year return period: " << target50 << std::endl;
        FF::coutI << "Obtained design storm intensity for 100 year return period: " << target100 << std::endl;


        FF::coutI << "Obtained design storm intensity for 5 year return period: " << target5 << std::endl;


        g_input.ds_5 = target5;
        ctx.ds_5_set = true;
        spline srf({ 2,5,10,20,50,100,200,500,1000},{target2, target5, target10, target20, target50, target100, target200, target500, target1000});

        double avg = srf(rain_rp);//GetGlobalWGSTiledMapAverage(target,g_input.ff_ret_WH) / std::stod(dur);
        //also alter the shape of the rainfall curve based on the size of the event
        g_input.shape = 1.0 * std::max(1.0,std::min(30.0,target_sd/std::max(1e-12,avg)));


        FF::coutI << "Obtained design storm: " << avg << std::endl;
        FF::coutI << "Design storm duration: " << dur << std::endl;
        FF::coutI << "Spline: " << srf(rain_rp) << std::endl;
        FF::coutI << "Shape: " << g_input.shape << std::endl;


        g_input.duration = std::stod(dur);
        if(g_input.RAIN == nullptr)
        {
            g_input.rain_was_not_map = true;
            g_input.RAIN = g_input.ff_ret_WH->GetCopySP0();
            for(int r = 0; r < g_input.RAIN->nrRows();r++)
            {
                for(int c = 0; c < g_input.RAIN->nrCols();c++)
                {
                    g_input.RAIN->data[r][c] = g_input.value_rainfall;
                }
            }
        }


        if(!g_parser.IsArgSet("rain"))
        {
            GeoMapf * low_res_rain = idf[0]->GetCopy0();
            int low_rows = idf[0]->nrRows();
            int low_cols = idf[0]->nrCols();
            int dur_stride = (int)g_options_designstorm_dur.size();

            #pragma omp parallel for collapse(2)
            for(int r = 0; r < low_rows; r++)
            {
                for(int c = 0; c < low_cols; c++)
                {
                    float p2 = idf[0 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p5 = idf[1 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p10 = idf[2 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p20 = idf[3 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p50 = idf[4 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p100 = idf[5 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p200 = idf[6 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p500 = idf[7 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);
                    float p1000 = idf[8 * dur_stride + index_dur]->data[r][c] / float(val_dur_closest);

                    bool valid = !pcr::isMV(p2) && !pcr::isMV(p5) && !pcr::isMV(p10) && !pcr::isMV(p20) &&
                                 !pcr::isMV(p50) && !pcr::isMV(p100) && !pcr::isMV(p200) && !pcr::isMV(p500) && !pcr::isMV(p1000) &&
                                 std::isnormal(p2) && std::isnormal(p5) && std::isnormal(p10) && std::isnormal(p20) &&
                                 std::isnormal(p50) && std::isnormal(p100) && std::isnormal(p200) && std::isnormal(p500) && std::isnormal(p1000);

                    if(valid)
                    {
                        spline srf_pixel({ 2,5,10,20,50,100,200,500,1000 },
                                         { (double)p2, (double)p5, (double)p10, (double)p20, (double)p50,
                                           (double)p100, (double)p200, (double)p500, (double)p1000 });
                        low_res_rain->data[r][c] = (float)std::max(0.0, srf_pixel(rain_rp));
                    }else
                    {
                        low_res_rain->data[r][c] = (float)avg;
                    }
                }
            }

            GeoProjection p2 = GeoProjection::GetFromEPSG(4326);
            GeoProjection p1 = GeoProjection::GetFromWKT(g_input.ff_ret_WH->projectionstring());

            LSMVector2 tl, tr_pt, bl, br;
            bool has_transform = false;
            if(p1.IsValid() && !p1.IsGeneric() && p2.IsValid())
            {
                GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1, p2);
                if(tr)
                {
                    tl = tr->Transform(LSMVector2(g_input.ff_ret_WH->west(), g_input.ff_ret_WH->north()));
                    tr_pt = tr->Transform(LSMVector2(g_input.ff_ret_WH->west() + g_input.ff_ret_WH->cellSizeX() * ((float)g_input.ff_ret_WH->nrCols()), g_input.ff_ret_WH->north()));
                    bl = tr->Transform(LSMVector2(g_input.ff_ret_WH->west(), g_input.ff_ret_WH->north() + g_input.ff_ret_WH->cellSizeY() * ((float)g_input.ff_ret_WH->nrRows())));
                    br = tr->Transform(LSMVector2(g_input.ff_ret_WH->west() + g_input.ff_ret_WH->cellSizeX() * ((float)g_input.ff_ret_WH->nrCols()), g_input.ff_ret_WH->north() + g_input.ff_ret_WH->cellSizeY() * ((float)g_input.ff_ret_WH->nrRows())));
                    delete tr;
                    has_transform = true;
                }
            }
            if(!has_transform)
            {
                tl = LSMVector2(g_input.ff_ret_WH->west(), g_input.ff_ret_WH->north());
                tr_pt = LSMVector2(g_input.ff_ret_WH->west() + g_input.ff_ret_WH->cellSizeX() * ((float)g_input.ff_ret_WH->nrCols()), g_input.ff_ret_WH->north());
                bl = LSMVector2(g_input.ff_ret_WH->west(), g_input.ff_ret_WH->north() + g_input.ff_ret_WH->cellSizeY() * ((float)g_input.ff_ret_WH->nrRows()));
                br = LSMVector2(g_input.ff_ret_WH->west() + g_input.ff_ret_WH->cellSizeX() * ((float)g_input.ff_ret_WH->nrCols()), g_input.ff_ret_WH->north() + g_input.ff_ret_WH->cellSizeY() * ((float)g_input.ff_ret_WH->nrRows()));
            }

            int n_rows = g_input.RAIN->nrRows();
            int n_cols = g_input.RAIN->nrCols();

            #pragma omp parallel for
            for(int r = 0; r < n_rows; r++)
            {
                double v = (double(r) + 0.5) / double(n_rows);
                double left_x = (1.0 - v) * tl.x + v * bl.x;
                double left_y = (1.0 - v) * tl.y + v * bl.y;
                double right_x = (1.0 - v) * tr_pt.x + v * br.x;
                double right_y = (1.0 - v) * tr_pt.y + v * br.y;

                for(int c = 0; c < n_cols; c++)
                {
                    double u = (double(c) + 0.5) / double(n_cols);
                    double lon = (1.0 - u) * left_x + u * right_x;
                    double lat = (1.0 - u) * left_y + u * right_y;

                    float val = low_res_rain->SampleLinear(lon, lat);
                    if(pcr::isMV(val) || !std::isnormal(val))
                    {
                        val = (float)avg;
                    }
                    g_input.RAIN->data[r][c] = std::max(0.0f, val);
                }
            }

            delete low_res_rain;
        }

        //clear all idf data
        SafeDeleteList(idf);
    }
    return FF_PREP_CONTINUE;
}

//-designsnowmelt: design snowmelt from the global snowmelt statistics
inline int FFPrepDesignSnowmelt(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    bool &rain_worker_error = ctx.rain_worker_error;

    if(g_parser.IsArgSet("designsnowmelt"))
    {
        int rpint = g_parser.GetValueI("designsnowmelt",0);
        //the snowmelt data starts at one day
        int durint = std::max(24,g_parser.GetValueI("designsnowmelt",1));
        float durf = durint;

        if(durint < 1 || durint > 240 || rpint < 2 || rpint > 1000 )
        {
            FF::coutE << "Error, return period and duration option for design storm not recognized." <<std::endl;
            FF::coutE << "use -helpfull for an explenation on usage" <<std::endl;
            clear_maps();
            rain_worker_error = true;
            return -1;
        }

        std::vector<GeoMapf *> idf = FFFetchGlobalTiledAlt("RPGEVSNOW",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

        //bands: snowmelt depth (mm) for each return period (g_options_designsnow_rp) and duration (g_options_designsnow_dur),
        //return period major as the design storm data: band index_rp * number of durations + index_dur
        size_t n_rp = g_options_designsnow_rp.size();
        size_t n_dur = g_options_designsnow_dur.size();
        if(idf.size() < n_rp * n_dur || AnyNullPtr(idf))
        {
            SafeDeleteList(idf);
            FF::coutE << "Error while downloading design snowmelt data" <<std::endl;
            clear_maps();
            rain_worker_error = true;
            return -1;
        }

        //depth for the requested return period, for each duration of the data
        std::vector<double> rp_x;
        for(size_t k = 0; k < n_rp; k++)
        {
            rp_x.push_back(std::stod(g_options_designsnow_rp[k]));
        }
        std::vector<double> dur_x;
        std::vector<double> depth_rp;
        for(size_t d = 0; d < n_dur; d++)
        {
            std::vector<double> depths;
            for(size_t k = 0; k < n_rp; k++)
            {
                depths.push_back(GetGlobalWGSTiledMapAverage(idf[k * n_dur + d],g_input.ff_ret_WH));
            }
            spline srf(rp_x,depths);
            dur_x.push_back(std::stod(g_options_designsnow_dur[d]));
            depth_rp.push_back(std::max(0.0,srf(rpint)));
            FF::coutI << "Design snowmelt depth for " << dur_x[d] << " hours: " << depth_rp[d] << std::endl;
        }

        //depth for the requested duration, interpolated between the durations of the data
        double dur_c = std::max(dur_x.front(),std::min(dur_x.back(),(double)durint));
        spline sdur(dur_x,depth_rp);
        double depth = std::max(0.0,sdur(dur_c));

        //mean intensity (mm/h)
        double avg = depth / durf;

        //also alter the shape of the curve: intensity over the first day relative to the mean intensity of the event
        double target_sd = depth_rp[0] / dur_x[0];
        double old_shape_storm = g_input.shape;
        g_input.shape = 1.0 * std::max(1.0,std::min(5.0,target_sd/std::max(1e-12,avg)));

        FF::coutI << "Obtained design snowmelt: " << avg << std::endl;
        FF::coutI << "Shape: " << g_input.shape << std::endl;

        //with a design storm (rain on snow): the snowmelt rate is added to the rain of the storm, which keeps its
        //duration and shape; alone: the snowmelt event sets them
        if(g_parser.IsArgSet("designstorm"))
        {
            g_input.shape = old_shape_storm;
        }else
        {
            g_input.duration = durf;
        }

        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                g_input.RAIN->data[r][c] += avg;
            }
        }

        //clear all idf data
        SafeDeleteList(idf);
    }
    return FF_PREP_CONTINUE;
}

//-designstormscale: areal reduction of the design storm for the size of the area
inline int FFPrepDesignStormScale(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    bool &rain_worker_error = ctx.rain_worker_error;

    if(g_parser.IsArgSet("designstormscale") && !g_parser.IsArgSet("noarf"))
    {
        double lengthscale = g_parser.GetValueD("designstormscale",0)/11.0; //to pixels in grid we used
        std::string dur = g_parser.GetValue("designstormscale",1);
        //the scaling data for the duration of the design storm (it may be the critical duration, see -critdur)
        if(g_parser.IsArgSet("critdur") && g_parser.IsArgSet("designstorm"))
        {
            dur = g_input.duration <= 24.0? "1" : (g_input.duration <= 72.0? "3" : (g_input.duration <= 168.0? "7" : "14"));
        }
        int index_scaledur = IndexOf(dur,g_options_designstormscale_dur);
        if(lengthscale < 0 || index_scaledur == -1)
        {
            FF::coutE << "Error, return period and duration option for design storm scale not recognized." <<std::endl;
            FF::coutE << "use -helpfull for an explenation on usage" <<std::endl;

            clear_maps();
            rain_worker_error = true;
            return -1;
        }
        std::vector<GeoMapf *> isf = FFFetchGlobalTiled("RPSPATIALSCALE",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
        if(!(isf.size() == 16))
        {
            FF::coutE << "fatal download error for climate spatial scaling data, closing" << std::endl;
            rain_worker_error = true;
            return -1;
        }
        if(AnyNullPtr(isf))
        {
            SafeDeleteList(isf);
            FF::coutE << "fatal download error for climate spatial scaling data, closing" << std::endl;
            rain_worker_error = true;
            return -1;
        }

        //areal reduction from the IMERG analysis (durations of 1, 3, 7 and 14 days), interpolated between the durations,
        //confined to the empirical curve (FFArealReductionEmpirical) +- 0.1, and below one day extrapolated with the
        //duration dependence of the empirical curve, anchored at the one-day value of the data
        double scale_ratio[4];
        size_t n_sc = g_options_designstormscale_scale.size();
        for(size_t k = 0; k < 4; k++)
        {
            double r3 = std::max(0.00001,std::min(5.0,GetGlobalWGSTiledMapAverage(isf[k * n_sc + 0],g_input.ff_ret_WH)));
            double r9 = std::max(0.00001,std::min(5.0,GetGlobalWGSTiledMapAverage(isf[k * n_sc + 1],g_input.ff_ret_WH)));
            double r27 = std::max(0.00001,std::min(5.0,GetGlobalWGSTiledMapAverage(isf[k * n_sc + 2],g_input.ff_ret_WH)));
            double r81 = std::max(0.00001,std::min(5.0,GetGlobalWGSTiledMapAverage(isf[k * n_sc + 3],g_input.ff_ret_WH)));
            spline sk({1.0,3.0,9.0,27.0,81.0},{1.0,r3,r9,r27,r81});
            scale_ratio[k] = std::max(0.05,std::min(1.0,sk(lengthscale)));
        }
        (void)index_scaledur;
        double dur_h = g_input.duration > 0.0 ? (double)g_input.duration : 24.0 * std::stod(dur);
        double dur_d = dur_h / 24.0;
        const double class_d[4] = {1.0,3.0,7.0,14.0};
        double ratio_data;
        if(dur_d <= class_d[0])
        {
            ratio_data = scale_ratio[0];
        }else if(dur_d >= class_d[3])
        {
            ratio_data = scale_ratio[3];
        }else
        {
            int k = 0;
            while(k < 2 && dur_d > class_d[k + 1]) k++;
            double w = std::log(dur_d / class_d[k]) / std::log(class_d[k + 1] / class_d[k]);
            ratio_data = scale_ratio[k] * (1.0 - w) + scale_ratio[k + 1] * w;
        }
        //(the area of the empirical curve: the catchment, about 60% of the domain; the length scale is the domain / 2.5)
        double A_km2 = 0.6 * std::pow(2.5 * g_parser.GetValueD("designstormscale",0),2.0);
        double emp = FFArealReductionEmpirical(A_km2,dur_h);
        double avg_ratio = ratio_data;
        if(dur_h < 24.0)
        {
            double emp24 = FFArealReductionEmpirical(A_km2,24.0);
            avg_ratio = (1.0 - emp24) > 1e-4 ? 1.0 - (1.0 - ratio_data) * (1.0 - emp) / (1.0 - emp24) : emp;
        }
        avg_ratio = std::max(emp - 0.1,std::min(emp + 0.1,avg_ratio));
        avg_ratio = std::max(0.2,std::min(1.0,avg_ratio));
        FF::coutI << "Areal reduction: data " << ratio_data << " (duration " << dur_h << " h), empirical " << emp << " (area " << A_km2 << " km2)" << std::endl;
        FF::coutI << "ratio due to spatial scale of design storm: " << avg_ratio << std::endl;
        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                g_input.RAIN->data[r][c] *= avg_ratio;
            }
        }

        //also alter the shape of the rainfall curve based on the size of the event
        g_input.shape *= std::max(0.2,1.0/std::max(0.2,std::sqrt(avg_ratio)));

        SafeDeleteList(isf);
    }
    return FF_PREP_CONTINUE;
}

//-climate: climate change factor on the rainfall
inline int FFPrepClimateChange(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    bool &rain_worker_error = ctx.rain_worker_error;

    if(g_parser.IsArgSet("climate"))
    {
        //validate input
        if(!g_parser.ValidateS("climate",0,g_options_climate_scenario))
        {
            FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }
        if(!g_parser.ValidateIR("climate",1,2020,2100))
        {
            FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }
        if(!g_parser.ValidateS("climate",2,g_options_climate_quantile))
        {
            FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }
        /*if(!g_parser.ValidateS("climate",3,g_options_climate_rp))
        {
            FF::cout << "invalid options for climate change, see -help for valid options" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }*/
        if(!g_parser.ValidateS("climate",4,g_options_climate_duration))
        {
            FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }

        std::string scenario = g_parser.GetValue("climate",0);
        int year = g_parser.GetValueI("climate",1);
        std::string quantile = g_parser.GetValue("climate",2);
        std::string rp = g_parser.GetValue("climate",3);
        std::string duration = g_parser.GetValue("climate",4);

        int index_of_scenario = IndexOf(scenario,g_options_climate_scenario);
        int index_of_duration = IndexOf(duration,g_options_climate_duration);
        int index_of_rp = BestIndexOfInt(std::stoi(rp),g_options_climate_rp);

        if(index_of_scenario < 0 || index_of_duration < 0 || index_of_rp < 0)
        {
            FF::coutE << "invalid options for climate change, see -help for valid options, fatal error" << std::endl;
            clear_maps();
            rain_worker_error = true;
            return 1;
        }

        std::vector<GeoMapf *> climdata;
        //std::vector<GeoMapf *> clim_q50 = FFFetchGlobalTiled("CMIP_q50",20,g_input.ff_ret_WH,g_input.ff_input_token);
        //std::vector<GeoMapf *> clim_q85 = FFFetchGlobalTiled("CMIP_q85",20,g_input.ff_ret_WH,g_input.ff_input_token);
        //std::vector<GeoMapf *> clim_q15 = FFFetchGlobalTiled("CMIP_q15",20,g_input.ff_ret_WH,g_input.ff_input_token);

        if(quantile == "15")
        {
            climdata = FFFetchGlobalTiled("CMIP_q15",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
        }else if (quantile == "50")
        {
            climdata = FFFetchGlobalTiled("CMIP_median",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
        }else if(quantile == "85")
        {
            climdata = FFFetchGlobalTiled("CMIP_q85",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);
        }

        int index_2030 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 0;
        int index_2050 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 1;
        int index_2080 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 2;

        if(climdata.size() == 0)
        {
            FF_ERROR("Could not import climate scenario data, closing");
            rain_worker_error = true;
            return -1;
        }
        std::vector<double> x = {2030.0,2050.0,2080.0};
        std::vector<double> y = {GetGlobalWGSTiledMapAverage(climdata[index_2030],g_input.ff_ret_WH),
                                GetGlobalWGSTiledMapAverage(climdata[index_2050],g_input.ff_ret_WH),
                                GetGlobalWGSTiledMapAverage(climdata[index_2080],g_input.ff_ret_WH)};
        spline s(x,y);

        //get the right factor for our particular model, spline interpolation of stored climate change points
        g_input.clim_rain_mult = s((double)year);

        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                g_input.RAIN->data[r][c] *= g_input.clim_rain_mult;
            }
        }


        FF::coutI << "climate change factor: " << g_input.clim_rain_mult << std::endl;
        //delete other data
        for(int i = 0; i < climdata.size(); i++)
        {
            delete climdata[i];
        }

    }
    return FF_PREP_CONTINUE;
}

//-rainregion: fixed rainfall within a region (pseudo-mercator coordinates)
inline int FFPrepRainRegion(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("rainregion"))
    {
        //define the domain in row and column
        //but original coordinates are in pseudo mercator

        float ulx_org = g_parser.GetValueD("rainregion",0);
        float uly_org = g_parser.GetValueD("rainregion",1);
        float brx_org = g_parser.GetValueD("rainregion",2);
        float bry_org = g_parser.GetValueD("rainregion",3);

        float valrainhere = g_parser.GetValueD("rainregion",4);
        GeoProjection p = GeoProjection::FromString(FFPrepGetDEM(ctx)->projectionstring());
        GeoProjection pto = GeoProjection::GetFromEPSG(3857);//to pseudo mercator

        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(pto,p);

        BoundingBox bbn = tr->Transform(BoundingBox(ulx_org, brx_org, uly_org, bry_org));

        ulx_org = bbn.GetMinX();
        uly_org = bbn.GetMaxY();
        brx_org = bbn.GetMaxX();
        bry_org = bbn.GetMinY();

        int r_min = std::max(0, std::min(g_input.RAIN->nrRows()-1,(int)((uly_org - FFPrepGetDEM(ctx)->north())/(FFPrepGetDEM(ctx)->cellSizeY()))));
        int r_max = std::max(0, std::min(g_input.RAIN->nrRows()-1,(int)((bry_org - FFPrepGetDEM(ctx)->north())/(FFPrepGetDEM(ctx)->cellSizeY()))));
        int c_min = std::max(0, std::min(g_input.RAIN->nrCols()-1,(int)((ulx_org - FFPrepGetDEM(ctx)->west())/(FFPrepGetDEM(ctx)->cellSizeX()))));
        int c_max = std::max(0, std::min(g_input.RAIN->nrCols()-1,(int)((brx_org - FFPrepGetDEM(ctx)->west())/(FFPrepGetDEM(ctx)->cellSizeX()))));

        FF::cout << " pixel range for rain region: r: " + std::to_string(r_min) + " - " + std::to_string(r_max) << " c: " + std::to_string( c_min) + " - " + std::to_string(c_max) << std::endl;
        g_input.noqfregion_rmin = r_min;
        g_input.noqfregion_cmin = c_min;
        g_input.noqfregion_rmax = r_max;
        g_input.noqfregion_cmax = c_max;

        if(c_min > c_max)
        {
            int temp = c_max;
            c_max = c_min;
            c_min = temp;
        }
        if(r_min > r_max)
        {
            int temp = r_max;
            r_max = r_min;
            r_min = temp;
        }
        for(int r = r_min; r < r_max;r++)
        {
            for(int c = c_min; c < c_max;c++)
            {
                g_input.RAIN->data[r][c] = valrainhere;

            }
        }
    }
    return FF_PREP_CONTINUE;
}

//-ocean, -d_ocean: ocean boundary level from tide, surge and sea level rise (worker thread)
inline int FFPrepWorkerOcean(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    g_input.do_ocean_boundary = g_parser.IsArgSet("ocean") || g_parser.IsArgSet("d_ocean");

    if(g_parser.IsArgSet("d_ocean"))
    {

        //get the raster data of global
        std::vector<GeoMapf *> coastdata;
        coastdata = FFFetchGlobalTiledAlt("COAST",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

        size_t n_coast = g_parser.IsArgSet("climate")? 18:10;
        if(coastdata.size() < n_coast || AnyNullPtr(coastdata))
        {
            FF::coutE << "Issue while downloading ocean boundary condition data, aborting"<<std::endl;
            Safe_Delete_MapVector(coastdata);
            return -1;
        }else
        {
            size_t climi = g_parser.IsArgSet("climate")? 8:0;
            double tide_1 = GetGlobalWGSTiledMapAverage(coastdata[0],g_input.ff_ret_WH);
            double tide_10 = GetGlobalWGSTiledMapAverage(coastdata[1],g_input.ff_ret_WH);
            double surge_1 = GetGlobalWGSTiledMapAverage(coastdata[2 + climi],g_input.ff_ret_WH);
            double surge_2 = GetGlobalWGSTiledMapAverage(coastdata[3 + climi],g_input.ff_ret_WH);
            double surge_5 = GetGlobalWGSTiledMapAverage(coastdata[4 + climi],g_input.ff_ret_WH);
            double surge_10 = GetGlobalWGSTiledMapAverage(coastdata[5 + climi],g_input.ff_ret_WH);
            double surge_25 = GetGlobalWGSTiledMapAverage(coastdata[6 + climi],g_input.ff_ret_WH);
            double surge_50 = GetGlobalWGSTiledMapAverage(coastdata[7 + climi],g_input.ff_ret_WH);
            double surge_75 = GetGlobalWGSTiledMapAverage(coastdata[8 + climi],g_input.ff_ret_WH);
            double surge_100 = GetGlobalWGSTiledMapAverage(coastdata[9 + climi],g_input.ff_ret_WH);

            std::vector<double> x = {1.0,2.0,5.0,10.0,25.0,50.0,75.0,100.0};
            std::vector<double> y = {surge_1,surge_2,surge_5,surge_10,surge_25,surge_50,surge_75,surge_100};
            spline s(x,y);

            std::vector<double> x2 = {1.0,50.0,100.0};
            std::vector<double> y2 = {tide_1, tide_1 + 0.75 * (tide_10-tide_1), tide_10};
            spline s2(x2,y2);

            //get the right factor for our particular model, spline interpolation of stored climate change points
            //(the surge data go up to 100 years: above that the surge grows linearly with the log of the return
            //period, with the slope between 50 and 100 years, instead of extrapolating the spline; the tide part
            //stays at its 100 year value)
            double rp_ocean = std::max(1.0,(double)g_parser.GetValueD("d_ocean",0));
            double surge_rp = s(std::min(100.0,rp_ocean));
            if(rp_ocean > 100.0)
            {
                double slope = std::max(0.0,(surge_100 - surge_50)/std::log(2.0));
                surge_rp = surge_100 + slope * std::log(rp_ocean/100.0);
            }
            g_input.ocean_boundary_value =  s2(std::min(100.0,rp_ocean)) + surge_rp;

            double slr = 0.0;
            if(g_parser.IsArgSet("climate"))
            {
                std::string clim_scen = g_parser.GetValue("climate",0);
                double clim_year = (double)g_parser.GetValueI("climate",1);
                std::string clim_q = g_parser.GetValue("climate",2);

                slr = InterpolateSeaLevelRise(clim_scen, clim_year, clim_q);
                g_input.ocean_boundary_value += slr;
                g_input.clim_sea_level_rise = (float)slr;

                FF::coutI << "Climate change sea level rise: " << slr << " m (scenario: " << clim_scen << ", year: " << clim_year << ", quantile: " << clim_q << ")" << std::endl;
            }

            FF::coutI << "Downloaded coast boundary condition: " << g_input.ocean_boundary_value << " of which tide is " << tide_1;
            if(g_parser.IsArgSet("climate"))
            {
                FF::coutI << " and sea level rise is " << slr << " m";
            }
            FF::coutI << std::endl;
        }
    }

    if(g_parser.IsArgSet("ocean"))
    {
        //specific setting overwrites the auto download
        g_input.ocean_boundary_value += g_parser.GetValueD("ocean",0);
    }
    return 0;
}

//true when the 5 year design intensity (g_input.ds_5) is needed for storm drains (-d_swd, or urban land use with protection levels) and there is no design storm
inline bool FFPrepNeedsDesignIntensityReference(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    if(g_parser.IsArgSet("designstorm"))
    {
        return false;
    }
    return g_parser.IsArgSet("d_swd") || (g_parser.IsArgSet("d_lu") && (g_parser.IsArgSet("protectionlevels") || g_parser.IsArgSet("d_protectionlevels")));
}

/*
 * @brief
 * The 5 year design rainfall intensity (g_input.ds_5, mm/h) is the reference for the capacity of storm drains (-d_swd,
 * and urban land use with protection levels, see ApplyHydrology). With -designstorm it comes from the design storm. Without
 * a design storm it is taken from the same global rainfall statistics for the event duration (-dur, or the duration of
 * the rainfall input), instead of the fixed default of 10 mm/h.
 */
inline int FFPrepDesignIntensityReference(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(ctx.ds_5_set)
    {
        return FF_PREP_CONTINUE;
    }
    if(!(g_parser.IsArgSet("d_swd") || (g_input.FPL && g_input.isLUDef)))
    {
        return FF_PREP_CONTINUE;
    }

    double dur = g_input.duration;
    if(g_parser.IsArgSet("dur") && g_parser.IsNumber("dur",0))
    {
        dur = g_parser.GetValueD("dur",0);
    }
    int durint = std::max(1,std::min(240,(int)std::round(dur)));
    int index_dur = BestIndexOfInt(durint,g_options_designstorm_dur);
    if(index_dur < 0)
    {
        index_dur = 0;
    }
    int val_dur_closest = std::stoi(g_options_designstorm_dur[index_dur]);

    std::vector<GeoMapf *> idf = FFFetchGlobalTiled("RPGEVNEW",40,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,ctx.customurl);
    size_t index_5 = 1 * g_options_designstorm_dur.size() + index_dur;
    if(idf.size() > index_5 && idf[index_5] != nullptr)
    {
        double target5 = GetGlobalWGSTiledMapAverage(idf[index_5],g_input.ff_ret_WH) / float(val_dur_closest);
        if(std::isfinite(target5) && target5 > 0.0)
        {
            g_input.ds_5 = target5;
            ctx.ds_5_set = true;
        }
    }
    SafeDeleteList(idf);

    if(ctx.ds_5_set)
    {
        FF::coutI << "5 year design intensity for storm drains: " << g_input.ds_5 << " mm/h (duration " << val_dur_closest << " hours)" << std::endl;
    }else
    {
        FF::coutE << "Could not download design storm data for the storm drain capacity, using " << g_input.ds_5 << " mm/h" << std::endl;
    }
    return FF_PREP_CONTINUE;
}

//all rainfall steps, in this order (worker thread)
inline int FFPrepWorkerRain(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    //the global datasets of the later steps are independent, start their downloads now (the steps use them in the same order)
    if(g_parser.IsArgSet("designstorm"))
    {
        FFPrefetchGlobalTiled("RPGEVNEW",40,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
    }
    if(g_parser.IsArgSet("designsnowmelt"))
    {
        FFPrefetchGlobalTiledAlt("RPGEVSNOW",20,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
    }
    if(g_parser.IsArgSet("designstormscale") && !g_parser.IsArgSet("noarf"))
    {
        FFPrefetchGlobalTiled("RPSPATIALSCALE",20,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
    }
    if(g_parser.IsArgSet("climate"))
    {
        std::string quantile = g_parser.GetValue("climate",2);
        if(quantile == "15")
        {
            FFPrefetchGlobalTiled("CMIP_q15",20,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
        }else if (quantile == "50")
        {
            FFPrefetchGlobalTiled("CMIP_median",20,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
        }else if(quantile == "85")
        {
            FFPrefetchGlobalTiled("CMIP_q85",20,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
        }
    }

    int res = FF_PREP_CONTINUE;
    if((res = FFPrepRainInput(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepRainForecast(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepDesignStorm(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepDesignSnowmelt(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepDesignStormScale(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepClimateChange(ctx)) != FF_PREP_CONTINUE) return res;
    if((res = FFPrepRainRegion(ctx)) != FF_PREP_CONTINUE) return res;
    return 0;
}

#endif // FFPREPRAIN_H
