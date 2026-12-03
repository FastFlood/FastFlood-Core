#ifndef FHSCRIPTTRUST_H
#define FHSCRIPTTRUST_H

/*
 * Where a script comes from: the scripts that were written or trusted on this computer, and the scripts from elsewhere
 *
 * A script is a program: it can read, change and delete files, download, and start the hazard models. A script from
 * elsewhere (an e-mail, a download, another computer or person) is shown with a warning before it is opened, and run
 * only after the user confirms it.
 *
 *  - Known: the scripts saved in the editor of FastHazard on this computer, and the scripts the user trusted, by the
 *    SHA-256 of their text (line ends left out) in <home>/FastHazard/trusted_scripts.txt (a line per script: the hash, a
 *    tab and the path where it was). Text that is known is trusted wherever the file is.
 *  - Built in: the example scripts of the program (its data folder), unless they were downloaded.
 *  - From elsewhere:
 *      downloaded      Windows marks downloaded files (Zone.Identifier, with the address it came from), macOS too
 *                      (com.apple.quarantine), and browsers on Linux (user.xdg.origin.url);
 *      changed         a known script whose file was changed outside FastHazard since it was saved or trusted here;
 *      unknown         any other script: not written or trusted on this computer.
 *  - Included files (#include "file.as") are checked as well: a trusted script that includes a script from elsewhere is
 *    asked about before it runs.
 * The command line (fh -run, fhscript) runs the script it is given: the user chose it there (and scheduled tasks run
 * that way).
 */

#include <string>
#include <vector>
#include <set>
#include <map>
#include <mutex>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <openssl/evp.h>
#include "fhunicode.h"
#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#elif defined(__APPLE__) || defined(__linux__)
    #include <sys/xattr.h>
#endif

