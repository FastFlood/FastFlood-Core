//
// FastWildfire command line: standard fuel models, ECMWF forecast weather and the fire spread
//
#ifndef FWFFORECAST_H
#define FWFFORECAST_H

#include <string>
#include <memory>
#include <cmath>
#include <fstream>
#include <sstream>
#include "../../model/fastmodeldata/fastmodelforecast.h"
#include "../../model/fastmodeldata/fastmodelfuel.h"
#include "../../model/fastwildfire/firespreadrun.h"
#include "../../model/fastwildfire/fastwildfire.h"
#include "fwfmodelinput.h"

// -fuelmethod sb40: the flammability from the Scott and Burgan fuel model of every cell (land cover in its WorldClim
// climate); -fuelmodelout: the codes. Called after the fuel of the land use and before the adaptations.
inline void FWFApplyFuelMethod(ArgParser & parser, FWFInputs & input, const std::string & customurl)
{
    std::string method = parser.IsArgSet("fuelmethod")? parser.GetValue("fuelmethod",0) : "landuse";
    bool want = method == "sb40" || parser.IsArgSet("fuelmodelout") || parser.IsArgSet("spread");
    if(!want || !input.LU) return;
    std::string err;
    if(FFFuel::FetchFuelClimate(input.DEM,input.ff_input_token,customurl,input.FUEL_PRECIP,input.FUEL_TMEAN,input.FUEL_DRY,err))
        FF::coutI << "[FastWildfire] Fuel climate from WorldClim (annual rain, mean temperature, dry summers)." << std::endl;
    else
        FF::coutI << "[FastWildfire] " << err << "; the fuel models take the middle choice of every land cover." << std::endl;
    input.FUELCODES = FFFuel::FuelModelMap(input.LU,input.FUEL_PRECIP,input.FUEL_TMEAN,input.FUEL_DRY);
    if(method == "sb40" && input.FUELCODES && !(parser.IsArgSet("fuel") || parser.IsArgSet("flammability")))
    {
        std::shared_ptr<GeoMapf> f = FFFuel::FlammabilityOfFuelModels(input.FUELCODES,nullptr);
        for(int r = 0; r < f->nrRows(); r++) for(int c = 0; c < f->nrCols(); c++)
        {
            if(pcr::isMV(input.DEM->data[r][c])) { pcr::setMV(f->data[r][c]); continue; }
            if(input.DEM->data[r][c] <= 0.0f) f->data[r][c] = 0.0f;
        }
        input.FUEL = f;
        FF::coutI << "[FastWildfire] Flammability from the Scott and Burgan fuel models (fire line intensity under reference weather)." << std::endl;
    }
}

// the run of -forecast (latest or a run), near the middle of the elevation model
inline bool FWFForecastRun(ArgParser & parser, std::shared_ptr<GeoMapf> dem, const std::string & token, const std::string & customurl, FFForecast::Run & run, FFForecast::RegionReader & reader, std::string & err)
{
    reader = parser.IsArgSet("forecastdir")? FFForecast::FolderReader(parser.GetValue("forecastdir",0)) : FFForecast::CogReader(token,customurl);
    LSMVector2 mid = dem->GetPixelLngLat(dem->nrRows() / 2,dem->nrCols() / 2);
    return FFForecast::ResolveRun(parser.GetValue("forecast",0),reader,run,err,mid.x,mid.y);
}

