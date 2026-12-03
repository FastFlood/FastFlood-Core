#ifndef AUTOCOMPLETER_H
#define AUTOCOMPLETER_H

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/widget.h>
#include <string>
#include <vector>
#include <stack>
#include "tuple"
#include "textdocument.h"
#include <utility>
#include "syntaxhighlighter.h"
#include <memory>  // for std::shared_ptr
#include "../../scripting/scriptparser.h"
#include "autocompleter.h"
#include "../common/threading/eventdispatcher.h"
#include "../common/object.h"
#include "../util/platform/fileutils.h"

// -----------------------------------------------------------------------------
// Tooltipper
// -----------------------------------------------------------------------------
class TextToolTipperI : public Object{
public:
    TextToolTipperI() {}
    virtual ~TextToolTipperI();

    // Thread-safe addition of a tooltip.
    void addTooltip(const std::string& key, const std::string& tooltipText,
                    const std::string& nameSpace = std::string()) {
        std::lock_guard<std::mutex> lock(dataMutex);
        tooltipData[nameSpace][key] = tooltipText;
    }

    // Thread-safe removal of a tooltip.
    void removeTooltip(const std::string& key, const std::string& nameSpace = std::string()) {
        std::lock_guard<std::mutex> lock(dataMutex);
        auto nsIt = tooltipData.find(nameSpace);
        if (nsIt != tooltipData.end()) {
            nsIt->second.erase(key);
        }
    }

    // Set the callback to be invoked (on the main thread) when a tooltip search completes.
    // The callback receives the tooltip text (or an empty string if not found).
    void setTooltipCallback(const std::function<void(const std::string&)>& callback) {
        std::lock_guard<std::mutex> lock(callbackMutex);
        onTooltipFound = callback;
    }

    // Asynchronous search for a tooltip by key.
    // The result is delivered via the onTooltipFound callback on the main thread.
    void searchAsync(const std::string& key, const std::string& nameSpace = std::string()) {
        auto resultPtr = std::make_shared<std::string>();
        DispatchEventToApp(
            // Background task: perform the lookup and store the result.
            [this, key, nameSpace, resultPtr]() {
                std::lock_guard<std::mutex> lock(dataMutex);
                auto nsIt = tooltipData.find(nameSpace);
                if (nsIt != tooltipData.end()) {
                    auto it = nsIt->second.find(key);
                    if (it != nsIt->second.end()) {
                        *resultPtr = it->second;
                    }
                }
            },
            // Completion task: call the callback with the result.
            [this, resultPtr]() {
                std::lock_guard<std::mutex> lock(callbackMutex);
                if (onTooltipFound) {
                    onTooltipFound(*resultPtr);
                }
            },
            true  // run completion on main thread.
        );
    }

private:
    std::shared_ptr<EventDispatcher> dispatcher;
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> tooltipData;
    std::mutex dataMutex;
    std::function<void(const std::string&)> onTooltipFound;
    std::mutex callbackMutex;
};

template<typename T>
inline std::vector<T> GetFirstOfPairList(const std::vector<std::pair<T,T>> &in)
{
    std::vector<T> ret;
    ret.reserve(in.size());
    for(size_t i = 0; i < in.size(); i++)
    {
        ret.push_back(in[i].first);
    }
    return ret;
}


// -----------------------------------------------------------------------------
// Autocompleter
// -----------------------------------------------------------------------------
class AutocompleterI : public Object{
public:
    AutocompleterI() {}
    virtual ~AutocompleterI();

    virtual inline void addSupplementSuggester(std::shared_ptr<AutocompleterI> suggester)
    {
        m_AddSuggester = suggester;
    }

    // Add a suggestion string to a namespace (thread-safe).
    virtual inline void addSuggestion(const std::string& suggestion, const std::string &description, const std::string& nameSpace = std::string()) {
        std::lock_guard<std::mutex> lock(dataMutex);
        auto& list = suggestions[nameSpace];

        list.push_back(std::pair<std::string,std::string>(suggestion,description));

    }

    virtual inline void ClearAll()
    {
        suggestions = {};
    }
    virtual inline void AddSuggestions(const std::vector<std::pair<std::string,std::string>> &list)
    {
        for(size_t i = 0; i < list.size(); i++)
        {
            addSuggestion(list[i].first,"",list[i].second);
        }
    }
    virtual inline void AddSuggestions(const std::vector<std::tuple<std::string,std::string,std::string>> &list)
    {
        for(size_t i = 0; i < list.size(); i++)
        {
            addSuggestion(std::get<0>(list[i]),std::get<2>(list[i]),std::get<1>(list[i]));
        }
    }
    // Remove a suggestion from a namespace (thread-safe).
    virtual inline void clearSuggestion(const std::string& nameSpace = std::string()) {
        std::lock_guard<std::mutex> lock(dataMutex);
        auto nsIt = suggestions.find(nameSpace);
        if (nsIt != suggestions.end()) {
            std::vector<std::pair<std::string,std::string>> &list = suggestions[nameSpace];
            list = {};
        }
    }