namespace fhtrust
{

namespace fs = std::filesystem;

// where a script comes from
struct Origin
{
    bool foreign = false;      // from elsewhere: warn before opening, confirm before running
    std::string reason;        // why, as a sentence (empty when not foreign)
    std::string file;          // the file that is from elsewhere (the script, or a file it includes)
};

// the text of a script as it is compared: without carriage returns and without white space at the end
inline std::string Normal(const std::string & text)
{
    std::string s;
    s.reserve(text.size());
    for(char c : text)
    {
        if(c != '\r') s += c;
    }
    while(!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
    {
        s.pop_back();
    }
    return s;
}

// the SHA-256 of the text of a script (hexadecimal)
inline std::string Hash(const std::string & text)
{
    std::string s = Normal(text);
    unsigned char h[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    if(EVP_Digest(s.data(),s.size(),h,&n,EVP_sha256(),nullptr) != 1)
    {
        return std::string();
    }
    static const char * hex = "0123456789abcdef";
    std::string out;
    for(unsigned int i = 0; i < n; i++)
    {
        out += hex[h[i] >> 4];
        out += hex[h[i] & 15];
    }
    return out;
}

// a path in one spelling, to compare paths
inline std::string Key(const std::string & path)
{
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::absolute(fhutf8::U8Path(path),ec),ec);
    std::string k = fhutf8::PathText(p.lexically_normal());
#if defined(_WIN32)
    k = fhutf8::ToLower(k);
    for(char & c : k) if(c == '/') c = '\\';
#endif
    return k;
}

inline std::string ReadText(const std::string & path, bool & ok)
{
    std::ifstream f(fhutf8::U8Path(path),std::ios::binary);
    ok = f.good();
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// the scripts known on this computer
class Store
{
public:

    static Store & Get()
    {
        static Store s;
        return s;
    }

    // the file of the known scripts: <home>/FastHazard/trusted_scripts.txt
    static fs::path File()
    {
        const char * h = std::getenv("USERPROFILE");
        if(h == nullptr || *h == 0) h = std::getenv("HOME");
        return fhutf8::U8Path(h != nullptr? h : ".") / "FastHazard" / "trusted_scripts.txt";
    }

    bool Known(const std::string & hash)
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        Load();
        return !hash.empty() && m_Hashes.count(hash) > 0;
    }

    // the hash of the text last saved or trusted at a path (empty when the path is not known)
    std::string HashAt(const std::string & path)
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        Load();
        auto it = m_Paths.find(Key(path));
        return it == m_Paths.end()? std::string() : it->second;
    }

    // the text (saved at path, or trusted there) as known
    void Add(const std::string & text, const std::string & path)
    {
        std::string hash = Hash(text);
        if(hash.empty())
        {
            return;
        }
        std::lock_guard<std::mutex> l(m_Mutex);
        Load();
        std::string key = path.empty()? std::string() : Key(path);
        bool same = m_Hashes.count(hash) > 0 && (key.empty() || (m_Paths.count(key) > 0 && m_Paths[key] == hash));
        if(same)
        {
            return;
        }
        m_Hashes.insert(hash);
        if(!key.empty())
        {
            m_Paths[key] = hash;
        }
        std::error_code ec;
        fs::create_directories(File().parent_path(),ec);
        std::ofstream f(File(),std::ios::binary | std::ios::app);
        f << hash << '\t' << key << '\n';
    }

private:

    std::mutex m_Mutex;
    bool m_Loaded = false;
    std::set<std::string> m_Hashes;
    std::map<std::string,std::string> m_Paths;   // the path (Key) and the hash of the last text known there

    void Load()
    {
        if(m_Loaded)
        {
            return;
        }
        m_Loaded = true;
        std::ifstream f(File(),std::ios::binary);
        std::string line;
        while(std::getline(f,line))
        {
            if(!line.empty() && line.back() == '\r') line.pop_back();
            size_t t = line.find('\t');
            std::string hash = line.substr(0,t);
            if(hash.size() != 64)
            {
                continue;
            }
            m_Hashes.insert(hash);
            if(t != std::string::npos && t + 1 < line.size())
            {
                m_Paths[line.substr(t + 1)] = hash;
            }
        }
    }
};

// where a downloaded file came from, as the system marked it (empty: not marked as downloaded)
inline std::string DownloadedFrom(const std::string & path)
{
#if defined(_WIN32)
    //(the Mark of the Web: an alternate data stream of the file)
    std::wstring w = fhutf8::U8Path(path).wstring() + L":Zone.Identifier";
    HANDLE h = CreateFileW(w.c_str(),GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(h == INVALID_HANDLE_VALUE)
    {
        return std::string();
    }
    std::string text;
    char buf[1024];
    DWORD n = 0;
    while(text.size() < 16384 && ReadFile(h,buf,sizeof(buf),&n,nullptr) && n > 0)
    {
        text.append(buf,n);
    }
    CloseHandle(h);
    int zone = -1;
    std::string host, referrer;
    std::istringstream is(text);
    std::string line;
    while(std::getline(is,line))
    {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        if(line.rfind("ZoneId=",0) == 0) zone = std::atoi(line.c_str() + 7);
        else if(line.rfind("HostUrl=",0) == 0) host = line.substr(8);
        else if(line.rfind("ReferrerUrl=",0) == 0) referrer = line.substr(12);
    }
    //(0 is this computer, 1 the local network, 2 trusted sites, 3 the internet, 4 restricted sites)
    if(zone <= 0)
    {
        return std::string();
    }
    std::string from = !host.empty()? host : referrer;
    std::string where = zone == 1? "the local network" : "the internet";
    return from.empty()? where : where + " (" + from + ")";
#elif defined(__APPLE__) || defined(__linux__)
    std::string p = fhutf8::PathText(fhutf8::U8Path(path));
    char buf[2048];
#if defined(__APPLE__)
    ssize_t n = getxattr(p.c_str(),"com.apple.quarantine",buf,sizeof(buf) - 1,0,0);
    if(n >= 0)
    {
        return "the internet (marked by macOS)";
    }
#else
    ssize_t n = getxattr(p.c_str(),"user.xdg.origin.url",buf,sizeof(buf) - 1);
    if(n > 0)
    {
        buf[n] = 0;
        return "the internet (" + std::string(buf) + ")";
    }
    n = getxattr(p.c_str(),"user.xdg.referrer.url",buf,sizeof(buf) - 1);
    if(n > 0)
    {
        buf[n] = 0;
        return "the internet (" + std::string(buf) + ")";
    }
#endif
    return std::string();
#else
    (void)(path);
    return std::string();
#endif
}

// true when path is in the folder dir (or below it)
inline bool Within(const std::string & path, const std::string & dir)
{
    if(dir.empty())
    {
        return false;
    }
    std::string p = Key(path), d = Key(dir);
    if(d.empty() || p.size() <= d.size())
    {
        return false;
    }
    char sep = p[d.size()];
    return p.compare(0,d.size(),d) == 0 && (sep == '/' || sep == '\\' || d.back() == '/' || d.back() == '\\');
}

// the origin of the script at path with the text (as read from the file); builtin: the folder of the scripts of the
// program
inline Origin OfFile(const std::string & path, const std::string & text, const std::string & builtin)
{
    Origin o;
    o.file = path;
    std::string hash = Hash(text);
    if(Store::Get().Known(hash))
    {
        return o;
    }
    std::string name = fhutf8::PathText(fhutf8::U8Path(path).filename());
    std::string dl = DownloadedFrom(path);
    if(!dl.empty())
    {
        o.foreign = true;
        o.reason = name + " was downloaded from " + dl + ".";
        return o;
    }
    if(Within(path,builtin))
    {
        return o;
    }
    o.foreign = true;
    std::string known = Store::Get().HashAt(path);
    if(!known.empty())
    {
        o.reason = name + " was changed outside FastHazard since it was saved or trusted here.";
    }else
    {
        o.reason = name + " was not written or trusted in FastHazard on this computer (it may come from another computer, program or person).";
    }
    return o;
}

// the files that a script includes (#include "file"), as written
inline std::vector<std::string> Includes(const std::string & text)
{
    std::vector<std::string> v;
    std::istringstream is(text);
    std::string line;
    while(std::getline(is,line))
    {
        size_t a = line.find_first_not_of(" \t");
        if(a == std::string::npos || line.compare(a,8,"#include") != 0)
        {
            continue;
        }
        size_t q1 = line.find('"',a + 8);
        size_t q2 = q1 == std::string::npos? std::string::npos : line.find('"',q1 + 1);
        if(q2 != std::string::npos)
        {
            v.push_back(line.substr(q1 + 1,q2 - q1 - 1));
        }
    }
    return v;
}

// the first file that a script includes (also through other included files) that is from elsewhere; the included
// files are looked for in the folders (the folder of the script, the working folder)
inline Origin OfIncludes(const std::string & text, const std::vector<std::string> & folders, const std::string & builtin)
{
    std::set<std::string> seen;
    std::function<Origin(const std::string &,const std::vector<std::string> &,int)> walk;
    walk = [&](const std::string & t, const std::vector<std::string> & dirs, int depth) -> Origin
    {
        if(depth > 16)
        {
            return Origin();
        }
        for(const std::string & inc : Includes(t))
        {
            std::error_code ec;
            std::string found;
            fs::path ip = fhutf8::U8Path(inc);
            if(ip.is_absolute())
            {
                if(fs::is_regular_file(ip,ec)) found = inc;
            }else
            {
                for(const std::string & d : dirs)
                {
                    if(d.empty()) continue;
                    fs::path c = fhutf8::U8Path(d) / ip;
                    if(fs::is_regular_file(c,ec)) { found = fhutf8::PathText(c); break; }
                }
            }
            if(found.empty() || !seen.insert(Key(found)).second)
            {
                continue;
            }
            bool ok = false;
            std::string it = ReadText(found,ok);
            if(!ok)
            {
                continue;
            }
            Origin o = OfFile(found,it,builtin);
            if(o.foreign)
            {
                o.reason = "It includes " + fhutf8::PathText(fhutf8::U8Path(found).filename()) + ": " + o.reason;
                return o;
            }
            std::vector<std::string> next = dirs;
            next.insert(next.begin(),fhutf8::PathText(fhutf8::U8Path(found).parent_path()));
            Origin deeper = walk(it,next,depth + 1);
            if(deeper.foreign)
            {
                return deeper;
            }
        }
        return Origin();
    };
    return walk(text,folders,0);
}

} // namespace fhtrust

#endif // FHSCRIPTTRUST_H
