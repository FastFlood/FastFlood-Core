#ifndef SCENARIOLINK_H
#define SCENARIOLINK_H

/*
 * Links to hazard scenarios of the platform (www.fastflood.org, global.fastflood.org: flood, landslide, wind, heat,
 * drought, fire, coast, noise, erosion), and of this program:
 *
 *   https://global.fastflood.org/fastslide?modelid=AbC123      a scenario shared on the website (shareapi.fastflood.org)
 *   https://global.fastflood.org/?modeljson=%7B...%7D          a scenario in the link itself (the request of the model)
 *   fasthazard://open?modelid=AbC123                           the same, to open in this program (the website's
 *                                                              "Open in FastHazard"; registered by fhlinkhandler.h)
 *   AbC123                                                     the id alone
 *
 * Parse gives the id or the scenario of any of these, and refuses everything else (other sites, ids with other
 * characters than letters, digits, - and _): a link comes from elsewhere (a browser, the clipboard, the command line)
 * and only says which shared scenario to fetch, never where from. Used by the history of simulations (simhistory.h),
 * the command line of fh (-open, or a link as its argument), pasting on the map and the web version (?modelid=).
 */

#include <string>
#include <cctype>
#include <cstdlib>

namespace fhlink
{

constexpr const char * kScheme = "fasthazard";
constexpr const char * kSiteHost = "global.fastflood.org";
constexpr const char * kShareApi = "https://shareapi.fastflood.org";

struct Parsed
{
    enum class Kind { None, ShareId, ModelJson };
    Kind kind = Kind::None;
    std::string id;         // ShareId: the id of the shared scenario
    std::string json;       // ModelJson: the scenario (decoded)
    std::string route;      // the page of the hazard on the website, when the link had one (/fastslide); else empty
    bool Ok() const { return kind != Kind::None; }
};

inline std::string PercentDecode(const std::string & in)
{
    std::string out;
    out.reserve(in.size());
    for(size_t i = 0; i < in.size(); i++)
    {
        if(in[i] == '%' && i + 2 < in.size() && std::isxdigit((unsigned char)in[i + 1]) && std::isxdigit((unsigned char)in[i + 2]))
        {
            out.push_back((char)std::strtol(in.substr(i + 1,2).c_str(),nullptr,16));
            i += 2;
        }else if(in[i] == '+')
        {
            out.push_back(' ');
        }else
        {
            out.push_back(in[i]);
        }
    }
    return out;
}

inline std::string PercentEncode(const std::string & in)
{
    static const char * hex = "0123456789ABCDEF";
    std::string out;
    for(unsigned char ch : in)
    {
        if(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~')
        {
            out.push_back((char)ch);
        }else
        {
            out.push_back('%');
            out.push_back(hex[ch >> 4]);
            out.push_back(hex[ch & 15]);
        }
    }
    return out;
}

// an id of the share service: 3 to 64 letters, digits, - or _ (it becomes part of the address that is fetched)
inline bool ValidId(const std::string & id)
{
    if(id.size() < 3 || id.size() > 64)
    {
        return false;
    }
    for(unsigned char ch : id)
    {
        if(!(std::isalnum(ch) || ch == '-' || ch == '_'))
        {
            return false;
        }
    }
    return true;
}

inline std::string Trim(const std::string & s)
{
    size_t a = s.find_first_not_of(" \t\r\n\"'<>");
    if(a == std::string::npos)
    {
        return "";
    }
    size_t b = s.find_last_not_of(" \t\r\n\"'<>");
    return s.substr(a,b - a + 1);
}

// the value of a parameter of the query (?a=1&b=2), percent decoded; empty when it is not there
inline std::string QueryValue(const std::string & url, const std::string & key)
{
    size_t q = url.find('?');
    if(q == std::string::npos)
    {
        return "";
    }
    size_t end = url.find('#',q);
    std::string query = url.substr(q + 1,end == std::string::npos? std::string::npos : end - q - 1);
    size_t pos = 0;
    while(pos <= query.size())
    {
        size_t amp = query.find('&',pos);
        std::string part = query.substr(pos,amp == std::string::npos? std::string::npos : amp - pos);
        size_t eq = part.find('=');
        if(eq != std::string::npos && part.substr(0,eq) == key)
        {
            return PercentDecode(part.substr(eq + 1));
        }
        if(amp == std::string::npos)
        {
            break;
        }
        pos = amp + 1;
    }
    return "";
}

inline std::string Lower(std::string s)
{
    for(char & ch : s) ch = (char)std::tolower((unsigned char)ch);
    return s;
}

// the host of an http(s) address (lower case, without port), else empty
inline std::string HostOf(const std::string & url)
{
    std::string low = Lower(url);
    size_t p = low.rfind("https://",0) == 0? 8 : (low.rfind("http://",0) == 0? 7 : std::string::npos);
    if(p == std::string::npos)
    {
        return "";
    }
    size_t e = low.find_first_of("/?#",p);
    std::string host = low.substr(p,e == std::string::npos? std::string::npos : e - p);
    size_t at = host.rfind('@');
    if(at != std::string::npos) host = host.substr(at + 1);     // (no user@: https://fastflood.org@evil.com)
    size_t colon = host.find(':');
    if(colon != std::string::npos) host = host.substr(0,colon);
    return host;
}

inline bool PlatformHost(const std::string & host)
{
    const std::string d = "fastflood.org";
    return host == d || (host.size() > d.size() && host.compare(host.size() - d.size(),d.size(),d) == 0 && host[host.size() - d.size() - 1] == '.');
}

inline Parsed Parse(const std::string & text)
{
    Parsed r;
    std::string s = Trim(text);
    if(s.empty() || s.size() > 100000)
    {
        return r;
    }
    std::string low = Lower(s);
    std::string scheme = std::string(kScheme) + ":";
    bool app = low.rfind(scheme,0) == 0;
    bool web = !app && PlatformHost(HostOf(s));
    if(!app && !web)
    {
        //the id alone
        if(ValidId(s))
        {
            r.kind = Parsed::Kind::ShareId;
            r.id = s;
        }
        return r;
    }
    if(web)
    {
        //(the path of the page: the hazard)
        size_t p = s.find("://");
        size_t slash = s.find('/',p + 3);
        if(slash != std::string::npos)
        {
            size_t e = s.find_first_of("?#",slash);
            std::string path = s.substr(slash,e == std::string::npos? std::string::npos : e - slash);
            if(path.size() > 1 && path.size() < 40 && path.find_first_not_of("/abcdefghijklmnopqrstuvwxyz-") == std::string::npos)
            {
                r.route = path;
            }
        }
    }
    std::string id = QueryValue(s,"modelid");
    if(id.empty() && app)
    {
        //fasthazard://open/AbC123
        size_t open = low.find("://open/");
        if(open != std::string::npos)
        {
            id = s.substr(open + 8);
            size_t e = id.find_first_of("?#/");
            if(e != std::string::npos) id = id.substr(0,e);
        }
    }
    if(!id.empty())
    {
        if(ValidId(id))
        {
            r.kind = Parsed::Kind::ShareId;
            r.id = id;
        }
        return r;
    }
    std::string mj = QueryValue(s,"modeljson");
    if(!mj.empty() && mj.front() == '{')
    {
        r.kind = Parsed::Kind::ModelJson;
        r.json = mj;
    }
    return r;
}

// does the text look like a link to a scenario (an address or fasthazard:, not the id alone: pasting a word on the
// map must not open anything)
inline bool IsLink(const std::string & text)
{
    std::string s = Trim(text);
    return s.find(':') != std::string::npos && Parse(s).Ok();
}

// the page of a shared scenario on the website (route: /fastslide, or / for floods)
inline std::string WebUrl(const std::string & route, const std::string & id)
{
    return std::string("https://") + kSiteHost + (route.empty()? std::string("/") : route) + "?modelid=" + PercentEncode(id);
}

// the link that opens a shared scenario in this program
inline std::string AppUrl(const std::string & id)
{
    return std::string(kScheme) + "://open?modelid=" + PercentEncode(id);
}

// the address of a shared scenario at the share service (only for a valid id)
inline std::string ApiUrl(const std::string & id)
{
    return ValidId(id)? std::string(kShareApi) + "/get/" + id : std::string();
}

} // namespace fhlink

#endif // SCENARIOLINK_H
