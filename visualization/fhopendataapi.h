#ifndef FHOPENDATAAPI_H
#define FHOPENDATAAPI_H

/*
 * The script functions of the open data (fhopendata.h) and the live sensors (fhsensors.h). Included by uiscriptapi.h
 * after the host of the interface (the data that is loaded is shown on the map).
 */

#include "uiscripthost.h"
#include "fhopendata.h"
#include "fhsensors.h"
#include "fhparallel.h"
#include "fhportfolio.h"
#include "fhscriptcall.h"

namespace fhodapi
{

using namespace fhod;

inline void Show(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h, name](){ if(h.show_data) h.show_data(name); });
}

inline std::string AddMaps(std::vector<GeoMapf *> & maps, const std::string & base, const std::string & category, const std::string & source, bool show)
{
    std::string first;
    for(size_t b = 0; b < maps.size(); b++)
    {
        std::string n = GetDataCatalog().UniqueName(base + (maps.size() > 1? " band " + std::to_string(b + 1) : std::string()));
        GetDataCatalog().Add<GeoMapf>(maps[b],n,category,"",source);
        if(b == 0) first = n;
    }
    maps.clear();
    if(show && !first.empty()) Show(first);
    return first;
}

// --- STAC ----------------------------------------------------------------------------------------------------------

inline CScriptArray * StacCatalogsS()
{
    std::vector<std::string> v;
    for(const StacCatalog & c : Catalogs()) v.push_back(c.id + "\t" + c.title + "\t" + c.url);
    return ScriptStringArray(v);
}

inline bool StacAddCatalog(const std::string & id, const std::string & url, const std::string & title)
{
    for(StacCatalog & c : Catalogs()) if(c.id == id) { c.url = url; if(!title.empty()) c.title = title; return true; }
    std::string u = url;
    while(!u.empty() && u.back() == '/') u.pop_back();
    Catalogs().push_back({id,title.empty()? id : title,u,"",""});
    return true;
}

inline CScriptArray * StacCollectionsS(const std::string & catalog)
{
    std::string err;
    auto c = Collections(catalog,err);
    if(c.empty() && !err.empty()) { ScriptSetException("StacCollections: " + err); return ScriptStringArray({}); }
    std::vector<std::string> v;
    for(auto & x : c) v.push_back(x.first + "\t" + x.second);
    return ScriptStringArray(v);
}

inline CScriptArray * StacSearchS(const std::string & catalog, const std::string & collections, const BoundingBox & area, const std::string & datetime, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    StacQuery q;
    q.catalog = catalog;
    q.collections = fhpar::SplitList(collections);
    q.area = area;
    q.datetime = datetime;
    if(o.count("cloud")) q.max_cloud = std::atof(o["cloud"].c_str());
    if(o.count("limit")) q.limit = std::atoi(o["limit"].c_str());
    std::string err;
    std::vector<StacItem> items = Search(q,err);
    if(items.empty() && !err.empty()) { ScriptSetException("StacSearch: " + err); return ScriptStringArray({}); }
    std::vector<std::string> v;
    for(const StacItem & it : items) v.push_back(it.key);
    return ScriptStringArray(v);
}

inline std::string StacItemInfo(const std::string & key)
{
    StacItem it;
    if(!ItemOf(key,it)) return "No item " + key + " (search first)";
    std::ostringstream o;
    o << it.id << "\ncollection: " << it.collection << "\ndate: " << it.datetime;
    if(it.cloud >= 0) o << "\ncloud cover: " << it.cloud << "%";
    o << "\nassets:";
    for(auto & a : Assets(it)) o << "\n  " << a.first << ": " << a.second;
    return o.str();
}

inline CScriptArray * StacAssetsS(const std::string & key)
{
    StacItem it;
    if(!ItemOf(key,it)) { ScriptSetException("No item " + key + " (search first)"); return ScriptStringArray({}); }
    std::vector<std::string> v;
    for(auto & a : Assets(it)) v.push_back(a.first);
    return ScriptStringArray(v);
}

