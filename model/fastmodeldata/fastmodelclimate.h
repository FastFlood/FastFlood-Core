#ifndef FASTMODELCLIMATE_H
#define FASTMODELCLIMATE_H

// Shared by the data of the hazard models (fastmodelheat.h, fastmodelwind.h, fastmodelhail.h, fastmodelwildfire.h,
// fastmodeldrought.h): the area of a map in longitude and latitude, the urls of the climate data behind the COG proxy
// of FastFlood, and the reading of the climate options (scenario, quantile, period) of the command lines and tools.

#include <string>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include "../../geospatial/map/map.h"
#include "../../common/globalffdataconstants.h"
#include "../../util/textnumber.h"

// a box in longitude and latitude (degrees)
struct FFLngLatBox
{
    double min_lng = 0.0, max_lng = 0.0, min_lat = 0.0, max_lat = 0.0;
};

// the box of the corners of a map in longitude and latitude; when they are not valid (outside -180..180, -90..90, or
// not a number) a box of half degrees around the center of the map
inline FFLngLatBox MapLngLatBox(GeoMapf & m, double half)
{
    int R = m.nrRows(), C = m.nrCols();
    LSMVector2 p[4] = {m.GetPixelLngLat(0,0),m.GetPixelLngLat(0,C - 1),m.GetPixelLngLat(R - 1,0),m.GetPixelLngLat(R - 1,C - 1)};
    FFLngLatBox b;
    b.min_lng = std::min({p[0].x,p[1].x,p[2].x,p[3].x});
    b.max_lng = std::max({p[0].x,p[1].x,p[2].x,p[3].x});
    b.min_lat = std::min({p[0].y,p[1].y,p[2].y,p[3].y});
    b.max_lat = std::max({p[0].y,p[1].y,p[2].y,p[3].y});
    bool valid = std::isfinite(b.min_lng) && std::isfinite(b.max_lng) && std::isfinite(b.min_lat) && std::isfinite(b.max_lat) &&
                 b.min_lng >= -180.0 && b.max_lng <= 180.0 && b.min_lat >= -90.0 && b.max_lat <= 90.0;
    if(!valid)
    {
        LSMVector2 c = m.GetPixelLngLat(R / 2,C / 2);
        b.min_lng = c.x - half;
        b.max_lng = c.x + half;
        b.min_lat = c.y - half;
        b.max_lat = c.y + half;
    }
    return b;
}

// the url of a file behind a COG proxy: base (or custom when given, made to end so that a path can follow) plus the
// relative path, with the token when there is one
inline std::string FFCogUrl(const std::string & base, const std::string & custom, const std::string & rel_path, const std::string & token)
{
    std::string b = base;
    if(!custom.empty())
    {
        b = custom;
        if(b.back() != '=' && b.back() != '/') b += (b.find('?') != std::string::npos)? "&path=" : "/?path=";
    }
    std::string u = b + rel_path;
    if(!token.empty()) u += (u.find('?') != std::string::npos? "&token=" : "?token=") + token;
    return u;
}

// the index of a climate scenario: 0 SSP1-2.6 (also 1-2.4), 1 SSP2-4.5 (the default), 2 SSP3-7.0 (also 4-6.0),
// 3 SSP5-8.5; clean_name and clean_label: its short name and its description
inline int ParseClimateScenarioIndex(const std::string& scenario_raw, std::string* clean_name = nullptr, std::string* clean_label = nullptr)
{
    std::string s = scenario_raw;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    std::string norm;
    for (char c : s) {
        if (c != '_' && c != '-' && c != '.') norm.push_back(c);
    }

    int idx = 1; // default to SSP2-4.5
    if (norm.find("126") != std::string::npos || norm.find("124") != std::string::npos || norm.find("ssp1") != std::string::npos) {
        idx = 0;
    } else if (norm.find("245") != std::string::npos || norm.find("ssp2") != std::string::npos) {
        idx = 1;
    } else if (norm.find("370") != std::string::npos || norm.find("460") != std::string::npos || norm.find("ssp3") != std::string::npos) {
        idx = 2;
    } else if (norm.find("585") != std::string::npos || norm.find("ssp5") != std::string::npos) {
        idx = 3;
    }

    if (clean_name) {
        switch (idx) {
            case 0: *clean_name = "ssp126"; break;
            case 1: *clean_name = "ssp245"; break;
            case 2: *clean_name = "ssp370"; break;
            case 3: *clean_name = "ssp585"; break;
        }
    }
    if (clean_label) {
        switch (idx) {
            case 0: *clean_label = "SSP1-2.6 (Low Emissions / Paris Agreement)"; break;
            case 1: *clean_label = "SSP2-4.5 (Middle of Road / Baseline Policy)"; break;
            case 2: *clean_label = "SSP3-7.0 (Regional Rivalry / High Emissions)"; break;
            case 3: *clean_label = "SSP5-8.5 (Fossil-Fueled Development)"; break;
        }
    }
    return idx;
}

// the index of a quantile of the climate models: 0 q15, 1 q50 (the default), 2 q85
inline int ParseClimateQuantileIndex(const std::string& quantile_raw, std::string* clean_name = nullptr)
{
    std::string s = quantile_raw;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });

    int qIdx = 1; // default q50 (median)
    if (s.find("15") != std::string::npos) {
        qIdx = 0;
    } else if (s.find("85") != std::string::npos) {
        qIdx = 2;
    } else if (s.find("50") != std::string::npos) {
        qIdx = 1;
    }

    if (clean_name) {
        switch (qIdx) {
            case 0: *clean_name = "q15"; break;
            case 1: *clean_name = "q50"; break;
            case 2: *clean_name = "q85"; break;
        }
    }
    return qIdx;
}

// the year of a period: the middle of 2041-2060, 2061-2080 or 2081-2100, else the first year in it between ymin and
// ymax ("2050", "ssp245_2050"), else fallback
inline double ParseClimateTargetYear(const std::string& period_raw, int ymin = 2020, int ymax = 2100, double fallback = 2080.0)
{
    if (period_raw == "2041-2060") return 2050.0;
    if (period_raw == "2061-2080") return 2070.0;
    if (period_raw == "2081-2100") return 2090.0;
    //(a number at the start, without exceptions)
    char * end = nullptr;
    double yr = std::strtod(period_raw.c_str(), &end);
    if (end != period_raw.c_str() && yr >= ymin && yr <= ymax) return yr;
    for (size_t i = 0; i + 3 < period_raw.size(); ++i) {
        const unsigned char * p = reinterpret_cast<const unsigned char *>(period_raw.data() + i);
        if (p[0] == '2' && p[1] == '0' && std::isdigit(p[2]) && std::isdigit(p[3])) {
            int y = (p[0] - '0') * 1000 + (p[1] - '0') * 100 + (p[2] - '0') * 10 + (p[3] - '0');
            if (y >= ymin && y <= ymax) return static_cast<double>(y);
        }
    }
    return fallback;
}

#endif // FASTMODELCLIMATE_H
