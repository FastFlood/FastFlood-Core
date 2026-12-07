#ifndef DOCSDB_H
#define DOCSDB_H

/*
 * The documentation of FastHazard: pages for hazards, functions, tools and topics, with sections (text, items, tables,
 * images), examples of scripts or commands, links and related pages.
 *  - one source: the .json files of data/docs (the hazard pages are generated from the website, tools/docs/export_hazard_docs.mjs),
 *    built into the program by tools/docs/embed_docs.mjs (docsdb_data.h)
 *  - a docs folder next to the program adds pages or replaces pages with the same key (images are looked for in
 *    docs/images)
 *  - the signature and the one-line description of a function or tool are not repeated here: the interface takes them
 *    from the program and shows the page next to them
 * Keys: the name of a function or tool, hazard:<id>, topic:<name>, type names.
 */

#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <mutex>
#include "json/json.hpp"
#include "docsdb_data.h"
#include "../../util/platform/executablepath.h"

struct FHDocItem
{
    std::string title;
    std::string text;
    std::string code;
};

struct FHDocSection
{
    std::string header;
    std::string text;
    std::string image;                                // a file in docs/images (or a path)
    std::vector<FHDocItem> items;
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

struct FHDocExample
{
    std::string title;
    std::string text;
    std::string code;
    std::string language = "script";                  // script or cli
};

struct FHDocLink
{
    std::string title;
    std::string url;
};

struct FHDocPage
{
    std::string key;
    std::string kind;                                 // hazard, function, tool, topic, type
    std::string title;
    std::string subtitle;
    std::string badge;
    std::string summary;
    std::vector<FHDocSection> sections;
    std::vector<FHDocExample> examples;
    std::vector<FHDocLink> links;
    std::vector<std::string> see_also;
    std::string source;                               // built in, or the file
};

class FHDocsDB
{
public:
    static FHDocsDB & Get()
    {
        static FHDocsDB db;
        return db;
    }

    const FHDocPage * Find(const std::string & key) const
    {
        auto it = m_Pages.find(key);
        if(it != m_Pages.end())
        {
            return &it->second;
        }
        //(not case sensitive as a second try)
        std::string l = Lower(key);
        for(const auto & kv : m_Pages)
        {
            if(Lower(kv.first) == l) return &kv.second;
        }
        return nullptr;
    }

    std::vector<const FHDocPage *> Pages(const std::string & kind = "") const
    {
        std::vector<const FHDocPage *> r;
        for(const auto & kv : m_Pages)
        {
            if(kind.empty() || kv.second.kind == kind) r.push_back(&kv.second);
        }
        return r;
    }

    // pages whose title, summary or text has all words of the search
    std::vector<const FHDocPage *> Search(const std::string & text) const
    {
        std::vector<std::string> words;
        std::stringstream ss(Lower(text));
        std::string w;
        while(ss >> w) words.push_back(w);
        std::vector<std::pair<int,const FHDocPage *>> hits;
        for(const auto & kv : m_Pages)
        {
            const FHDocPage & p = kv.second;
            std::string head = Lower(p.key + " " + p.title + " " + p.subtitle);
            std::string body = Lower(p.summary);
            for(const FHDocSection & s : p.sections) body += " " + Lower(s.header + " " + s.text);
            int score = 0;
            bool all = true;
            for(const std::string & x : words)
            {
                if(head.find(x) != std::string::npos) score += 3;
                else if(body.find(x) != std::string::npos) score += 1;
                else all = false;
            }
            if(all && score > 0) hits.push_back({score,&p});
        }
        std::stable_sort(hits.begin(),hits.end(),[](const auto & a, const auto & b){ return a.first > b.first; });
        std::vector<const FHDocPage *> r;
        for(const auto & h : hits) r.push_back(h.second);
        return r;
    }

    // the file of an image of a page (empty: not found)
    std::string ImagePath(const std::string & image) const
    {
        if(image.empty())
        {
            return "";
        }
        std::error_code ec;
        std::vector<std::filesystem::path> c = {std::filesystem::path(image),m_Folder / "images" / image,std::filesystem::path(getExecutableDirectory()) / "data" / "docs" / "images" / image};
        for(const auto & p : c)
        {
            if(std::filesystem::exists(p,ec)) return p.string();
        }
        return "";
    }

