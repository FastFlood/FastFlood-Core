#ifndef FASTMODELFORECAST_H
#define FASTMODELFORECAST_H

/*
 * ECMWF forecasts as boundary conditions of the models (FastWind, the fire spread, FastWildfire):
 *  - the runs that FastDataProcessing uploads to the R2 bucket fastflood-ecmwf-forecast, read through the cogdata
 *    worker with the data token (cogdata path forecast/...):
 *      wind/YYYY_MM_DD/{1|2}/ecmwf_wind_10u_cog.tif, ecmwf_wind_10v_cog.tif   10 m wind east and north (m/s)
 *      temp/YYYY_MM_DD/{1|2}/ecmwf_temp_2m_cog.tif                            2 m temperature (deg C)
 *        (EPSG:4326, 0.25 degrees, 13 bands: every 6 hours from 0 to 72 h; run 1 is 00 UTC, run 2 is 12 UTC)
 *      ensq/YYYY_MM_DD/{1|2}/ecmwf_ensq_cog.tif   the 10, 50 and 90 % quantiles of the 50 member ensemble of the
 *        accumulated rain (m) for 63 steps up to 240 h (bands 3i+1..3i+3); also on ensq-cogtif.fastflood.org
 *  - any hour of the run: wind and temperature linear between the 6 hour steps, rain from the median accumulation:
 *    rain (mm/h over the step that holds the hour), rain_acc (mm since the start of the run), rain_24h (mm in the 24
 *    hours before the hour, for the moisture of fuels)
 *  - the latest run that is there, searched back from now
 * Every field is warped to the grid of a reference map (bilinear). The reading of a band of a region is a function, so
 * tests and other sources (local files) can stand in for the network.
 */

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <ctime>

template<typename T> class GeoMap;
using GeoMapf = GeoMap<float>;

namespace FFForecast
{

struct Run
{
    int year = 0, month = 0, day = 0;
    int run = 1;                         // 1: 00 UTC, 2: 12 UTC
    int Hour() const { return run == 2? 12 : 0; }
    std::string Day() const;             // YYYY_MM_DD (the folder)
    std::string Label() const;           // 2026-11-23 00 UTC
    std::time_t BaseUtc() const;         // the time of the run (UTC)
    bool Valid() const { return year > 1900 && month >= 1 && month <= 12 && day >= 1 && day <= 31; }
};

// 2026_11_23/1, 2026-11-23/2, 2026-11-23T12, 2026-11-23 00, 20261123/12; false: not a run
bool ParseRun(const std::string & text, Run & run);
// the runs from a time back (the newest first): the 12 and 00 UTC runs of that day and the days before
std::vector<Run> RunsBefore(std::time_t t, int count = 8);

// the variables: u10, v10 (m/s, east and north), t2m (deg C), rain (mm/h), rain_acc (mm), rain_24h (mm); speed and
// direction (m/s, degrees the wind comes from) are made of u10 and v10
const std::vector<std::string> & Variables();
bool IsVariable(const std::string & var);
std::string Unit(const std::string & var);

// the path of the file of a variable of a run, behind the cogdata worker
std::string RelPath(const Run & run, const std::string & var);
// the hours of the bands of a variable (from the start of the run)
const std::vector<double> & BandHours(const std::string & var);
// the band (1 based) of step i of a variable (the median for the rain)
int Band(const std::string & var, size_t step);

// reads a band of a region (lon/lat box) of a file; the url is the cogdata path or a full url
using RegionReader = std::function<std::shared_ptr<GeoMapf>(const std::string & path, int band, double min_lng, double min_lat, double max_lng, double max_lat, std::string & err)>;
// the reader of cloud optimized geotiffs over the cogdata worker (with the token), with the public copy of the rain
RegionReader CogReader(const std::string & token, const std::string & customurl = "");
// the reader of a local copy of the bucket (a folder with wind/, temp/ and ensq/ as on R2), for work without a
// connection and for tests
RegionReader FolderReader(const std::string & folder);

// a variable at an hour of a run on the grid of ref (bilinear); nullptr with err
std::shared_ptr<GeoMapf> Field(GeoMapf * ref, const Run & run, const std::string & var, double hour, const RegionReader & reader, std::string & err);
// the newest run (from now back) that has the wind; false with err
bool LatestRun(const RegionReader & reader, Run & run, std::string & err, std::time_t now = 0, double lng = 5.0, double lat = 52.0);
// the run of a text: a run, or latest (or empty)
bool ResolveRun(const std::string & text, const RegionReader & reader, Run & run, std::string & err, double lng = 5.0, double lat = 52.0);

// hours from a text: 12, 0-72:6 (from, to, step), 0,6,24
std::vector<double> ParseHours(const std::string & text);

}

#endif
