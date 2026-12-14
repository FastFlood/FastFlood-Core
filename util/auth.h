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
#include "keytoken.h"

/* ======================================================================================
 * API KEYS AND DATA TOKENS
 * ======================================================================================
 *
 * The programs send a data token to the data services of FastHazard. They need no key to run: without one they work
 * with local data. The token comes from the account (the account service), from -token, or from the API key with the
 * salt of the services that official builds get when they are configured (FHDataToken). The servers check every
 * request themselves, so nothing in this code gives access to data.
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

// the data token of an API key for the data services of FastHazard (util/keytoken.h: made with the salt of an official
// build, else given by the authentication service for the key)
inline std::string FHDataToken(const std::string & api_key)
{
    return FHKeyDataToken(api_key);
}

#endif // AUTH_H