// the address of an asset with what is needed to read it
inline bool AssetAccess(const std::string & key, const std::string & asset, StacItem & it, json & a, std::string & url, std::vector<std::string> & headers, std::string & err)
{
    if(!ItemOf(key,it)) { err = "No item " + key + " (search first)"; return false; }
    const json & as = it.raw.value("assets",json::object());
    if(!as.contains(asset)) { err = "No asset " + asset + " in " + it.id; return false; }
    a = as[asset];
    url = AssetUrl(it,a.value("href",""),err);
    const StacCatalog * c = FindCatalog(it.catalog);
    if(c && c->signing == "cdse")
    {
        std::string t = CdseToken(err);
        if(t.empty()) return false;
        headers.push_back("Authorization: Bearer " + t);
    }
    return !url.empty();
}

inline std::string StacLoad(const std::string & key, const std::string & asset, const BoundingBox & area, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    StacItem it;
    json a;
    std::string url, err;
    std::vector<std::string> headers;
    if(!AssetAccess(key,asset,it,a,url,headers,err)) { ScriptSetException("StacLoad: " + err); return ""; }
    std::string name = o.count("name")? o["name"] : it.collection + " " + it.datetime.substr(0,10) + " " + asset;
    if(IsCog(a) && headers.empty())
    {
        std::vector<GeoMapf *> maps = ReadCogArea(url,area,o.count("res")? std::atof(o["res"].c_str()) : 0.0,o.count("max")? std::atoi(o["max"].c_str()) : 4096,err);
        if(maps.empty()) { ScriptSetException("StacLoad: " + err); return ""; }
        return AddMaps(maps,name,"Open data/STAC",it.key + " " + asset,true);
    }
    //(other files: downloaded whole, then opened)
    std::string f = Download(url,o.count("folder")? o["folder"] : "",err,headers);
    if(f.empty()) { ScriptSetException("StacLoad: " + err); return ""; }
    std::shared_ptr<DataItem> d = GetDataCatalog().Load(f,name,"Open data/STAC");
    if(!d) { ScriptSetException("StacLoad: downloaded to " + f + ", but it could not be opened"); return f; }
    Show(d->Name());
    return d->Name();
}

inline std::string StacDownload(const std::string & key, const std::string & asset, const std::string & folder)
{
    StacItem it;
    json a;
    std::string url, err;
    std::vector<std::string> headers;
    if(!AssetAccess(key,asset,it,a,url,headers,err)) { ScriptSetException("StacDownload: " + err); return ""; }
    auto last = std::chrono::steady_clock::now();
    std::string f = Download(url,folder,err,headers,[&last](double now, double total)
    {
        if(std::chrono::duration<double>(std::chrono::steady_clock::now() - last).count() > 3.0)
        {
            last = std::chrono::steady_clock::now();
            AS_PRINT_STRING("download: " + std::to_string((long long)(now / 1e6)) + (total > 0? " of " + std::to_string((long long)(total / 1e6)) : std::string()) + " MB");
        }
        return !fhpar::StopRequested();
    });
    if(f.empty()) ScriptSetException("StacDownload: " + err);
    return f;
}

inline bool CdseLogin(const std::string & user, const std::string & password)
{
    CdseUser() = user;
    CdsePassword() = password;
    std::string err;
    std::string t = CdseToken(err);
    if(t.empty()) ScriptSetException("CdseLogin: " + err);
    return !t.empty();
}

// --- AWS -------------------------------------------------------------------------------------------------------------

inline CScriptArray * AwsDatasets(const std::string & search)
{
    std::string err;
    std::vector<AwsDataset> & r = AwsRegistry(false,err);
    if(r.empty()) { ScriptSetException("AwsDatasets: " + err); return ScriptStringArray({}); }
    std::vector<std::string> v;
    std::string s = Lower(search);
    for(const AwsDataset & d : r)
    {
        std::string hay = Lower(d.name + " " + d.description);
        for(const std::string & t : d.tags) hay += " " + Lower(t);
        if(!s.empty() && hay.find(s) == std::string::npos) continue;
        std::string b = d.Bucket(), reg = d.resources.empty()? std::string() : d.resources[0].region;
        v.push_back(d.name + "\t" + (b.empty()? std::string() : "s3://" + b) + "\t" + reg);
    }
    return ScriptStringArray(v);
}

inline std::string AwsDatasetInfo(const std::string & name)
{
    std::string err;
    for(const AwsDataset & d : AwsRegistry(false,err))
    {
        if(d.name != name && d.file != name) continue;
        std::ostringstream o;
        o << d.name << "\n" << d.description << "\nlicense: " << d.license << "\nupdated: " << d.update << "\ntags:";
        for(const std::string & t : d.tags) o << " " << t;
        for(const auto & r : d.resources) o << "\n- " << r.type << " " << r.arn << " (" << r.region << "): " << r.description;
        return o.str();
    }
    return "No dataset " + name;
}

