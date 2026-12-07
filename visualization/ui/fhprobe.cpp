#include "../../common/defines.h"

/*
 * What is on the map at a place (the right click menu): the value of every visible raster layer (also of every band,
 * cloud optimized geotiffs read on a thread) and the attributes of the features of every visible vector layer at the
 * place (in a polygon, or within a few pixels of a line or point).
 */

#include "fhshell.h"
#include "fhui.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../layers/geo/maprasterlayer.h"
#include "../layers/geo/mappmtileslayer.h"
#include "../../geospatial/shape/shapefile.h"
#include <cmath>
#include <thread>
#include <sstream>
#include "imgui.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhrivertools.h"
#include "../fhscriptcharts.h"
#include "../fhreclass.h"
#include "../fhdatasources.h"
#include "../../common/registry/datacatalog.h"
#include "../../io/csv.h"
#include "fhchart.h"
#include "../fhrivertools.h"
#include <algorithm>
#include <cstdlib>
#include "../../common/threading/background.h"
#include "../layers/geo/fhimagelayer.h"
#include <gdal.h>

namespace
{

std::string FHNum(double v)
{
    char b[64];
    if(std::fabs(v) >= 1e6 || (std::fabs(v) < 1e-3 && v != 0.0)) std::snprintf(b,sizeof(b),"%.4g",v);
    else std::snprintf(b,sizeof(b),"%.4f",v);
    std::string s = b;
    //(no trailing zeros)
    if(s.find('.') != std::string::npos && s.find('e') == std::string::npos)
    {
        while(!s.empty() && s.back() == '0') s.pop_back();
        if(!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

// the value of a map at a place in longitude and latitude (a map without coordinate system is drawn in the coordinates
// of the map view: w turns the place into those)
bool FHMapValue(GeoMapf * m, double lon, double lat, double & v, FFUIWindow * w = nullptr)
{
    if(m == nullptr) return false;
    double x = lon, y = lat;
    std::string wkt = m->GetProjection().GetWKT();
    if(!wkt.empty()) FHToCogCrs(wkt,4326,x,y);
    else if(w != nullptr && !w->WGS84ToMap(lon,lat,x,y)) return false;
    int col = (int)(std::floor((x - m->west())/m->cellSizeX()));
    int row = (int)(std::floor((y - m->north())/m->cellSizeY()));
    if(row < 0 || col < 0 || row >= m->nrRows() || col >= m->nrCols()) return false;
    float f = m->data[row][col];
    if(pcr::isMV(f) || !std::isfinite(f)) return false;
    v = f;
    return true;
}

// the index of an attribute by its name (any case), -1 when there is none
int FHAttrIndex(ShapeLayer * sl, const std::string & name_in)
{
    std::string name = name_in;
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
    {
        std::string n = sl->GetAttributeName(a);
        std::transform(n.begin(),n.end(),n.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        if(n == name) return a;
    }
    return -1;
}

// a number attribute of a feature (NaN when it has none)
double FHAttrNumber(ShapeLayer * sl, const std::string & name, int fi)
{
    int a = FHAttrIndex(sl,name);
    if(a < 0) return std::nan("");
    std::string v = sl->GetAttributeValue(a,fi);
    char * end = nullptr;
    double d = std::strtod(v.c_str(),&end);
    return (end != v.c_str() && std::isfinite(d))? d : std::nan("");
}

// the card of the features of a layer by what they hold: the river network of FastFlood (q, ss, cl), discharge boundary
// conditions (discharge, area), culverts (by name)
std::string FHCardKind(ShapeLayer * sl, const std::string & layer)
{
    std::string ln = layer;
    std::transform(ln.begin(),ln.end(),ln.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    if(FHAttrIndex(sl,"q") >= 0 && FHAttrIndex(sl,"ss") >= 0 && FHAttrIndex(sl,"cl") >= 0) return "river";
    if(FHAttrIndex(sl,"profile") >= 0) return "cross_section";
    //the stations of FastFlood (fhstations.h)
    for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
    {
        std::string n = sl->GetAttributeName(a);
        if(n.find("h_rl_") != std::string::npos || n.find("h_gev_c") != std::string::npos) return "rain_station";
        if(n.rfind("LBRP",0) == 0 || n.rfind("RP ",0) == 0) return "discharge_station";
        if(n.rfind("gev_temp_",0) == 0) return "heat_station";
        if(n.rfind("dir_",0) == 0 && n.find("_gev_xi") != std::string::npos) return "wind_station";
    }
    if(FHAttrIndex(sl,"discharge") >= 0 && (FHAttrIndex(sl,"area") >= 0 || FHAttrIndex(sl,"block") >= 0)) return "boundary";
    if(ln.find("culvert") != std::string::npos) return "culvert";
    if(ln.find("river network") != std::string::npos || ln.find("channel") != std::string::npos) return "river";
    if(ln.find("boundary") != std::string::npos) return "boundary";
    return "";
}

// the feature of a layer at a place (tolerance in the units of the layer), -1 when there is none
int FHFeatureAt(ShapeLayer * sl, double x, double y, double tol)
{
    LSMVector2 p((float)(x),(float)(y));
    for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
    {
        Feature * f = sl->GetFeature(fi);
        if(f == nullptr) continue;
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            LSMShape * s = f->GetShape(si);
            if(s != nullptr && s->Contains(p,tol)) return fi;
        }
    }
    return -1;
}

// the values of the bands of a raster file at a place (read from the file: a raster that is not in memory); not a number
// where a band has no data. False: not in the file
bool FHFileValuesAt(const std::string & file, double lon, double lat, std::vector<double> & vals, int max_bands)
{
    vals.clear();
    GDALDatasetH ds = GDALOpenEx(file.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY | GDAL_OF_SHARED,nullptr,nullptr,nullptr);
    if(ds == nullptr) return false;
    double gt[6];
    bool ok = false;
    if(GDALGetGeoTransform(ds,gt) == CE_None && gt[1] != 0.0 && gt[5] != 0.0)
    {
        double x = lon, y = lat;
        const char * wkt = GDALGetProjectionRef(ds);
        if(wkt != nullptr && wkt[0] != 0) FHToCogCrs(wkt,4326,x,y);
        //(no rotation: column and row from the corner and the cell size)
        int col = (int)(std::floor((x - gt[0])/gt[1]));
        int row = (int)(std::floor((y - gt[3])/gt[5]));
        if(col >= 0 && row >= 0 && col < GDALGetRasterXSize(ds) && row < GDALGetRasterYSize(ds))
        {
            ok = true;
            int nb = std::min(max_bands,GDALGetRasterCount(ds));
            for(int b = 1; b <= nb; b++)
            {
                GDALRasterBandH band = GDALGetRasterBand(ds,b);
                double v = std::nan("");
                if(GDALRasterIO(band,GF_Read,col,row,1,1,&v,1,1,GDT_Float64,0,0) != CE_None) v = std::nan("");
                int has_nd = 0;
                double nd = GDALGetRasterNoDataValue(band,&has_nd);
                if(has_nd && (v == nd || (std::isnan(nd) && std::isnan(v)))) v = std::nan("");
                vals.push_back(v);
            }
        }
    }
    GDALClose(ds);
    return ok;
}

} // namespace

// the value of a map at a place in longitude and latitude, for the other parts of the interface (the comparison)
bool FHMapValueAt(GeoMapf * m, double lon, double lat, double & v, FFUIWindow * w)
{
    return FHMapValue(m,lon,lat,v,w);
}

void FHShell::SetLayerClick(const std::string & layer, const std::string & kind)
{
    if(kind.empty() || kind == "auto") m_ClickLayers.erase(layer);
    else m_ClickLayers[layer] = kind;
}

bool FHShell::FeatureClickAt(double lon, double lat)
{
    double tol_deg = 0.0001;
    BoundingBox v;
    if(m_Window->GetViewRegionWGS84(v))
    {
        tol_deg = 6.0 * (v.GetMaxX() - v.GetMinX())/std::max(100.0f,m_MapMax.x - m_MapMin.x);
    }
    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    //(the top layer first)
    for(int i = (int)(layers.size()) - 1; i >= 0; i--)
    {
        std::shared_ptr<UILayer> l = layers[(size_t)(i)];
        if(!l || !l->IsActive()) continue;
        MapVectorLayer * vec = dynamic_cast<MapVectorLayer *>(l.get());
        if(vec == nullptr || !vec->m_VectorDataProvider) continue;
        ShapeFile * sf = vec->m_VectorDataProvider->GetShapeFile(0);
        if(sf == nullptr || sf->GetLayerCount() == 0 || sf->GetLayer(0) == nullptr) continue;
        std::string name = l->GetName();
        auto it = m_ClickLayers.find(name);
        std::string kind = it != m_ClickLayers.end()? it->second : FHCardKind(sf->GetLayer(0),name);
        if(kind.empty() || kind == "none") continue;
        double x = lon, y = lat, x2 = lon + tol_deg, y2 = lat;
        std::string wkt = sf->GetProjection().GetWKT();
        if(!wkt.empty())
        {
            FHToCogCrs(wkt,4326,x,y);
            FHToCogCrs(wkt,4326,x2,y2);
        }
        //(a large layer: the features at the place are read from its file first)
        if(fhvec::LargeVector * lv = FHLargeOf(vec)) lv->EnsureAt(x,y,std::hypot(x2 - x,y2 - y));
        int fi = FHFeatureAt(sf->GetLayer(0),x,y,std::hypot(x2 - x,y2 - y));
        if(fi >= 0 && ShowFeatureCard(name,fi))
        {
            m_Card.lon = lon;
            m_Card.lat = lat;
            return true;
        }
    }
    //the features of tiles (stations and other PMTiles layers that keep their features)
    for(int i = (int)(layers.size()) - 1; i >= 0; i--)
    {
        std::shared_ptr<UILayer> l = layers[(size_t)(i)];
        MapPMTilesLayer * pm = l && l->IsActive()? dynamic_cast<MapPMTilesLayer *>(l.get()) : nullptr;
        if(pm == nullptr || !pm->m_KeepFeatures) continue;
        //(web mercator, the tolerance a few pixels)
        const double R = 6378137.0, PI = 3.14159265358979323846;
        auto mx = [&](double lo){ return lo * PI/180.0 * R; };
        auto my = [&](double la){ return R * std::log(std::tan(PI * 0.25 + 0.5 * std::max(-85.0,std::min(85.0,la)) * PI/180.0)); };
        double x = mx(lon), y = my(lat);
        double tol = std::fabs(mx(lon + tol_deg) - x) * 1.5;
        std::shared_ptr<ShapeFile> sf;
        int li = -1, fi = -1;
        if(pm->FeatureAt(x,y,tol,sf,li,fi) && sf && ShowFeatureCardOf(sf.get(),sf->GetLayer(li),fi,l->GetName()))
        {
            m_Card.lon = lon;
            m_Card.lat = lat;
            m_Card.tile = true;
            return true;
        }
    }
    return false;
}

bool FHShell::ShowFeatureCard(const std::string & layer, int feature)
{
    std::shared_ptr<UILayer> l = m_Window->GetLayerByName(layer);
    MapVectorLayer * vec = l? dynamic_cast<MapVectorLayer *>(l.get()) : nullptr;
    ShapeFile * sf = (vec != nullptr && vec->m_VectorDataProvider)? vec->m_VectorDataProvider->GetShapeFile(0) : nullptr;
    ShapeLayer * sl = (sf != nullptr && sf->GetLayerCount() > 0)? sf->GetLayer(0) : nullptr;
    return ShowFeatureCardOf(sf,sl,feature,layer);
}

// the card of a feature of any shapes (of a vector layer, or of a tile of a PMTiles layer)
bool FHShell::ShowFeatureCardOf(ShapeFile * sf, ShapeLayer * sl, int feature, const std::string & layer)
{
    if(sf == nullptr || sl == nullptr || feature < 0 || feature >= sl->GetFeatureCount())
    {
        return false;
    }
    auto it = m_ClickLayers.find(layer);
    std::string kind = it != m_ClickLayers.end()? it->second : FHCardKind(sl,layer);
    if(kind.empty() || kind == "none") kind = "attributes";

    FeatureCard c;
    c.pending = true;
    c.layer = layer;
    c.kind = kind;
    c.feature = feature;
    //(the place: the first point of the feature)
    if(Feature * f = sl->GetFeature(feature))
    {
        if(f->GetShapeCount() > 0 && f->GetShape(0) != nullptr)
        {
            BoundingBox b = f->GetShape(0)->GetBoundingBox();
            double x = 0.5 * (b.GetMinX() + b.GetMaxX()), y = 0.5 * (b.GetMinY() + b.GetMaxY());
            std::string wkt = sf->GetProjection().GetWKT();
            if(!wkt.empty()) FHFromCogCrs(wkt,4326,x,y);
            c.lon = x;
            c.lat = y;
        }
    }
    for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
    {
        c.attrs.push_back({sl->GetAttributeName(a),sl->GetAttributeValue(a,feature)});
    }
    auto num = [&](const char * n){ return FHAttrNumber(sl,n,feature); };
    auto add = [&c](const char * icon, const char * label, double v, const char * unit, const char * tip)
    {
        if(!std::isfinite(v)) return;
        //(three significant digits are enough on a card)
        char b[64];
        double a = std::fabs(v);
        std::snprintf(b,sizeof(b),a >= 100.0? "%.0f" : (a >= 10.0? "%.1f" : "%.2f"),v);
        std::string sv = b;
        if(sv.find('.') != std::string::npos)
        {
            while(sv.back() == '0') sv.pop_back();
            if(sv.back() == '.') sv.pop_back();
        }
        c.stats.push_back({icon,label,sv,unit,tip});
    };
    if(kind == "river")
    {
        double q = num("q"), ss = num("ss"), cl = num("cl"), vel = num("b"), dur = num("duration");
        if(!(vel > 0.0)) vel = num("upvel");
        add(ICON_LC_WAVES,"Peak discharge",q,"m\xC2\xB3/s","The highest flow of the river here during the event");
        add(ICON_LC_GAUGE,"Flow velocity",vel > 0.0? vel : std::nan(""),"m/s","The mean velocity of the water flowing to this point");
        if(cl > 0.0) add(ICON_LC_RULER,"Flow length",cl >= 1000.0? cl/1000.0 : cl,cl >= 1000.0? "km" : "m","The length of the longest flow path to this point");
        if(cl > 0.0 && vel > 0.0) add(ICON_LC_TIMER,"Time to peak",cl/vel/3600.0,"h","How long the water takes to get here (flow length / velocity)");
        add(ICON_LC_ACTIVITY,"Peak to steady flow",ss,"","The ratio of the peak and the steady flow of the event");
        add(ICON_LC_MOUNTAIN,"Upstream area",num("drainage"),"","The area that drains to this point");
        if(dur > 0.0) add(ICON_LC_CLOCK,"Event duration",dur,"h","The duration of the rainfall event");
        //the hydrograph, as FastFlood constructs it (io/csv.h GetDischargeCurveAtTime)
        if(q > 0.0 && ss > 0.0 && cl > 0.0 && vel > 0.0)
        {
            if(!(dur > 0.0)) dur = 1.0;
            double tpeak = cl/vel/3600.0;
            double tg = std::max(dur * 2.0,tpeak * 2.25);
            std::vector<double> tt, qq;
            for(int k = 0; k <= 200; k++)
            {
                double t = tg * k/200.0;
                double v = GetDischargeCurveAtTime((float)(q),(float)(ss),(float)(cl),(float)(vel),1.0f,0.0f,(float)(dur),(float)(t * 3600.0));
                if(!std::isfinite(v)) v = 0.0;
                tt.push_back(t);
                qq.push_back(v);
            }
            FHChart ch;
            ch.title = "Constructed hydrograph";
            ch.xlabel = "Time (h)";
            ch.ylabel = "Discharge (m3/s)";
            ch.Add("Discharge",tt,qq,FHChartKind::Area);
            ch.note = "From the peak discharge, time to peak and event duration of this river reach";
            c.charts.push_back(ch);
        }
    }else if(kind == "boundary")
    {
        add(ICON_LC_DROPLETS,"Peak discharge",num("discharge"),"m\xC2\xB3/s","The discharge that flows into the model here");
        add(ICON_LC_MOUNTAIN,"Upstream area",num("area"),"km\xC2\xB2","The area upstream of this point that drains into the model");
        double bl = num("block");
        if(std::isfinite(bl)) add(ICON_LC_BRICK_WALL,"Blockage factor",bl,"","Factor on the discharge for blockage (1: none)");
    }else if(kind == "cross_section")
    {
        std::vector<double> d, z;
        int pa = FHAttrIndex(sl,"profile");
        if(pa >= 0 && fhrivers::ParseProfile(sl->GetAttributeValue(pa,feature),d,z))
        {
            size_t low, lb, rb;
            fhrivers::Banks(z,low,lb,rb);
            c.title = "Cross section";
            double st = num("station_m");
            std::string sts = std::isfinite(st)? FHNum(st) + " m along the river" : std::string();
            int sa = FHAttrIndex(sl,"station");
            if(sts.empty() && sa >= 0) sts = "River station " + sl->GetAttributeValue(sa,feature);
            c.subtitle = sts;
            add(ICON_LC_ARROW_DOWN_TO_LINE,"Bed",z[low],"m","The lowest point of the section");
            add(ICON_LC_MOVE_HORIZONTAL,"Width between the banks",d[rb] - d[lb],"m","Between the highest points next to the bed (an estimate)");
            add(ICON_LC_ARROW_UP_TO_LINE,"Left bank",z[lb],"m","Looking downstream");
            add(ICON_LC_ARROW_UP_TO_LINE,"Right bank",z[rb],"m","Looking downstream");
            add(ICON_LC_RULER,"Bank height",std::min(z[lb],z[rb]) - z[low],"m","The lower bank above the bed");
            FHChart ch;
            ch.title = "Profile of the terrain";
            ch.xlabel = "Distance from the left end (m)";
            ch.ylabel = "Elevation (m)";
            ch.Add("Terrain",d,z,FHChartKind::Line);
            //(the water up to the lower bank)
            double wl = std::min(z[lb],z[rb]);
            std::vector<double> wx, wy, wlo;
            for(size_t i = lb; i <= rb; i++)
            {
                wx.push_back(d[i]);
                wy.push_back(std::max(z[i],wl));
                wlo.push_back(z[i]);
            }
            FHChartSeries & ws = ch.Add("Bankfull water",wx,wy,FHChartKind::Line);
            ws.lo = wlo;
            ws.hi = wy;
            ws.color = 0x0284C7FF;
            ch.note = "Bankfull: the water up to the lower bank";
            c.charts.push_back(ch);
        }
    }else if(kind == "rain_station" || kind == "discharge_station" || kind == "heat_station" || kind == "wind_station")
    {
        StationCard(sl,feature,kind,c);
    }else if(kind == "culvert")
    {
        for(const auto & kv : c.attrs)
        {
            if(c.stats.size() >= 6) break;
            char * end = nullptr;
            double d = std::strtod(kv.second.c_str(),&end);
            if(end != kv.second.c_str() && std::isfinite(d)) c.stats.push_back({ICON_LC_CONSTRUCTION,kv.first,FHNum(d),"",""});
        }
    }
    m_Card = c;
    return true;
}

// the card of a station of FastFlood (fhstations.h), as the stations of the website: the IDF curves and GEV parameters of
// a rainfall station, the return periods (with bounds) of a discharge station, the extreme temperatures of a heat
// station, the extreme winds by direction of a wind station
void FHShell::StationCard(ShapeLayer * sl, int fi, const std::string & kind, FeatureCard & c)
{
    auto num = [&](const std::string & n){ return FHAttrNumber(sl,n,fi); };
    auto text = [&](const std::string & n) -> std::string
    {
        int a = FHAttrIndex(sl,n);
        if(a < 0)
        {
            //(any case)
            std::string l = n;
            std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            a = FHAttrIndex(sl,l);
        }
        return a < 0? std::string() : sl->GetAttributeValue(a,fi);
    };
    auto fmt = [](double v, int d)
    {
        if(!std::isfinite(v)) return std::string("-");
        char b[64];
        std::snprintf(b,sizeof(b),"%.*f",d,v);
        return std::string(b);
    };
    auto stat = [&c](const char * icon, const std::string & label, const std::string & value, const std::string & unit, const std::string & tip)
    {
        if(value.empty() || value == "nan") return;
        c.stats.push_back({icon,label,value,unit,tip});
    };
    c.stats.clear();
    if(kind == "rain_station")
    {
        std::string id = text("station_id");
        c.title = "Rainfall station" + (id.empty()? std::string() : ": " + id);
        stat(ICON_LC_CALENDAR,"Years of data",fmt(num("n_years"),0),"years","The number of years with hourly rainfall");
        stat(ICON_LC_GAUGE,"Data available",fmt(num("avg_avail"),2),"","The mean fraction of the hours with data");
        //IDF: the intensity (mm/h) for every return period over the durations (as the website: the depths of the GEV fits
        //divided by the duration, kept monotonic over durations and return periods)
        const int durs[] = {1,3,6,12,24,48};
        const int rps[] = {2,5,10,20,50,100,200,500,1000};
        const std::vector<std::vector<std::string>> suffixes = {{"2yr","2y"},{"5yr","5y"},{"10yr","10y"},{"20yr","20y"},{"50yr","50y"},
                                                                {"100y","100yr","100"},{"200y","200yr","200"},{"500y","500yr","500"},{"1000","1000y","1000yr","1_1"}};
        std::vector<std::vector<double>> I(9,std::vector<double>(6,std::nan("")));
        for(int r = 0; r < 9; r++)
        {
            for(int d = 0; d < 6; d++)
            {
                for(const std::string & sfx : suffixes[(size_t)(r)])
                {
                    double v = num(std::to_string(durs[d]) + "h_rl_" + sfx);
                    if(std::isfinite(v)) { I[(size_t)(r)][(size_t)(d)] = v/durs[d]; break; }
                }
            }
            //(intensity falls with the duration)
            std::vector<double> vals;
            for(double v : I[(size_t)(r)]) if(std::isfinite(v)) vals.push_back(v);
            std::sort(vals.begin(),vals.end(),std::greater<double>());
            size_t k = 0;
            for(double & v : I[(size_t)(r)]) if(std::isfinite(v)) v = vals[k++];
        }
        for(int d = 0; d < 6; d++)
        {
            //(and rises with the return period)
            std::vector<double> vals;
            for(int r = 0; r < 9; r++) if(std::isfinite(I[(size_t)(r)][(size_t)(d)])) vals.push_back(I[(size_t)(r)][(size_t)(d)]);
            std::sort(vals.begin(),vals.end());
            size_t k = 0;
            for(int r = 0; r < 9; r++) if(std::isfinite(I[(size_t)(r)][(size_t)(d)])) I[(size_t)(r)][(size_t)(d)] = vals[k++];
        }
        FHChart ch;
        ch.title = "Intensity duration frequency (IDF) curves";
        ch.xlabel = "Duration (h)";
        ch.ylabel = "Intensity (mm/h)";
        ch.logx = true;
        ch.logy = true;
        FeatureCard::Table idf;
        idf.title = "Rainfall intensity (mm/h)";
        idf.head = {"Duration"};
        for(int r = 0; r < 9; r++)
        {
            std::vector<double> x, y;
            for(int d = 0; d < 6; d++)
            {
                if(std::isfinite(I[(size_t)(r)][(size_t)(d)])) { x.push_back(durs[d]); y.push_back(I[(size_t)(r)][(size_t)(d)]); }
            }
            if(!x.empty()) ch.Add(std::to_string(rps[r]) + " years",x,y,FHChartKind::Line);
            idf.head.push_back(std::to_string(rps[r]) + " y");
        }
        for(int d = 0; d < 6; d++)
        {
            std::vector<std::string> row = {std::to_string(durs[d]) + " h"};
            for(int r = 0; r < 9; r++) row.push_back(fmt(I[(size_t)(r)][(size_t)(d)],2));
            idf.rows.push_back(row);
        }
        if(!ch.series.empty())
        {
            ch.note = "From the GEV fits of the annual maxima of the station";
            c.charts.push_back(ch);
            c.tables.push_back(idf);
        }
        FeatureCard::Table gev;
        gev.title = "GEV parameters";
        gev.head = {"Duration","Location","Scale","Shape"};
        for(int d = 0; d < 6; d++)
        {
            std::string p = std::to_string(durs[d]) + "h_gev_";
            auto first = [&](const char * a, const char * b){ double v = num(p + a); return std::isfinite(v)? v : num(p + b); };
            double cc = first("c","pa"), loc = first("loc","lo"), sca = first("sca","sc");
            if(std::isfinite(loc) || std::isfinite(sca)) gev.rows.push_back({std::to_string(durs[d]) + " h",fmt(loc,3),fmt(sca,3),fmt(cc,3)});
        }
        if(!gev.rows.empty()) c.tables.push_back(gev);
    }else if(kind == "discharge_station")
    {
        std::string name = text("Station Na");
        if(name.empty()) name = text("Station Name");
        if(name.empty()) name = text("Station ID");
        c.title = "Discharge station" + (name.empty()? std::string() : ": " + name);
        stat(ICON_LC_HASH,"Station",text("Station ID"),"","The number of the station (GRDC)");
        double ca = num("catchment_");
        if(!std::isfinite(ca)) ca = num("Catchment Area");
        stat(ICON_LC_MOUNTAIN,"Catchment area",fmt(ca,0),"km\xC2\xB2","The area upstream of the station");
        std::string sy = text("Start Year"), ey = text("End Year");
        if(!sy.empty()) stat(ICON_LC_CALENDAR,"Record",sy + (ey.empty()? std::string() : " - " + ey),"","The years with measurements");
        stat(ICON_LC_CIRCLE_ALERT,"Missing data",text("Missing_Da"),"","Missing days in the record");
        //the discharge for the return periods, with the lower and upper bounds
        const double rps[] = {1.5,2,5,10,20,50,100,200};
        auto find = [&](const std::string & type, double rp) -> double
        {
            char rb[32];
            std::snprintf(rb,sizeof(rb),"%g",rp);
            for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
            {
                std::string n = sl->GetAttributeName(a);
                if(n.rfind(type + " ",0) != 0) continue;
                std::string rest = n.substr(type.size() + 1);
                if(rest.substr(0,rest.find(' ')) == rb) return FHAttrNumber(sl,n,fi);
            }
            return std::nan("");
        };
        std::vector<double> x, y, lo, hi;
        FeatureCard::Table tb;
        tb.title = "Discharge for return periods (m3/s)";
        tb.head = {"Return period","Lower","Discharge","Upper"};
        for(double rp : rps)
        {
            double v = find("RP",rp), l = find("LBRP",rp), u = find("UBRP",rp);
            if(!std::isfinite(v)) continue;
            x.push_back(rp);
            y.push_back(v);
            lo.push_back(std::isfinite(l)? l : v);
            hi.push_back(std::isfinite(u)? u : v);
            char rb[32];
            std::snprintf(rb,sizeof(rb),"%g y",rp);
            tb.rows.push_back({rb,fmt(l,1),fmt(v,1),fmt(u,1)});
        }
        if(!x.empty())
        {
            FHChart ch;
            ch.title = "Discharge for return periods";
            ch.xlabel = "Return period (years)";
            ch.ylabel = "Discharge (m3/s)";
            ch.logx = true;
            FHChartSeries & sr = ch.Add("Discharge",x,y,FHChartKind::Line);
            sr.lo = lo;
            sr.hi = hi;
            ch.note = "The band: the lower and upper bounds of the estimate";
            c.charts.push_back(ch);
            c.tables.push_back(tb);
            stat(ICON_LC_WAVES,"100 year discharge",fmt(find("RP",100),0),"m\xC2\xB3/s","The discharge with a return period of 100 years");
        }
    }else if(kind == "heat_station")
    {
        std::string name = text("name"), id = text("station_id");
        c.title = "Heat station" + (name.empty()? (id.empty()? std::string() : ": " + id) : ": " + name);
        c.subtitle = id;
        stat(ICON_LC_MOUNTAIN,"Elevation",fmt(num("elevation"),0),"m","The elevation of the station");
        std::string sy = text("start_year"), ey = text("end_year");
        if(!sy.empty()) stat(ICON_LC_CALENDAR,"Record",sy + (ey.empty()? std::string() : " - " + ey),"","The years with measurements");
        stat(ICON_LC_GAUGE,"Data available",fmt(num("pct_available"),1),"%","The part of the record with data");
        stat(ICON_LC_THERMOMETER,"95th percentile",fmt(num("threshold_temp_t95"),1),"\xC2\xB0""C","The daily maximum temperature exceeded 5% of the days");
        stat(ICON_LC_THERMOMETER,"99th percentile",fmt(num("threshold_temp_t99"),1),"\xC2\xB0""C","The daily maximum temperature exceeded 1% of the days");
        const int rps[] = {2,5,10,20,50,100,200,500,1000};
        std::vector<double> x, y;
        FeatureCard::Table tb;
        tb.title = "Extremes for return periods";
        tb.head = {"Return period","Temperature (\xC2\xB0""C)","Days > 30\xC2\xB0""C","Days > 35\xC2\xB0""C","Days > 40\xC2\xB0""C"};
        for(int rp : rps)
        {
            std::string r = std::to_string(rp) + "yr";
            double t = num("gev_temp_" + r);
            if(std::isfinite(t)) { x.push_back(rp); y.push_back(t); }
            if(std::isfinite(t) || std::isfinite(num("gev_days_gt30_" + r)))
            {
                tb.rows.push_back({std::to_string(rp) + " y",fmt(t,1),fmt(num("gev_days_gt30_" + r),1),fmt(num("gev_days_gt35_" + r),2),fmt(num("gev_days_gt40_" + r),2)});
            }
        }
        if(!x.empty())
        {
            FHChart ch;
            ch.title = "Extreme temperature";
            ch.xlabel = "Return period (years)";
            ch.ylabel = "Temperature (\xC2\xB0""C)";
            ch.logx = true;
            ch.Add("Maximum temperature",x,y,FHChartKind::Line);
            ch.note = "GEV: location " + fmt(num("gev_temp_loc_mu"),2) + ", scale " + fmt(num("gev_temp_scale_sigma"),2) + ", shape " + fmt(num("gev_temp_shape_xi"),3);
            c.charts.push_back(ch);
        }
        if(!tb.rows.empty()) c.tables.push_back(tb);
    }else if(kind == "wind_station")
    {
        std::string name = text("name"), id = text("station_id");
        c.title = "Wind station" + (name.empty()? (id.empty()? std::string() : ": " + id) : ": " + name);
        c.subtitle = id;
        stat(ICON_LC_MOUNTAIN,"Elevation",fmt(num("elevation"),0),"m","The elevation of the station");
        std::string sy = text("start_year"), ey = text("end_year");
        if(!sy.empty()) stat(ICON_LC_CALENDAR,"Record",sy + (ey.empty()? std::string() : " - " + ey),"","The years with measurements");
        stat(ICON_LC_GAUGE,"Data available",fmt(num("pct_available"),1),"%","The part of the record with data");
        //12 directions of 30 degrees, a GEV for each (as the website)
        struct Sec { const char * key; const char * name; };
        const Sec secs[] = {{"dir_000_030","NNE"},{"dir_030_060","ENE"},{"dir_060_090","E"},{"dir_090_120","ESE"},{"dir_120_150","SSE"},{"dir_150_180","S"},
                            {"dir_180_210","SSW"},{"dir_210_240","WSW"},{"dir_240_270","W"},{"dir_270_300","WNW"},{"dir_300_330","NNW"},{"dir_330_360","N"}};
        auto gev = [](double xi, double alpha, double k, double rp)
        {
            if(rp <= 1.0 || !std::isfinite(xi) || !std::isfinite(alpha) || !std::isfinite(k)) return 0.0;
            double yy = -std::log(1.0 - 1.0/rp);
            if(std::fabs(k) < 1e-6) return std::max(0.0,xi - alpha * std::log(yy));
            return std::max(0.0,xi + (alpha/k) * (1.0 - std::pow(yy,k)));
        };
        FeatureCard::Table tb;
        tb.title = "Extreme wind speed by direction (m/s)";
        tb.head = {"Direction","Max observed","10 y","50 y","100 y"};
        std::vector<double> x, r10, r50, r100;
        double best = 0.0;
        std::string best_dir;
        for(int i = 0; i < 12; i++)
        {
            std::string k = secs[i].key;
            double xi = num(k + "_gev_xi"), al = num(k + "_gev_alpha"), kk = num(k + "_gev_k"), mo = num(k + "_max_obs");
            double v10 = num(k + "_rp10");
            if(!(v10 > 0.0)) v10 = gev(xi,al,kk,10.0);
            double v50 = gev(xi,al,kk,50.0), v100 = gev(xi,al,kk,100.0);
            x.push_back(i);
            r10.push_back(v10);
            r50.push_back(v50);
            r100.push_back(v100);
            c.rose.push_back({std::string(secs[i].name) + " (" + k.substr(4,3) + "-" + k.substr(8,3) + "\xC2\xB0)",v100});
            tb.rows.push_back({secs[i].name,fmt(mo,1),fmt(v10,1),fmt(v50,1),fmt(v100,1)});
            if(v100 > best) { best = v100; best_dir = secs[i].name; }
        }
        c.rose_title = "100 year wind speed by direction";
        stat(ICON_LC_WIND,"Strongest (100 y)",fmt(best,1),"m/s","The 100 year wind speed of the strongest direction: " + best_dir);
        FHChart ch;
        ch.title = "Extreme wind speed by direction";
        ch.xlabel = "Direction";
        ch.ylabel = "Wind speed (m/s)";
        for(int i = 0; i < 12; i++) ch.ticks.push_back(secs[i].name);
        ch.Add("10 years",x,r10,FHChartKind::Bars);
        ch.Add("50 years",x,r50,FHChartKind::Bars);
        ch.Add("100 years",x,r100,FHChartKind::Bars);
        c.charts.push_back(ch);
        c.tables.push_back(tb);
    }
}

// the card of a clicked feature: its key numbers as tiles with icons, the constructed hydrograph of a river, all
// attributes on request
void FHShell::DrawFeatureCard()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(m_Card.pending)
    {
        m_Card.pending = false;
        ImGui::OpenPopup("##featurecard");
    }
    FHUI::CenterNextWindow(0.8f);
    ImGui::SetNextWindowSize(ImVec2(440.0f * s,0.0f),ImGuiCond_Appearing);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(16.0f * s,14.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10.0f * s);
    bool open = ImGui::BeginPopupModal("##featurecard",nullptr,ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar(2);
    if(!open)
    {
        return;
    }
    const FeatureCard & card = m_Card;
    const char * icon = card.kind == "river"? ICON_LC_WAVES : (card.kind == "boundary"? ICON_LC_DROPLETS : (card.kind == "culvert"? ICON_LC_CONSTRUCTION : ICON_LC_SHAPES));
    if(card.kind == "rain_station") icon = ICON_LC_CLOUD_RAIN;
    else if(card.kind == "discharge_station") icon = ICON_LC_WAVES;
    else if(card.kind == "heat_station") icon = ICON_LC_THERMOMETER;
    else if(card.kind == "wind_station") icon = ICON_LC_WIND;
    std::string title = card.kind == "river"? "River" : (card.kind == "boundary"? "Discharge boundary condition" : (card.kind == "culvert"? "Culvert" : "Feature"));
    if(!card.title.empty()) title = card.title;
    //header: icon, what it is, the layer, close
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::TextColored(c.accent,"%s",icon);
    ImGui::SameLine();
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    float xw = ImGui::GetFrameHeight();
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - xw);
    bool close = ImGui::Button(ICON_LC_X "##close",ImVec2(xw,xw));
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    if(!card.subtitle.empty()) ImGui::TextColored(c.text_secondary,"%s",card.subtitle.c_str());
    if(card.tile) ImGui::TextColored(c.text_secondary,"%s  " ICON_LC_MAP_PIN " %.5f, %.5f",card.layer.c_str(),card.lat,card.lon);
    else ImGui::TextColored(c.text_secondary,"%s, feature %d  " ICON_LC_MAP_PIN " %.5f, %.5f",card.layer.c_str(),card.feature + 1,card.lat,card.lon);
    ImGui::PopFont();
    ImGui::Spacing();

    //the key numbers as tiles, two in a row
    if(!card.stats.empty())
    {
        float gap = 8.0f * s;
        float tw = std::max(150.0f * s,(ImGui::GetContentRegionAvail().x - gap) * 0.5f);
        float th = 58.0f * s;
        for(size_t i = 0; i < card.stats.size(); i++)
        {
            const FeatureCard::Stat & st = card.stats[i];
            if(i % 2 == 1) ImGui::SameLine(0,gap);
            ImGui::PushID((int)(i));
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImDrawList * dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0,ImVec2(p0.x + tw,p0.y + th),ImGui::GetColorU32(c.surface),8.0f * s);
            dl->AddRect(p0,ImVec2(p0.x + tw,p0.y + th),ImGui::GetColorU32(c.border),8.0f * s);
            ImGui::BeginGroup();
            ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f * s,p0.y + 8.0f * s));
            ImGui::TextColored(c.accent,"%s",st.icon.c_str());
            ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f * s + ImGui::GetFontSize() * 1.4f,p0.y + 8.0f * s + 1.0f * s));
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextColored(c.text_secondary,"%s",st.label.c_str());
            ImGui::PopFont();
            ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f * s,p0.y + 28.0f * s));
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(st.value.c_str());
            float vw = ImGui::CalcTextSize(st.value.c_str()).x;
            ImGui::PopFont();
            if(!st.unit.empty())
            {
                ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f * s + vw + 5.0f * s,p0.y + 28.0f * s));
                ImGui::TextColored(c.text_secondary,"%s",st.unit.c_str());
            }
            ImGui::SetCursorScreenPos(p0);
            ImGui::InvisibleButton("##tile",ImVec2(tw,th));
            if(!st.tip.empty()) FHUI::Tooltip(st.tip.c_str());
            if(ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                ImGui::SetClipboardText(st.value.c_str());
                Message("Copied",st.label + ": " + st.value,0);
            }
            ImGui::EndGroup();
            ImGui::PopID();
        }
        ImGui::Spacing();
    }

    //the charts (hydrograph of a river, IDF curves and return periods of a station)
    for(size_t k = 0; k < card.charts.size(); k++)
    {
        const FHChart & ch = card.charts[k];
        ImGui::PushID((int)(k));
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(ch.title.c_str());
        ImGui::PopFont();
        FHChartOptions opt;
        opt.legend = ch.series.size() > 1;
        FHDrawChart(("##cardchart" + std::to_string(k)).c_str(),ch,(ch.series.size() > 3? 240.0f : 190.0f) * s,opt);
        if(ImGui::SmallButton(ICON_LC_CHART_LINE " Open in the Charts panel"))
        {
            GetScriptCharts().Set(ch);
            ShowPanel("charts");
        }
        ImGui::PopID();
        ImGui::Spacing();
    }
    //a rose of values by direction (wind stations)
    if(!card.rose.empty())
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(card.rose_title.c_str());
        ImGui::PopFont();
        float size = 200.0f * s;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImVec2 ctr(p0.x + w * 0.5f,p0.y + size * 0.5f + 6.0f * s);
        float rmax = size * 0.5f - 14.0f * s;
        double vmax = 0.0;
        for(const auto & r : card.rose) vmax = std::max(vmax,r.second);
        ImDrawList * dl = ImGui::GetWindowDrawList();
        for(int ring = 1; ring <= 4; ring++)
        {
            dl->AddCircle(ctr,rmax * ring/4.0f,ImGui::GetColorU32(c.border),48,1.0f);
        }
        size_t n = card.rose.size();
        const float PI = 3.14159265f;
        for(size_t i = 0; i < n && vmax > 0.0; i++)
        {
            float a0 = -PI * 0.5f + 2.0f * PI * (float)(i)/(float)(n);
            float a1 = -PI * 0.5f + 2.0f * PI * (float)(i + 1)/(float)(n);
            float r = rmax * (float)(card.rose[i].second/vmax);
            dl->PathLineTo(ctr);
            for(int k = 0; k <= 8; k++)
            {
                float a = a0 + (a1 - a0) * k/8.0f + 0.02f;
                if(k == 8) a = a1 - 0.02f;
                dl->PathLineTo(ImVec2(ctr.x + std::cos(a) * r,ctr.y + std::sin(a) * r));
            }
            ImVec4 col = c.accent;
            col.w = 0.35f + 0.6f * (float)(card.rose[i].second/vmax);
            dl->PathFillConvex(ImGui::GetColorU32(col));
        }
        for(const char * lab : {"N","E","S","W"})
        {
            int k = lab[0] == 'N'? 0 : (lab[0] == 'E'? 1 : (lab[0] == 'S'? 2 : 3));
            float a = -PI * 0.5f + PI * 0.5f * k;
            ImVec2 ts = ImGui::CalcTextSize(lab);
            dl->AddText(ImVec2(ctr.x + std::cos(a) * (rmax + 8.0f * s) - ts.x * 0.5f,ctr.y + std::sin(a) * (rmax + 8.0f * s) - ts.y * 0.5f),ImGui::GetColorU32(c.text_secondary),lab);
        }
        ImGui::InvisibleButton("##rose",ImVec2(w,size + 12.0f * s));
        if(ImGui::IsItemHovered() && vmax > 0.0)
        {
            ImVec2 m = ImGui::GetIO().MousePos;
            float a = std::atan2(m.y - ctr.y,m.x - ctr.x) + PI * 0.5f;
            if(a < 0.0f) a += 2.0f * PI;
            size_t i = std::min(n - 1,(size_t)(a/(2.0f * PI) * n));
            ImGui::SetTooltip("%s: %s",card.rose[i].first.c_str(),FHNum(card.rose[i].second).c_str());
        }
        ImGui::Spacing();
    }
    //tables (GEV parameters, return periods by direction)
    for(size_t k = 0; k < card.tables.size(); k++)
    {
        const FeatureCard::Table & tb = card.tables[k];
        if(tb.head.empty()) continue;
        ImGui::PushID((int)(k) + 100);
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(tb.title.c_str());
        ImGui::PopFont();
        if(ImGui::BeginTable("##cardtable",(int)(tb.head.size()),ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame))
        {
            for(const std::string & h : tb.head) ImGui::TableSetupColumn(h.c_str());
            ImGui::TableHeadersRow();
            for(const auto & row : tb.rows)
            {
                ImGui::TableNextRow();
                for(size_t j = 0; j < row.size() && j < tb.head.size(); j++)
                {
                    ImGui::TableSetColumnIndex((int)(j));
                    ImGui::TextUnformatted(row[j].c_str());
                }
            }
            ImGui::EndTable();
        }
        if(ImGui::SmallButton(ICON_LC_COPY " Copy"))
        {
            std::string txt;
            for(size_t j = 0; j < tb.head.size(); j++) txt += (j? "\t" : "") + tb.head[j];
            for(const auto & row : tb.rows)
            {
                txt += "\n";
                for(size_t j = 0; j < row.size(); j++) txt += (j? "\t" : "") + row[j];
            }
            ImGui::SetClipboardText(txt.c_str());
            Message("Copied",tb.title + " (paste it in a spreadsheet)",0);
        }
        ImGui::PopID();
        ImGui::Spacing();
    }
    if(!card.tile && FHUI::SecondaryButton(ICON_LC_TABLE "  Attribute table"))
    {
        m_TableData = card.layer;
        close = true;
    }
    if(ImGui::CollapsingHeader("All attributes"))
    {
        if(ImGui::BeginTable("##cardattrs",2,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("k",ImGuiTableColumnFlags_WidthFixed,140.0f * s);
            ImGui::TableSetupColumn("v",ImGuiTableColumnFlags_WidthStretch);
            for(const auto & kv : card.attrs)
            {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(c.text_secondary,"%s",kv.first.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(kv.second.c_str());
            }
            ImGui::EndTable();
        }
        if(card.attrs.empty()) ImGui::TextColored(c.text_disabled,"This feature has no attributes");
    }
    //(closes with the button, escape, or a click outside)
    if(close || ImGui::IsKeyPressed(ImGuiKey_Escape) ||
       (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && !ImGui::IsAnyItemActive()))
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void FHShell::ProbeAt(double lon, double lat)
{
    m_Probe.clear();
    m_ProbeGen++;
    int gen = m_ProbeGen;
    //a few pixels of the screen in degrees (for lines and points)
    double tol_deg = 0.0001;
    {
        BoundingBox v;
        if(m_Window->GetViewRegionWGS84(v))
        {
            tol_deg = 6.0 * (v.GetMaxX() - v.GetMinX())/std::max(100.0f,m_MapMax.x - m_MapMin.x);
        }
    }
    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    //comparing: A, B and their difference first
    {
        ProbeRow cr;
        if(CompareProbe(lon,lat,cr.attrs))
        {
            cr.layer = "Compare";
            cr.kind = "raster";
            cr.all = cr.attrs;
            m_Probe.push_back(cr);
        }
    }
    for(int i = (int)(layers.size()) - 1; i >= 0; i--)
    {
        std::shared_ptr<UILayer> l = layers[(size_t)(i)];
        if(!l || !l->IsActive() || l->GetName().empty()) continue;
        std::string name = l->GetName();
        ProbeRow row;
        row.layer = name;

        //rasters: of the catalog, of a layer in memory, or a cloud geotiff (read on a thread)
        GeoMapf * dm = nullptr;
        if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(name)) dm = di->As<GeoMapf>();
        MapRasterLayer * ras = dynamic_cast<MapRasterLayer *>(l.get());
        if(dm == nullptr && ras != nullptr && ras->m_RasterDataProvider && ras->m_RasterDataProvider->IsMemoryMap())
        {
            int nb = std::max(1,ras->m_RasterDataProvider->GetBandCount());
            row.kind = "raster";
            for(int b = 0; b < nb && b < 12; b++)
            {
                double v;
                GeoMapf * m = ras->m_RasterDataProvider->GetMemoryMap(b);
                std::string label = nb > 1? "band " + std::to_string(b + 1) : std::string("value");
                row.attrs.push_back({label,FHMapValue(m,lon,lat,v,m_Window)? FHNum(v) : std::string("no value")});
            }
            if(nb > 12) row.more = nb - 12;
            m_Probe.push_back(row);
            continue;
        }
        if(dm != nullptr)
        {
            double v;
            row.kind = "raster";
            bool has = FHMapValue(dm,lon,lat,v,m_Window);
            row.attrs.push_back({"value",has? FHNum(v) : std::string("no value")});
            //(the name of the class, from a class table: SetClassNames, ReclassifyByTable)
            std::shared_ptr<DataItem> di2 = GetDataCatalog().Find(name);
            std::string classes = di2? di2->GetMeta("classes") : std::string();
            if(has && !classes.empty())
            {
                std::string cn = FHClassNameOf(classes,v);
                if(!cn.empty()) row.attrs.push_back({"class",cn});
            }
            m_Probe.push_back(row);
            continue;
        }
        //an image: the values of its bands (red, green, blue, alpha)
        if(FHImageLayer * im = dynamic_cast<FHImageLayer *>(l.get()))
        {
            static const char * names[] = {"red","green","blue","alpha"};
            row.kind = "raster";
            bool any = false;
            //(the bands it was made of, while they are in the data)
            for(size_t b = 0; b < im->Sources().size() && b < 4; b++)
            {
                GeoMapf * found = nullptr;
                for(const auto & it : GetDataCatalog().Items()) if(it && it->As<GeoMapf>() == im->Sources()[b]) found = it->As<GeoMapf>();
                double v;
                bool has = found != nullptr && FHMapValue(found,lon,lat,v,m_Window);
                any = any || has;
                row.attrs.push_back({im->Sources().size() >= 3? names[b] : "value",has? FHNum(v) : std::string("no value")});
            }
            if(any) m_Probe.push_back(row);
            continue;
        }
        //a raster read from its file as needed: the value from the file (on a thread)
        if(ras != nullptr && ras->m_RasterDataProvider && !ras->m_RasterDataProvider->IsMemoryMap())
        {
            std::string file = m_Window->LayerFile(l);
            if(!file.empty())
            {
                row.kind = "raster";
                row.pending = true;
                row.attrs.push_back({"value","reading..."});
                m_Probe.push_back(row);
                FHRunInBackground([this, file, name, lon, lat, gen]()
                {
                    std::vector<double> vals;
                    bool ok = FHFileValuesAt(file,lon,lat,vals,12);
                    UIPost([this, name, ok, vals, gen]()
                    {
                        if(gen != m_ProbeGen) return;
                        for(ProbeRow & r : m_Probe)
                        {
                            if(r.layer != name || !r.pending) continue;
                            r.pending = false;
                            r.attrs.clear();
                            if(!ok || vals.empty()) r.attrs.push_back({"value","no value"});
                            for(size_t b = 0; b < vals.size(); b++)
                            {
                                std::string label = vals.size() > 1? "band " + std::to_string(b + 1) : std::string("value");
                                r.attrs.push_back({label,std::isfinite(vals[b])? FHNum(vals[b]) : std::string("no value")});
                            }
                        }
                    });
                },"a lookup of a place");
                continue;
            }
        }
        FFUIWindow::CogLayer cog;
        if(m_Window->GetCogLayer(name,cog))
        {
            row.kind = "raster";
            row.pending = true;
            row.attrs.push_back({cog.band < (int)(cog.labels.size())? cog.labels[(size_t)(cog.band)] : std::string("value"),"reading..."});
            m_Probe.push_back(row);
            FFUIWindow * w = m_Window;
            FHRunInBackground([this, w, name, lon, lat, gen]()
            {
                double v = 0.0;
                bool ok = w->CogValueAt(name,lon,lat,v);
                UIPost([this, name, ok, v, gen]()
                {
                    if(gen != m_ProbeGen) return;
                    for(ProbeRow & r : m_Probe)
                    {
                        if(r.layer == name && r.pending && !r.attrs.empty())
                        {
                            r.pending = false;
                            r.attrs[0].second = ok? FHNum(v) : std::string("no value");
                        }
                    }
                });
            },"a lookup of a place");
            continue;
        }

        //vectors: the features at the place, with their attributes
        MapVectorLayer * vec = dynamic_cast<MapVectorLayer *>(l.get());
        if(vec != nullptr && vec->m_VectorDataProvider)
        {
            ShapeFile * sf = vec->m_VectorDataProvider->GetShapeFile(0);
            if(sf == nullptr) continue;
            double x = lon, y = lat, x2 = lon + tol_deg, y2 = lat;
            std::string wkt = sf->GetProjection().GetWKT();
            if(!wkt.empty())
            {
                FHToCogCrs(wkt,4326,x,y);
                FHToCogCrs(wkt,4326,x2,y2);
            }
            double tol = std::hypot(x2 - x,y2 - y);
            if(fhvec::LargeVector * lv = FHLargeOf(vec)) lv->EnsureAt(x,y,tol);
            LSMVector2 p((float)(x),(float)(y));
            int found = 0, total = 0;
            for(int li = 0; li < sf->GetLayerCount(); li++)
            {
                ShapeLayer * sl = sf->GetLayer(li);
                if(sl == nullptr) continue;
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    Feature * f = sl->GetFeature(fi);
                    if(f == nullptr) continue;
                    bool hit = false;
                    for(int si = 0; si < f->GetShapeCount() && !hit; si++)
                    {
                        LSMShape * s = f->GetShape(si);
                        hit = s != nullptr && s->Contains(p,tol);
                    }
                    if(!hit) continue;
                    total++;
                    if(found >= 3) continue;
                    found++;
                    ProbeRow fr;
                    fr.layer = name;
                    fr.kind = "feature";
                    fr.feature = fi;
                    int na = sl->GetNumberOfAttributes();
                    for(int a = 0; a < na; a++)
                    {
                        std::string val = sl->GetAttributeValue(a,fi);
                        //(all the attributes, whole, for the table)
                        fr.all.push_back({sl->GetAttributeName(a),val});
                        if((int)(fr.attrs.size()) >= 12) { fr.more++; continue; }
                        //(numbers without trailing zeros)
                        {
                            char * end = nullptr;
                            double d = std::strtod(val.c_str(),&end);
                            if(!val.empty() && end != nullptr && *end == 0 && val.find('.') != std::string::npos && std::isfinite(d)) val = FHNum(d);
                        }
                        if(val.size() > 80) val = val.substr(0,77) + "...";
                        fr.attrs.push_back({sl->GetAttributeName(a),val});
                    }
                    if(na == 0) fr.attrs.push_back({"feature",std::to_string(fi + 1)});
                    m_Probe.push_back(fr);
                }
            }
            if(total > found && !m_Probe.empty())
            {
                m_Probe.back().more_features = total - found;
            }
        }
    }
}

