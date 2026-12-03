//
// Created by basti on 29/06/2026.
//

#ifndef WEBCACHE_H
#define WEBCACHE_H

#include <map>
#include <string>
#include <vector>

typedef struct CacheWebRequest
{
  std::string url;
  std::string message_post;
  std::string file_extension;
} CacheWebRequest;

class WebCache
{

  private:


  public:

  inline virtual bool Initialize()
  {
      return true;
  }
  inline virtual bool IsInitialized()
  {
    return true;
  }

  inline virtual bool HasFile(const CacheWebRequest &request)
  {
    return true;
  }

  inline virtual std::vector<char> GetFile(const CacheWebRequest &request)
  {
    return {0};
  }

  inline virtual bool ClearFile()
  {
    return true;
  }

  inline virtual bool ClearAll()
  {
    return true;
  }


  inline virtual bool AddEntry(const CacheWebRequest &request,const std::vector<char> &data, const std::string file_extension = ".dat")
  {
    return true;
  }

  inline virtual std::vector<char> GetFile(const CacheWebRequest request)
  {
    return {0};
  }

};

//stores on the disk,
//can be nice for running in offline mode as well
class DiskStoredWebCache
{


  std::map<CacheWebRequest,std::string> cachefiles; //maps web requests to locally stored files

};
#endif //WEBCACHE_H
