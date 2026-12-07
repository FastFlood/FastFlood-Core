#ifndef FHCLIMATE_H
#define FHCLIMATE_H

/*
 * Climate and extreme value statistics at a location, as in the climate panels of the FastHazard website:
 *  - wind: GEV of the yearly maxima, omnidirectional and for 12 directions (era5l_wind), and the CMIP6 change of the
 *    extremes (4 scenarios, 3 periods, 15/50/85% quantiles),
 *  - heat: GEV of the yearly maximum temperature (era5l_temp) and the CMIP6 change of the mean temperature,
 *  - hail: GEV of the hail size (era5l_hail) and the CMIP6 change of size and occurrence (4 horizons),
 *  - discharge: return levels of the river discharge with uncertainty (GloFAS, 15/50/85%),
 *  - rainfall: IDF curves (9 return periods, 9 durations) from the global GEV of the rainfall,
 *  - climate: the monthly climate of WorldClim 2.1 (temperature, rainfall, radiation, vapour pressure, wind), the
 *    potential evaporation (Thornthwaite) and the aridity (rainfall over potential evaporation, UNEP classes).
 * The cloud optimized geotiffs are read at the point only (GDAL reads the small part that holds the point).
 */

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <ctime>
#include "fhdatasources.h"
#include "fhchartdata.h"
#include "../util/session.h"
#include "../web/glbdownload.h"

//the charts of the panels (fhchartdata.h: lines, bars, bands, a second axis, tables and csv)
using FHClimateSeries = FHChartSeries;
using FHClimateChart = FHChart;

struct FHClimateResult
{
    std::string hazard;
    double lon = 0.0, lat = 0.0;
    std::string error;
    std::vector<std::pair<std::string,std::string>> facts;
    std::vector<FHClimateChart> charts;
};

// a file of the FastHazard climate data (read with the token of the account)
inline std::string FHClimateUrl(const std::string & path)
{
    return "cogdata:" + path;
}

// the values of all bands of a file at a point (empty when outside or not readable)
inline std::vector<double> FHClimateBands(const std::string & vsipath, double lon, double lat)
{
    FHDataSource d;
    d.id = "climate";
    d.title = vsipath;
    d.kind = "cog";
    d.source = vsipath;
    std::vector<double> v;
    std::vector<std::string> l;
    std::string err;
    FHDataSourceValues(d,lon,lat,v,l,err);
    return v;
}

inline double FHClimateBand(const std::vector<double> & v, size_t i)
{
    return i < v.size()? v[i] : std::nan("");
}

inline const std::vector<double> & FHReturnPeriods()
{
    static std::vector<double> rp = {2,5,10,20,50,100,200,500,1000};
    return rp;
}

// GEV return level, wind convention (Hosking, shape k)
inline double FHGevHosking(double xi, double alpha, double k, double T)
{
    double y = -std::log(1.0 - 1.0/std::max(1.0001,T));
    return std::fabs(k) < 1e-5? xi - alpha * std::log(y) : xi + (alpha/k) * (1.0 - std::pow(y,k));
}

// GEV return level, usual convention (shape xi)
inline double FHGev(double mu, double sigma, double xi, double T)
{
    double y = -std::log(1.0 - 1.0/std::max(1.0001,T));
    return std::fabs(xi) < 1e-6? mu - sigma * std::log(y) : mu + (sigma/xi) * (std::pow(y,-xi) - 1.0);
}

