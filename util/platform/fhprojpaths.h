#ifndef FHPROJPATHS_H
#define FHPROJPATHS_H

/*
 * Where PROJ finds its database (proj.db), for every program (fh, fhscript, fastflood and the other command line
 * programs): a folder is only used when the proj.db in it is one this PROJ can read (EPSG:4326 can be made from it), so
 * an old proj.db of another program (PROJ_LIB or PROJ_DATA of QGIS, PostGIS, an older GDAL, ...) is skipped instead of
 * making every coordinate system fail. Looked for, in this order:
 *   next to the program (and its proj, share/proj, ../share/proj, ../Resources/proj folders), PROJ_DATA, PROJ_LIB,
 *   the PROJ of the build (FH_PROJ_DATA_DIR of CMake: for programs run from the build folder), the working folder,
 *   and the usual folders of Homebrew and Linux.
 * The folder found is set for PROJ (the default context) and for GDAL (OSRSetPROJSearchPaths: GDAL has contexts of its
 * own). When none is found and PROJ works as it is (its own defaults), nothing is changed. Otherwise every coordinate
 * system fails: FHProjSetup returns false with a message that says what was tried.
 */

#include <string>
#include <vector>

struct FHProjSetupResult
{
    bool ok = false;               // EPSG:4326 can be made
    std::string folder;            // the folder set (empty: the defaults of PROJ were kept, or none works)
    std::string message;           // what was tried and why it did not work (empty when all went well)
};

// the folders that are tried, in order (only those that exist are returned)
std::vector<std::string> FHProjCandidateFolders();
// whether the proj.db of a folder is one this PROJ can read
bool FHProjFolderWorks(const std::string & folder);
// sets the folder of proj.db for PROJ and GDAL (once per program; again with force)
FHProjSetupResult FHProjSetup(bool force = false);

#endif // FHPROJPATHS_H
