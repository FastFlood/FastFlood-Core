#ifndef SIMHISTORY_H
#define SIMHISTORY_H

#include <string>
#include "../../util/platform/fhplatform.h"
#include <vector>
#include <mutex>
#include <functional>
#include <fstream>
#include <filesystem>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <cstdlib>
#include "json/json.hpp"
#include "../../util/session.h"
#include "scenariolink.h"
#include <iostream>

struct SharedSimEntry
{
    std::string id;
    std::string name;
    std::string tool_id;
    std::string hazard_type = "flood";
    std::string created_at;
    std::string args_text;
    std::vector<double> region; // [minLng, maxLat, maxLng, minLat] (WGS84, matching web share.ts)
    nlohmann::json json_body = nlohmann::json::object();
    std::string share_id;
    std::string share_url;
    std::string share_title;
    std::string share_description;
    std::string run_dir;        // folder of the results on this computer (empty: not known, or a run of the website)
    std::vector<std::string> own_data;  // inputs of the website that were the user's own data (OwnDataInputs): not
                                        // in a shared scenario, the program uses its global data for them
};

class SimulationHistoryManager
{
    mutable std::mutex m_Mutex;
    std::vector<SharedSimEntry> m_Entries;
    bool m_Loaded = false;

    // <home>/.fasthazard/simulation_history.json (fhplatform.h)
    static std::filesystem::path HistoryFilePath()
    {
        return fhplatform::DotDir() / "simulation_history.json";
    }

    static std::string NowIso()
    {
        std::time_t t = std::time(nullptr);
        std::tm tm_buf{};
        tm_buf = fhplatform::LocalTime(t);
        std::ostringstream o;
        o << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
        return o.str();
    }

    static std::string HazardRoute(const std::string & hz)
    {
        if(hz == "landslide") return "/fastslide";
        if(hz == "wind") return "/fastwind";
        if(hz == "heat") return "/fastheat";
        if(hz == "drought") return "/fastdrought";
        if(hz == "fire" || hz == "wildfire") return "/fastfire";
        if(hz == "coast" || hz == "wave") return "/fastwave";
        if(hz == "noise") return "/fastnoise";
        if(hz == "erosion") return "/fasterosion";
        return "/";
    }

    void EnsureLoadedLocked()
    {
        if(m_Loaded) return;
        m_Loaded = true;
        std::ifstream f(HistoryFilePath());
        if(!f.good()) return;
        try
        {
            nlohmann::json j = nlohmann::json::parse(f);
            if(j.is_array())
            {
                for(const auto & it : j)
                {
                    if(!it.is_object()) continue;
                    SharedSimEntry e;
                    e.id = it.value("id", "");
                    e.name = it.value("name", "");
                    e.tool_id = it.value("tool_id", "");
                    e.hazard_type = it.value("hazard_type", "flood");
                    e.created_at = it.value("created_at", "");
                    e.args_text = it.value("args_text", "");
                    if(it.contains("region") && it["region"].is_array())
                    {
                        for(const auto & v : it["region"])
                        {
                            if(v.is_number()) e.region.push_back(v.get<double>());
                        }
                    }
                    if(it.contains("json_body") && it["json_body"].is_object())
                    {
                        e.json_body = it["json_body"];
                    }
                    e.share_id = it.value("share_id", "");
                    e.share_url = it.value("share_url", "");
                    e.share_title = it.value("share_title", "");
                    e.share_description = it.value("share_description", "");
                    e.run_dir = it.value("run_dir", "");
                    if(!e.id.empty()) m_Entries.push_back(std::move(e));
                }
            }
        }catch(const std::exception & e)
        {
            // a damaged history: the runs that were read stay, the file is rewritten at the next save
            std::cerr << "The history of the simulations could not be read: " << e.what() << std::endl;
        }
    }

    void SaveLocked() const
    {
        nlohmann::json arr = nlohmann::json::array();
        for(const auto & e : m_Entries)
        {
            arr.push_back({
                {"id", e.id},
                {"name", e.name},
                {"tool_id", e.tool_id},
                {"hazard_type", e.hazard_type},
                {"created_at", e.created_at},
                {"args_text", e.args_text},
                {"region", e.region},
                {"json_body", e.json_body},
                {"share_id", e.share_id},
                {"share_url", e.share_url},
                {"share_title", e.share_title},
                {"share_description", e.share_description},
                {"run_dir", e.run_dir}
            });
        }
        std::ofstream f(HistoryFilePath());
        if(f.good())
        {
            f << arr.dump(2);
        }
    }

public:
    static SimulationHistoryManager & Get()
    {
        static SimulationHistoryManager mgr;
        return mgr;
    }

