#ifndef SESSION_H
#define SESSION_H

/*
 * User session: sign in with the FastHazard account, as on the website
 *
 *  - SignIn posts the user name and password to the authentication service (auth.fastflood.org/login) and gets a session
 *    token, Restore checks a remembered token (auth.fastflood.org/auth),
 *  - the account (sub.fastflood.org/account) gives the CLI key of the user, that the hazard models and data downloads
 *    use (passed with -key),
 *  - the token is remembered when asked, so the next start is signed in: in the credential store of the system
 *    (fhsecretstore.h: the Windows Credential Manager, the macOS Keychain, the Secret Service of Linux; a file only
 *    the user can read as the last resort), the user name in the settings; a token of an older version in the
 *    settings is moved to the store,
 *  - the connections to the services check the certificates of the servers (fhcurltls.h), so the password and the
 *    token only go to the real services.
 * A key given on the command line (-key) is used as it is, without an account.
 *
 * As on the website the session token does not change: it is checked again every few minutes (Verify), and when the
 * service says it is no longer valid the user is signed out with a message. Without a connection the session stays.
 */

#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <functional>
#include <curl/curl.h>
#include "json/json.hpp"
#include "platform/generalsettingsmanager.h"
#include "platform/fhcurltls.h"
#include "platform/fhsecretstore.h"

struct UserSession
{
    bool signed_in = false;
    bool key_only = false;           // a key from the command line, no account
    std::string username;
    std::string email;
    std::string token;               // session token of the account
    std::string cli_key;             // key for the models and downloads
    std::string plan;                // name of the subscription
    std::string account;             // the whole answer of the account service (json), for the details of the account
};

struct HttpResult
{
    long code = 0;
    std::string body;
    std::string error;
    bool Ok() const { return error.empty() && code >= 200 && code < 300; }
};

inline size_t SessionWriteCallback(char * ptr, size_t size, size_t n, void * userdata)
{
    static_cast<std::string *>(userdata)->append(ptr,size * n);
    return size * n;
}

// a POST with a json body
inline HttpResult HttpPostJson(const std::string & url, const std::string & json, long timeout_seconds = 20)
{
    HttpResult res;
    CURL * curl = curl_easy_init();
    if(curl == nullptr)
    {
        res.error = "Could not start the connection";
        return res;
    }
    struct curl_slist * headers = nullptr;
    headers = curl_slist_append(headers,"Content-Type: application/json");
    headers = curl_slist_append(headers,"Accept: application/json");
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,json.c_str());
    curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)json.size());
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,timeout_seconds);
    //(only over https, also after a redirect, with the certificate of the server checked)
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,(long)(CURLPROTO_HTTPS));
    curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS,(long)(CURLPROTO_HTTPS));
#endif
    FHCurlTls(curl);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,SessionWriteCallback);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&res.body);
    CURLcode c = curl_easy_perform(curl);
    if(c != CURLE_OK)
    {
        res.error = curl_easy_strerror(c);
    }
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&res.code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return res;
}

inline HttpResult HttpGet(const std::string & url, long timeout_seconds = 20)
{
    HttpResult res;
    CURL * curl = curl_easy_init();
    if(curl == nullptr)
    {
        res.error = "Could not start the connection";
        return res;
    }
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,timeout_seconds);
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);
    FHCurlTls(curl);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,SessionWriteCallback);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&res.body);
    CURLcode c = curl_easy_perform(curl);
    if(c != CURLE_OK)
    {
        res.error = curl_easy_strerror(c);
    }
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&res.code);
    curl_easy_cleanup(curl);
    return res;
}

class SessionManager
{
    mutable std::mutex m_Mutex;
    UserSession m_Session;
    std::atomic<size_t> m_Version{1};
    std::vector<std::function<void(const UserSession &)>> m_Listeners;
    bool m_RestoreOffline = false;

    void Changed()
    {
        m_Version++;
        std::vector<std::function<void(const UserSession &)>> listeners;
        UserSession s;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            listeners = m_Listeners;
            s = m_Session;
        }
        for(auto & f : listeners)
        {
            f(s);
        }
    }

    static bool ParseJson(const std::string & body, nlohmann::json & j)
    {
        try
        {
            j = nlohmann::json::parse(body);
            return true;
        }catch(...)
        {
            return false;
        }
    }

    static std::string JsonString(const nlohmann::json & j, const char * key)
    {
        if(j.is_object() && j.contains(key) && j[key].is_string())
        {
            return j[key].get<std::string>();
        }
        return "";
    }