// -forecast RUN HOUR: the fire weather of that hour instead of the return periods (temperature and the 10 m wind of the
// ECMWF forecast, the sector of its direction)
inline int FWFApplyForecast(ArgParser & parser, FWFInputs & input, const std::string & customurl)
{
    if(!parser.IsArgSet("forecast")) return 0;
    FFForecast::Run run;
    FFForecast::RegionReader reader;
    std::string err;
    if(!FWFForecastRun(parser,input.DEM,input.ff_input_token,customurl,run,reader,err)) { FF::coutE << "[FastWildfire] " << err << std::endl; return -1; }
    double hour = parser.GetValueD("forecast",1);
    input.forecast_run = run;
    input.forecast_reader = reader;
    input.forecast_hour = hour;
    std::shared_ptr<GeoMapf> t = FFForecast::Field(input.DEM.get(),run,"t2m",hour,reader,err);
    std::shared_ptr<GeoMapf> s = t? FFForecast::Field(input.DEM.get(),run,"speed",hour,reader,err) : nullptr;
    std::shared_ptr<GeoMapf> d = s? FFForecast::Field(input.DEM.get(),run,"direction",hour,reader,err) : nullptr;
    if(!d) { FF::coutE << "[FastWildfire] " << err << std::endl; return -1; }
    // km/h, the mean direction of the area as the sector
    double sx = 0, sy = 0;
    for(int r = 0; r < s->nrRows(); r++) for(int c = 0; c < s->nrCols(); c++)
    {
        if(pcr::isMV(s->data[r][c])) continue;
        double a = d->data[r][c] * M_PI / 180.0;
        sx += s->data[r][c] * std::sin(a); sy += s->data[r][c] * std::cos(a);
        s->data[r][c] *= 3.6f;
    }
    double from = std::atan2(sx,sy) * 180.0 / M_PI;
    if(from < 0) from += 360.0;
    int sector = ((int)(std::lround(from / 30.0))) % FastWildfireModel::NUM_SECTORS;
    input.TEMP_EXT = t;
    input.TEMP_COMP = std::shared_ptr<GeoMapf>(t->GetCopy());
    for(int k = 0; k < FastWildfireModel::NUM_SECTORS; k++) { input.WIND_EXT[k] = s; input.WIND_COMP[k] = std::shared_ptr<GeoMapf>(s->GetCopy()); }
    input.single_sector = sector;
    FF::coutI << "[FastWildfire] Forecast weather of the ECMWF run " << run.Label() << " +" << hour << " h: wind from " << (int)(from) << " degrees (sector " << sector + 1 << ")." << std::endl;
    return 0;
}

