#ifndef FHCURLTLS_H
#define FHCURLTLS_H

/*
 * Checked secure connections (https) with libcurl on every system.
 * curl with OpenSSL does not know where the trusted certificates of Windows are (CURLSSLOPT_NATIVE_CA only works in
 * newer curl versions), so connections fail with "SSL peer certificate or SSH remote key was not OK" or "unable to get
 * local issuer certificate". FHCurlTls gives curl the certificates:
 *  - a bundle named by the environment (CURL_CA_BUNDLE, SSL_CERT_FILE), or cacert.pem / curl-ca-bundle.crt next to the
 *    program
 *  - on Windows the trusted root certificates of the system (the ROOT and CA stores of Windows), written once per
 *    session to a PEM file in the temporary folder (only system libraries: crypt32)
 *  - curl with the Schannel backend of Windows needs none of this, it uses the system itself
 *  - on macOS and Linux the certificate file of the system (/etc/ssl/cert.pem, ...): a curl built elsewhere looks where it
 *    was built
 * FHCurlIsCertificateError tells whether a failed request failed on the certificate, for a clear message (or, for public
 * data only, a repeat without the check).
 */

#include <string>
#include <algorithm>
#include <mutex>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <curl/curl.h>
#include "executablepath.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

// whether curl uses the TLS of Windows itself (Schannel). A curl with several TLS backends (MSYS2: "OpenSSL/3.4.1
// (Schannel)") names the ones it does not use in parentheses: only the one in use counts
inline bool FHCurlUsesSchannel()
{
    curl_version_info_data * v = curl_version_info(CURLVERSION_NOW);
    std::string ssl = (v != nullptr && v->ssl_version != nullptr)? v->ssl_version : "";
    std::string active;
    int depth = 0;
    for(char ch : ssl)
    {
        if(ch == '(') depth++;
        else if(ch == ')') depth = std::max(0,depth - 1);
        else if(depth == 0) active += ch;
    }
    return active.find("Schannel") != std::string::npos || active.find("schannel") != std::string::npos;
}

#ifdef _WIN32
// the trusted certificates of Windows as a PEM file (written once per session); empty when it fails
inline std::string FHWindowsCertificateBundle()
{
    static std::once_flag once;
    static std::string path;
    std::call_once(once,[]()
    {
        std::string pem;
        size_t count = 0;
        for(const wchar_t * storename : {L"ROOT",L"CA"})
        {
            HCERTSTORE store = CertOpenSystemStoreW(0,storename);
            if(store == nullptr) continue;
            PCCERT_CONTEXT ctx = nullptr;
            while((ctx = CertEnumCertificatesInStore(store,ctx)) != nullptr)
            {
                DWORD len = 0;
                if(!CryptBinaryToStringA(ctx->pbCertEncoded,ctx->cbCertEncoded,CRYPT_STRING_BASE64HEADER | CRYPT_STRING_NOCR,nullptr,&len)) continue;
                std::string b(len,'\0');
                if(!CryptBinaryToStringA(ctx->pbCertEncoded,ctx->cbCertEncoded,CRYPT_STRING_BASE64HEADER | CRYPT_STRING_NOCR,b.data(),&len)) continue;
                b.resize(len);
                while(!b.empty() && b.back() == '\0') b.pop_back();
                pem += b;
                count++;
            }
            CertCloseStore(store,0);
        }
        if(count == 0) return;
        std::error_code ec;
        std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
        std::filesystem::create_directories(dir,ec);
        std::filesystem::path file = dir / "ca-bundle.pem";
        std::ofstream f(file,std::ios::binary);
        if(!f.good()) return;
        f << pem;
        f.close();
        path = file.string();
    });
    return path;
}
#endif

// the certificate bundle for curl ("" when curl finds the certificates itself)
inline std::string FHCurlCertificateBundle()
{
    for(const char * env : {"CURL_CA_BUNDLE","SSL_CERT_FILE"})
    {
        const char * v = std::getenv(env);
        std::error_code ec;
        if(v != nullptr && v[0] != '\0' && std::filesystem::exists(v,ec)) return v;
    }
    std::error_code ec;
    std::filesystem::path exe(getExecutableDirectory());
    for(const char * n : {"cacert.pem","curl-ca-bundle.crt"})
    {
        if(std::filesystem::exists(exe / n,ec)) return (exe / n).string();
    }
#ifdef _WIN32
    if(!FHCurlUsesSchannel())
    {
        return FHWindowsCertificateBundle();
    }
#elif !defined(__EMSCRIPTEN__)
    //the certificates of the system: a curl that comes with the program (built elsewhere, with OpenSSL) looks where it
    //was built, not here, and every https request fails (macOS: /etc/ssl/cert.pem, kept current by the system;
    //Homebrew; the Linux distributions)
    for(const char * p : {
#if defined(__APPLE__)
        "/etc/ssl/cert.pem", "/opt/homebrew/etc/ca-certificates/cert.pem", "/usr/local/etc/ca-certificates/cert.pem",
        "/opt/homebrew/etc/openssl@3/cert.pem", "/usr/local/etc/openssl@3/cert.pem"
#else
        "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem",
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", "/etc/ssl/cert.pem"
#endif
        })
    {
        if(std::filesystem::exists(p,ec)) return p;
    }
#endif
    return "";
}

// sets up the checked secure connection of a request
inline void FHCurlTls(CURL * c)
{
    curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
    std::string bundle = FHCurlCertificateBundle();
    if(!bundle.empty())
    {
        curl_easy_setopt(c,CURLOPT_CAINFO,bundle.c_str());
    }
#if defined(_WIN32) && defined(CURLSSLOPT_NATIVE_CA)
    else
    {
        curl_easy_setopt(c,CURLOPT_SSL_OPTIONS,(long)(CURLSSLOPT_NATIVE_CA));
    }
#endif
}

// whether a request failed on the certificate of the server or the certificates of this computer
inline bool FHCurlIsCertificateError(CURLcode rc)
{
    return rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE || rc == CURLE_SSL_CERTPROBLEM ||
           rc == CURLE_SSL_ISSUER_ERROR
#if LIBCURL_VERSION_NUM < 0x073e00
           || rc == CURLE_SSL_CACERT
#endif
           ;
}

#endif // FHCURLTLS_H
