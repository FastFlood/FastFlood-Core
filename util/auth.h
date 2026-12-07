#ifndef AUTH_H
#define AUTH_H
#include "../common/defines.h"
#include <stdio.h>
#include <cassert>
#include "openssl/sha.h"
#include "openssl/evp.h"
#include <chrono>
#include <fstream>
#include "../external/json/json.hpp"
#include "authsecrets.h"

/* ======================================================================================
 * API KEYS AND DATA TOKENS
 * ======================================================================================
 *
 * The programs send a data token (derived from the API key) to the data services of FastHazard. The licence check
 * and the derivation of the token of the official builds are in the private part of the repository, which is not in
 * the open-source release (fhprivate/licence.h, included below when it is there). Without it this is a community
 * build: the programs work with local data, there is no licence check, and the data services of FastHazard refuse
 * the requests (the servers check every request themselves; changing this code can not change that).
 * ======================================================================================
 */

using json = nlohmann::json;
using namespace nlohmann::literals;

// make the decltype slightly easier to the eye
using seconds_t = std::chrono::seconds;

// return the same type as seconds.count() below does.
// note: C++14 makes this a lot easier.
inline decltype(seconds_t().count()) get_seconds_since_epoch()
{
    // get the current time
    const auto now     = std::chrono::system_clock::now();

    // transform the time into a duration since the epoch
    const auto epoch   = now.time_since_epoch();

    // cast the duration into seconds
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(epoch);

    // return the number of seconds
    return seconds.count();
}

inline std::string sha256(const std::string &str)
{
    // (the EVP interface: SHA256_Init/Update/Final are deprecated since OpenSSL 3.0)
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if(EVP_Digest(str.data(), str.size(), hash, &len, EVP_sha256(), nullptr) != 1)
    {
        return "";
    }
    std::stringstream ss;
    for(unsigned int i = 0; i < len; i++)
    {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    }
    return ss.str();
}

// the answer of CheckLicence for a valid key
#define FH_LICENCE_OK 690420

#if defined(__has_include)
#if __has_include("fhprivate/licence.h")
#define FH_HAS_PRIVATE_LICENCE 1
#endif
#endif

#ifdef FH_HAS_PRIVATE_LICENCE
#include "fhprivate/licence.h"
#else

// community build: the data token is the hash of the key (the data services of FastHazard do not accept it)
inline std::string FHDataToken(const std::string & api_key)
{
    return sha256(FHAuthTokenSalt() + api_key);
}

#if FF_HAS_AUTH
// community build: no licence check (the same answers as an official build without its secrets)
inline static int CheckLicence(std::string API_KEY, bool use_cache)
{
    (void)use_cache;
    if(API_KEY.size() != 32)
    {
        FF::coutE << "Invalid API KEY"<<std::endl;
        return -1;
    }
    FF::coutE << "This build has no licence check: the data services of FastHazard are only available in the official builds (www.fasthazard.com)" << std::endl;
    return -1;
}
#endif

#endif
#endif // AUTH_H