    // Remove a suggestion from a namespace (thread-safe).
    virtual inline void removeSuggestion(const std::string& suggestion, const std::string& nameSpace = std::string()) {
        std::lock_guard<std::mutex> lock(dataMutex);
        auto nsIt = suggestions.find(nameSpace);
        if (nsIt != suggestions.end()) {

            std::vector<std::pair<std::string,std::string>> &list  = suggestions[nameSpace];
            for(size_t i = list.size()-1; i > -1; i--)
            {
                if(list[i].first == suggestion)
                {
                    list.erase(list.begin() + i);
                }
            }
        }
    }

    // Set the callback to be called on the main thread when suggestions are found.
    // The callback receives a vector of matching suggestion strings.
    virtual inline void setResultsCallback(const std::function<void(const std::vector<std::pair<std::string,std::string>>&)>& callback) {
        std::lock_guard<std::mutex> lock(callbackMutex);
        onResults = callback;
    }
    virtual inline std::vector<std::pair<std::string,std::string>> search(const std::string& query, const std::string& nameSpace = std::string())
    {
        std::vector<std::pair<std::string,std::string>> res;
        std::lock_guard<std::mutex> lock(dataMutex);
        if(m_AddSuggester)
        {
            auto restemp =m_AddSuggester->search(query,nameSpace);
            for(size_t i = 0; i < restemp.size(); i++)
            {
                res.push_back(restemp[i]);
            }
        }
        auto nsIt = suggestions.find(nameSpace);
        if (nsIt != suggestions.end()) {
            const auto& list = nsIt->second;
            for (const auto& sug : list) {
                // Check if 'sug' starts with 'query'.
                if (sug.first.rfind(query, 0) == 0) {
                    res.push_back(sug);
                }
            }
        }
        return res;
    }

    // Asynchronous search for suggestions that start with the given query string.
    // The onResults callback is invoked on the main thread with the list of matches.
    virtual inline void searchAsync(const std::string& query, const std::string& nameSpace = std::string()) {
        auto resultsPtr = std::make_shared<std::vector<std::pair<std::string,std::string>>>();
        DispatchEventToApp(
            // Background task: collect matches.
            [this, query, nameSpace, resultsPtr]() {
                std::lock_guard<std::mutex> lock(dataMutex);
                if(m_AddSuggester)
                {
                    auto restemp =m_AddSuggester->search(query,nameSpace);
                    for(size_t i = 0; i < restemp.size(); i++)
                    {
                        resultsPtr->push_back(restemp[i]);
                    }
                }
                auto nsIt = suggestions.find(nameSpace);
                if (nsIt != suggestions.end()) {
                    const auto& list = nsIt->second;
                    for (const auto& sug : list) {
                        // Check if 'sug' starts with 'query'.
                        if (sug.first.rfind(query, 0) == 0) {
                            resultsPtr->push_back(sug);
                        }
                    }
                }
            },
            // Completion task: call the callback with the results.
            [this, resultsPtr]() {
                std::lock_guard<std::mutex> lock(callbackMutex);
                if (onResults) {
                    onResults(*resultsPtr);
                }
            },
            true  // run completion on main thread.
        );
    }

private:
    std::unordered_map<std::string, std::vector<std::pair<std::string,std::string>>> suggestions;
    std::mutex dataMutex;
    std::function<void(const std::vector<std::pair<std::string,std::string>>&)> onResults;
    std::mutex callbackMutex;
    std::shared_ptr<AutocompleterI> m_AddSuggester;
};


// -----------------------------------------------------------------------------
// Autocompleter
// -----------------------------------------------------------------------------
class FileSystemAutocompleter : public AutocompleterI{
private:
    FileWatchID m_Fwid;
    std::string m_folder;
    std::mutex m_DataMutex;
    std::vector<FileInfo> m_FileInfo;
public:
    FileSystemAutocompleter() {
    }

    virtual ~FileSystemAutocompleter();

    inline void SetFolder(const std::string & folder)
    {
        bool do_set =false;
        if(m_folder != folder)
        {
            do_set =true;
        }
        if(do_set)
        {
            m_folder =folder;
            m_DataMutex.lock();
            m_FileInfo = GetAllFilesInDir(m_folder);

            this->clearSuggestion();
            for(int i = 0; i < m_FileInfo.size(); i++)
            {
                this->addSuggestion(m_FileInfo[i].name,formatFileSize(m_FileInfo[i].size));
            }
            m_DataMutex.unlock();
        }

        RemoveFolderWatch(m_Fwid);
        m_Fwid =RegisterFolderWatch(m_folder,[&]()
        {
            m_DataMutex.lock();
            m_FileInfo = GetAllFilesInDir(m_folder);

            this->clearSuggestion();
            for(int i = 0; i < m_FileInfo.size(); i++)
            {
                this->addSuggestion(m_FileInfo[i].name,formatFileSize(m_FileInfo[i].size));
            }
            m_DataMutex.unlock();
        });
    }

};
#endif
#endif // AUTOCOMPLETER_H