// the CMIP6 projections of a band file with blocks of (scenario: q15, q50, q85) per period
inline FHClimateChart FHClimateProjection(const std::vector<double> & bands, const std::string & title, const std::string & ylabel,
                                          const std::vector<double> & years, double baseline, double scale, double offset)
{
    static const char * scen[] = {"SSP1-2.6","SSP2-4.5","SSP3-7.0","SSP5-8.5"};
    FHClimateChart c;
    c.title = title;
    c.xlabel = "Year";
    c.ylabel = ylabel;
    for(int si = 0; si < 4; si++)
    {
        FHClimateSeries s;
        s.name = scen[si];
        s.x.push_back(2020.0);
        s.y.push_back(baseline);
        s.lo.push_back(baseline);
        s.hi.push_back(baseline);
        for(size_t pi = 0; pi < years.size(); pi++)
        {
            size_t b = pi * 12 + si * 3;
            double q15 = FHClimateBand(bands,b), q50 = FHClimateBand(bands,b + 1), q85 = FHClimateBand(bands,b + 2);
            if(!std::isfinite(q50))
            {
                continue;
            }
            s.x.push_back(years[pi]);
            s.y.push_back(q50 * scale + offset);
            s.lo.push_back((std::isfinite(q15)? q15 : q50) * scale + offset);
            s.hi.push_back((std::isfinite(q85)? q85 : q50) * scale + offset);
        }
        c.series.push_back(s);
    }
    return c;
}