    const std::vector<std::string> & Errors() const { return m_Errors; }
    std::string Folder() const { return m_Folder.string(); }

    // (re)reads the pages: the built in ones, then the docs folder next to the program
    void Load()
    {
        m_Pages.clear();
        m_Errors.clear();
        Parse(FHDocsDatabaseText(),"built in");
        m_Folder = std::filesystem::path(getExecutableDirectory()) / "docs";
        std::error_code ec;
        if(std::filesystem::is_directory(m_Folder,ec))
        {
            for(const auto & f : std::filesystem::directory_iterator(m_Folder,ec))
            {
                if(f.path().extension() != ".json") continue;
                std::ifstream in(f.path(),std::ios::binary);
                std::stringstream ss;
                ss << in.rdbuf();
                Parse(ss.str(),f.path().string());
            }
        }
    }

private:
    std::map<std::string,FHDocPage> m_Pages;
    std::vector<std::string> m_Errors;
    std::filesystem::path m_Folder;

    FHDocsDB()
    {
        Load();
    }

    static std::string Lower(std::string s)
    {
        for(char & c : s) c = (char)(std::tolower((unsigned char)(c)));
        return s;
    }

    static std::string Text(const nlohmann::json & j, const char * key)
    {
        auto it = j.find(key);
        return (it != j.end() && it->is_string())? it->get<std::string>() : std::string();
    }

    void Parse(const std::string & text, const std::string & source)
    {
        nlohmann::json j;
        try
        {
            j = nlohmann::json::parse(text);
        }catch(const std::exception & e)
        {
            m_Errors.push_back(source + ": " + e.what());
            return;
        }
        if(!j.contains("entries") || !j["entries"].is_array())
        {
            m_Errors.push_back(source + ": no entries");
            return;
        }
        for(const auto & ej : j["entries"])
        {
            try
            {
                FHDocPage p;
                p.key = Text(ej,"key");
                if(p.key.empty()) continue;
                p.kind = Text(ej,"kind");
                p.title = Text(ej,"title");
                p.subtitle = Text(ej,"subtitle");
                p.badge = Text(ej,"badge");
                p.summary = Text(ej,"summary");
                p.source = source;
                if(p.title.empty()) p.title = p.key;
                for(const auto & sj : ej.value("sections",nlohmann::json::array()))
                {
                    FHDocSection s;
                    s.header = Text(sj,"header");
                    s.text = Text(sj,"text");
                    s.image = Text(sj,"image");
                    for(const auto & ij : sj.value("items",nlohmann::json::array()))
                    {
                        s.items.push_back({Text(ij,"title"),Text(ij,"text"),Text(ij,"code")});
                    }
                    if(sj.contains("table") && sj["table"].is_object())
                    {
                        for(const auto & c : sj["table"].value("columns",nlohmann::json::array())) if(c.is_string()) s.columns.push_back(c.get<std::string>());
                        for(const auto & rj : sj["table"].value("rows",nlohmann::json::array()))
                        {
                            std::vector<std::string> row;
                            for(const auto & c : rj) row.push_back(c.is_string()? c.get<std::string>() : c.dump());
                            s.rows.push_back(row);
                        }
                    }
                    p.sections.push_back(s);
                }
                for(const auto & xj : ej.value("examples",nlohmann::json::array()))
                {
                    FHDocExample x;
                    x.title = Text(xj,"title");
                    x.text = Text(xj,"text");
                    x.code = Text(xj,"code");
                    std::string l = Text(xj,"language");
                    if(!l.empty()) x.language = l;
                    if(!x.code.empty()) p.examples.push_back(x);
                }
                for(const auto & lj : ej.value("links",nlohmann::json::array()))
                {
                    p.links.push_back({Text(lj,"title"),Text(lj,"url")});
                }
                for(const auto & sa : ej.value("see_also",nlohmann::json::array()))
                {
                    if(sa.is_string()) p.see_also.push_back(sa.get<std::string>());
                }
                m_Pages[p.key] = p;
            }catch(const std::exception & e)
            {
                m_Errors.push_back(source + ": " + e.what());
            }
        }
    }
};

#endif // DOCSDB_H
