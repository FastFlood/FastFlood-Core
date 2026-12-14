#ifndef KEYTOKEN_H
#define KEYTOKEN_H

/*
 * The data token of an API key or CLI key (-key, or the key of the signed in account).
 *
 * The data services of FastHazard take a session token of the account or the token of a key. Official builds make
 * the token of a key themselves, with the salt of the services (FH_AUTH_TOKEN_SALT, util/authsecrets.h). Builds
 * without the salt (the open-source build, the web app) ask the authentication service for it:
 *     POST https://authapi.fastflood.org/datatoken {"key": "..."}  ->  {"data_token": "..."}
 * It is the same token in both cases, and the service refuses unknown and inactive keys. The answer is kept for the
 * run, so a key is exchanged once.
 */

#include <string>
#include <map>
#include <mutex>
#include <openssl/evp.h>
#include "../common/defines.h"
#include "authsecrets.h"

#if FF_HAS_CURL
#include <curl/curl.h>
#include "../external/json/json.hpp"
#include "platform/fhcurltls.h"
#endif

// the sha256 of the salt and the key, in hex (empty when the hash fails)
inline std::string FHSaltedKeyToken(const std::string & salt, const std::string & key)
{
    std::string s = salt + key;
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    if(EVP_Digest(s.data(),s.size(),hash,&n,EVP_sha256(),nullptr) != 1)
    {
        return std::string();
    }
    static const char * hex = "0123456789abcdef";
    std::string out;
    out.reserve(2 * n);
    for(unsigned int i = 0; i < n; i++)
    {
        out += hex[hash[i] >> 4];
        out += hex[hash[i] & 15];
    }
    return out;
}

// the services that exchange a key (the second one when the first can not be reached)
inline const std::vector<std::string> & FHKeyExchangeUrls()
{
    static const std::vector<std::string> urls = {"https://authapi.fastflood.org/datatoken","https://authapi.fastflood.workers.dev/datatoken"};
    return urls;
}

#if FF_HAS_CURL
inline size_t FHKeyTokenWrite(char * ptr, size_t size, size_t n, void * userdata)
{
    std::string * s = static_cast<std::string *>(userdata);
    if(s->size() < 65536) s->append(ptr,size * n);
    return size * n;
}

// one exchange: the token, or empty with the reason in err (refused is set when the service answered that the key is
// not valid, so the second address is not asked)
inline std::string FHExchangeKey(const std::string & url, const std::string & key, std::string & err, bool & refused)
{
    refused = false;
    CURL * curl = curl_easy_init();
    if(curl == nullptr)
    {
        err = "could not start the connection";
        return std::string();
    }
    std::string body = nlohmann::json({{"key",key}}).dump();
    std::string answer;
    struct curl_slist * headers = nullptr;
    headers = curl_slist_append(headers,"Content-Type: application/json");
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,body.c_str());
    curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)body.size());
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,20L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,10L);
    // the key only goes over https, with the certificate of the server checked
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,(long)(CURLPROTO_HTTPS));
#endif
    FHCurlTls(curl);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,FHKeyTokenWrite);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&answer);
    CURLcode c = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if(c != CURLE_OK)
    {
        err = curl_easy_strerror(c);
        return std::string();
    }
    nlohmann::json j = nlohmann::json::parse(answer,nullptr,false);
    if(code < 200 || code >= 300 || !j.is_object())
    {
        err = "the service answered with HTTP " + std::to_string(code);
        return std::string();
    }
    if(j.contains("data_token") && j["data_token"].is_string() && !j["data_token"].get<std::string>().empty())
    {
        return j["data_token"].get<std::string>();
    }
    refused = true;
    err = (j.contains("error") && j["error"].is_string())? j["error"].get<std::string>() : std::string("no token in the answer");
    return std::string();
}
#endif

// the last problem of an exchange (for the messages of the programs)
inline std::string & FHKeyTokenError()
{
    static std::string e;
    return e;
}

// the data token of a key: made here with the salt of an official build, else from the service (kept for the run)
inline std::string FHKeyDataToken(const std::string & key)
{
    if(key.empty())
    {
        return std::string();
    }
    std::string salt = FHAuthTokenSalt();
    if(!salt.empty())
    {
        return FHSaltedKeyToken(salt,key);
    }
    static std::mutex m;
    static std::map<std::string,std::string> known;
    std::lock_guard<std::mutex> lock(m);
    auto it = known.find(key);
    if(it != known.end())
    {
        return it->second;
    }
    std::string token;
    bool refused = false;
#if FF_HAS_CURL
    std::string err;
    for(const std::string & url : FHKeyExchangeUrls())
    {
        token = FHExchangeKey(url,key,err,refused);
        if(!token.empty() || refused) break;
    }
    FHKeyTokenError() = token.empty()? ("The key could not be used for data: " + err) : std::string();
#else
    FHKeyTokenError() = "The key could not be used for data: this build has no network";
#endif
    // a refused key is remembered as well (empty), a failed connection is tried again next time
    if(!token.empty() || refused) known[key] = token;
    return token;
}

#endif // KEYTOKEN_H
