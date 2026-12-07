#ifndef GENERICCRS_H
#define GENERICCRS_H

#include <string>

// The name given to the coordinate system of a map that has none (a grid of cells without a place on the earth).
inline constexpr const char * FH_GENERIC_CRS = "FH_GENERIC";

// True for a map without a coordinate system: no name, FH_GENERIC_CRS, or "LISEM_GENERIC", the name that older versions
// wrote into project and map files (kept so these files still open as they did).
inline bool IsGenericCRSName(const std::string & name)
{
    return name.empty() || name == FH_GENERIC_CRS || name == "LISEM_GENERIC";
}

#endif // GENERICCRS_H