inline std::string RegionOf(const std::string & path, const std::string & region)
{
    if(!region.empty()) return region;
    std::string p = path.rfind("s3://",0) == 0? path.substr(5) : path;
    std::string bucket = p.substr(0,p.find('/'));
    for(auto & b : UserBuckets()) if(b.first.rfind(bucket,0) == 0) return b.second;
    std::string err;
    std::vector<AwsDataset> & r = AwsRegistry(false,err);
    for(const AwsDataset & d : r) for(const auto & res : d.resources) if(res.arn.find(":::" + bucket) != std::string::npos) return res.region;
    return "us-east-1";
}

inline CScriptArray * S3ListS(const std::string & path, const std::string & region)
{
    std::string err;
    std::vector<S3Entry> e = S3List(path,RegionOf(path,region),err);
    if(e.empty() && !err.empty()) { ScriptSetException("S3List: " + err); return ScriptStringArray({}); }
    std::vector<std::string> v;
    for(const S3Entry & x : e) v.push_back(x.dir? x.key : x.key + "\t" + std::to_string((long long)(x.size)));
    return ScriptStringArray(v);
}

inline std::string HttpsOf(const std::string & path, const std::string & region)
{
    std::string p = path.rfind("s3://",0) == 0? path.substr(5) : path;
    std::string bucket = p.substr(0,p.find('/'));
    std::string key = p.find('/') == std::string::npos? std::string() : p.substr(p.find('/') + 1);
    return S3Https(bucket,RegionOf(path,region),key);
}

inline std::string S3Download(const std::string & path, const std::string & folder, const std::string & region)
{
    std::string err;
    auto last = std::chrono::steady_clock::now();
    std::string f = Download(HttpsOf(path,region),folder,err,{},[&last](double now, double total)
    {
        if(std::chrono::duration<double>(std::chrono::steady_clock::now() - last).count() > 3.0)
        {
            last = std::chrono::steady_clock::now();
            AS_PRINT_STRING("download: " + std::to_string((long long)(now / 1e6)) + (total > 0? " of " + std::to_string((long long)(total / 1e6)) : std::string()) + " MB");
        }
        return !fhpar::StopRequested();
    });
    if(f.empty()) ScriptSetException("S3Download: " + err);
    return f;
}

inline std::string S3Load(const std::string & path, const BoundingBox & area, const std::string & region)
{
    std::string err;
    std::string url = HttpsOf(path,region);
    std::string name = path.substr(path.find_last_of('/') + 1);
    std::string l = Lower(name);
    if(l.size() > 4 && (l.find(".tif") != std::string::npos))
    {
        std::vector<GeoMapf *> maps = ReadCogArea(url,area,0.0,4096,err);
        if(!maps.empty()) return AddMaps(maps,name,"Open data/AWS",path,true);
    }
    std::string f = Download(url,"",err);
    if(f.empty()) { ScriptSetException("S3Load: " + err); return ""; }
    std::shared_ptr<DataItem> d = GetDataCatalog().Load(f,name,"Open data/AWS");
    if(!d) { ScriptSetException("S3Load: downloaded to " + f + ", but it could not be opened"); return f; }
    Show(d->Name());
    return d->Name();
}

inline bool S3AddBucket(const std::string & path, const std::string & region)
{
    std::string p = path.rfind("s3://",0) == 0? path.substr(5) : path;
    for(auto & b : UserBuckets()) if(b.first == p) { b.second = region; return true; }
    UserBuckets().push_back({p,region});
    return true;
}

// --- forecasts -------------------------------------------------------------------------------------------------------

inline std::string ForecastRunS(const std::string & source)
{
    ForecastRun r;
    std::string err;
    if(!LatestRun(source,0,r,err)) { ScriptSetException("ForecastRun: " + err); return ""; }
    return r.Text();
}

