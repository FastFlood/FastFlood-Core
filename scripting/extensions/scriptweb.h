#ifndef SCRIPTWEB_H
#define SCRIPTWEB_H

#include "../../common/defines.h"
#include "../../common/object.h"
#include "../angelscript/angelscript.h"
#include "../scriptmanager.h"
#include "../../web/demdownload.h"
#include "../../web/gendownload.h"
#include "../../web/ffdatadownload.h"


inline std::string GetFFAPIToken()
{

}

inline std::string AS_DownloadFileStringAndWait(std::string url, std::string post,std::string username, std::string password)
{

}

inline GeoMapf* AS_DownloadMapAndWait(std::string url, std::string post,std::string username, std::string password)
{

}

inline std::string AS_DownloadFilesStringAndWait(std::vector<std::string> url, std::string post,std::string username, std::string password)
{

}

inline GeoMapf* AS_DownloadMapsAndWait(std::vector<std::string> url, std::vector<std::string> post,std::string username, std::string password)
{

}

inline std::vector<GeoMapf>* AS_DownloadFFDataset(GeoMapf*mask, std::string name)
{



}

inline ShapeFile* AS_DownloadFFDatasetV(BoundingBox*region,std::string name)
{


}


inline void RegisterScriptWeb(asIScriptEngine *engine)
{





}
