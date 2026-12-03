#ifndef FHRECENT_H
#define FHRECENT_H

/*
 * What the start window offers to open again:
 *  - the recent projects and files (recent.json next to the program), newest first; files that are outputs of runs or
 *    in the temporary folder are left out (FHIsTemporaryOutput)
 *  - small pictures of them (thumbnails/<hash>.png): of a file drawn from the file itself (a raster stretched with a
 *    colour ramp, or a colour image; the lines and points of shapes), in the background; of a project the map as it
 *    was saved or opened (FHShell asks the window for it)
 *  - the last session: the files that were on the map when the program closed (or a minute before), also when they
 *    were never saved as a project, but not the outputs of runs (session/last_session.fhproj, with its picture)
 */

#include <string>
#include <vector>

struct FHRecentEntry
{
    std::string path;
    long long time = 0;          // when it was opened or saved last (seconds since 1970)
};

// the recent projects ("projects") or files ("files"), newest first
std::vector<FHRecentEntry> FHRecent(const std::string & kind);
void FHRecentAdd(const std::string & kind, const std::string & path);
void FHRecentForget(const std::string & kind, const std::string & path);

// a file that was opened: a recent file (with a picture made in the background), unless it is an output or remote
void FHRecentFileOpened(const std::string & path);

// is a file an output of a run, or in the temporary folder (not offered again, not kept in the session)
bool FHIsTemporaryOutput(const std::string & path);

// the picture of a project or file (it may not be there yet)
std::string FHThumbnailPath(const std::string & path);

// the project of the last session, and its picture
std::string FHSessionFile();
std::string FHSessionThumbnail();

#endif
