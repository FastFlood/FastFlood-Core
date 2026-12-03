#ifndef AUTHSECRETS_H
#define AUTHSECRETS_H

/*
 * The settings of the official builds (licence check and data services). They are in the private part of the
 * repository (fhprivate/secrets.h), which is not in the open-source release. Without it this is a community build:
 * the functions below return empty values, FHAuthConfigured() is false, and the data services of FastHazard refuse
 * the requests.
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

inline std::string FHAuthMagicKey()
{
    return std::string();
}

inline std::string FHAuthTokenSalt()
{
    return std::string();
}

#endif

#endif // AUTHSECRETS_H
