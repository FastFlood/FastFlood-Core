#ifndef AUTHSECRETS_H
#define AUTHSECRETS_H

/*
 * The salt of the data tokens of official builds (fhprivate/secrets.h, in the private part of the repository). It is
 * optional: without it the token of a key comes from the authentication service (util/keytoken.h), and every build
 * runs without a key, with local data only.
 */

#include <string>

#if defined(__has_include)
#if __has_include("fhprivate/secrets.h")
#define FH_HAS_PRIVATE_SECRETS 1
#endif
#endif

#ifdef FH_HAS_PRIVATE_SECRETS
#include "fhprivate/secrets.h"
#else

inline bool FHAuthConfigured()
{
    return false;
}

inline std::string FHAuthTokenSalt()
{
    return std::string();
}

#endif

#endif // AUTHSECRETS_H
