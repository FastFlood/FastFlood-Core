#ifndef SIMHISTORY_H
#define SIMHISTORY_H

#include <string>
#include <vector>
#include <mutex>
#include <fstream>
#include <filesystem>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <cstdlib>
#include "json/json.hpp"
#include "../../util/session.h"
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
};

class SimulationHistoryManager
{
    mutable std::mutex m_Mutex;
    std::vector<SharedSimEntry> m_Entries;
    bool m_Loaded = false;

    static std::string HistoryFilePath()
    {
        std::string home;
#ifdef _WIN32
        const char * p = std::getenv("USERPROFILE");
        if(p) home = p;
#endif
        if(home.empty())
        {
            const char * p = std::getenv("HOME");
            if(p) home = p;
        }
        if(home.empty()) home = ".";
        std::filesystem::path dir = std::filesystem::path(home) / ".fasthazard";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return (dir / "simulation_history.json").string();
    }

    static std::string NowIso()
    {
        std::time_t t = std::time(nullptr);
        std::tm tm_buf{};
#ifdef _WIN32
        localtime_s(&tm_buf, &t);
#else
        localtime_r(&t, &tm_buf);
#endif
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
        std::string path = HistoryFilePath();
        std::ifstream f(path);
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
            //(a damaged history: the runs that were read stay, the file is rewritten at the next save)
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
        if(hz == "coast" || hz == "wave") return "AutoHazardCoastal";
        if(hz == "noise") return "AutoHazardNoise";
        if(hz == "erosion") return "AutoHazardErosion";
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
        std::string url = "https://global.fastflood.org" + HazardRoute(copy.hazard_type) + "?modelid=" + sid;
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

    static std::string UrlDecode(const std::string & in)
    {
        std::string out;
        out.reserve(in.size());
        for(size_t i = 0; i < in.size(); i++)
        {
            if(in[i] == '%' && i + 2 < in.size())
            {
                unsigned int v = 0;
                std::istringstream iss(in.substr(i + 1, 2));
                if(iss >> std::hex >> v) { out.push_back((char)v); i += 2; continue; }
            }else if(in[i] == '+')
            {
                out.push_back(' ');
                continue;
            }
            out.push_back(in[i]);
        }
        return out;
    }

    bool FetchFromWeb(const std::string & id_or_url, SharedSimEntry & out_entry, std::string & err)
    {
        nlohmann::json raw;
        std::string id;
        size_t mj = id_or_url.find("modeljson=");
        if(mj != std::string::npos)
        {
            std::string enc = id_or_url.substr(mj + 10);
            size_t amp = enc.find('&');
            if(amp != std::string::npos) enc = enc.substr(0, amp);
            try { raw = nlohmann::json::parse(UrlDecode(enc)); }
            catch(...) { err = "Invalid modeljson parameter"; return false; }
        }else
        {
            id = id_or_url;
            size_t q = id.find("modelid=");
            if(q != std::string::npos)
            {
                id = id.substr(q + 8);
                size_t amp = id.find('&');
                if(amp != std::string::npos) id = id.substr(0, amp);
            }
            while(!id.empty() && (id.back() == ' ' || id.back() == '\n' || id.back() == '\r')) id.pop_back();
            while(!id.empty() && id.front() == ' ') id.erase(id.begin());
            if(id.empty()) { err = "Enter a share ID or URL"; return false; }

            HttpResult r = HttpGet("https://shareapi.fastflood.org/get/" + id);
            if(!r.Ok())
            {
                err = r.code == 404 ? "The shared simulation link has expired or is invalid." : (r.error.empty() ? "Could not load the shared simulation." : r.error);
                return false;
            }
            try { raw = nlohmann::json::parse(r.body); }
            catch(...) { err = "Could not load the shared simulation."; return false; }
        }

        bool is_env = raw.is_object() && raw.contains("ff_share") && raw.contains("json_body");
        nlohmann::json jb = is_env ? raw["json_body"] : raw;
        std::string hz = is_env ? NormHazard(raw.value("hazard_type", "flood")) : "flood";
        std::string title = is_env ? raw.value("title", "") : "";
        std::string desc = is_env ? raw.value("description", "") : "";
        std::string name = !title.empty() ? title : (is_env ? raw.value("name", "Shared simulation") : "Shared simulation");

        std::vector<double> region;
        auto read_bbox = [&](const nlohmann::json & arr)
        {
            if(arr.is_array() && arr.size() == 4)
            {
                for(const auto & v : arr) if(v.is_number()) region.push_back(v.get<double>());
            }
        };
        if(is_env && raw.contains("region")) read_bbox(raw["region"]);
        if(region.size() != 4 && jb.is_object())
        {
            for(const char * k : {"autohazard", "autoforecast", "autoscenario", "autodem"})
            {
                if(jb.contains(k) && jb[k].is_object() && jb[k].contains("bbox"))
                {
                    read_bbox(jb[k]["bbox"]);
                    if(region.size() == 4) break;
                    region.clear();
                }
            }
        }

        // Reconstruct args_text for fh.exe
        std::ostringstream args;
        bool first = true;
        auto add_arg = [&](const std::string & k, const std::string & v)
        {
            if(v.empty()) return;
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

        std::string tool_id = HazardToToolId(hz, is_dyn);
        std::string local_id = RecordRun(tool_id, name, args.str(), region, jb);
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(auto & e : m_Entries)
            {
                if(e.id == local_id)
                {
                    e.share_id = id;
                    e.share_title = title;
                    e.share_description = desc;
                    e.share_url = id.empty() ? "" : ("https://global.fastflood.org" + HazardRoute(hz) + "?modelid=" + id);
                    out_entry = e;
                    break;
                }
            }
            SaveLocked();
        }
        return true;
    }
};

inline SimulationHistoryManager & GetSimulationHistory()
{
    return SimulationHistoryManager::Get();
}

#endif // SIMHISTORY_H

