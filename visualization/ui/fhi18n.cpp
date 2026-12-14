#include "fhi18n.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../util/platform/fhplatform.h"
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <cstring>

namespace fhi18n
{

// the table of translations (fhi18n_tables.cpp): rows of English and the languages in the order of Languages() after it
struct Row { const char * t[9]; };
const Row * TableRows(size_t & count);

const std::vector<Language> & Languages()
{
    static const std::vector<Language> l = {{"en","English"},{"nl","Nederlands"},{"de","Deutsch"},{"fr","Fran\xc3\xa7" "ais"},{"es","Espa\xc3\xb1ol"},
                                            {"pt","Portugu\xc3\xaas"},{"it","Italiano"},{"zh","\xe4\xb8\xad\xe6\x96\x87"},{"ja","\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e"}};
    return l;
}

namespace
{
std::mutex g_Mutex;
std::string g_Code;
bool g_Init = false;
// English to the language of the interface (the strings live here, so the pointers stay)
std::unordered_map<std::string,std::string> g_Map;

void Load(const std::string & code)
{
    g_Map.clear();
    g_Code = code;
    int col = -1;
    const std::vector<Language> & ls = Languages();
    for(size_t i = 0; i < ls.size(); i++) if(code == ls[i].code) col = (int)(i);
    if(col <= 0) return;
    size_t n = 0;
    const Row * rows = TableRows(n);
    for(size_t i = 0; i < n; i++) if(rows[i].t[col] != nullptr && rows[i].t[col][0] != 0) g_Map[rows[i].t[0]] = rows[i].t[col];
    // the translations of the user
    std::filesystem::path f = fhplatform::SettingsDir(false) / "translations" / (code + ".json");
    std::error_code ec;
    if(std::filesystem::exists(f,ec))
    {
        std::ifstream in(f,std::ios::binary);
        nlohmann::json j = nlohmann::json::parse(in,nullptr,false);
        if(j.is_object()) for(auto it = j.begin(); it != j.end(); ++it) if(it.value().is_string()) g_Map[it.key()] = it.value().get<std::string>();
    }
}

void Init()
{
    if(g_Init) return;
    g_Init = true;
    std::string c = GeneralSettingsManager::getInstance().getSetting<std::string>("Language","en");
    Load(c.empty()? "en" : c);
}
}

const std::string & Current()
{
    std::lock_guard<std::mutex> lock(g_Mutex);
    Init();
    return g_Code;
}

void Set(const std::string & code, bool keep)
{
    std::lock_guard<std::mutex> lock(g_Mutex);
    g_Init = true;
    Load(code);
    if(keep) GeneralSettingsManager::getInstance().setSetting<std::string>("Language",code);
}

const char * Tr(const char * en)
{
    if(en == nullptr || en[0] == 0) return en;
    std::lock_guard<std::mutex> lock(g_Mutex);
    Init();
    if(g_Map.empty()) return en;
    auto it = g_Map.find(en);
    return it != g_Map.end()? it->second.c_str() : en;
}

std::string Label(const char * label, bool widget)
{
    if(label == nullptr) return std::string();
    std::string s = label;
    // the id after ##: kept as it is
    std::string id;
    size_t h = s.find("##");
    if(h != std::string::npos) { id = s.substr(h); s = s.substr(0,h); }
    // an icon before the words: the characters of the private use area, U+E000 to U+F8FF, three bytes EE..EF in UTF-8
    std::string pre;
    size_t i = 0;
    while(i + 2 < s.size() && ((unsigned char)(s[i]) == 0xEE || (unsigned char)(s[i]) == 0xEF)) i += 3;
    while(i < s.size() && s[i] == ' ') i++;
    pre = s.substr(0,i);
    std::string words = s.substr(i);
    // spaces after the words, as some labels have
    size_t e = words.find_last_not_of(' ');
    std::string post = e == std::string::npos? std::string() : words.substr(e + 1);
    if(e != std::string::npos) words = words.substr(0,e + 1);
    if(words.empty()) return label;
    const char * t = Tr(words.c_str());
    if(t == words.c_str()) return label;
    // a translated label keeps the English as its id when it had none, so the widget is the same in every language
    if(id.empty() && widget) id = "###" + words;
    return pre + t + post + id;
}

}