inline CScriptArray * ForecastLoad(const std::string & source, const std::string & variables, const BoundingBox & area, const std::string & steps, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::vector<std::string> vars = fhpar::SplitList(variables);
    std::vector<int> st;
    for(const std::string & s : fhpar::SplitList(steps.empty()? std::string("0") : steps)) st.push_back(std::atoi(s.c_str()));
    ForecastRun run;
    std::string err;
    if(o.count("run") && o["run"].size() >= 10)
    {
        run.source = source;
        bool gfs = Lower(source) == "gfs";
        run.model = gfs? "gfs" : (Lower(source).find("aifs") != std::string::npos? "aifs-single" : "ifs");
        run.day = o["run"].substr(0,8);
        run.hour = std::atoi(o["run"].substr(8,2).c_str());
        run.base = gfs? "" : EcmwfMirrors()[0];
    }else if(!LatestRun(source,st.empty()? 0 : st[0],run,err))
    {
        ScriptSetException("ForecastLoad: " + err);
        return ScriptStringArray({});
    }
    std::vector<std::string> names;
    for(int step : st)
    {
        std::string file = (CacheDir() / (run.model + "_" + run.day + "_" + std::to_string(run.hour) + "_" + std::to_string(step) + "_" + std::to_string(std::hash<std::string>()(variables)) + ".grib2")).string();
        std::vector<std::string> got;
        if(!FetchStep(run,step,vars,file,got,err))
        {
            //(the other copies of the ECMWF open data when one does not answer)
            bool ok = false;
            if(run.model != "gfs") for(const std::string & m : EcmwfMirrors())
            {
                if(m == run.base) continue;
                ForecastRun r2 = run;
                r2.base = m;
                got.clear();
                std::string e2;
                if(FetchStep(r2,step,vars,file,got,e2)) { ok = true; break; }
            }
            if(!ok) { ScriptSetException("ForecastLoad: " + err); return ScriptStringArray(names); }
        }
        std::vector<std::string> desc;
        std::vector<GeoMapf *> maps = GribArea(file,area,desc,err);
        if(maps.empty()) { ScriptSetException("ForecastLoad: " + err); return ScriptStringArray(names); }
        for(size_t k = 0; k < maps.size(); k++)
        {
            std::string var = k < got.size()? got[k] : desc[k];
            std::string n = GetDataCatalog().UniqueName((run.model == "gfs"? std::string("GFS ") : std::string("ECMWF ")) + var + " +" + std::to_string(step) + "h (" + run.Text() + ")");
            GetDataCatalog().Add<GeoMapf>(maps[k],n,"Open data/Forecasts",desc[k],run.source + " " + run.Text());
            names.push_back(n);
        }
    }
    if(!names.empty() && !(o.count("show") && o["show"] == "false")) Show(names.front());
    return ScriptStringArray(names);
}

// --- sensors ---------------------------------------------------------------------------------------------------------

inline ShapeFile * SensorLayer(const std::vector<fhsens::Reading> & rs)
{
    ShapeFile * out = new ShapeFile();
    out->SetProjection(GeoProjection::GetFromEPSG(4326));
    ShapeLayer * ol = new ShapeLayer();
    out->AddLayer(ol);
    for(const char * a : {"station","quantity","unit","time","provider","series","id"}) ol->AddAttribute(a,ATTRIBUTE_TYPE_STRING);
    for(const char * a : {"value","high","above_high"}) ol->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    for(const fhsens::Reading & r : rs)
    {
        Feature * f = new Feature();
        f->AddShape(new LSMPoint(r.lon,r.lat));
        int id = ol->AddFeature(f);
        ol->SetFeatureAttribute(id,"station",r.station);
        ol->SetFeatureAttribute(id,"quantity",r.quantity);
        ol->SetFeatureAttribute(id,"unit",r.unit);
        ol->SetFeatureAttribute(id,"time",r.time);
        ol->SetFeatureAttribute(id,"provider",r.provider);
        ol->SetFeatureAttribute(id,"series",r.series);
        ol->SetFeatureAttribute(id,"id",r.station_id);
        ol->SetFeatureAttribute(id,"value",r.value);
        ol->SetFeatureAttribute(id,"high",r.high);
        ol->SetFeatureAttribute(id,"above_high",std::isfinite(r.high) && std::isfinite(r.value)? (r.value > r.high? 1.0 : 0.0) : std::nan(""));
    }
    return out;
}

inline CScriptArray * SensorProvidersS()
{
    std::vector<std::string> v;
    for(const fhsens::Provider & p : fhsens::Providers()) v.push_back(p.id + "\t" + p.title + "\t" + p.url);
    return ScriptStringArray(v);
}

