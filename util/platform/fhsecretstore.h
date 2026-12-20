#ifndef FHSECRETSTORE_H
#define FHSECRETSTORE_H

/*
 * Secrets of the user (the session token of the account) in the credential store of the system
 *
 *  - Windows: the Credential Manager (generic credentials "FastHazard/<name>", per user, protected by Windows),
 *  - macOS: the login Keychain (generic passwords of the service "FastHazard"), through the Security framework,
 *  - Linux and other: the Secret Service (GNOME Keyring, KWallet, KeePassXC) through libsecret,
 *  - the Android app (the web build in it): the app, encrypted with a key of the Android Keystore (wasm/app/secure.js),
 *  - the last resort, when the system has none of these (a server without a desktop, a minimal container): a file
 *    in <home>/FastHazard/secrets/ that only the user can read (permissions 0600 on Linux and macOS; on Windows the
 *    folder of the user).
 * The libraries of macOS and Linux are loaded when they are first needed (dlopen), so the programs need no extra
 * libraries to build or to start: without them the file is used.
 *
 *   fhsecret::Store("session","...")   true when stored; where (System or File) in where
 *   fhsecret::Load("session",value)    true when there is one
 *   fhsecret::Erase("session")         from every place it may be (the system and the file)
 */

#include <string>
#include "fhplatform.h"
#include <vector>
#include <mutex>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <fstream>
#include <sstream>
#include <filesystem>
#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <wincred.h>
#elif defined(__EMSCRIPTEN__)
    #include <emscripten/emscripten.h>
    #include <cstdint>
#else
    #include <dlfcn.h>
    #include <sys/stat.h>
    #include <fcntl.h>
    #include <unistd.h>
#endif

namespace fhsecret
{

enum class Where
{
    None,
    System,     // the credential store of the system
    File        // the file of the last resort
};

inline const char * Service()
{
    return "FastHazard";
}

// --- the file of the last resort -------------------------------------------------------------------------------------

inline std::filesystem::path FileOf(const std::string & name)
{
    std::string safe;
    for(char c : name) safe += (std::isalnum((unsigned char)(c)) || c == '_' || c == '-')? c : '_';
    return fhplatform::FastHazardDir(false) / "secrets" / safe;
}

inline bool FileStore(const std::string & name, const std::string & value)
{
    std::filesystem::path p = FileOf(name);
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(),ec);
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
    std::ofstream f(p,std::ios::binary | std::ios::trunc);
    f << value;
    return f.good();
#else
    // created readable by the user only, before anything is written in it; the folder as well
    ::chmod(p.parent_path().c_str(),0700);
    std::string tmp = p.string() + ".tmp";
    int fd = ::open(tmp.c_str(),O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW,0600);
    if(fd < 0)
    {
        return false;
    }
    ::fchmod(fd,0600);
    bool ok = ::write(fd,value.data(),value.size()) == (ssize_t)(value.size());
    ok = (::fsync(fd) == 0) && ok;
    ::close(fd);
    if(!ok || ::rename(tmp.c_str(),p.c_str()) != 0)
    {
        ::unlink(tmp.c_str());
        return false;
    }
    return true;
#endif
}

inline bool FileLoad(const std::string & name, std::string & value)
{
    std::ifstream f(FileOf(name),std::ios::binary);
    if(!f.good())
    {
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    value = ss.str();
    return !value.empty();
}

inline void FileErase(const std::string & name)
{
    std::error_code ec;
    std::filesystem::remove(FileOf(name),ec);
}

// --- Windows: the Credential Manager --------------------------------------------------------------------------------

#if defined(_WIN32)

inline std::wstring TargetOf(const std::string & name)
{
    std::string t = std::string(Service()) + "/" + name;
    return std::wstring(t.begin(),t.end());
}

inline bool SystemStore(const std::string & name, const std::string & value)
{
    std::wstring target = TargetOf(name);
    std::wstring user = L"FastHazard";
    CREDENTIALW c;
    std::memset(&c,0,sizeof(c));
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = &target[0];
    c.UserName = &user[0];
    c.CredentialBlobSize = (DWORD)(value.size());
    c.CredentialBlob = (LPBYTE)(value.data());
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&c,0) == TRUE;
}

inline bool SystemLoad(const std::string & name, std::string & value)
{
    std::wstring target = TargetOf(name);
    PCREDENTIALW c = nullptr;
    if(CredReadW(target.c_str(),CRED_TYPE_GENERIC,0,&c) != TRUE || c == nullptr)
    {
        return false;
    }
    value.assign((const char *)(c->CredentialBlob),(size_t)(c->CredentialBlobSize));
    SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);
    CredFree(c);
    return !value.empty();
}

inline void SystemErase(const std::string & name)
{
    std::wstring target = TargetOf(name);
    CredDeleteW(target.c_str(),CRED_TYPE_GENERIC,0);
}

