// The network of FastHazard in the browser: libcurl over the fetch of the browser.
//
// A page has no sockets, so the transfers of libcurl can not connect. The functions of libcurl that the code uses are
// wrapped at the link (-Wl,--wrap=curl_easy_perform ..., wasm/CMakeLists.txt): the options of a handle are recorded as
// they are set, and a transfer is made with a synchronous XMLHttpRequest (allowed in workers: the module and its
// threads all run in workers), its headers and body given to the callbacks of the handle as libcurl would. The multi
// interface runs its handles one after the other. Everything else of libcurl (escaping, lists, URLs) is the real one.
//
// What the browser allows: only servers that allow it (CORS: open data such as AWS open data, STAC catalogs and many
// tile servers do; servers without it fail, as a page can not read their answers), only http and https, and some
// headers are set by the browser itself (User-Agent, Cookie, ...). FTP, uploads of forms (mime) and websockets fail.
// The page can route the requests to other sites through a proxy that makes them itself, so no server has to allow
// pages (RouteOf below): the Android app does (MainActivity.kt), and a website can name one (wasm/app/index.html).

#include <emscripten/emscripten.h>
#include <curl/curl.h>

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{

// the options of a handle that a transfer needs
struct FHWebTransfer
{
    std::string url, method, body, range, userpwd, accept_encoding;
    bool post = false, nobody = false, has_body = false;
    long body_size = -1;
    std::vector<std::string> headers;
    curl_write_callback write = nullptr;
    void * write_data = nullptr;
    curl_write_callback header = nullptr;
    void * header_data = nullptr;
    curl_xferinfo_callback xferinfo = nullptr;
    void * xferinfo_data = nullptr;
    bool noprogress = true;
    long timeout_ms = 0;
    char * error_buffer = nullptr;
    // the result
    long code = 0;
    std::string content_type, effective_url;
    double downloaded = 0.0, seconds = 0.0;
};

std::mutex g_mtx;
std::map<CURL *,FHWebTransfer> g_transfers;
// the multi interface: the handles of every multi handle, and the messages of the transfers that are done
std::map<CURLM *,std::vector<CURL *>> g_multi;
std::map<CURLM *,std::deque<CURLMsg>> g_messages;

FHWebTransfer & Of(CURL * h)
{
    return g_transfers[h];
}

// Where a request goes, as the page says (wasm/app/index.html, fhWebRoute): to the server itself, or through a proxy
// (FH_WEB_PROXY) that takes the address, escaped, after its own: the Android app, or a proxy of the website, either of
// which makes the request itself, so the server does not have to allow pages (CORS). The page's own site
// (FH_WEB_ORIGIN) is asked directly. A proxy that can not see the body of a request (FH_WEB_PROXY_BODY=header: the
// app, Android does not show bodies) gets it in the header X-FH-Body, in base64; a body too large for a header goes
// to the server itself.
struct FHWebRoute
{
    std::string url;        // the address asked
    std::string headers;    // headers of the route, lines
    bool proxied = false;
};

constexpr size_t kMaxBodyInHeader = 192 * 1024;

std::string EnvText(const char * name)
{
    const char * v = std::getenv(name);
    return v? v : "";
}

// an address as a value of a query (RFC 3986: all but the unreserved characters escaped)
std::string Escaped(const std::string & s)
{
    static const char * hex = "0123456789ABCDEF";
    std::string e;
    for(unsigned char c : s)
    {
        if(std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') e += (char)(c);
        else { e += '%'; e += hex[c >> 4]; e += hex[c & 15]; }
    }
    return e;
}

std::string Base64(const std::string & s)
{
    static const char * abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string e;
    e.reserve((s.size() + 2) / 3 * 4);
    for(size_t i = 0; i < s.size(); i += 3)
    {
        unsigned int n = (unsigned char)(s[i]) << 16;
        if(i + 1 < s.size()) n |= (unsigned char)(s[i + 1]) << 8;
        if(i + 2 < s.size()) n |= (unsigned char)(s[i + 2]);
        e += abc[(n >> 18) & 63];
        e += abc[(n >> 12) & 63];
        e += i + 1 < s.size()? abc[(n >> 6) & 63] : '=';
        e += i + 2 < s.size()? abc[n & 63] : '=';
    }
    return e;
}

FHWebRoute RouteOf(const std::string & url, const std::string & body)
{
    static const std::string proxy = EnvText("FH_WEB_PROXY"), origin = EnvText("FH_WEB_ORIGIN");
    static const bool body_in_header = EnvText("FH_WEB_PROXY_BODY") == "header";
    FHWebRoute r{url,"",false};
    const bool own_site = !origin.empty() && (url == origin || url.rfind(origin + "/",0) == 0);
    if(proxy.empty() || own_site) return r;
    if(body_in_header && !body.empty())
    {
        if(body.size() > kMaxBodyInHeader) return r;
        r.headers = "X-FH-Body: " + Base64(body) + "\n";
    }
    r.url = proxy + Escaped(url);
    r.proxied = true;
    return r;
}

} // namespace

// the request in the browser: synchronous, binary; the answer in memory of the module (freed by the caller)
EM_JS(int, fh_web_request, (const char * method, const char * url, const char * headers, const char * body, int body_len,
                            int timeout_ms, char ** out_headers, char ** out_body, int * out_len, char ** out_url), {
    try {
        var xhr = new XMLHttpRequest();
        xhr.open(UTF8ToString(method), UTF8ToString(url), false);
        // (on the thread of the page, the program: a synchronous request can not be binary nor have a timeout there,
        // so the bytes come as text of single bytes; in workers, the toolbox and the threads, as they are)
        var page = typeof document !== 'undefined';
        if (page) xhr.overrideMimeType('text/plain; charset=x-user-defined');
        else {
            xhr.responseType = 'arraybuffer';
            if (timeout_ms > 0) xhr.timeout = timeout_ms;
        }
        var hs = UTF8ToString(headers).split('\n');
        for (var i = 0; i < hs.length; i++) {
            var k = hs[i].indexOf(':');
            if (k <= 0) continue;
            try { xhr.setRequestHeader(hs[i].substring(0, k).trim(), hs[i].substring(k + 1).trim()); } catch (e) { }
        }
        // (the body is copied out of the shared memory of the module: XMLHttpRequest does not take a view of it)
        xhr.send(body_len > 0 ? HEAPU8.slice(body, body + body_len) : null);
        var head = xhr.getAllResponseHeaders() || "";
        var bytes;
        if (page) {
            var t = xhr.responseText || "";
            bytes = new Uint8Array(t.length);
            for (var j = 0; j < t.length; j++) bytes[j] = t.charCodeAt(j) & 255;
        } else bytes = new Uint8Array(xhr.response || new ArrayBuffer(0));
        var hlen = lengthBytesUTF8(head) + 1, hp = _malloc(hlen);
        stringToUTF8(head, hp, hlen);
        var bp = _malloc(Math.max(1, bytes.length));
        HEAPU8.set(bytes, bp);
        var u = xhr.responseURL || UTF8ToString(url), ulen = lengthBytesUTF8(u) + 1, up = _malloc(ulen);
        stringToUTF8(u, up, ulen);
        HEAP32[out_headers >> 2] = hp;
        HEAP32[out_body >> 2] = bp;
        HEAP32[out_len >> 2] = bytes.length;
        HEAP32[out_url >> 2] = up;
        return xhr.status;
    } catch (e) {
        // (once per server: a server that does not allow pages (CORS) or no network; in the console of the page, and
        // in the start log of the Android app)
        try {
            var host = new URL(UTF8ToString(url)).host;
            self.fhFailedHosts = self.fhFailedHosts || {};
            if (!self.fhFailedHosts[host]) {
                self.fhFailedHosts[host] = 1;
                console.warn('network: could not read ' + UTF8ToString(url) + ' (' + (e && e.name || e) + '): no network, or the server does not allow pages (CORS)');
            }
        } catch (e2) { }
        return -1;
    }
});

extern "C"
{

CURLcode __real_curl_easy_setopt(CURL * h, CURLoption o, ...);
CURLcode __real_curl_easy_getinfo(CURL * h, CURLINFO i, ...);
void __real_curl_easy_cleanup(CURL * h);
void __real_curl_easy_reset(CURL * h);
CURL * __real_curl_easy_duphandle(CURL * h);
CURLMcode __real_curl_multi_add_handle(CURLM * m, CURL * h);
CURLMcode __real_curl_multi_remove_handle(CURLM * m, CURL * h);
CURLMcode __real_curl_multi_cleanup(CURLM * m);

// (the wrappers have the signatures of libcurl, whose fixed argument before the ... is an enum: va_start after an enum
// is what libcurl itself does, and fine where the enum has the size of an int, as in WebAssembly; clang warns of it)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wvarargs"

CURLcode __wrap_curl_easy_setopt(CURL * h, CURLoption o, ...)
{
    va_list ap;
    va_start(ap,o);
    // (the value by the type of the option, as libcurl reads it)
    long lv = 0;
    void * pv = nullptr;
    curl_off_t ov = 0;
    int type = (int)(o) / 10000 * 10000;
    if(type == CURLOPTTYPE_LONG) lv = va_arg(ap,long);
    else if(type == CURLOPTTYPE_OFF_T) ov = va_arg(ap,curl_off_t);
    else pv = va_arg(ap,void *);
    va_end(ap);
    {
        std::lock_guard<std::mutex> l(g_mtx);
        FHWebTransfer & t = Of(h);
        switch(o)
        {
            case CURLOPT_URL: t.url = pv? (const char *)(pv) : ""; break;
            case CURLOPT_CUSTOMREQUEST: t.method = pv? (const char *)(pv) : ""; break;
            case CURLOPT_POST: t.post = lv != 0; break;
            case CURLOPT_HTTPGET: if(lv) { t.post = false; t.has_body = false; t.method.clear(); } break;
            case CURLOPT_NOBODY: t.nobody = lv != 0; break;
            case CURLOPT_POSTFIELDS:
            case CURLOPT_COPYPOSTFIELDS:
                t.has_body = pv != nullptr;
                t.body = pv? std::string((const char *)(pv),t.body_size >= 0? (size_t)(t.body_size) : std::strlen((const char *)(pv))) : "";
                t.post = true;
                break;
            case CURLOPT_POSTFIELDSIZE: t.body_size = lv; if(t.has_body && lv >= 0) t.body.resize((size_t)(lv)); break;
            case CURLOPT_POSTFIELDSIZE_LARGE: t.body_size = (long)(ov); if(t.has_body && ov >= 0) t.body.resize((size_t)(ov)); break;
            case CURLOPT_HTTPHEADER:
                t.headers.clear();
                for(curl_slist * s = (curl_slist *)(pv); s != nullptr; s = s->next) if(s->data) t.headers.push_back(s->data);
                break;
            case CURLOPT_WRITEFUNCTION: t.write = (curl_write_callback)(pv); break;
            case CURLOPT_WRITEDATA: t.write_data = pv; break;
            case CURLOPT_HEADERFUNCTION: t.header = (curl_write_callback)(pv); break;
            case CURLOPT_HEADERDATA: t.header_data = pv; break;
            case CURLOPT_XFERINFOFUNCTION: t.xferinfo = (curl_xferinfo_callback)(pv); break;
            case CURLOPT_XFERINFODATA: t.xferinfo_data = pv; break;
            case CURLOPT_NOPROGRESS: t.noprogress = lv != 0; break;
            case CURLOPT_RANGE: t.range = pv? (const char *)(pv) : ""; break;
            case CURLOPT_USERPWD: t.userpwd = pv? (const char *)(pv) : ""; break;
            case CURLOPT_TIMEOUT: t.timeout_ms = lv * 1000; break;
            case CURLOPT_TIMEOUT_MS: t.timeout_ms = lv; break;
            case CURLOPT_ERRORBUFFER: t.error_buffer = (char *)(pv); break;
            default: break;
        }
    }
    // (libcurl keeps the options too: for getinfo, duphandle and what is not wrapped)
    if(type == CURLOPTTYPE_LONG) return __real_curl_easy_setopt(h,o,lv);
    if(type == CURLOPTTYPE_OFF_T) return __real_curl_easy_setopt(h,o,ov);
    return __real_curl_easy_setopt(h,o,pv);
}

CURLcode __wrap_curl_easy_perform(CURL * h)
{
    FHWebTransfer t;
    {
        std::lock_guard<std::mutex> l(g_mtx);
        t = Of(h);
    }
    if(t.url.rfind("http://",0) != 0 && t.url.rfind("https://",0) != 0)
    {
        if(t.error_buffer) std::snprintf(t.error_buffer,CURL_ERROR_SIZE,"only http and https in the browser: %s",t.url.c_str());
        return CURLE_UNSUPPORTED_PROTOCOL;
    }
    std::string method = !t.method.empty()? t.method : (t.nobody? "HEAD" : ((t.post || t.has_body)? "POST" : "GET"));
    std::string headers;
    for(const std::string & s : t.headers) headers += s + "\n";
    if(!t.range.empty()) headers += "Range: bytes=" + t.range + "\n";
    const FHWebRoute route = RouteOf(t.url,t.body);
    headers += route.headers;
    double t0 = emscripten_get_now();
    char * out_headers = nullptr, * out_body = nullptr, * out_url = nullptr;
    int out_len = 0;
    int status = fh_web_request(method.c_str(),route.url.c_str(),headers.c_str(),t.body.data(),(int)(t.body.size()),(int)(t.timeout_ms),
                                &out_headers,&out_body,&out_len,&out_url);
    t.seconds = (emscripten_get_now() - t0)/1000.0;
    CURLcode result = CURLE_OK;
    if(status <= 0)
    {
        // (no answer the page may read: the network, or a server that does not allow it, CORS)
        if(t.error_buffer) std::snprintf(t.error_buffer,CURL_ERROR_SIZE,"the browser could not read %s (network, or the server does not allow pages: CORS)",t.url.c_str());
        result = CURLE_COULDNT_CONNECT;
    }else
    {
        t.code = status;
        // (through a proxy: the address after the redirects is what the proxy says in X-FH-URL, else the one asked)
        t.effective_url = route.proxied? t.url : (out_url? out_url : t.url);
        // the headers, as lines, to the header callback (a status line first, as libcurl gives it)
        std::string hs = out_headers? out_headers : "";
        std::vector<std::string> lines = {"HTTP/1.1 " + std::to_string(status) + "\r\n"};
        size_t a = 0;
        while(a < hs.size())
        {
            size_t b = hs.find("\r\n",a);
            if(b == std::string::npos) b = hs.size();
            std::string line = hs.substr(a,b - a);
            if(!line.empty()) lines.push_back(line + "\r\n");
            std::string low = line;
            for(char & c : low) c = (char)(std::tolower((unsigned char)(c)));
            if(low.rfind("content-type:",0) == 0) { t.content_type = line.substr(13); while(!t.content_type.empty() && t.content_type[0] == ' ') t.content_type.erase(0,1); }
            if(route.proxied && low.rfind("x-fh-url:",0) == 0) { t.effective_url = line.substr(9); while(!t.effective_url.empty() && t.effective_url[0] == ' ') t.effective_url.erase(0,1); }
            a = b + 2;
        }
        lines.push_back("\r\n");
        if(t.header)
        {
            for(std::string & l : lines) if(t.header(l.data(),1,l.size(),t.header_data) != l.size()) { result = CURLE_WRITE_ERROR; break; }
        }
        // the body, in parts, to the write callback (or the FILE * of WRITEDATA, as libcurl does without a callback)
        if(result == CURLE_OK && !t.nobody)
        {
            size_t part = 1 << 16;
            for(size_t off = 0; off < (size_t)(out_len); off += part)
            {
                size_t n = std::min(part,(size_t)(out_len) - off);
                size_t w = t.write? t.write(out_body + off,1,n,t.write_data) : std::fwrite(out_body + off,1,n,t.write_data? (FILE *)(t.write_data) : stdout);
                if(w != n) { result = CURLE_WRITE_ERROR; break; }
                t.downloaded += (double)(n);
                if(!t.noprogress && t.xferinfo && t.xferinfo(t.xferinfo_data,out_len,(curl_off_t)(off + n),0,0) != 0) { result = CURLE_ABORTED_BY_CALLBACK; break; }
            }
        }
    }
    std::free(out_headers);
    std::free(out_body);
    std::free(out_url);
    {
        std::lock_guard<std::mutex> l(g_mtx);
        FHWebTransfer & r = Of(h);
        r.code = t.code;
        r.content_type = t.content_type;
        r.effective_url = t.effective_url;
        r.downloaded = t.downloaded;
        r.seconds = t.seconds;
    }
    return result;
}

CURLcode __wrap_curl_easy_getinfo(CURL * h, CURLINFO i, ...)
{
    va_list ap;
    va_start(ap,i);
    void * p = va_arg(ap,void *);
    va_end(ap);
    std::lock_guard<std::mutex> l(g_mtx);
    auto it = g_transfers.find(h);
    if(it != g_transfers.end())
    {
        FHWebTransfer & t = it->second;
        switch(i)
        {
            case CURLINFO_RESPONSE_CODE: *(long *)(p) = t.code; return CURLE_OK;
            case CURLINFO_CONTENT_TYPE: *(const char **)(p) = t.content_type.empty()? nullptr : t.content_type.c_str(); return CURLE_OK;
            case CURLINFO_EFFECTIVE_URL: *(const char **)(p) = t.effective_url.empty()? t.url.c_str() : t.effective_url.c_str(); return CURLE_OK;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            // deprecated in libcurl, but GDAL still asks for it
            case CURLINFO_SIZE_DOWNLOAD: *(double *)(p) = t.downloaded; return CURLE_OK;
#pragma clang diagnostic pop
            case CURLINFO_SIZE_DOWNLOAD_T: *(curl_off_t *)(p) = (curl_off_t)(t.downloaded); return CURLE_OK;
            case CURLINFO_TOTAL_TIME: *(double *)(p) = t.seconds; return CURLE_OK;
            case CURLINFO_TOTAL_TIME_T: *(curl_off_t *)(p) = (curl_off_t)(t.seconds * 1e6); return CURLE_OK;
            default: break;
        }
    }
    return __real_curl_easy_getinfo(h,i,p);
}

#pragma clang diagnostic pop

void __wrap_curl_easy_cleanup(CURL * h)
{
    {
        std::lock_guard<std::mutex> l(g_mtx);
        g_transfers.erase(h);
    }
    __real_curl_easy_cleanup(h);
}

void __wrap_curl_easy_reset(CURL * h)
{
    {
        std::lock_guard<std::mutex> l(g_mtx);
        g_transfers.erase(h);
    }
    __real_curl_easy_reset(h);
}

CURL * __wrap_curl_easy_duphandle(CURL * h)
{
    CURL * d = __real_curl_easy_duphandle(h);
    std::lock_guard<std::mutex> l(g_mtx);
    auto it = g_transfers.find(h);
    if(d != nullptr && it != g_transfers.end()) g_transfers[d] = it->second;
    return d;
}

// --- the multi interface: its transfers one after the other, at curl_multi_perform --------------------------------

CURLMcode __wrap_curl_multi_add_handle(CURLM * m, CURL * h)
{
    {
        std::lock_guard<std::mutex> l(g_mtx);
        g_multi[m].push_back(h);
    }
    return __real_curl_multi_add_handle(m,h);
}

CURLMcode __wrap_curl_multi_remove_handle(CURLM * m, CURL * h)
{
    {
        std::lock_guard<std::mutex> l(g_mtx);
        auto & v = g_multi[m];
        for(size_t i = 0; i < v.size(); i++) if(v[i] == h) { v.erase(v.begin() + (long)(i)); break; }
    }
    return __real_curl_multi_remove_handle(m,h);
}

CURLMcode __wrap_curl_multi_perform(CURLM * m, int * running)
{
    std::vector<CURL *> todo;
    {
        std::lock_guard<std::mutex> l(g_mtx);
        todo.swap(g_multi[m]);
    }
    for(CURL * h : todo)
    {
        CURLcode r = __wrap_curl_easy_perform(h);
        CURLMsg msg;
        std::memset(&msg,0,sizeof(msg));
        msg.msg = CURLMSG_DONE;
        msg.easy_handle = h;
        msg.data.result = r;
        std::lock_guard<std::mutex> l(g_mtx);
        g_messages[m].push_back(msg);
    }
    if(running) *running = 0;
    return CURLM_OK;
}

CURLMsg * __wrap_curl_multi_info_read(CURLM * m, int * left)
{
    static thread_local CURLMsg out;
    std::lock_guard<std::mutex> l(g_mtx);
    auto & q = g_messages[m];
    if(q.empty())
    {
        if(left) *left = 0;
        return nullptr;
    }
    out = q.front();
    q.pop_front();
    if(left) *left = (int)(q.size());
    return &out;
}

CURLMcode __wrap_curl_multi_poll(CURLM *, curl_waitfd *, unsigned int, int, int * numfds)
{
    if(numfds) *numfds = 0;
    return CURLM_OK;
}

CURLMcode __wrap_curl_multi_wait(CURLM *, curl_waitfd *, unsigned int, int, int * numfds)
{
    if(numfds) *numfds = 0;
    return CURLM_OK;
}

CURLMcode __wrap_curl_multi_cleanup(CURLM * m)
{
    {
        std::lock_guard<std::mutex> l(g_mtx);
        g_multi.erase(m);
        g_messages.erase(m);
    }
    return __real_curl_multi_cleanup(m);
}

} // extern "C"