inline bool SensorAddProvider(const std::string & id, const std::string & url, const std::string & title)
{
    for(fhsens::Provider & p : fhsens::Providers()) if(p.id == id) { p.url = url; return true; }
    fhsens::Providers().push_back({id,title.empty()? id : title,"sensorthings",url,""});
    return true;
}

inline std::string SensorsLoad(const std::string & provider, const BoundingBox & area, const std::string & filter, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::string err;
    std::vector<fhsens::Reading> rs = fhsens::Latest(provider,area,filter,o.count("max")? std::atoi(o["max"].c_str()) : 2000,err);
    if(rs.empty()) { ScriptSetException("SensorsLoad: " + (err.empty()? std::string("no stations in the area") : err)); return ""; }
    std::string name = o.count("name")? o["name"] : "Sensors " + provider;
    std::shared_ptr<DataItem> old = GetDataCatalog().Find(name);
    GetDataCatalog().Set<ShapeFile>(SensorLayer(rs),name,"Open data/Sensors");
    if(!old) Show(name);
    else
    {
        UIScriptHost & h = GetUIScriptHost();
        UIPost([&h, name](){ if(h.show_data) h.show_data(name); });
    }
    return name;
}

inline std::string SensorSeriesS(const std::string & provider, const std::string & series, int days)
{
    fhsens::Reading r;
    r.provider = provider;
    r.series = series;
    std::string err;
    auto s = fhsens::Series(r,std::max(1,days),err);
    if(s.empty() && !err.empty()) { ScriptSetException("SensorSeries: " + err); return ""; }
    std::ostringstream o;
    o << "time,value\n";
    for(auto & x : s) o << x.first << "," << x.second << "\n";
    return o.str();
}


// --- portfolios --------------------------------------------------------------------------------------------------------

inline std::string PortfolioAssess(const std::string & addresses, const std::string & hazards, const std::string & output, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::vector<fhport::Asset> assets;
    std::string err;
    std::shared_ptr<DataItem> it = GetDataCatalog().Find(addresses);
    ShapeFile * s = it? it->As<ShapeFile>() : nullptr;
    if(s != nullptr)
    {
        //(points or polygons: their middle; name and value from the attributes)
        ShapeFile * w = s;
        bool warped = false;
        if(s->GetProjection().IsValid() && !s->GetProjection().IsGeneric() && !s->GetProjection().IsEqualTo(GeoProjection::GetFromEPSG(4326)))
        {
            w = VectorWarp(s,GeoProjection::GetFromEPSG(4326));
            warped = true;
        }
        for(int li = 0; li < w->GetLayerCount(); li++)
        {
            ShapeLayer * lay = w->GetLayer(li);
            int ni = -1, vi = -1, ai = -1;
            for(const char * n : {"name","id","label","naam"}) if(ni < 0) ni = lay->GetAttributeIndex(n);
            for(const char * n : {"value","waarde","exposure"}) if(vi < 0) vi = lay->GetAttributeIndex(n);
            for(const char * n : {"address","adres"}) if(ai < 0) ai = lay->GetAttributeIndex(n);
            for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
            {
                Feature * f = lay->GetFeature(fi);
                if(f->GetShapeCount() == 0) continue;
                BoundingBox b = f->GetShape(0)->GetBoundingBox();
                fhport::Asset a;
                a.lon = 0.5 * (b.GetMinX() + b.GetMaxX());
                a.lat = 0.5 * (b.GetMinY() + b.GetMaxY());
                a.name = ni >= 0? lay->GetAttributeValue(ni,fi) : "asset " + std::to_string(fi + 1);
                if(ai >= 0) a.address = lay->GetAttributeValue(ai,fi);
                if(vi >= 0) a.value = std::atof(lay->GetAttributeValue(vi,fi).c_str());
                assets.push_back(a);
            }
        }
        if(warped) { w->Destroy(); delete w; }
    }else if(!fhport::ReadCsv(addresses,assets,err))
    {
        ScriptSetException("PortfolioAssess: " + err);
        return "";
    }
    fhport::Result R;
    if(!fhport::Assess(assets,fhport::ParseHazards(hazards),o,R,err,[](const std::string & l){ AS_PRINT_STRING(l); }))
    {
        ScriptSetException("PortfolioAssess: " + err);
        return "";
    }
    std::string name = o.count("name")? o["name"] : "Portfolio";
    if(!output.empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(output,ec);
        R.csv = (std::filesystem::path(output) / (name + ".csv")).string();
        R.report = (std::filesystem::path(output) / (name + ".html")).string();
        fhport::WriteCsv(R,R.csv);
        fhport::WriteReport(R,R.report,name);
    }
    R.layer = name;
    std::shared_ptr<DataItem> old = GetDataCatalog().Find(name);
    GetDataCatalog().Set<ShapeFile>(fhport::Layer(R),name,"Portfolio");
    Show(name);
    fhport::Last() = R;
    AS_PRINT_STRING(R.summary + (R.report.empty()? std::string() : "\nReport: " + R.report));
    return R.summary;
}