// --- macOS: the Keychain (the Security framework, loaded when needed) ----------------------------------------------

#elif defined(__APPLE__)

struct MacKeychain
{
    typedef const void * CFTypeRef;
    typedef int OSStatus;
    struct CallBacks { long version; void * retain; void * release; void * copyDescription; void * equal; void * hash; };
    bool ok = false;
    CFTypeRef (*StringCreate)(CFTypeRef,const char *,unsigned int) = nullptr;
    CFTypeRef (*DataCreate)(CFTypeRef,const unsigned char *,long) = nullptr;
    CFTypeRef (*DictionaryCreate)(CFTypeRef,const void **,const void **,long,const void *,const void *) = nullptr;
    void (*Release)(CFTypeRef) = nullptr;
    long (*DataGetLength)(CFTypeRef) = nullptr;
    const unsigned char * (*DataGetBytePtr)(CFTypeRef) = nullptr;
    OSStatus (*ItemAdd)(CFTypeRef,CFTypeRef *) = nullptr;
    OSStatus (*ItemCopyMatching)(CFTypeRef,CFTypeRef *) = nullptr;
    OSStatus (*ItemDelete)(CFTypeRef) = nullptr;
    const void * keyCallBacks = nullptr;
    const void * valueCallBacks = nullptr;
    CFTypeRef cfTrue = nullptr;
    CFTypeRef kClass = nullptr, kClassGeneric = nullptr, kService = nullptr, kAccount = nullptr, kValueData = nullptr;
    CFTypeRef kReturnData = nullptr, kMatchLimit = nullptr, kMatchLimitOne = nullptr;

    static MacKeychain & Get()
    {
        static MacKeychain k;
        static std::once_flag once;
        std::call_once(once,[](){ k.Load(); });
        return k;
    }

    void Load()
    {
        void * cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_LAZY);
        void * sec = dlopen("/System/Library/Frameworks/Security.framework/Security",RTLD_LAZY);
        if(cf == nullptr || sec == nullptr)
        {
            return;
        }
        auto fn = [](void * lib, const char * name){ return dlsym(lib,name); };
        // the constants are globals of the frameworks: dlsym gives their address
        auto cst = [](void * lib, const char * name) -> CFTypeRef { void * p = dlsym(lib,name); return p? *(CFTypeRef *)(p) : nullptr; };
        StringCreate = (CFTypeRef (*)(CFTypeRef,const char *,unsigned int))(fn(cf,"CFStringCreateWithCString"));
        DataCreate = (CFTypeRef (*)(CFTypeRef,const unsigned char *,long))(fn(cf,"CFDataCreate"));
        DictionaryCreate = (CFTypeRef (*)(CFTypeRef,const void **,const void **,long,const void *,const void *))(fn(cf,"CFDictionaryCreate"));
        Release = (void (*)(CFTypeRef))(fn(cf,"CFRelease"));
        DataGetLength = (long (*)(CFTypeRef))(fn(cf,"CFDataGetLength"));
        DataGetBytePtr = (const unsigned char * (*)(CFTypeRef))(fn(cf,"CFDataGetBytePtr"));
        keyCallBacks = fn(cf,"kCFTypeDictionaryKeyCallBacks");
        valueCallBacks = fn(cf,"kCFTypeDictionaryValueCallBacks");
        cfTrue = cst(cf,"kCFBooleanTrue");
        ItemAdd = (OSStatus (*)(CFTypeRef,CFTypeRef *))(fn(sec,"SecItemAdd"));
        ItemCopyMatching = (OSStatus (*)(CFTypeRef,CFTypeRef *))(fn(sec,"SecItemCopyMatching"));
        ItemDelete = (OSStatus (*)(CFTypeRef))(fn(sec,"SecItemDelete"));
        kClass = cst(sec,"kSecClass");
        kClassGeneric = cst(sec,"kSecClassGenericPassword");
        kService = cst(sec,"kSecAttrService");
        kAccount = cst(sec,"kSecAttrAccount");
        kValueData = cst(sec,"kSecValueData");
        kReturnData = cst(sec,"kSecReturnData");
        kMatchLimit = cst(sec,"kSecMatchLimit");
        kMatchLimitOne = cst(sec,"kSecMatchLimitOne");
        ok = StringCreate && DataCreate && DictionaryCreate && Release && DataGetLength && DataGetBytePtr && keyCallBacks &&
             valueCallBacks && cfTrue && ItemAdd && ItemCopyMatching && ItemDelete && kClass && kClassGeneric && kService &&
             kAccount && kValueData && kReturnData && kMatchLimit && kMatchLimitOne;
    }

    // a query of the item of the name (with extra keys and values)
    CFTypeRef Query(const std::string & name, std::vector<const void *> keys, std::vector<const void *> values, std::vector<CFTypeRef> & owned)
    {
        const unsigned int utf8 = 0x08000100;
        CFTypeRef service = StringCreate(nullptr,Service(),utf8);
        CFTypeRef account = StringCreate(nullptr,name.c_str(),utf8);
        owned.push_back(service);
        owned.push_back(account);
        keys.insert(keys.begin(),{kClass,kService,kAccount});
        values.insert(values.begin(),{kClassGeneric,service,account});
        CFTypeRef q = DictionaryCreate(nullptr,keys.data(),values.data(),(long)(keys.size()),keyCallBacks,valueCallBacks);
        owned.push_back(q);
        return q;
    }

    void Free(std::vector<CFTypeRef> & owned)
    {
        for(CFTypeRef r : owned) if(r) Release(r);
        owned.clear();
    }
};