    static std::string InferHazardType(const std::string & tool_id)
    {
        std::string low = tool_id;
        for(char & c : low) c = (char)std::tolower((unsigned char)c);
        if(low.find("landslide") != std::string::npos || low.find("fastslide") != std::string::npos) return "landslide";
        if(low.find("wind") != std::string::npos) return "wind";
        if(low.find("heat") != std::string::npos) return "heat";
        if(low.find("drought") != std::string::npos) return "drought";
        if(low.find("fire") != std::string::npos) return "fire";
        if(low.find("tsunami") != std::string::npos) return "tsunami";
        if(low.find("coast") != std::string::npos || low.find("wave") != std::string::npos) return "coast";
        if(low.find("noise") != std::string::npos) return "noise";
        if(low.find("erosion") != std::string::npos) return "erosion";
        return "flood";
    }

    static std::string HazardToToolId(const std::string & hz, bool is_dynamic = false)
    {
        if(hz == "flood" && is_dynamic) return "SimulateFullFlood";
        if(hz == "landslide") return "AutoHazardLandslide";
        if(hz == "wind") return "AutoHazardWind";
        if(hz == "heat") return "AutoHazardHeat";
        if(hz == "drought") return "AutoHazardDrought";
        if(hz == "fire" || hz == "wildfire") return "AutoHazardWildfire";
        if(hz == "coast" || hz == "wave") return "AutoHazardWave";
        if(hz == "tsunami") return "AutoHazardTsunami";
        if(hz == "noise") return "AutoHazardNoise";
        return "AutoHazardFlood";
    }