// the table of all the attributes of a feature (or the bands of a raster) at a place: filter, click a value to copy it,
// copy all as two columns (name and value) or as one row (the names on the first line), tab separated for a spreadsheet
void FHShell::DrawProbeTable()
{
    if(!m_AttrTableOpen) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGui::SetNextWindowSize(ImVec2(460.0f * s,520.0f * s),ImGuiCond_FirstUseEver);
    FHUI::CenterNextWindow();
    std::string title = std::string(ICON_LC_TABLE "  ") + m_AttrTableTitle + "###attrtable";
    if(!ImGui::Begin(title.c_str(),&m_AttrTableOpen,ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        return;
    }
    auto copy_columns = [&]()
    {
        std::string t;
        for(const auto & kv : m_AttrTable) t += kv.first + "\t" + kv.second + "\n";
        ImGui::SetClipboardText(t.c_str());
        Message("Copied",std::to_string(m_AttrTable.size()) + " attributes (name and value)",0);
    };
    auto copy_row = [&]()
    {
        std::string h, v;
        for(size_t i = 0; i < m_AttrTable.size(); i++)
        {
            h += (i? "\t" : "") + m_AttrTable[i].first;
            v += (i? "\t" : "") + m_AttrTable[i].second;
        }
        std::string t = h + "\n" + v + "\n";
        ImGui::SetClipboardText(t.c_str());
        Message("Copied",std::to_string(m_AttrTable.size()) + " attributes as one row",0);
    };
    if(FHUI::PrimaryButton(ICON_LC_COPY " Copy all",ImVec2(0,0))) copy_columns();
    FHUI::Tooltip("All the attributes as two columns, name and value (tab separated: paste in a spreadsheet)");
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::SecondaryButton(ICON_LC_COPY " Copy as one row",ImVec2(0,0))) copy_row();
    FHUI::Tooltip("The names on one line and the values on the next (tab separated)");
    ImGui::SameLine(0,8.0f * s);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    FHUI::SearchField("##attrfilter",m_AttrTableFilter,"Filter",-1.0f);
    std::string q = m_AttrTableFilter;
    std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    ImGui::Spacing();
    if(ImGui::BeginTable("##attrs",2,ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,ImVec2(0,ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing())))
    {
        ImGui::TableSetupScrollFreeze(0,1);
        ImGui::TableSetupColumn("Attribute",ImGuiTableColumnFlags_WidthStretch,0.45f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,0.55f);
        ImGui::TableHeadersRow();
        int n = 0;
        for(size_t i = 0; i < m_AttrTable.size(); i++)
        {
            const auto & kv = m_AttrTable[i];
            if(!q.empty())
            {
                std::string a = kv.first + " " + kv.second;
                std::transform(a.begin(),a.end(),a.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                if(a.find(q) == std::string::npos) continue;
            }
            n++;
            ImGui::PushID((int)(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(c.text_secondary,"%s",kv.first.c_str());
            ImGui::TableNextColumn();
            if(ImGui::Selectable(kv.second.empty()? " " : kv.second.c_str(),false))
            {
                ImGui::SetClipboardText(kv.second.c_str());
                Message("Copied",kv.first + ": " + kv.second,0);
            }
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && kv.second.size() > 40) ImGui::SetTooltip("%s",kv.second.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
        ImGui::TextColored(c.text_disabled,"%d of %d attributes. Click a value to copy it",n,(int)(m_AttrTable.size()));
    }
    ImGui::End();
}

// the values and attributes at the place, as cards in the right click menu
void FHShell::DrawProbe()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(m_Probe.empty())
    {
        ImGui::TextColored(c.text_disabled,"No layer has data here");
        return;
    }
    //compact: a raster with one value is one line (the layer on the left, the value on the right); bands and the
    //attributes of features are short lines under their layer
    const float w = 300.0f * s;
    const float x0 = ImGui::GetCursorPosX();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(6.0f * s,2.0f * s));
    auto value_at_right = [&](const std::string & v)
    {
        float vw = ImGui::CalcTextSize(v.c_str()).x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(),x0 + w - vw));
        ImGui::TextUnformatted(v.c_str());
        if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if(ImGui::IsItemClicked(ImGuiMouseButton_Right) || ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            ImGui::SetClipboardText(v.c_str());
            Message("Copied",v,0);
        }
    };
    //(a text cut to fit, with ... at the end)
    auto fit = [&](const std::string & t, float max_w)
    {
        if(ImGui::CalcTextSize(t.c_str()).x <= max_w) return t;
        std::string r = t;
        while(!r.empty() && ImGui::CalcTextSize((r + "...").c_str()).x > max_w) r.pop_back();
        return r + "...";
    };
    const size_t max_rows = 10;
    std::string last;
    size_t shown = 0;
    for(size_t i = 0; i < m_Probe.size() && shown < max_rows; i++)
    {
        const ProbeRow & r = m_Probe[i];
        ImGui::PushID((int)(i));
        bool single = r.kind != "feature" && r.attrs.size() == 1 && r.more == 0;
        const char * icon = r.kind == "feature"? ICON_LC_SHAPES : ICON_LC_GRID_3X3;
        if(single)
        {
            //one line: icon, layer, value
            std::string v = r.attrs[0].second;
            float vw = ImGui::CalcTextSize(v.c_str()).x;
            ImGui::TextColored(c.text_disabled,"%s",icon);
            ImGui::SameLine();
            std::string nm = fit(r.layer,w - vw - ImGui::GetFontSize() * 2.0f);
            ImGui::TextUnformatted(nm.c_str());
            if(nm != r.layer && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",r.layer.c_str());
            if(r.pending) { ImGui::SameLine(x0 + w - vw); ImGui::TextColored(c.text_disabled,"%s",v.c_str()); }
            else value_at_right(v);
            last = r.layer;
            shown++;
        }else
        {
            if(r.layer != last)
            {
                ImGui::TextColored(c.text_disabled,"%s",icon);
                ImGui::SameLine();
                ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                ImGui::TextUnformatted(fit(r.layer,w - ImGui::GetFontSize() * 3.5f).c_str());
                ImGui::PopFont();
                last = r.layer;
                shown++;
                //(a small button at the right: the table of all the attributes or bands, to read and copy them)
                if(!r.pending)
                {
                    float bs = ImGui::GetFontSize() * 1.3f;
                    ImGui::SameLine(x0 + w - bs);
                    if(FHUI::IconButton(ICON_LC_TABLE,"All the attributes in a table (to copy them)",false,bs))
                    {
                        m_AttrTable = r.all.empty()? r.attrs : r.all;
                        m_AttrTableTitle = r.layer + (r.kind == "feature" && r.feature >= 0? "  (feature " + std::to_string(r.feature + 1) + ")" : std::string());
                        m_AttrTableFilter.clear();
                        m_AttrTableOpen = true;
                        ImGui::CloseCurrentPopup();
                    }
                }
            }
            //(the bands or attributes, indented; at most 6 of a feature)
            size_t n = 0;
            for(const auto & kv : r.attrs)
            {
                if(n++ >= 6) break;
                ImGui::SetCursorPosX(x0 + ImGui::GetFontSize() * 1.4f);
                std::string k = fit(kv.first,w * 0.5f);
                ImGui::TextColored(c.text_secondary,"%s",k.c_str());
                if(r.pending) { ImGui::SameLine(); ImGui::TextColored(c.text_disabled,"%s",kv.second.c_str()); }
                else value_at_right(fit(kv.second,w * 0.45f));
            }
            int more = r.more + (r.attrs.size() > 6? (int)(r.attrs.size()) - 6 : 0);
            if(more > 0)
            {
                ImGui::SetCursorPosX(x0 + ImGui::GetFontSize() * 1.4f);
                ImGui::TextColored(c.text_disabled,"and %d more  " ICON_LC_TABLE,more);
                if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                FHUI::Tooltip("Show all the attributes in a table");
                if(ImGui::IsItemClicked())
                {
                    m_AttrTable = r.all.empty()? r.attrs : r.all;
                    m_AttrTableTitle = r.layer + (r.kind == "feature" && r.feature >= 0? "  (feature " + std::to_string(r.feature + 1) + ")" : std::string());
                    m_AttrTableFilter.clear();
                    m_AttrTableOpen = true;
                    ImGui::CloseCurrentPopup();
                }
            }
            if(r.more_features > 0)
            {
                ImGui::SetCursorPosX(x0 + ImGui::GetFontSize() * 1.4f);
                ImGui::TextColored(c.text_disabled,"%d more feature%s here",r.more_features,r.more_features == 1? "" : "s");
            }
        }
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    //(layers not shown)
    size_t layers = 0;
    {
        std::string prev;
        for(const ProbeRow & r : m_Probe) if(r.layer != prev) { layers++; prev = r.layer; }
    }
    if(layers > shown) ImGui::TextColored(c.text_disabled,"and %d more layers",(int)(layers - shown));
    ImGui::TextColored(c.text_disabled,"Click a value to copy it");
}
