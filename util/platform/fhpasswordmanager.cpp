// The sign-in of the account in the password manager of the device (fhpasswordmanager.h)
#include "fhpasswordmanager.h"
#include "fhsecretstore.h"
#include "../../external/json/json.hpp"

#include <mutex>
#include <map>
#include <thread>

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
// the functions of Emscripten the code of the page below and in fhsecretstore.h uses (linked only when named)
EM_JS_DEPS(fhpasswords, "$stringToNewUTF8,$UTF8ToString");
#endif

namespace fhpasswords
{

Done & Filled()
{
    static Done f;
    return f;
}

#if defined(__EMSCRIPTEN__)

// --- the web build: the password manager of the device or the browser, through the page (wasm/app/secure.js) -------

namespace
{
std::mutex g_mutex;
std::map<int,Done> g_waiting;
int g_next = 0;
}

// (the code of the page in EM_ASM is an argument of a macro: double quotes only, and no comma outside parentheses)

bool Available()
{
    return MAIN_THREAD_EM_ASM_INT({ return (typeof window !== "undefined" && window.fhPasswords && window.fhPasswords.available) ? 1 : 0; }) != 0;
}

std::string StoreName()
{
    char * v = (char *)(uintptr_t)MAIN_THREAD_EM_ASM_INT({
        return (typeof window !== "undefined" && window.fhPasswords) ? stringToNewUTF8(window.fhPasswords.name || "") : 0;
    });
    std::string name = v != nullptr? std::string(v) : std::string();
    std::free(v);
    return name;
}

bool AsksToSave()
{
    return true;
}

void Get(Done done)
{
    int id;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        id = ++g_next;
        g_waiting[id] = std::move(done);
    }
    // (the answer comes later, from the page: fhPasswordAnswer below)
    MAIN_THREAD_ASYNC_EM_ASM({
        const id = $0;
        const answer = (u) => (p) => (e) => _fhPasswordAnswer(id, stringToNewUTF8(u || ""), stringToNewUTF8(p || ""), stringToNewUTF8(e || ""));
        if (!window.fhPasswords || !window.fhPasswords.available) { answer("")("")("No password manager here"); return; }
        window.fhPasswords.get().then((r) => answer(r ? r.id : "")(r ? r.password : "")(""),
                                      (x) => answer("")("")(String((x && x.message) || x || "The password manager did not answer")));
    }, id);
}

void Save(const std::string & user, const std::string & password)
{
    MAIN_THREAD_EM_ASM({
        if (window.fhPasswords && window.fhPasswords.available) window.fhPasswords.save(UTF8ToString($0), UTF8ToString($1)).catch(() => {});
    }, user.c_str(), password.c_str());
}

bool HasSaved()
{
    return false;
}

void Forget()
{
}

} // namespace fhpasswords

// the answer of the page to Get: user, password and error as new strings of the page (freed here; the password is
// wiped first)
extern "C" EMSCRIPTEN_KEEPALIVE void fhPasswordAnswer(int id, char * user, char * password, char * error)
{
    std::string u = user != nullptr? user : "", p = password != nullptr? password : "", e = error != nullptr? error : "";
    if(password != nullptr) std::memset(password,0,p.size());
    std::free(user);
    std::free(password);
    std::free(error);
    fhpasswords::Done done;
    {
        std::lock_guard<std::mutex> lock(fhpasswords::g_mutex);
        auto it = fhpasswords::g_waiting.find(id);
        if(it == fhpasswords::g_waiting.end()) return;
        done = std::move(it->second);
        fhpasswords::g_waiting.erase(it);
    }
    if(done) done(u,p,e);
}

// what a password manager filled into the fields of the page (wasm/app/touch.js; the strings are of the call)
extern "C" EMSCRIPTEN_KEEPALIVE void fhPasswordFilled(const char * user, const char * password)
{
    if(user != nullptr && password != nullptr && fhpasswords::Filled()) fhpasswords::Filled()(user,password,"");
}

namespace fhpasswords
{

#else

// --- the desktop: the credential store of the system, only when the user asks (never the file of the last resort) --

namespace
{
const char * kName = "signin";
}

bool Available()
{
    return fhsecret::SystemAvailable();
}

std::string StoreName()
{
    return Available()? fhsecret::SystemName() : std::string();
}

bool AsksToSave()
{
    return false;
}

void Get(Done done)
{
    // (the store can take a moment, the Secret Service asks to unlock the keyring: not on the thread of the interface)
    std::thread([done]()
    {
        std::string v;
        if(!Available() || !fhsecret::SystemLoad(kName,v))
        {
            done("","",Available()? "" : "No credential store on this computer");
            return;
        }
        std::string user, pw, err;
        try
        {
            nlohmann::json j = nlohmann::json::parse(v);
            user = j.value("user",std::string());
            pw = j.value("password",std::string());
        }catch(...)
        {
            err = "The saved sign-in can not be read";
        }
        std::fill(v.begin(),v.end(),'\0');
        done(user,pw,err);
        std::fill(pw.begin(),pw.end(),'\0');
    }).detach();
}

void Save(const std::string & user, const std::string & password)
{
    if(!Available() || user.empty() || password.empty()) return;
    std::string v = nlohmann::json{{"user",user},{"password",password}}.dump();
    fhsecret::SystemStore(kName,v);
    std::fill(v.begin(),v.end(),'\0');
}

bool HasSaved()
{
    std::string v;
    bool there = Available() && fhsecret::SystemLoad(kName,v);
    std::fill(v.begin(),v.end(),'\0');
    return there;
}

void Forget()
{
    fhsecret::SystemErase(kName);
}

#endif

} // namespace fhpasswords
