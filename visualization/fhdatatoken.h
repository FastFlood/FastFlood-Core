#ifndef FHDATATOKEN_H
#define FHDATATOKEN_H

#include <string>
#include "../common/registry/clitools.h"
#include "../util/session.h"

// the key for the downloads of the model data (elevation, national elevation, land use, the climate data): the key of
// the models (as the hazard programs get it with -token), else the token made from the API key (-key, or the key of
// the signed in account), else the session token of the account. The API key itself is not a token (the data server
// refuses it, and only the public global data came back).
inline std::string FHDataToken()
{
    CommandLineSettings & s = GetCommandLineSettings();
    if(!s.token.empty())
    {
        return s.token;
    }
    std::string key = s.key.empty()? GetSessionManager().Key() : s.key;
    if(!key.empty())
    {
        return CLIDataTokenFromKey(key);
    }
    return GetSessionManager().Current().token;
}

#endif // FHDATATOKEN_H