public:
    std::string auth_url = "https://auth.fastflood.org/";
    std::string info_url = "https://sub.fastflood.org/";

    static SessionManager & Get()
    {
        static SessionManager m;
        return m;
    }

    size_t Version() const { return m_Version; }

    UserSession Current() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Session;
    }

    bool SignedIn() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Session.signed_in;
    }

    // the key for the models and downloads (empty when not signed in)
    std::string Key() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Session.cli_key;
    }

    void AddListener(std::function<void(const UserSession &)> f)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Listeners.push_back(f);
    }

    // a key from the command line (no account information)
    void UseKey(const std::string & key)
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Session = UserSession();
            m_Session.signed_in = !key.empty();
            m_Session.key_only = true;
            m_Session.cli_key = key;
            m_Session.username = "API key";
        }
        Changed();
    }

    // the account of a session token: the CLI key and the subscription
    bool FetchAccount(std::string & err)
    {
        std::string token;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            token = m_Session.token;
        }
        nlohmann::json body = {{"token",token}};
        HttpResult r = HttpPostJson(info_url + "account",body.dump());
        nlohmann::json j;
        if(!r.Ok() || !ParseJson(r.body,j))
        {
            err = r.error.empty()? ("Account information not available (HTTP " + std::to_string(r.code) + ")") : r.error;
            return false;
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Session.account = r.body;
        if(j.contains("cli") && j["cli"].is_object())
        {
            m_Session.cli_key = JsonString(j["cli"],"token");
        }
        if(j.contains("billing") && j["billing"].is_object() && j["billing"].contains("subscription") && j["billing"]["subscription"].is_object())
        {
            m_Session.plan = JsonString(j["billing"]["subscription"],"plan_name");
            if(m_Session.plan.empty())
            {
                m_Session.plan = JsonString(j["billing"]["subscription"],"product");
            }
            if(m_Session.plan.empty())
            {
                m_Session.plan = JsonString(j["billing"]["subscription"],"name");
            }
        }
        if(j.contains("profile") && j["profile"].is_object())
        {
            std::string mail = JsonString(j["profile"],"email");
            if(mail.empty())
            {
                mail = JsonString(j["profile"],"mail");
            }
            if(!mail.empty())
            {
                m_Session.email = mail;
            }
        }
        return true;
    }

    // sign in with the user name (or e-mail) and password of the account
    bool SignIn(const std::string & username, const std::string & password, bool remember, std::string & err)
    {
        nlohmann::json body = {{"username",username},{"password",password}};
        HttpResult r = HttpPostJson(auth_url + "login",body.dump());
        nlohmann::json j;
        if(!r.error.empty())
        {
            err = "No connection to the sign in service: " + r.error;
            return false;
        }
        if(!ParseJson(r.body,j) || JsonString(j,"token").empty())
        {
            std::string e = ParseJson(r.body,j)? JsonString(j,"error") : std::string();
            err = e.empty()? "Invalid user name or password" : e;
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Session = UserSession();
            m_Session.token = JsonString(j,"token");
            m_Session.username = JsonString(j,"username").empty()? username : JsonString(j,"username");
            m_Session.signed_in = true;
        }
        std::string aerr;
        if(!FetchAccount(aerr))
        {
            err = "Signed in, but " + aerr;
        }
        if(remember)
        {
            UserSession s = Current();
            Remember(s.token,s.username);
        }
        Changed();
        return true;
    }

    // signs in with the remembered session (when it is still valid)
    bool Restore(std::string & err)
    {
        std::string token = RememberedToken();
        std::string user = GeneralSettingsManager::getInstance().getSetting<std::string>("SessionUser","");
        if(token.empty())
        {
            err = "No remembered session";
            return false;
        }
        nlohmann::json body = {{"token",token}};
        HttpResult r = HttpPostJson(auth_url + "auth",body.dump());
        nlohmann::json j;
        m_RestoreOffline = !r.error.empty() || r.code >= 500 || r.code == 0;
        if(!r.Ok() || !ParseJson(r.body,j))
        {
            err = r.error.empty()? "The session could not be checked" : r.error;
            return false;
        }
        m_RestoreOffline = false;
        bool ok = j.contains("authenticated")? (j["authenticated"].is_boolean()? j["authenticated"].get<bool>() : JsonString(j,"authenticated") == "true") : !JsonString(j,"username").empty();
        if(!ok)
        {
            err = "The session has expired, sign in again";
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Session = UserSession();
            m_Session.token = token;
            m_Session.username = JsonString(j,"username").empty()? user : JsonString(j,"username");
            m_Session.email = JsonString(j,"email");
            m_Session.signed_in = true;
        }
        std::string aerr;
        FetchAccount(aerr);
        Changed();
        return true;
    }

    // the last Restore failed for lack of a connection (the remembered session may still be valid, try again later)
    bool RestoreOffline() const { return m_RestoreOffline; }

    // checks the session token again: 1 valid, 0 no longer valid (expired or signed out elsewhere), -1 no connection
    int Verify(std::string & err)
    {
        UserSession s = Current();
        if(!s.signed_in || s.key_only || s.token.empty())
        {
            return 1;
        }
        nlohmann::json body = {{"token",s.token}};
        HttpResult r = HttpPostJson(auth_url + "auth",body.dump(),15);
        nlohmann::json j;
        if(!r.error.empty() || r.code == 0 || r.code >= 500)
        {
            err = r.error.empty()? "The sign in service is not available" : r.error;
            return -1;
        }
        if(!ParseJson(r.body,j))
        {
            err = "Unexpected answer of the sign in service";
            return -1;
        }
        bool ok = j.contains("authenticated")? (j["authenticated"].is_boolean()? j["authenticated"].get<bool>() : JsonString(j,"authenticated") == "true") : !JsonString(j,"username").empty();
        if(!ok)
        {
            err = "Your session has expired, sign in again";
            return 0;
        }
        //the key of the account may have changed on the website
        std::string aerr;
        std::string old_key = s.cli_key;
        FetchAccount(aerr);
        if(Current().cli_key != old_key)
        {
            Changed();
        }
        return 1;
    }

    // the session is no longer valid: signed out, the remembered token is removed
    void Expire()
    {
        SignOut();
    }

    void SignOut()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Session = UserSession();
        }
        Forget();
        Changed();
    }

    // --- the remembered session ---------------------------------------------------------------------------------------

    // the token in the credential store (and a token of an older version in the settings moved there)
    std::string RememberedToken()
    {
        std::lock_guard<std::mutex> lock(m_StoreMutex);
        std::string token;
        std::string old = GeneralSettingsManager::getInstance().getSetting<std::string>("SessionToken","");
        if(!old.empty())
        {
            //(an older version kept it as text in the settings: moved, and removed from there)
            if(fhsecret::Store("session-token",old))
            {
                GeneralSettingsManager::getInstance().setSetting<std::string>("SessionToken","");
            }
            token = old;
        }else
        {
            fhsecret::Load("session-token",token);
        }
        m_Remembered = token.empty()? 0 : 1;
        return token;
    }

    // true when a session is remembered (asked of the store once, then kept)
    bool HasRemembered()
    {
        if(m_Remembered < 0)
        {
            RememberedToken();
        }
        return m_Remembered > 0;
    }

    // where the token is remembered on this computer, as text
    std::string RememberedWhere() const
    {
        return fhsecret::SystemName();
    }

