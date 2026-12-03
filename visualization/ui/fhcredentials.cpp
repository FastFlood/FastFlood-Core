// The credentials of services (fhcredentials.h): compiled once here.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <thread>
#include <cstdlib>
#include "fhcredentials.h"
#include "../fhcopernicus.h"
#include "../fhopendata.h"
#include "../../util/platform/generalsettingsmanager.h"

namespace
{

GeneralSettingsManager & GS() { return GeneralSettingsManager::getInstance(); }
std::string Env(const char * k) { const char * v = std::getenv(k); return v && *v? std::string(v) : std::string(); }
std::string Setting(const char * k) { return GS().getSetting<std::string>(k,""); }
void Remember(const char * k, const std::string & v) { GS().setSetting<std::string>(k,v); }

}

void FHCredentialsLoad()
{
    static bool done = false;
    if(done) return;
    done = true;
    std::string id = Setting("CdseClientId"), secret = Setting("CdseClientSecret");
    if(!id.empty() && !secret.empty()) fhcop::Login(id,secret);
    std::string user = Setting("CdseUser"), pw = Setting("CdsePassword");
    if(!user.empty() && !pw.empty()) { fhod::CdseUser() = user; fhod::CdsePassword() = pw; }
}

FHCredentialStatus FHCopernicusClientStatus()
{
    FHCredentialStatus s;
    fhcop::Account & a = fhcop::Acc();
    std::string id;
    {
        std::lock_guard<std::mutex> l(a.m);
        id = a.id;
        s.set = !a.id.empty() && !a.secret.empty();
    }
    if(s.set) { s.source = Setting("CdseClientId") == id? "remembered on this computer" : "this session"; s.detail = id; return s; }
    if(!Env("FH_CDSE_CLIENT_ID").empty() && !Env("FH_CDSE_CLIENT_SECRET").empty()) { s.set = true; s.source = "variables FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET"; s.detail = Env("FH_CDSE_CLIENT_ID"); }
    return s;
}

void FHCopernicusClientSet(const std::string & id, const std::string & secret, bool remember)
{
    fhcop::Login(id,secret);
    Remember("CdseClientId",remember? id : std::string());
    Remember("CdseClientSecret",remember? secret : std::string());
}

void FHCopernicusClientForget()
{
    fhcop::Login("","");
    Remember("CdseClientId","");
    Remember("CdseClientSecret","");
}

FHCredentialStatus FHCdseAccountStatus()
{
    FHCredentialStatus s;
    std::string user = fhod::CdseUser();
    if(!user.empty() && !fhod::CdsePassword().empty()) { s.set = true; s.source = Setting("CdseUser") == user? "remembered on this computer" : "this session"; s.detail = user; return s; }
    if(!Env("FH_CDSE_USER").empty() && !Env("FH_CDSE_PASSWORD").empty()) { s.set = true; s.source = "variables FH_CDSE_USER and FH_CDSE_PASSWORD"; s.detail = Env("FH_CDSE_USER"); }
    return s;
}

void FHCdseAccountSet(const std::string & user, const std::string & password, bool remember)
{
    fhod::CdseUser() = user;
    fhod::CdsePassword() = password;
    Remember("CdseUser",remember? user : std::string());
    Remember("CdsePassword",remember? password : std::string());
}

void FHCdseAccountForget()
{
    fhod::CdseUser().clear();
    fhod::CdsePassword().clear();
    Remember("CdseUser","");
    Remember("CdsePassword","");
}

void FHCredentialTest(const std::string & which, const std::function<void(bool,std::string)> & done)
{
    std::thread([which, done]()
    {
        std::string err, t;
        if(which == "copernicus") t = fhcop::Token(err);
        else if(which == "cdse") t = fhod::CdseToken(err);
        else err = "Nothing to test";
        if(done) done(!t.empty(),t.empty()? err : std::string("Accepted"));
    }).detach();
}

#endif