    // removes an entry of the history (the files of the run stay)
    void Remove(const std::string & entry_id)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        EnsureLoadedLocked();
        for(size_t i = 0; i < m_Entries.size(); i++)
        {
            if(m_Entries[i].id == entry_id)
            {
                m_Entries.erase(m_Entries.begin() + (long)(i));
                SaveLocked();
                return;
            }
        }
    }

    // the page of the hazard on the website (with the shared run when it has been shared)
    static std::string SiteUrl(const SharedSimEntry & e)
    {
        if(!e.share_url.empty())
        {
            return e.share_url;
        }
        return "https://global.fastflood.org" + HazardRoute(NormHazard(e.hazard_type));
    }

    std::vector<SharedSimEntry> Entries()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        EnsureLoadedLocked();
        return m_Entries;
    }

    std::string RecordRun(const std::string & tool_id, const std::string & name, const std::string & args_text,
                          const std::vector<double> & region, const nlohmann::json & json_body, const std::string & run_dir = "")
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        EnsureLoadedLocked();
        SharedSimEntry e;
        e.id = std::to_string((uint64_t)std::time(nullptr)) + "_" + std::to_string(m_Entries.size() + 1);
        e.name = name.empty() ? tool_id : name;
        e.tool_id = tool_id;
        e.hazard_type = InferHazardType(tool_id);
        e.created_at = NowIso();
        e.args_text = args_text;
        e.region = region;
        e.json_body = json_body;
        e.run_dir = run_dir;
        m_Entries.insert(m_Entries.begin(), e);
        if(m_Entries.size() > 100) m_Entries.resize(100);
        SaveLocked();
        return e.id;
    }

    static std::string NormHazard(const std::string & h)
    {
        if(h == "wildfire") return "fire";
        if(h == "wave") return "coast";
        return h.empty() ? "flood" : h;
    }

    static std::string HazardAppName(const std::string & hz)
    {
        std::string nh = NormHazard(hz);
        if(nh == "landslide") return "FastSlide";
        if(nh == "wind") return "FastWind";
        if(nh == "heat") return "FastHeat";
        if(nh == "drought") return "FastDrought";
        if(nh == "fire") return "FastFire";
        if(nh == "coast") return "FastWave";
        if(nh == "tsunami") return "FastTsunami";
        if(nh == "noise") return "FastNoise";
        if(nh == "erosion") return "FastErosion";
        return "FastFlood";
    }

    static std::string HazardNoun(const std::string & hz)
    {
        std::string nh = NormHazard(hz);
        if(nh == "landslide") return "Landslide";
        if(nh == "wind") return "Wind storm";
        if(nh == "heat") return "Heat";
        if(nh == "drought") return "Drought";
        if(nh == "fire") return "Wildfire";
        if(nh == "coast") return "Coastal flood";
        if(nh == "tsunami") return "Tsunami";
        if(nh == "noise") return "Noise";
        if(nh == "erosion") return "Soil erosion";
        return "Flood";
    }

    static std::string DescribeScenario(const SharedSimEntry & e)
    {
        const nlohmann::json & b = e.json_body;
        if(!b.is_object()) return "Custom scenario";
        nlohmann::json auto_obj = nlohmann::json::object();
        if(b.contains("autohazard") && b["autohazard"].is_object()) auto_obj = b["autohazard"];
        else if(b.contains("autoscenario") && b["autoscenario"].is_object()) auto_obj = b["autoscenario"];

        std::ostringstream parts;
        if(b.contains("autoforecast"))
        {
            parts << "Forecast";
        }else if(auto_obj.contains("return_period") && auto_obj["return_period"].is_number())
        {
            double rp = auto_obj["return_period"].get<double>();
            parts << ((rp == (int)rp) ? std::to_string((int)rp) : std::to_string(rp))
                  << "-year " << (NormHazard(e.hazard_type) == "flood" ? "storm" : "event");
        }else if(b.contains("rain") && b["rain"].is_number())
        {
            parts << b["rain"].get<double>() << " mm/h";
            if(b.contains("dur") && b["dur"].is_number()) parts << " for " << b["dur"].get<double>() << " h";
        }else if(b.contains("qin"))
        {
            parts << "Inflow event";
        }else
        {
            parts << "Custom scenario";
        }
        if(b.contains("climatechange") && b["climatechange"].is_string())
        {
            std::string cc = b["climatechange"].get<std::string>();
            if(!cc.empty()) parts << ", climate " << cc;
        }
        return parts.str();
    }

    static std::string DefaultShareTitle(const SharedSimEntry & e)
    {
        std::string t = HazardNoun(e.hazard_type) + ": " + DescribeScenario(e);
        if(t.size() > 80) t.resize(80);
        return t;
    }

    static std::string DefaultShareDescription(const SharedSimEntry & e)
    {
        std::string sc = DescribeScenario(e);
        for(char & c : sc) c = (char)std::tolower((unsigned char)c);
        std::string d = HazardAppName(e.hazard_type) + " simulation (" + sc + "). Open the link to see the results on the map, click any location for details, and read or add comments.";
        if(d.size() > 300) d.resize(300);
        return d;
    }

    bool ShareToWeb(const std::string & entry_id, const std::string & title, const std::string & description,
                    std::string & out_url, std::string & err)
    {
        SharedSimEntry copy;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            EnsureLoadedLocked();
            for(const auto & e : m_Entries)
            {
                if(e.id == entry_id) { copy = e; break; }
            }
        }
        if(copy.id.empty()) { err = "Simulation not found in history"; return false; }

        std::string final_title = title.empty() ? (copy.share_title.empty() ? DefaultShareTitle(copy) : copy.share_title) : title;
        if(final_title.size() > 80) final_title.resize(80);
        std::string final_desc = description.empty() ? (copy.share_description.empty() ? DefaultShareDescription(copy) : copy.share_description) : description;
        if(final_desc.size() > 300) final_desc.resize(300);

        nlohmann::json jb = copy.json_body.is_object() ? copy.json_body : nlohmann::json::object();
        if(!jb.contains("p24h")) jb["p24h"] = true;
        if(!jb.contains("osmchanshape")) jb["osmchanshape"] = true;
        if(!jb.contains("precalib") && NormHazard(copy.hazard_type) == "flood") jb["precalib"] = true;

        nlohmann::json payload = {
            {"ff_share", 2},
            {"hazard_type", NormHazard(copy.hazard_type)},
            {"name", copy.name},
            {"title", final_title},
            {"description", final_desc},
            {"json_body", jb},
            {"annotations", nlohmann::json::array()}
        };
        if(copy.region.size() == 4)
        {
            payload["region"] = copy.region;
        }
        HttpResult r = HttpPostJson("https://shareapi.fastflood.org/store", payload.dump());
        if(!r.Ok())
        {
            err = r.error.empty() ? ("Share API error (HTTP " + std::to_string(r.code) + ")") : r.error;
            return false;
        }
        std::string sid = r.body;
        while(!sid.empty() && (sid.back() == '\n' || sid.back() == '\r' || sid.back() == ' ')) sid.pop_back();
        if(sid.empty())
        {
            err = "Share API returned empty id";
            return false;
        }
        if(!fhlink::ValidId(sid))
        {
            err = "The share service gave an unexpected answer";
            return false;
        }
        std::string url = fhlink::WebUrl(HazardRoute(copy.hazard_type), sid);
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(auto & e : m_Entries)
            {
                if(e.id == entry_id)
                {
                    e.share_id = sid;
                    e.share_url = url;
                    e.share_title = final_title;
                    e.share_description = final_desc;
                    break;
                }
            }
            SaveLocked();
        }
        out_url = url;
        return true;
    }

    // a shared scenario of the website or of this program (a link, see scenariolink.h): fetched, not yet in the
    // history (AddShared), so that it can be shown before anything runs. out_entry: its name, hazard, area, settings
    // and the tool and arguments that run it here
    static bool FetchShared(const std::string & link, SharedSimEntry & out_entry, std::string & err)
    {
        fhlink::Parsed p = fhlink::Parse(link);
        if(!p.Ok())
        {
            err = "This is not a link to a scenario of fastflood.org (it has ?modelid=... or is fasthazard://open?modelid=...).";
            return false;
        }
        nlohmann::json raw;
        if(p.kind == fhlink::Parsed::Kind::ModelJson)
        {
            try { raw = nlohmann::json::parse(p.json); }
            catch(...) { err = "The scenario in the link (modeljson) is not valid."; return false; }
        }else
        {
            HttpResult r = HttpGet(fhlink::ApiUrl(p.id));
            if(!r.Ok())
            {
                err = r.code == 404 ? "The shared scenario has expired, or the link is not right." : (r.error.empty() ? "Could not load the shared scenario." : r.error);
                return false;
            }
            try { raw = nlohmann::json::parse(r.body); }
            catch(...) { err = "Could not read the shared scenario."; return false; }
        }
        return EntryFromShare(raw, p, out_entry, err);
    }

    // the inputs of a request of the website that are the user's own data, by their key: an uploaded file
    // ("userfile::name", {source: "custom", file}), a link to one ({type: "url", url}, a signed link of the storage of
    // the account) or the result of an earlier run. A shared scenario does not bring them (a signed link expires, the
    // files are the user's), so the program runs such a scenario with its global data for them, and says so. Drawn
    // inputs ({type: "geojson"}) and the global data (true) are in the scenario itself.
    static std::vector<std::string> OwnDataInputs(const nlohmann::json & jb)
    {
        std::vector<std::string> keys;
        if(!jb.is_object())
        {
            return keys;
        }
        // (depth: the request has its inputs at the top, some in an object of a module; no more is looked at)
        std::function<bool(const nlohmann::json &, int)> own = [&own](const nlohmann::json & v, int depth) -> bool
        {
            if(v.is_string())
            {
                const std::string & t = v.get_ref<const std::string &>();
                return t.rfind("userfile::",0) == 0 || t.rfind("blob:",0) == 0 || t.find("X-Amz-Signature") != std::string::npos;
            }
            if(v.is_object())
            {
                if(v.contains("type") && v["type"].is_string() && v["type"].get<std::string>() == "url") return true;
                if(v.contains("source") && v["source"].is_string() && v["source"].get<std::string>() == "custom") return true;
                if(depth >= 3) return false;
                for(auto it = v.begin(); it != v.end(); ++it) if(own(it.value(),depth + 1)) return true;
                return false;
            }
            if(v.is_array() && depth < 3)
            {
                size_t n = 0;
                for(const auto & x : v)
                {
                    if(++n > 64) break;
                    if(own(x,depth + 1)) return true;
                }
            }
            return false;
        };
        for(auto it = jb.begin(); it != jb.end(); ++it)
        {
            if(own(it.value(),0)) keys.push_back(it.key());
        }
        return keys;
    }

    // a shared scenario from what the share service (or the link) gave: the envelope {ff_share, hazard_type, title,
    // description, region, json_body} or the request of the model alone. No network, nothing run: also fuzzed
    // (test/fuzz/fuzz_scenariolink.cc)
    static bool EntryFromShare(const nlohmann::json & raw, const fhlink::Parsed & p, SharedSimEntry & out_entry, std::string & err)
    {
        if(!raw.is_object())
        {
            err = "Could not read the shared scenario.";
            return false;
        }

        bool is_env = raw.contains("ff_share") && raw.contains("json_body");
        nlohmann::json jb = is_env ? raw["json_body"] : raw;
        // each field only when it is text: a share of another version, or a wrong one, must not stop the program
        auto text = [&](const char * k, const std::string & def)
        {
            return raw.contains(k) && raw[k].is_string() ? raw[k].get<std::string>() : def;
        };
        std::string hz = is_env ? NormHazard(text("hazard_type", "flood")) : HazardOfRoute(p.route);
        std::string title = is_env ? text("title", "") : "";
        std::string desc = is_env ? text("description", "") : "";
        std::string name = !title.empty() ? title : (is_env ? text("name", "Shared scenario") : "Shared scenario");
        if(title.size() > 200) title.resize(200);
        if(desc.size() > 2000) desc.resize(2000);
        if(name.size() > 200) name.resize(200);

        std::vector<double> region;
        auto read_bbox = [&](const nlohmann::json & arr)
        {
            region.clear();
            if(arr.is_array() && arr.size() == 4)
            {
                for(const auto & v : arr) if(v.is_number()) region.push_back(v.get<double>());
            }
            if(region.size() != 4) region.clear();
        };
        if(is_env && raw.contains("region")) read_bbox(raw["region"]);
        if(region.empty() && jb.is_object())
        {
            for(const char * k : {"autohazard", "autoforecast", "autoscenario", "autodem"})
            {
                if(jb.contains(k) && jb[k].is_object() && jb[k].contains("bbox"))
                {
                    read_bbox(jb[k]["bbox"]);
                    if(!region.empty()) break;
                }
            }
        }

        //the arguments of the tool that runs it here (fh), from what the request of the website says
        std::ostringstream args;
        bool first = true;
        auto add_arg = [&](const std::string & k, const std::string & v)
        {
            if(v.empty() || v.find(';') != std::string::npos) return;
            if(!first) args << "; ";
            first = false;
            args << k << "=" << v;
        };
        if(region.size() == 4)
        {
            double minx = std::min(region[0], region[2]), maxx = std::max(region[0], region[2]);
            double miny = std::min(region[1], region[3]), maxy = std::max(region[1], region[3]);
            std::ostringstream ab;
            ab << minx << " " << miny << " " << maxx << " " << maxy;
            add_arg("area", ab.str());
        }
        bool is_dyn = jb.is_object() && jb.contains("dynamic");
        if(jb.is_object() && jb.contains("autohazard") && jb["autohazard"].is_object())
        {
            const auto & ah = jb["autohazard"];
            if(ah.contains("processes") && ah["processes"].is_string()) add_arg("processes", ah["processes"].get<std::string>());
            if(ah.contains("return_period") && ah["return_period"].is_number()) add_arg("return_period", std::to_string(ah["return_period"].get<double>()));
            if(ah.contains("detail") && ah["detail"].is_string()) add_arg("detail", ah["detail"].get<std::string>());
            else if(ah.contains("resolution") && ah["resolution"].is_string()) add_arg("detail", ah["resolution"].get<std::string>());
        }
        if(jb.is_object() && jb.contains("sim_time_h") && jb["sim_time_h"].is_number())
        {
            add_arg("simulation_time", std::to_string(jb["sim_time_h"].get<double>()));
        }

        SharedSimEntry e;
        e.name = name;
        e.tool_id = HazardToToolId(hz, is_dyn);
        e.hazard_type = hz;
        e.args_text = args.str();
        e.region = region;
        e.json_body = jb;
        e.share_id = p.id;
        e.share_title = title;
        e.share_description = desc;
        e.share_url = p.id.empty() ? "" : fhlink::WebUrl(HazardRoute(hz), p.id);
        e.own_data = OwnDataInputs(jb);
        out_entry = e;
        return true;
    }

    // a fetched scenario (FetchShared) into the history; gives the entry as it is there (with its id)
    SharedSimEntry AddShared(const SharedSimEntry & fetched)
    {
        std::string local_id = RecordRun(fetched.tool_id, fetched.name, fetched.args_text, fetched.region, fetched.json_body);
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(auto & e : m_Entries)
        {
            if(e.id == local_id)
            {
                e.hazard_type = fetched.hazard_type;
                e.share_id = fetched.share_id;
                e.share_title = fetched.share_title;
                e.share_description = fetched.share_description;
                e.share_url = fetched.share_url;
                SaveLocked();
                return e;
            }
        }
        return fetched;
    }

    // fetches a shared scenario and adds it to the history (FetchShared and AddShared)
    bool FetchFromWeb(const std::string & id_or_url, SharedSimEntry & out_entry, std::string & err)
    {
        SharedSimEntry f;
        if(!FetchShared(id_or_url, f, err))
        {
            return false;
        }
        out_entry = AddShared(f);
        return true;
    }

    // the hazard of a page of the website (/fastslide: landslide), for a link without the envelope of the share service
    static std::string HazardOfRoute(const std::string & route)
    {
        for(const char * hz : {"landslide", "wind", "heat", "drought", "fire", "coast", "noise", "erosion"})
        {
            if(route == HazardRoute(hz)) return hz;
        }
        return "flood";
    }
};

inline SimulationHistoryManager & GetSimulationHistory()
{
    return SimulationHistoryManager::Get();
}

#endif // SIMHISTORY_H