private:

    std::mutex m_StoreMutex;
    int m_Remembered = -1;       // -1 not asked yet, 0 none, 1 a session is remembered

    void Remember(const std::string & token, const std::string & user)
    {
        std::lock_guard<std::mutex> lock(m_StoreMutex);
        fhsecret::Where where = fhsecret::Where::None;
        if(fhsecret::Store("session-token",token,&where))
        {
            m_Remembered = 1;
        }
        GeneralSettingsManager::getInstance().setSetting<std::string>("SessionToken","");
        GeneralSettingsManager::getInstance().setSetting<std::string>("SessionUser",user);
    }

    void Forget()
    {
        std::lock_guard<std::mutex> lock(m_StoreMutex);
        fhsecret::Erase("session-token");
        m_Remembered = 0;
        GeneralSettingsManager::getInstance().setSetting<std::string>("SessionToken","");
        GeneralSettingsManager::getInstance().setSetting<std::string>("SessionUser","");
    }
};

inline SessionManager & GetSessionManager()
{
    return SessionManager::Get();
}

// what the user needs for an action
enum class FHAccessNeed
{
    Data,       // the FastHazard data: signed in with the account, or a key (-key)
    Key,        // the hazard models: the model key of the account, or a key (-key)
    Account     // the account itself (sharing runs, the runs on the website): signed in with user name and password
};

// a message for the user when the action is not possible (empty when it is)
inline std::string FHAccessProblem(const std::string & what, FHAccessNeed need)
{
    UserSession u = GetSessionManager().Current();
    if(!u.signed_in)
    {
        return "To use " + what + ", sign in with your FastHazard account under Account (top right), or start the program with -key.";
    }
    if(need == FHAccessNeed::Account && u.key_only)
    {
        return "To use " + what + ", sign in with your FastHazard account under Account (top right). The key from the command line (-key) only runs the models and downloads data.";
    }
    if(need == FHAccessNeed::Key && u.cli_key.empty())
    {
        return "To use " + what + ", your account needs a key for the models: create one on the account page of the website.";
    }
    return "";
}

#endif // SESSION_H
