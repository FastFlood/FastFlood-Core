#ifndef GEOPROJECTIONDB_H
#define GEOPROJECTIONDB_H

#include "../common/defines.h"

#if FF_HAS_VISUAL

#include <string>
#include "../util/table.h"

// The projected coordinate systems of EPSG: the code, the name and the parameters of each. The text of 800 kB is in
// geoprojectiondb.cpp, so a program has it once, and only a program that asks for it. It is read at the first call.
const Table & CRSTable();

#endif
#endif // GEOPROJECTIONDB_H