inline void SystemErase(const std::string & name)
{
    MacKeychain & k = MacKeychain::Get();
    if(!k.ok) return;
    std::vector<MacKeychain::CFTypeRef> owned;
    k.ItemDelete(k.Query(name,{},{},owned));
    k.Free(owned);
}

inline bool SystemStore(const std::string & name, const std::string & value)
{
    MacKeychain & k = MacKeychain::Get();
    if(!k.ok) return false;
    SystemErase(name);
    std::vector<MacKeychain::CFTypeRef> owned;
    MacKeychain::CFTypeRef data = k.DataCreate(nullptr,(const unsigned char *)(value.data()),(long)(value.size()));
    owned.push_back(data);
    int st = k.ItemAdd(k.Query(name,{k.kValueData},{data},owned),nullptr);
    k.Free(owned);
    return st == 0;
}

inline bool SystemLoad(const std::string & name, std::string & value)
{
    MacKeychain & k = MacKeychain::Get();
    if(!k.ok) return false;
    std::vector<MacKeychain::CFTypeRef> owned;
    MacKeychain::CFTypeRef result = nullptr;
    int st = k.ItemCopyMatching(k.Query(name,{k.kReturnData,k.kMatchLimit},{k.cfTrue,k.kMatchLimitOne},owned),&result);
    k.Free(owned);
    if(st != 0 || result == nullptr)
    {
        return false;
    }
    value.assign((const char *)(k.DataGetBytePtr(result)),(size_t)(k.DataGetLength(result)));
    k.Release(result);
    return !value.empty();
}

// --- Linux and other: the Secret Service (libsecret, loaded when needed) -------------------------------------------

#elif !defined(__EMSCRIPTEN__)

struct SecretService
{
    // the layout of SecretSchema of libsecret 0.18 and later, stable
    struct Attribute { const char * name; int type; };
    struct Schema
    {
        const char * name;
        int flags;
        Attribute attributes[32];
        int reserved;
        void * reserved1, * reserved2, * reserved3, * reserved4, * reserved5, * reserved6, * reserved7;
    };
    bool ok = false;
    Schema schema;
    int (*StoreSync)(const Schema *,const char *,const char *,const char *,void *,void **,...) = nullptr;
    char * (*LookupSync)(const Schema *,void *,void **,...) = nullptr;
    int (*ClearSync)(const Schema *,void *,void **,...) = nullptr;
    void (*PasswordFree)(char *) = nullptr;

    static SecretService & Get()
    {
        static SecretService s;
        static std::once_flag once;
        std::call_once(once,[](){ s.Load(); });
        return s;
    }

    void Load()
    {
        std::memset(&schema,0,sizeof(schema));
        schema.name = "org.fasthazard.Secret";
        schema.flags = 0;
        schema.attributes[0] = {"service",0};
        schema.attributes[1] = {"name",0};
        // no desktop session: no Secret Service to talk to, the file is used
        if(std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr && std::getenv("XDG_RUNTIME_DIR") == nullptr)
        {
            return;
        }
        void * lib = dlopen("libsecret-1.so.0",RTLD_LAZY | RTLD_LOCAL);
        if(lib == nullptr)
        {
            return;
        }
        StoreSync = (int (*)(const Schema *,const char *,const char *,const char *,void *,void **,...))(dlsym(lib,"secret_password_store_sync"));
        LookupSync = (char * (*)(const Schema *,void *,void **,...))(dlsym(lib,"secret_password_lookup_sync"));
        ClearSync = (int (*)(const Schema *,void *,void **,...))(dlsym(lib,"secret_password_clear_sync"));
        PasswordFree = (void (*)(char *))(dlsym(lib,"secret_password_free"));
        ok = StoreSync && LookupSync && ClearSync && PasswordFree;
    }
};

inline bool SystemStore(const std::string & name, const std::string & value)
{
    SecretService & s = SecretService::Get();
    if(!s.ok) return false;
    std::string label = std::string(Service()) + " " + name;
    return s.StoreSync(&s.schema,nullptr,label.c_str(),value.c_str(),nullptr,nullptr,"service",Service(),"name",name.c_str(),(char *)(nullptr)) != 0;
}