inline FHClimateResult FHClimateAt(const std::string & hazard, double lon, double lat)
{
    FHClimateResult r;
    r.hazard = hazard;
    r.lon = lon;
    r.lat = lat;
    const std::vector<double> & rps = FHReturnPeriods();
    char buf[128];
    try
    {
    if(hazard == "wind")
    {
        static const char * sectors[] = {"000_030","030_060","060_090","090_120","120_150","150_180","180_210","210_240","240_270","270_300","300_330","330_360"};
        static const char * labels[] = {"NNE","NE","ENE","ESE","SE","SSE","SSW","SW","WSW","WNW","NW","NNW"};
        auto par = [&](const std::string & mode, const std::string & p){ return FHClimateBand(FHClimateBands(FHClimateUrl("era5l_wind/corr_" + mode + "_gev_" + p + ".tif"),lon,lat),0); };
        double xi = par("omnidirectional","xi"), al = par("omnidirectional","alpha"), k = par("omnidirectional","k");
        if(!std::isfinite(xi))
        {
            r.error = "No wind statistics here (or no access: sign in with your account)";
            return r;
        }
        FHClimateChart c;
        c.title = "Extreme wind speed (all directions)";
        c.xlabel = "Return period (years)";
        c.ylabel = "Wind speed (m/s)";
        c.logx = true;
        FHClimateSeries s;
        s.name = "GEV";
        for(double T : rps)
        {
            s.x.push_back(T);
            s.y.push_back(FHGevHosking(xi,al,k,T));
        }
        c.series.push_back(s);
        r.charts.push_back(c);
        std::snprintf(buf,sizeof(buf),"%.1f m/s (%.0f km/h)",FHGevHosking(xi,al,k,50),FHGevHosking(xi,al,k,50) * 3.6);
        r.facts.push_back({"50-year wind speed",buf});
        //the 12 directions
        FHClimateChart rose;
        rose.title = "50-year wind speed by direction";
        rose.ylabel = "Wind speed (m/s)";
        rose.bars = true;
        FHClimateSeries rs;
        rs.name = "50 years";
        for(int i = 0; i < 12; i++)
        {
            std::string m = std::string("dir_") + sectors[i];
            double sx = par(m,"xi"), sa = par(m,"alpha"), sk = par(m,"k");
            rs.x.push_back(i);
            rs.y.push_back(std::isfinite(sx)? FHGevHosking(sx,sa,sk,50) : 0.0);
            rose.ticks.push_back(labels[i]);
        }
        rose.series.push_back(rs);
        r.charts.push_back(rose);
        std::vector<double> cc = FHClimateBands(FHClimateUrl("cmip6/wind_proc/ratio_sfcWind_extremes_36b_cog.tif"),lon,lat);
        if(!cc.empty())
        {
            r.charts.push_back(FHClimateProjection(cc,"Climate change of the extreme wind (CMIP6)","Ratio to now",{2050,2070,2090},1.0,1.0,0.0));
        }
    }else if(hazard == "heat")
    {
        double mu = FHClimateBand(FHClimateBands(FHClimateUrl("era5l_temp/gev_param_location_mu.tif"),lon,lat),0);
        double sg = FHClimateBand(FHClimateBands(FHClimateUrl("era5l_temp/gev_param_scale_sigma.tif"),lon,lat),0);
        double xi = FHClimateBand(FHClimateBands(FHClimateUrl("era5l_temp/gev_param_shape_xi.tif"),lon,lat),0);
        if(!std::isfinite(mu))
        {
            r.error = "No temperature statistics here (or no access: sign in with your account)";
            return r;
        }
        double off = mu > 150.0? -273.15 : 0.0;
        FHClimateChart c;
        c.title = "Extreme maximum temperature";
        c.xlabel = "Return period (years)";
        c.ylabel = "Temperature (C)";
        c.logx = true;
        FHClimateSeries s;
        s.name = "GEV";
        for(double T : rps)
        {
            s.x.push_back(T);
            s.y.push_back(FHGev(mu,sg,xi,T) + off);
        }
        c.series.push_back(s);
        r.charts.push_back(c);
        std::snprintf(buf,sizeof(buf),"%.1f C",FHGev(mu,sg,xi,50) + off);
        r.facts.push_back({"50-year maximum temperature",buf});
        std::vector<double> cc = FHClimateBands(FHClimateUrl("era5l_temp/delta_t_mean_36b_cog_005deg.tif"),lon,lat);
        if(!cc.empty())
        {
            r.charts.push_back(FHClimateProjection(cc,"Climate change of the temperature (CMIP6)","Change (C)",{2050,2070,2090},0.0,1.0,0.0));
        }
    }else if(hazard == "hail")
    {
        std::vector<double> p = FHClimateBands(FHClimateUrl("era5l_hail/pointstats/hail_size_gev_parameters.tif"),lon,lat);
        if(p.size() < 3 || !std::isfinite(p[0]))
        {
            p = FHClimateBands(FHClimateUrl("era5l_hail/hail_size_gev_parameters.tif"),lon,lat);
        }
        if(p.size() < 3 || !std::isfinite(p[0]))
        {
            r.error = "No hail statistics here (or no access: sign in with your account)";
            return r;
        }
        FHClimateChart c;
        c.title = "Hail size";
        c.xlabel = "Return period (years)";
        c.ylabel = "Hail diameter (cm)";
        c.logx = true;
        FHClimateSeries s;
        s.name = "GEV";
        for(double T : rps)
        {
            s.x.push_back(T);
            s.y.push_back(std::max(0.0,std::min(25.0,FHGev(p[0],p[1],p[2],T))));
        }
        c.series.push_back(s);
        r.charts.push_back(c);
        std::snprintf(buf,sizeof(buf),"%.1f cm",std::max(0.0,std::min(25.0,FHGev(p[0],p[1],p[2],50))));
        r.facts.push_back({"50-year hail size",buf});
        std::vector<double> aep = FHClimateBands(FHClimateUrl("era5l_hail/pointstats/hail_annual_exceedance_probability.tif"),lon,lat);
        if(!aep.empty() && std::isfinite(aep[0]))
        {
            std::snprintf(buf,sizeof(buf),"%.1f %%",aep[0] * 100.0);
            r.facts.push_back({"Chance of hail in a year",buf});
        }
        std::vector<double> cs = FHClimateBands(FHClimateUrl("era5l_hail/pointstats/hail_climate_relchange_size_48b.tif"),lon,lat);
        if(!cs.empty())
        {
            r.charts.push_back(FHClimateProjection(cs,"Climate change of the hail size (CMIP6)","Change (%)",{2040,2060,2080,2100},0.0,100.0,0.0));
        }
        std::vector<double> co = FHClimateBands(FHClimateUrl("era5l_hail/pointstats/hail_climate_relchange_occurrence_48b.tif"),lon,lat);
        if(!co.empty())
        {
            r.charts.push_back(FHClimateProjection(co,"Climate change of the hail occurrence (CMIP6)","Change (%)",{2040,2060,2080,2100},0.0,100.0,0.0));
        }
    }else if(hazard == "discharge")
    {
        std::vector<double> b = FHClimateBands("https://cogtif.fastflood.workers.dev/glofas_rp_v5.tif",lon,lat);
        if(b.size() < 27)
        {
            r.error = "No river discharge statistics here (click on a river)";
            return r;
        }
        static const double drp[] = {1.5,2,5,10,20,50,100,200};
        FHClimateChart c;
        c.title = "River discharge (GloFAS)";
        c.xlabel = "Return period (years)";
        c.ylabel = "Discharge (m3/s)";
        c.logx = true;
        FHClimateSeries s;
        s.name = "Median (15-85%)";
        for(int i = 0; i < 8; i++)
        {
            s.x.push_back(drp[i]);
            s.lo.push_back(b[3 + i]);
            s.y.push_back(b[11 + i]);
            s.hi.push_back(b[19 + i]);
        }
        c.series.push_back(s);
        r.charts.push_back(c);
        std::snprintf(buf,sizeof(buf),"%.0f m3/s (%.0f to %.0f)",b[11 + 6],b[3 + 6],b[19 + 6]);
        r.facts.push_back({"100-year discharge",buf});
    }else if(hazard == "rain")
    {
        //a small grid around the point, the global rainfall statistics warped to it
        float data[9] = {0,0,0,0,0,0,0,0,0};
        float d = 0.01f;
        GeoMapf ref(data,3,3,(float)(lat + 1.5 * d),(float)(lon - 1.5 * d),d,-d,GeoProjection::GetFromEPSG(4326).GetWKT());
        std::vector<GeoMapf *> idf = DownloadAndParseGlobalTiled("RPGEVNEW",40,&ref,FHDataToken(),1.0,"");
        if(idf.size() < 81)
        {
            for(GeoMapf * m : idf) delete m;
            r.error = "No rainfall statistics here (or no access: sign in with your account)";
            return r;
        }
        static const double dur[] = {1,3,6,12,24,48,72,120,240};
        std::vector<double> v;
        for(GeoMapf * m : idf)
        {
            v.push_back(m->data[1][1]);
            delete m;
        }
        FHClimateChart c;
        c.title = "Rainfall intensity (IDF curves)";
        c.xlabel = "Duration (hours)";
        c.ylabel = "Intensity (mm/h)";
        c.logx = true;
        for(size_t i = 0; i < rps.size(); i++)
        {
            FHClimateSeries s;
            std::snprintf(buf,sizeof(buf),"%.0f years",rps[i]);
            s.name = buf;
            for(int j = 0; j < 9; j++)
            {
                s.x.push_back(dur[j]);
                s.y.push_back(v[i * 9 + j]/dur[j]);
            }
            c.series.push_back(s);
        }
        r.charts.push_back(c);
        std::snprintf(buf,sizeof(buf),"%.0f mm",v[5 * 9 + 4]);
        r.facts.push_back({"100-year rainfall in 24 hours",buf});
    }else if(hazard == "forecast")
    {
        //the ECMWF ensemble forecast of the rainfall (as the website): a file per run, 63 steps up to 10 days, for every
        //step the 10, 50 and 90% quantiles of the accumulated rainfall (m); the latest run that can be read
        static const int steps[] = {0,3,6,9,12,15,18,21,24,27,30,33,36,39,42,45,48,51,54,57,60,63,66,69,72,75,78,81,84,87,90,93,96,99,
                                    102,105,108,111,114,117,120,123,126,129,132,135,138,141,144,150,156,162,168,174,180,192,204,210,216,222,228,234,240};
        std::time_t now = std::time(nullptr);
        std::vector<double> v;
        std::string run_text;
        static const int back[] = {0,1,1,2,2,3};
        static const char * runs[] = {"01","02","01","02","01","02"};
        for(int k = 0; k < 6 && v.size() < 189; k++)
        {
            //(the run of today from the afternoon, else the runs of the days before, as the website)
            std::time_t day = now - (std::time_t)(back[k] * 86400);
            std::tm tm_buf{};
#ifdef _WIN32
            gmtime_s(&tm_buf,&day);
#else
            gmtime_r(&day,&tm_buf);
#endif
            const char * run = runs[k];
            char url[160];
            std::snprintf(url,sizeof(url),"https://ensq-cogtif.fastflood.org/%02d_%02d_%04d_%s.tif",tm_buf.tm_mday,tm_buf.tm_mon + 1,tm_buf.tm_year + 1900,run);
            v = FHClimateBands(url,lon,lat);
            std::snprintf(buf,sizeof(buf),"%04d-%02d-%02d, run %s",tm_buf.tm_year + 1900,tm_buf.tm_mon + 1,tm_buf.tm_mday,run);
            run_text = buf;
        }
        if(v.size() < 189)
        {
            r.error = "No rainfall forecast could be read (check the connection)";
            return r;
        }
        std::vector<double> t, q10, q50, q90;
        for(int i = 0; i < 63; i++)
        {
            double a = v[(size_t)(i * 3)] * 1000.0, b = v[(size_t)(i * 3 + 1)] * 1000.0, cc = v[(size_t)(i * 3 + 2)] * 1000.0;
            if(!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(cc)) continue;
            double s3[3] = {a,b,cc};
            std::sort(s3,s3 + 3);
            t.push_back(steps[i]);
            q10.push_back(std::max(0.0,s3[0]));
            q50.push_back(std::max(0.0,s3[1]));
            q90.push_back(std::max(0.0,s3[2]));
        }
        if(t.size() < 2)
        {
            r.error = "The rainfall forecast has no values here";
            return r;
        }
        //intensity: the rainfall of every step over its length
        std::vector<double> ti, i10, i50, i90;
        double wettest = 0.0;
        for(size_t i = 1; i < t.size(); i++)
        {
            double dt = t[i] - t[i - 1];
            if(dt <= 0.0) continue;
            double s3[3] = {std::max(0.0,q10[i] - q10[i - 1])/dt,std::max(0.0,q50[i] - q50[i - 1])/dt,std::max(0.0,q90[i] - q90[i - 1])/dt};
            std::sort(s3,s3 + 3);
            ti.push_back(0.5 * (t[i] + t[i - 1]));
            i10.push_back(s3[0]);
            i50.push_back(s3[1]);
            i90.push_back(s3[2]);
        }
        for(size_t i = 0; i < t.size(); i++)
        {
            //(the most in 24 hours, of the median)
            for(size_t j = i + 1; j < t.size(); j++)
            {
                if(t[j] - t[i] > 24.0 + 1e-6) break;
                if(t[j] - t[i] >= 24.0 - 1e-6) wettest = std::max(wettest,q50[j] - q50[i]);
            }
        }
        FHClimateChart ci;
        ci.title = "Rainfall forecast: intensity";
        ci.xlabel = "Hours from the start of the forecast";
        ci.ylabel = "Rainfall (mm/h)";
        FHClimateSeries si;
        si.name = "Median";
        si.x = ti;
        si.y = i50;
        si.lo = i10;
        si.hi = i90;
        si.kind = FHChartKind::Area;
        ci.series.push_back(si);
        ci.note = "ECMWF ensemble, " + run_text + "; the band: 10 to 90% of the members";
        r.charts.push_back(ci);
        FHClimateChart cc;
        cc.title = "Rainfall forecast: accumulated";
        cc.xlabel = "Hours from the start of the forecast";
        cc.ylabel = "Rainfall (mm)";
        FHClimateSeries sc;
        sc.name = "Median";
        sc.x = t;
        sc.y = q50;
        sc.lo = q10;
        sc.hi = q90;
        cc.series.push_back(sc);
        cc.note = "ECMWF ensemble, " + run_text;
        r.charts.push_back(cc);
        r.facts.push_back({"Forecast",run_text});
        std::snprintf(buf,sizeof(buf),"%.1f mm (%.1f to %.1f)",q50.back(),q10.back(),q90.back());
        r.facts.push_back({"Rainfall in 10 days",buf});
        std::snprintf(buf,sizeof(buf),"%.1f mm",wettest);
        r.facts.push_back({"Wettest 24 hours (median)",buf});
    }else if(hazard == "climate")
    {
        //WorldClim 2.1, 30 seconds, 12 bands (months)
        auto months = [&](const char * var){ return FHClimateBands(FHClimateUrl(std::string("worldclim/wc2.1_30s_") + var + "_12m_cog.tif"),lon,lat); };
        std::vector<double> tavg = months("tavg"), prec = months("prec");
        if(tavg.size() < 12 || prec.size() < 12 || !std::isfinite(tavg[0]) || tavg[0] < -100.0)
        {
            r.error = "No climate data here (the sea, or no access: sign in with your account)";
            return r;
        }
        std::vector<double> srad = months("srad"), vapr = months("vapr"), wind = months("wind");
        static const char * mnames[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
        static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        std::vector<double> mx;
        std::vector<std::string> mt;
        for(int m = 0; m < 12; m++)
        {
            mx.push_back(m + 1);
            mt.push_back(mnames[m]);
        }
        //potential evaporation (Thornthwaite), with the length of the day in the middle of the month
        double I = 0.0;
        for(int m = 0; m < 12; m++)
        {
            if(tavg[m] > 0.0) I += std::pow(tavg[m]/5.0,1.514);
        }
        double a = 6.75e-7 * I * I * I - 7.71e-5 * I * I + 1.792e-2 * I + 0.49239;
        std::vector<double> pet(12,0.0);
        double phi = lat * 3.14159265358979/180.0;
        int doy = 0;
        for(int m = 0; m < 12; m++)
        {
            int J = doy + mdays[m]/2;
            doy += mdays[m];
            double decl = 0.409 * std::sin(2.0 * 3.14159265358979 * J/365.0 - 1.39);
            double x = std::max(-1.0,std::min(1.0,-std::tan(phi) * std::tan(decl)));
            double N = 24.0/3.14159265358979 * std::acos(x);
            if(tavg[m] > 0.0 && I > 0.0)
            {
                pet[m] = 16.0 * std::pow(10.0 * tavg[m]/I,a) * (N/12.0) * (mdays[m]/30.0);
            }
        }
        double tmean = 0.0, ptot = 0.0, pettot = 0.0;
        int wet = 0, warm = 0, cold = 0;
        for(int m = 0; m < 12; m++)
        {
            tmean += tavg[m]/12.0;
            ptot += prec[m];
            pettot += pet[m];
            if(prec[m] > prec[wet]) wet = m;
            if(tavg[m] > tavg[warm]) warm = m;
            if(tavg[m] < tavg[cold]) cold = m;
        }
        //climograph: rainfall as bars, temperature on the right axis
        FHClimateChart cg;
        cg.title = "Climate (monthly normals 1970-2000)";
        cg.xlabel = "Month";
        cg.ylabel = "Rainfall (mm)";
        cg.y2label = "Temperature (C)";
        cg.ticks = mt;
        FHChartSeries & ps = cg.Add("Rainfall",mx,std::vector<double>(prec.begin(),prec.begin() + 12),FHChartKind::Bars);
        ps.unit = "mm";
        ps.color = 0x0284C7FF;
        FHChartSeries & ts = cg.Add("Temperature",mx,std::vector<double>(tavg.begin(),tavg.begin() + 12),FHChartKind::Line);
        ts.y2 = true;
        ts.unit = "C";
        ts.color = 0xEF4444FF;
        cg.note = "WorldClim 2.1 (Fick and Hijmans 2017), 1 km";
        r.charts.push_back(cg);
        //water balance
        FHClimateChart wb;
        wb.title = "Water balance";
        wb.xlabel = "Month";
        wb.ylabel = "mm per month";
        wb.ticks = mt;
        FHChartSeries & pr2 = wb.Add("Rainfall",mx,std::vector<double>(prec.begin(),prec.begin() + 12),FHChartKind::Bars);
        pr2.color = 0x0284C7FF;
        pr2.unit = "mm";
        std::vector<double> surplus(12);
        for(int m = 0; m < 12; m++) surplus[m] = prec[m] - pet[m];
        FHChartSeries & pe = wb.Add("Potential evaporation",mx,pet,FHChartKind::Line);
        pe.color = 0xF59E0BFF;
        pe.unit = "mm";
        FHChartSeries & su = wb.Add("Surplus (rain - evaporation)",mx,surplus,FHChartKind::Line);
        su.color = 0x10B981FF;
        su.unit = "mm";
        wb.lines.push_back({0.0,"",false});
        wb.note = "Potential evaporation after Thornthwaite (temperature and day length)";
        r.charts.push_back(wb);
        //radiation, vapour pressure and wind
        if(srad.size() >= 12 && vapr.size() >= 12 && wind.size() >= 12)
        {
            FHClimateChart en;
            en.title = "Radiation, humidity and wind";
            en.xlabel = "Month";
            en.ylabel = "Radiation (MJ/m2/day)";
            en.y2label = "Vapour pressure (kPa), wind (m/s)";
            en.ticks = mt;
            std::vector<double> mj(12);
            for(int m = 0; m < 12; m++) mj[m] = srad[m]/1000.0;
            FHChartSeries & rs = en.Add("Solar radiation",mx,mj,FHChartKind::Area);
            rs.color = 0xF59E0BFF;
            rs.unit = "MJ/m2/day";
            FHChartSeries & vs = en.Add("Vapour pressure",mx,std::vector<double>(vapr.begin(),vapr.begin() + 12),FHChartKind::Line);
            vs.y2 = true;
            vs.color = 0x8B5CF6FF;
            vs.unit = "kPa";
            FHChartSeries & ws = en.Add("Wind speed",mx,std::vector<double>(wind.begin(),wind.begin() + 12),FHChartKind::Line);
            ws.y2 = true;
            ws.color = 0x64748BFF;
            ws.unit = "m/s";
            r.charts.push_back(en);
        }
        double ai = pettot > 0.0? ptot/pettot : 99.0;
        const char * cls = ai < 0.05? "hyper-arid" : (ai < 0.2? "arid" : (ai < 0.5? "semi-arid" : (ai < 0.65? "dry sub-humid" : "humid")));
        std::snprintf(buf,sizeof(buf),"%.1f C (%s %.1f, %s %.1f)",tmean,mnames[cold],tavg[cold],mnames[warm],tavg[warm]);
        r.facts.push_back({"Mean temperature",buf});
        std::snprintf(buf,sizeof(buf),"%.0f mm (wettest: %s, %.0f mm)",ptot,mnames[wet],prec[wet]);
        r.facts.push_back({"Yearly rainfall",buf});
        std::snprintf(buf,sizeof(buf),"%.0f mm",pettot);
        r.facts.push_back({"Potential evaporation",buf});
        std::snprintf(buf,sizeof(buf),"%.2f, %s",ai,cls);
        r.facts.push_back({"Aridity (rain / evaporation)",buf});
    }else
    {
        r.error = "Unknown: " + hazard;
    }
    }catch(...)
    {
        r.error = "Could not read the statistics (check the connection and the account)";
    }
    return r;
}

#endif // FHCLIMATE_H
