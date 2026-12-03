#ifndef FHCREDENTIALS_H
#define FHCREDENTIALS_H

/*
 * The credentials of services other than the FastHazard account, in one place (the Credentials tab of the settings):
 *  - the OAuth client of the Copernicus Data Space (Sentinel Hub processing: CopernicusLoad, CopernicusAIModel)
 *  - the account of the Copernicus Data Space (downloads of whole scenes from its STAC catalog)
 *  - the keys of the agent (Anthropic, OpenAI, Gemini, Mistral; kept by the agent panel)
 * Each can come from the settings (when remembered on this computer), from this session only, or from an environment
 * variable. Remembered values are in settings.ini next to the program, in plain text: the checkbox says so.
 */

#include <string>
#include <vector>
#include <functional>

struct FHCredentialStatus
{
    bool set = false;
    std::string source;          // "settings", "this session", "variable FH_..." or ""
    std::string detail;          // the user or the id (never a secret)
};

// the remembered credentials into the services (once, at the start)
void FHCredentialsLoad();

// the Copernicus Data Space OAuth client (id and secret)
FHCredentialStatus FHCopernicusClientStatus();
void FHCopernicusClientSet(const std::string & id, const std::string & secret, bool remember);
void FHCopernicusClientForget();
// the Copernicus Data Space account (user and password)
FHCredentialStatus FHCdseAccountStatus();
void FHCdseAccountSet(const std::string & user, const std::string & password, bool remember);
void FHCdseAccountForget();
// a test of a credential in the background: done(ok, message) is called from another thread
void FHCredentialTest(const std::string & which, const std::function<void(bool,std::string)> & done);

#endif // FHCREDENTIALS_H