inline bool SystemLoad(const std::string & name, std::string & value)
{
    SecretService & s = SecretService::Get();
    if(!s.ok) return false;
    char * p = s.LookupSync(&s.schema,nullptr,nullptr,"service",Service(),"name",name.c_str(),(char *)(nullptr));
    if(p == nullptr)
    {
        return false;
    }
    value = p;
    s.PasswordFree(p);
    return !value.empty();
}

inline void SystemErase(const std::string & name)
{
    SecretService & s = SecretService::Get();
    if(!s.ok) return;
    s.ClearSync(&s.schema,nullptr,nullptr,"service",Service(),"name",name.c_str(),(char *)(nullptr));
}

#elif defined(__EMSCRIPTEN__)

// --- the web build: the store of the page, window.fhSecrets (wasm/app/secure.js) ------------------------------------
// In the Android app the secrets are kept by the app, encrypted with a key of the Android Keystore that never leaves
// the device (MainActivity.kt); in a browser there is none (the file is used). The page is asked on its own thread
// (MAIN_THREAD_EM_ASM: also from a thread of the program, which waits for the answer).

inline bool SystemStoreThere()
{
    return MAIN_THREAD_EM_ASM_INT({ return (typeof window !== "undefined" && window.fhSecrets)? 1 : 0; }) != 0;
}

inline bool SystemStore(const std::string & name, const std::string & value)
{
    return MAIN_THREAD_EM_ASM_INT({
        if (typeof window === "undefined" || !window.fhSecrets) return 0;
        return window.fhSecrets.store(UTF8ToString($0), UTF8ToString($1)) ? 1 : 0;
    }, name.c_str(), value.c_str()) != 0;
}

inline bool SystemLoad(const std::string & name, std::string & value)
{
    char * v = (char *)(uintptr_t)MAIN_THREAD_EM_ASM_INT({
        if (typeof window === "undefined" || !window.fhSecrets) return 0;
        const v = window.fhSecrets.load(UTF8ToString($0));
        return (typeof v === "string" && v.length > 0) ? stringToNewUTF8(v) : 0;
    }, name.c_str());
    if(v == nullptr)
    {
        return false;
    }
    value = v;
    std::memset(v,0,value.size());
    std::free(v);
    return !value.empty();
}

inline void SystemErase(const std::string & name)
{
    MAIN_THREAD_EM_ASM({
        if (typeof window !== "undefined" && window.fhSecrets) window.fhSecrets.erase(UTF8ToString($0));
    }, name.c_str());
}

#else

inline bool SystemStore(const std::string &, const std::string &) { return false; }
inline bool SystemLoad(const std::string &, std::string &) { return false; }
inline void SystemErase(const std::string &) {}

#endif

// --- the store ------------------------------------------------------------------------------------------------------

// stores a secret in the credential store of the system, else in the file; where it went in where
inline bool Store(const std::string & name, const std::string & value, Where * where = nullptr)
{
    if(where) *where = Where::None;
    if(value.empty())
    {
        return false;
    }
    if(SystemStore(name,value))
    {
        // an older copy in the file goes
        FileErase(name);
        if(where) *where = Where::System;
        return true;
    }
    if(FileStore(name,value))
    {
        if(where) *where = Where::File;
        return true;
    }
    return false;
}

// the secret of the name: from the system, else from the file
inline bool Load(const std::string & name, std::string & value, Where * where = nullptr)
{
    value.clear();
    if(SystemLoad(name,value))
    {
        if(where) *where = Where::System;
        return true;
    }
    if(FileLoad(name,value))
    {
        if(where) *where = Where::File;
        return true;
    }
    if(where) *where = Where::None;
    return false;
}

// removes the secret from every place where it may be
inline void Erase(const std::string & name)
{
    SystemErase(name);
    FileErase(name);
}

// whether the system has a credential store here (not the file of the last resort)
inline bool SystemAvailable()
{
#if defined(_WIN32)
    return true;
#elif defined(__APPLE__)
    return MacKeychain::Get().ok;
#elif !defined(__EMSCRIPTEN__)
    return SecretService::Get().ok;
#else
    return SystemStoreThere();
#endif
}

// where secrets are kept on this computer, as text
inline std::string SystemName()
{
#if defined(_WIN32)
    return "the Windows Credential Manager";
#elif defined(__APPLE__)
    return MacKeychain::Get().ok? "the macOS Keychain" : "a protected file";
#elif !defined(__EMSCRIPTEN__)
    return SecretService::Get().ok? "the Secret Service (keyring)" : "a protected file";
#else
    return SystemStoreThere()? "the Android Keystore" : "a file";
#endif
}

} // namespace fhsecret

#endif // FHSECRETSTORE_H
