#ifndef FFIO_H
#define FFIO_H

#include <string>
#include "../geospatial/shape/shapefile.h"
#include "iogdal.h"
#include "iogdalshape.h"
#include "../web/download.h"
#include "proj.h"
#include <fstream>
#include <iostream>
#include <sstream> //std::stringstream
#include <regex>
#include <cctype>

namespace fs = std::filesystem;

// -----------------------------------------------------------------------------
// Convert a wildcard pattern to a regular expression string.
// This function converts '*' to ".*", '?' to '.', and escapes other regex–special
// characters so that a pattern like "*.tif" becomes a regex that matches any file
// whose name ends with ".tif".
//
// Note: This is a simple implementation and may need adjustment for more complex
// patterns.
inline std::string wildcardToRegex(const std::string& pattern) {
    std::string regexStr;
    regexStr.push_back('^'); // start-of-string anchor
    for (char ch : pattern) {
        switch (ch) {
            case '*':
                regexStr.append(".*");
                break;
            case '?':
                regexStr.push_back('.');
                break;
            // Escape special regex characters.
            case '.': case '+': case '(': case ')': case '^':
            case '$': case '|': case '{': case '}': case '[':
            case ']': case '\\':
                regexStr.push_back('\\');
                regexStr.push_back(ch);
                break;
            default:
                regexStr.push_back(ch);
                break;
        }
    }
    regexStr.push_back('$'); // end-of-string anchor
    return regexStr;
}

// -----------------------------------------------------------------------------
// Returns a vector of full paths (as std::string) for all files in the given
// directory (non-recursive). Only regular files are included.
inline std::vector<std::string> getAllFilesInDirectory(const std::string& directoryPath) {
    std::vector<std::string> files;

    // Use a directory_iterator to iterate through the directory.
    for (const auto& entry : fs::directory_iterator(directoryPath)) {
        if (entry.is_regular_file()) {
            files.push_back(entry.path().string());
        }
    }
    return files;
}

// -----------------------------------------------------------------------------
// Returns a vector of full paths (as std::string) for all files in the given
// directory (non-recursive) that match the provided wildcard pattern.
// For example, pattern "*.tif" matches all files with a ".tif" extension.
inline std::vector<std::string> getFilesInDirectoryMatching(const std::string& directoryPath,
                                                     const std::string& wildcardPattern) {
    std::vector<std::string> files;
    std::string regexPattern = wildcardToRegex(wildcardPattern);
    std::regex re(regexPattern, std::regex::icase); // case-insensitive match

    for (const auto& entry : fs::directory_iterator(directoryPath)) {
        if (entry.is_regular_file()) {
            // Get only the filename portion (without the directory path)
            std::string filename = entry.path().filename().string();
            if (std::regex_match(filename, re)) {
                files.push_back(entry.path().string());
            }
        }
    }
    return files;
}

inline bool DoesFileExist(const std::string& filepath) {
    return std::filesystem::exists(filepath) && std::filesystem::is_regular_file(filepath);
}

inline std::string ReadFileToString(std::string filepath)
{
    std::ifstream inFile;
    inFile.open(filepath); //open the input file

    std::stringstream strStream;
    strStream << inFile.rdbuf(); //read the file
    std::string str = strStream.str(); //str holds the content of the file

    return str;
}

inline ShapeFile * GetShapeFileFromFileURLorData(std::string data_or_url)
{
    //get the data
    ShapeFile * s = nullptr;

    FF::coutI << "Read vector file from: " << data_or_url << std::endl;
    //is it a url?
    if(data_or_url.size() > 1)
    {
        if(data_or_url[0] == '{')
        {
            //std::ifstream t(data_or_url);
            //if(t.is_open())
            {
                //std::stringstream buffer;
                //data_or_url = buffer.str();
                return LoadVectorFromString(data_or_url);
            }
        }else
        {
            if(data_or_url.rfind("http",0) == 0)
            {
                std::vector<std::optional<std::string>> data = DownloadFileStringAndWait({data_or_url},{""},[](){});
                if(data.size() > 0)
                {
                    if(data[0])
                    {
                        s = LoadVectorFromString(data[0].value());
                    }
                }

            }else
            {
                //read the file contents
                s = LoadVector(data_or_url);

            }
        }
    }else
    {
        FF::cout << "Invalid barrier shape data " << std::endl;

        return nullptr;
    }

    if(s == nullptr)
    {
        if(data_or_url.size() > 0)
        {
            if(data_or_url[0] != '{')
            {
                FF::cout << "Could not load barrier shapes (GeoJSON or other format) at: " << std::endl;
            }else
            {
                FF::cout << "Could not parse barrier shapes (GeoJSON)" << std::endl;
            }
        }else
        {
            FF::cout << "Could not parse barrier shapes (GeoJSON)" << std::endl;
        }
        return nullptr;
    }

    if(s->GetShapeCount() == 0)
    {
        FF::cout << "No features found in GeoJSON file, perhaps invalid formatting (continuing simulation)" << std::endl;
    }

    return s;
}



inline void SaveMapTimeStep(int i_rep, GeoMapf * map, std::string input_out_dir,std::string name, std::string extra = "")
{
    std::string ff_input_whout_t = name;
    if(ff_input_whout_t.size() > 4)
    {
        if(ff_input_whout_t[ff_input_whout_t.size()-4] == '.')
        {
            ff_input_whout_t.insert(ff_input_whout_t.size()-4,"_" + std::to_string(i_rep) + extra);
        }else
        {
            ff_input_whout_t += "_"+std::to_string(i_rep) + extra;
        }
    }else
    {
        ff_input_whout_t += "_" +std::to_string(i_rep) + extra;
    }
    //add history step
    writeRaster(*map,input_out_dir +ff_input_whout_t);
}

#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <string>

inline void SaveFileToDisk(const std::string& path,
                           const std::string& text,
                           bool overwrite = true)
{
    namespace fs = std::filesystem;
    fs::path p{path};

    // 1.  Ensure the parent directory exists.
    if (p.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);   // no‑op if it exists
        if (ec)
            throw std::runtime_error("SaveFileToDisk: cannot create directories for \"" +
                                     path + "\" – " + ec.message());
    }

    // 2.  Refuse to overwrite when requested.
    if (!overwrite && fs::exists(p))
        throw std::runtime_error("SaveFileToDisk: file already exists – \"" +
                                 path + "\"");

    // 3.  Open file (truncate guarantees a clean write).
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("SaveFileToDisk: cannot open \"" + path + "\"");

    // 4.  Write the buffer atomically.
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out)
        throw std::runtime_error("SaveFileToDisk: write failure for \"" + path + "\"");
}


#endif // FFIO_H