// -spread HOURS: the spread of the fire from the ignitions (-ignition raster, -ignitionxy x y), with the forecast
// weather (-forecast, frames every -spreadstep minutes from its hour) or the constant weather of -wind, -temp and -rh,
// the wind downscaled by FastWind with -spreadfastwind or given as maps with -spreadwind; the crowns of trees with -crowns (-canopy), embers with -embers
inline int FWFRunSpread(ArgParser & parser, FWFInputs & input)
{
    if(!parser.IsArgSet("spread")) return 0;
    FireSpreadRun::Inputs in;
    in.DEM = input.DEM;
    in.LU = input.LU;
    if(!in.LU) { FF::coutE << "[FastWildfire] The fire spread needs the land cover (-d_lu)." << std::endl; return -1; }
    in.FUEL = parser.IsArgSet("fuel") || parser.IsArgSet("flammability")? input.FUEL : nullptr;
    in.FUELCODES = input.FUELCODES;
    in.duration_min = parser.GetValueD("spread",0) * 60.0;
    in.frame_step_min = parser.IsArgSet("spreadstep")? parser.GetValueD("spreadstep",0) : 60.0;
    in.fastwind = parser.IsArgSet("spreadfastwind");
    // the curing of the herbs: of the model run, else of the drought factor
    if(input.fwf_ret_Curing) { std::shared_ptr<GeoMapf> c(input.fwf_ret_Curing->GetCopy()); for(int r = 0; r < c->nrRows(); r++) for(int k = 0; k < c->nrCols(); k++) if(!pcr::isMV(c->data[r][k])) c->data[r][k] /= 100.0f; in.CURING = c; }
    else in.curing = FastWildfireModel::curingFromDroughtFactor(input.drought_factor) / 100.0;
    if(input.IGNITION) for(int r = 0; r < input.IGNITION->nrRows(); r++) for(int c = 0; c < input.IGNITION->nrCols(); c++) if(!pcr::isMV(input.IGNITION->data[r][c]) && input.IGNITION->data[r][c] > 0) in.ignitions.push_back({r,c});
    if(parser.IsArgSet("ignitionxy"))
    {
        double x = parser.GetValueD("ignitionxy",0), y = parser.GetValueD("ignitionxy",1);
        int r = (int)(std::floor((y - input.DEM->north()) / input.DEM->cellSizeY())), c = (int)(std::floor((x - input.DEM->west()) / input.DEM->cellSizeX()));
        if(r >= 0 && c >= 0 && r < input.DEM->nrRows() && c < input.DEM->nrCols()) in.ignitions.push_back({r,c});
        else FF::coutI << "[FastWildfire] The ignition " << x << " " << y << " is outside the elevation model." << std::endl;
    }
    if(input.forecast_run.Valid())
    {
        in.use_forecast = true;
        in.run = input.forecast_run;
        in.reader = input.forecast_reader;
        in.start_hour = input.forecast_hour;
    }else
    {
        // the constant weather: the median of the extreme temperature and wind of the inputs
        auto mean = [](const std::shared_ptr<GeoMapf> & m, double def) { if(!m) return def; double s = 0; long n = 0; for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) if(!pcr::isMV(m->data[r][c])) { s += m->data[r][c]; n++; } return n? s / n : def; };
        in.temp = mean(input.TEMP_EXT,30.0);
        int k = input.single_sector >= 0? input.single_sector : 9;
        in.wind_speed = mean(input.WIND_EXT[k],30.0) / 3.6;
        in.wind_from_deg = k * 30.0;
    }
    if(parser.IsArgSet("rh")) { double v; if(TryParseNumber(parser.GetValue("rh",0),v)) in.rh = v; }
    if(parser.IsArgSet("spreadweather"))
    {
        std::ifstream f(parser.GetValue("spreadweather",0));
        std::stringstream text;
        text << f.rdbuf();
        std::string e;
        if(!f || !FireSpreadRun::ReadWeather(text.str(),in.table,e)) { FF::coutE << "[FastWildfire] Weather: " << (f? e : "can not read " + parser.GetValue("spreadweather",0)) << std::endl; return -1; }
    }
    // the crowns and the embers
    auto number = [&](const char * name, double def) { return parser.IsArgSet(name)? parser.GetValueD(name,0) : def; };
    in.options.crowns = parser.IsArgSet("crowns");
    in.options.foliar_moisture = number("foliarmoisture",in.options.foliar_moisture);
    in.options.embers = std::max(0.0,number("embers",0.0));
    in.options.runs = std::max(1,(int)(number("emberruns",20)));
    // the maps of an option on the grid of the elevation model
    auto read = [&](const char * name, const std::vector<std::shared_ptr<GeoMapf> *> & maps, const char * method)
    {
        for(size_t k = 0; parser.IsArgSet(name) && k < maps.size(); k++)
        {
            std::unique_ptr<GeoMapf> raw(readRaster(parser.GetValue(name,(int)(k))));
            if(!raw) { FF::coutE << "[FastWildfire] Can not read " << parser.GetValue(name,(int)(k)) << " of -" << name << std::endl; return false; }
            *maps[k] = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(),raw.get(),method));
        }
        return true;
    };
    if(!read("canopy",{&in.CANOPYBASE,&in.CANOPYDENSITY,&in.CANOPYHEIGHT},"nearest")) return -1;
    if(!read("spreadwind",{&in.WINDEAST,&in.WINDNORTH},"bilinear")) return -1;
    if(parser.IsArgSet("spreadwind")) in.wind_map_height = parser.GetValueD("spreadwind",2);
    in.progress = [](double f, const std::string & what) { FF::coutI << "[FireSpread] " << (int)(f * 100) << "% " << what << std::endl; };
    FireSpreadRun::Outputs out;
    std::string err;
    if(!FireSpreadRun::Run(in,out,err)) { FF::coutE << "[FastWildfire] Fire spread: " << err << std::endl; return -1; }
    FF::coutI << "[FastWildfire] Fire spread: " << out.log << std::endl;
    fhalg::Grid hours = out.result.arrival;
    for(float & v : hours.v) if(std::isfinite(v)) v /= 60.0f;
    input.fwf_ret_Arrival = FireSpreadRun::MapOf(hours,input.DEM.get());
    input.fwf_ret_ROS = FireSpreadRun::MapOf(out.result.rate,input.DEM.get());
    input.fwf_ret_Intensity = FireSpreadRun::MapOf(out.result.intensity,input.DEM.get());
    input.fwf_ret_Flame = FireSpreadRun::MapOf(out.result.flame,input.DEM.get());
    if(in.options.crowns) input.fwf_ret_Crown = FireSpreadRun::MapOf(out.result.crown,input.DEM.get());
    if(in.options.embers > 0.0) input.fwf_ret_Share = FireSpreadRun::MapOf(out.result.share,input.DEM.get());
    input.fwf_ret_FuelModels = FireSpreadRun::MapOf(out.result.fuel,input.DEM.get());
    return 0;
}

#endif
