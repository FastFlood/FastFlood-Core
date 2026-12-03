#ifndef FILEINFO_H
#define FILEINFO_H


#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;

struct HumanReadable
{
    std::uintmax_t size{};

private:
    friend std::ostream& operator<<(std::ostream& os, HumanReadable hr)
    {
        int o{};
        double mantissa = hr.size;
        for (; mantissa >= 1024.; mantissa /= 1024., ++o);
        os << std::ceil(mantissa * 10.) / 10. << "BKMGTPE"[o];
        return o ? os << "B (" << hr.size << ')' : os;
    }
};

inline std::uintmax_t GetFileSize(std::string file)
{
    try
    {
        return fs::file_size(file);
    }catch (fs::filesystem_error& e)
    {
        return 0;
    }
}

inline std::string GetFileSizeString(std::string file)
{
    std::ostringstream stream;
    stream << HumanReadable{GetFileSize(file)};
    return  stream.str();


}

inline double GetFileSizeMB(std::string file)
{
    return ((double)(GetFileSize(file)))/1000000.0;
}

#endif // FILEINFO_H