inline CScriptArray * PortfoliosS()
{
    std::vector<std::string> v;
    for(auto & p : fhport::Projects()) v.push_back(p.first + "\t" + p.second);
    return ScriptStringArray(v);
}

inline bool PortfolioSave(const std::string & name, const std::string & file)
{
    std::string f = file;
    if(f.empty())
    {
        std::string safe;
        for(char c : name) safe.push_back(std::isalnum((unsigned char)(c))? c : '_');
        f = (fhport::UserDir() / "portfolios" / safe / (safe + ".fhproj")).string();
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(f).parent_path(),ec);
    if(!UIScriptProjectSave(f,true,true)) return false;
    fhport::Register(name,f);
    return true;
}

inline bool PortfolioOpen(const std::string & name)
{
    for(auto & p : fhport::Projects()) if(p.first == name) return UIScriptProjectOpen(p.second,"",true);
    ScriptSetException("No portfolio " + name);
    return false;
}

} // namespace fhodapi

inline void FHRegisterOpenDataScripting(const FHScriptReg & reg)
{
    using namespace fhodapi;
    reg("string PortfolioAssess(const string &in addresses, const string &in hazards, const string &in output = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(PortfolioAssess),"Portfolio","Hazard and damage for a list of addresses: a CSV file (address, or lon/lat; name, value) or points/polygons in the data; hazards: maps (data or files) with return periods, \"depth_rp10.tif|10; depth_rp100.tif|100\". options: geocoder=auto|nominatim|pdok|none, curve=residential|commercial|industrial|agriculture|none or depth:fraction pairs, value= (a value for every asset without one), zero_rp= (the return period without damage), threshold, name. Adds a point layer; with an output folder also a CSV table and a report (HTML).");
    reg("array<string>@ Portfolios()",FH_SCRIPT_PTR_FUNCTION(PortfoliosS),"Portfolio","The portfolio projects (name and file separated by a tab).");
    reg("bool PortfolioSave(const string &in name, const string &in file = \"\")",FH_SCRIPT_PTR_FUNCTION(PortfolioSave),"Portfolio","Saves the map as a portfolio project (in the folder of the user when no file is given) to return to.");
    reg("bool PortfolioOpen(const string &in name)",FH_SCRIPT_PTR_FUNCTION(PortfolioOpen),"Portfolio","Opens a portfolio project.");
    reg("array<string>@ StacCatalogs()",FH_SCRIPT_PTR_FUNCTION(StacCatalogsS),"Open data/STAC","The STAC catalogs (id, title, address separated by tabs).");
    reg("bool StacAddCatalog(const string &in id, const string &in url, const string &in title = \"\")",FH_SCRIPT_PTR_FUNCTION(StacAddCatalog),"Open data/STAC","Adds a STAC API by its address.");
    reg("array<string>@ StacCollections(const string &in catalog)",FH_SCRIPT_PTR_FUNCTION(StacCollectionsS),"Open data/STAC","The collections of a catalog (id and title separated by a tab).");
    reg("array<string>@ StacSearch(const string &in catalog, const string &in collections, const Region &in area, const string &in dates = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(StacSearchS),"Open data/STAC","Searches items of collections (comma separated) for an area and dates (2024-06-01/2024-06-30 or one day); options cloud=20 (most cloud cover, %), limit=50. Returns the items (keys for StacLoad).");
    reg("string StacItemInfo(const string &in item)",FH_SCRIPT_PTR_FUNCTION(StacItemInfo),"Open data/STAC","The date, cloud cover and assets of an item.");
    reg("array<string>@ StacAssets(const string &in item)",FH_SCRIPT_PTR_FUNCTION(StacAssetsS),"Open data/STAC","The assets of an item (bands, previews, metadata).");
    reg("string StacLoad(const string &in item, const string &in asset, const Region &in area, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(StacLoad),"Open data/STAC","Loads an asset for an area into the data and shows it: cloud optimized geotiffs are read for the area only (options res= cell size in the units of the file, max=4096 cells, name=), other files are downloaded and opened.");
    reg("string StacDownload(const string &in item, const string &in asset, const string &in folder = \"\")",FH_SCRIPT_PTR_FUNCTION(StacDownload),"Open data/STAC","Downloads a whole asset (into the folder, or a cache); returns the file.");
    reg("bool CdseLogin(const string &in user, const string &in password)",FH_SCRIPT_PTR_FUNCTION(CdseLogin),"Open data/STAC","Signs in to the Copernicus Data Space Ecosystem (a free account) for its downloads (also FH_CDSE_USER and FH_CDSE_PASSWORD).");
    reg("array<string>@ AwsDatasets(const string &in search = \"\")",FH_SCRIPT_PTR_FUNCTION(AwsDatasets),"Open data/AWS","The datasets of the Registry of Open Data on AWS that match the search (name, s3://bucket and region separated by tabs).");
    reg("string AwsDatasetInfo(const string &in name)",FH_SCRIPT_PTR_FUNCTION(AwsDatasetInfo),"Open data/AWS","The description, license, tags and resources (buckets) of a dataset of the registry.");
    reg("array<string>@ S3List(const string &in path, const string &in region = \"\")",FH_SCRIPT_PTR_FUNCTION(S3ListS),"Open data/AWS","The folders (ending in /) and files (with their size) of a public bucket: s3://bucket/prefix/.");
    reg("string S3Load(const string &in path, const Region &in area, const string &in region = \"\")",FH_SCRIPT_PTR_FUNCTION(S3Load),"Open data/AWS","Loads a file of a public bucket: GeoTIFFs for an area only, other files downloaded and opened.");
    reg("string S3Download(const string &in path, const string &in folder = \"\", const string &in region = \"\")",FH_SCRIPT_PTR_FUNCTION(S3Download),"Open data/AWS","Downloads a file of a public bucket; returns the file.");
    reg("bool S3AddBucket(const string &in path, const string &in region = \"us-east-1\")",FH_SCRIPT_PTR_FUNCTION(S3AddBucket),"Open data/AWS","Adds a public bucket (s3://bucket/prefix) of your own to the list of the Open data window.");
    reg("string ForecastRun(const string &in source = \"ecmwf\")",FH_SCRIPT_PTR_FUNCTION(ForecastRunS),"Open data/Forecasts","The latest run of a forecast: ecmwf (IFS), ecmwf-aifs or gfs.");
    reg("array<string>@ ForecastLoad(const string &in source, const string &in variables, const Region &in area, const string &in steps = \"0,24,48\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(ForecastLoad),"Open data/Forecasts","Loads fields of the latest forecast for an area: ecmwf/ecmwf-aifs variables tp (total precipitation, m, accumulated), 2t, 10u, 10v, msl, sp, tcwv, ... (or param:levtype:level such as t:pl:850); gfs variables as VAR:LEVEL (APCP:surface, TMP:2 m above ground, UGRD:10 m above ground, PRMSL:mean sea level). steps: hours after the run; options run=YYYYMMDDHH, show=false. Only those fields are downloaded.");
    reg("array<string>@ SensorProviders()",FH_SCRIPT_PTR_FUNCTION(SensorProvidersS),"Open data/Sensors","The providers of live measurements (id, title, address).");
    reg("bool SensorAddProvider(const string &in id, const string &in url, const string &in title = \"\")",FH_SCRIPT_PTR_FUNCTION(SensorAddProvider),"Open data/Sensors","Adds an OGC SensorThings API by its address (https://.../v1.1).");
    reg("string SensorsLoad(const string &in provider, const Region &in area, const string &in filter = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(SensorsLoad),"Open data/Sensors","The stations of a provider in an area with their latest values as a point layer (station, quantity, value, unit, time, high, above_high, series); filter: a part of the name of the quantity (usgs: parameter codes 00065,00060); loading again refreshes the layer. options max=2000, name=.");
    reg("string SensorSeries(const string &in provider, const string &in series, int days = 7)",FH_SCRIPT_PTR_FUNCTION(SensorSeriesS),"Open data/Sensors","The measurements of a station over the last days as CSV (time,value); series: the series attribute of the sensor layer.");
}

#endif // FHOPENDATAAPI_H
