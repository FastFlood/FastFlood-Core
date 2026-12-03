// The web server of scripts (fhserver.h) with cpp-httplib (only in this file, as it brings the headers of sockets).
#ifdef _WIN32
#ifdef _WIN32_WINNT
#undef _WIN32_WINNT
#endif
#define _WIN32_WINNT 0x0A00
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include "fhunicode.h"
#include "fhserver.h"
#include <map>
#include <set>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <cmath>
#include <sstream>
#include <filesystem>
#include <condition_variable>
#include <algorithm>
#include <random>
#include <cstring>
#include <cstdio>
#include <unordered_map>
#include <openssl/rand.h>
#include "../external/json/json.hpp"
#include "gdal_priv.h"
#include "cpl_vsi.h"
#define CPPHTTPLIB_THREAD_POOL_COUNT 8
#include "../external/httplib/httplib.h"
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif

namespace fhserve
{

using json = nlohmann::json;
const double R_EARTH = 6378137.0;
const double HALF = 20037508.342789244;

struct Layer
{
    std::shared_ptr<const Raster> raster;
    std::string geojson, style;
    std::array<double,4> bounds = {0,0,0,0};
};

struct Widget_
{
    std::string name, kind;
    json data;
    int width = 1;
    long version = 0;
};

struct Dash
{
    std::string title, options;
    std::vector<Widget_> widgets;
    long version = 0;
};

struct State
{
    std::mutex mu;
    std::condition_variable changed;
    std::unique_ptr<httplib::Server> server;
    std::thread thread;
    Options opt;
    std::map<std::string,Layer> layers;
    std::map<std::string,std::string> folders;          // prefix -> folder
    std::map<std::string,Dash> dashes;
    std::set<std::string> handlers, controls;           // controls: dash + "\n" + name
    std::deque<std::shared_ptr<Pending>> queue;
    std::condition_variable queued;
    long version = 0;
    std::atomic<bool> stopping{false};
    ~State()
    {
        //(the program ends: the server stops)
        stopping = true;
        changed.notify_all();
        if(server) server->stop();
        if(thread.joinable()) thread.join();
    }
};
State & S() { static State s; return s; }

// --- drawing of rasters ---------------------------------------------------------------------------------------------------

// an RGBA image (w x h) of a raster for a box in EPSG:3857 (geographic: the box in longitude and latitude)
std::vector<unsigned char> Draw(const Raster & r, double x0, double y0, double x1, double y1, int w, int h, bool geographic)
{
    std::vector<unsigned char> px((size_t)(w) * h * 4,0);
    for(int j = 0; j < h; j++)
    {
        double y = y1 - (j + 0.5) / h * (y1 - y0);
        if(geographic) { double lat = std::max(-85.05,std::min(85.05,y)); y = R_EARTH * std::log(std::tan(3.14159265358979 / 4 + lat * 3.14159265358979 / 360)); }
        int row = (int)(std::floor((y - r.gt[3]) / r.gt[5]));
        if(row < 0 || row >= r.h) continue;
        for(int i = 0; i < w; i++)
        {
            double x = x0 + (i + 0.5) / w * (x1 - x0);
            if(geographic) x = R_EARTH * x * 3.14159265358979 / 180.0;
            int col = (int)(std::floor((x - r.gt[0]) / r.gt[1]));
            if(col < 0 || col >= r.w) continue;
            float v = r.v[(size_t)(row) * r.w + col];
            if(!std::isfinite(v)) continue;
            int k = (int)(std::lround((v - r.vmin) / std::max(1e-30,r.vmax - r.vmin) * 255.0));
            const auto & c = r.lut[(size_t)(std::max(0,std::min(255,k)))];
            std::copy(c.begin(),c.end(),px.begin() + ((size_t)(j) * w + i) * 4);
        }
    }
    return px;
}

// a PNG of RGBA pixels (GDAL, in memory)
std::string Png(const std::vector<unsigned char> & px, int w, int h)
{
    static std::atomic<long> counter{0};
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    GDALDriver * png = GetGDALDriverManager()->GetDriverByName("PNG");
    if(mem == nullptr || png == nullptr) return "";
    GDALDataset * d = mem->Create("",w,h,4,GDT_Byte,nullptr);
    if(d == nullptr) return "";
    for(int b = 0; b < 4; b++)
    {
        std::vector<unsigned char> band((size_t)(w) * h);
        for(size_t i = 0; i < band.size(); i++) band[i] = px[i * 4 + (size_t)(b)];
        if(d->GetRasterBand(b + 1)->RasterIO(GF_Write,0,0,w,h,band.data(),w,h,GDT_Byte,0,0) != CE_None) { GDALClose(d); return ""; }
    }
    std::string f = "/vsimem/fhserve_" + std::to_string(counter++) + ".png";
    GDALDataset * o = png->CreateCopy(f.c_str(),d,FALSE,nullptr,nullptr,nullptr);
    GDALClose(d);
    if(o == nullptr) return "";
    GDALClose(o);
    vsi_l_offset len = 0;
    GByte * buf = VSIGetMemFileBuffer(f.c_str(),&len,FALSE);
    std::string s = buf? std::string((const char *)(buf),(size_t)(len)) : std::string();
    VSIUnlink(f.c_str());
    return s;
}

// --- pages -----------------------------------------------------------------------------------------------------------------

std::string Html(const std::string & s)
{
    std::string o;
    for(char c : s) { if(c == '<') o += "&lt;"; else if(c == '>') o += "&gt;"; else if(c == '&') o += "&amp;"; else if(c == '"') o += "&quot;"; else o += c; }
    return o;
}

const char * DashPage = R"FHDASH(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Dashboard</title>
<link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css" integrity="sha512-Zcn6bjR/8RZbLEpLIeOwNtzREBAJnUKESxces60Mpoj+2okopSAcSUIUOseddDm0cxnGQzxIR7vJgsLZbdLE3w==" crossorigin="">
<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js" integrity="sha512-BwHfrr4c9kmRkLw6iXFdzcdWV/PGkVgiIyIWLLlTSXzWQzxuSg4DiQUCpauz/EWjgk5TYQqX/kvn9pG1NpYfqg==" crossorigin=""></script>
<style>
:root{--bg:#f4f5f7;--card:#fff;--text:#1d2330;--muted:#667085;--line:#e4e7ec;--accent:#2563eb}
@media (prefers-color-scheme: dark){:root{--bg:#111418;--card:#1b2027;--text:#e6e8eb;--muted:#9aa3af;--line:#2b313a;--accent:#60a5fa}}
*{box-sizing:border-box}body{margin:0;font:14px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--text)}
header{padding:16px 20px;font-size:20px;font-weight:600;display:flex;justify-content:space-between;align-items:center}
header small{font-size:12px;color:var(--muted);font-weight:400}
#grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(280px,1fr));gap:14px;padding:0 20px 20px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;min-width:0}
.w2{grid-column:span 2}.w3{grid-column:span 3}.w4{grid-column:1/-1}
@media (max-width:700px){.w2,.w3{grid-column:auto}}
.name{color:var(--muted);font-size:12px;margin-bottom:6px;text-transform:uppercase;letter-spacing:.03em}
.value{font-size:32px;font-weight:600}.unit{font-size:14px;color:var(--muted);margin-left:4px}
.map{height:340px;border-radius:6px}table{border-collapse:collapse;width:100%;font-size:13px}
td,th{border-bottom:1px solid var(--line);padding:4px 6px;text-align:left}th{color:var(--muted);font-weight:500}
.tw{overflow:auto;max-height:320px}svg text{fill:var(--muted);font-size:11px}
button,select,input{font:inherit}button{background:var(--accent);color:#fff;border:0;border-radius:6px;padding:8px 14px;cursor:pointer}
input[type=range]{width:100%}.legend{font-size:12px;color:var(--muted);margin-top:4px}
pre{white-space:pre-wrap;margin:0;font:inherit}
</style></head><body>
<header><span id="title"></span><small id="status">connecting</small></header>
<div id="grid"></div>
<script>
const base = location.pathname.replace(/\/$/,'');
const token = new URLSearchParams(location.search).get('token') || '';
const q = token ? ('?token=' + encodeURIComponent(token)) : '';
const auth = token ? {'Authorization': 'Bearer ' + token} : {};
//(the data of the script is text, never markup: escaped wherever it goes into the page)
function esc(v){ return String(v ?? '').replace(/[&<>"']/g, ch => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'})[ch]); }
function color(v){ return /^(#[0-9a-fA-F]{3,8}|[a-zA-Z]{1,20}|rgba?\([0-9., %]{1,40}\))$/.test(String(v || '')) ? v : ''; }
let version = -1, cards = {}, maps = {};
const colors = ['#2563eb','#dc2626','#16a34a','#d97706','#7c3aed','#0891b2'];
function csv(t){ return t.trim().split(/\r?\n/).map(l => { const r = []; let c = '', s = false; for (const ch of l) { if (ch === '"') s = !s; else if (ch === ',' && !s) { r.push(c); c = ''; } else c += ch; } r.push(c); return r; }); }
function chart(el, d){
  const rows = csv(d.csv || ''); if (rows.length < 2) { el.textContent = 'no data'; return; }
  const head = rows[0], data = rows.slice(1), W = 560, H = 240, L = 48, B = 28;
  const xs = data.map(r => parseFloat(r[0])), numx = xs.every(v => isFinite(v));
  let ys = []; for (let k = 1; k < head.length; k++) ys.push(data.map(r => parseFloat(r[k])));
  const all = ys.flat().filter(v => isFinite(v)); if (!all.length) { el.textContent = 'no data'; return; }
  let y0 = Math.min(0, ...all), y1 = Math.max(...all); if (y1 === y0) y1 = y0 + 1;
  const logx = (d.options || '').includes('logx') && numx && xs.every(v => v > 0);
  const fx = v => logx ? Math.log10(v) : v;
  const x0 = numx ? Math.min(...xs.map(fx)) : 0, x1 = numx ? Math.max(...xs.map(fx)) : data.length - 1;
  const px = (v, i) => L + (W - L - 8) * ((numx ? fx(v) : i) - x0) / Math.max(1e-12, x1 - x0);
  const py = v => H - B - (H - B - 8) * (v - y0) / (y1 - y0);
  let s = `<svg viewBox="0 0 ${W} ${H}" width="100%">`;
  for (let t = 0; t <= 4; t++) { const v = y0 + (y1 - y0) * t / 4, y = py(v); s += `<line x1="${L}" x2="${W - 8}" y1="${y}" y2="${y}" stroke="currentColor" opacity=".12"/><text x="${L - 6}" y="${y + 4}" text-anchor="end">${+v.toPrecision(3)}</text>`; }
  const bar = (d.type || '') === 'bar';
  ys.forEach((ser, k) => {
    const c = colors[k % colors.length];
    if (bar) { const bw = (W - L - 8) / data.length / ys.length * 0.8; ser.forEach((v, i) => { if (!isFinite(v)) return; const x = L + (W - L - 8) * (i + 0.1) / data.length + k * bw, y = py(Math.max(v, 0)); s += `<rect x="${x}" y="${y}" width="${bw}" height="${Math.abs(py(v) - py(0))}" fill="${c}"/>`; }); }
    else { let p = ''; ser.forEach((v, i) => { if (isFinite(v)) p += (p ? 'L' : 'M') + px(xs[i], i).toFixed(1) + ',' + py(v).toFixed(1); }); s += `<path d="${p}" fill="none" stroke="${c}" stroke-width="2"/>`; }
  });
  const n = Math.min(6, data.length); for (let t = 0; t < n; t++) { const i = Math.round(t * (data.length - 1) / Math.max(1, n - 1)); s += `<text x="${bar ? L + (W - L - 8) * (i + 0.5) / data.length : px(xs[i], i)}" y="${H - 8}" text-anchor="middle">${esc(data[i][0])}</text>`; }
  s += '</svg><div class="legend">' + head.slice(1).map((h, k) => `<span style="color:${colors[k % colors.length]}">&#9632;</span> ${esc(h)}`).join(' &nbsp; ') + (d.xlabel ? ' &middot; ' + esc(d.xlabel) : '') + '</div>';
  el.innerHTML = s;
}
function table(el, d){ const rows = csv(d.csv || ''); el.innerHTML = '<div class="tw"><table>' + rows.map((r, i) => '<tr>' + r.map(c => i ? `<td>${esc(c)}</td>` : `<th>${esc(c)}</th>`).join('') + '</tr>').join('') + '</table></div>'; }
function send(name, value){ fetch(base + '/control', {method:'POST', headers:Object.assign({'Content-Type':'application/json'}, auth), body: JSON.stringify({name, value: String(value)})}).then(r => { if (!r.ok) r.text().then(t => document.getElementById('status').textContent = t); }); }
function draw(w){
  let c = cards[w.name];
  if (!c) { c = document.createElement('div'); c.className = 'card'; c.innerHTML = '<div class="name"></div><div class="body"></div>'; document.getElementById('grid').appendChild(c); cards[w.name] = c; }
  c.className = 'card' + (w.width > 1 ? ' w' + Math.min(4, w.width) : '');
  c.querySelector('.name').textContent = w.name;
  const b = c.querySelector('.body'), d = w.data;
  if (w.kind === 'value') b.innerHTML = `<span class="value" style="${color(d.color) ? 'color:' + color(d.color) : ''}"></span><span class="unit"></span>`, b.querySelector('.value').textContent = d.value, b.querySelector('.unit').textContent = d.unit || '';
  else if (w.kind === 'text') { b.innerHTML = '<pre></pre>'; b.querySelector('pre').textContent = d.text; }
  else if (w.kind === 'chart') chart(b, d);
  else if (w.kind === 'table') table(b, d);
  else if (w.kind === 'slider') {
    let i = b.querySelector('input');
    if (!i) { b.innerHTML = '<input type="range"><div class="legend"></div>'; i = b.querySelector('input'); i.onchange = () => send(w.name, i.value); i.oninput = () => b.querySelector('.legend').textContent = i.value; }
    i.min = d.min; i.max = d.max; i.step = d.step; if (document.activeElement !== i) { i.value = d.value; b.querySelector('.legend').textContent = d.value; }
  }
  else if (w.kind === 'button') { if (!b.querySelector('button')) { b.innerHTML = '<button></button>'; b.querySelector('button').onclick = () => send(w.name, '1'); } b.querySelector('button').textContent = d.label || w.name; }
  else if (w.kind === 'select') {
    let s = b.querySelector('select');
    if (!s) { b.innerHTML = '<select></select>'; s = b.querySelector('select'); s.onchange = () => send(w.name, s.value); }
    s.innerHTML = (d.choices || []).map(x => `<option value="${esc(x)}">${esc(x)}</option>`).join(''); s.value = d.value;
  }
  else if (w.kind === 'map') {
    if (typeof L === 'undefined') { b.textContent = 'The map needs the internet (Leaflet)'; return; }
    let m = maps[w.name];
    if (m) { m.map.remove(); }
    b.innerHTML = '<div class="map"></div>';
    const map = L.map(b.querySelector('.map')); maps[w.name] = {map};
    if (d.basemap !== 'none') L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {maxZoom: 19, attribution: '&copy; OpenStreetMap'}).addTo(map);
    let bounds = null;
    (d.layers || []).forEach(l => {
      if (l.type === 'raster') L.tileLayer(`/tiles/${encodeURIComponent(l.name)}/{z}/{x}/{y}.png` + q, {opacity: l.opacity ?? 0.8, maxZoom: 22}).addTo(map);
      else fetch(`/collections/${encodeURIComponent(l.name)}/items`, {headers: auth}).then(r => r.json()).then(g => { const st = l.style || {}; L.geoJSON(g, {style: () => st, pointToLayer: (f, ll) => L.circleMarker(ll, Object.assign({radius: 5}, st)), onEachFeature: (f, ly) => ly.bindPopup(Object.entries(f.properties || {}).map(([k, v]) => `<b>${esc(k)}</b>: ${esc(v)}`).join('<br>'))}).addTo(map); });
      if (l.bounds) { const bb = L.latLngBounds([l.bounds[1], l.bounds[0]], [l.bounds[3], l.bounds[2]]); bounds = bounds ? bounds.extend(bb) : bb; }
    });
    if (bounds) map.fitBounds(bounds); else map.setView([20, 0], 2);
  }
}
async function poll(){
  try {
    const r = await fetch(base + '/state?since=' + version, {headers: auth});
    if (r.status === 401) { document.getElementById('status').textContent = 'token needed'; return; }
    const s = await r.json();
    if (s.version !== version) {
      document.title = s.title; document.getElementById('title').textContent = s.title;
      const names = new Set(s.widgets.map(w => w.name));
      Object.keys(cards).forEach(n => { if (!names.has(n)) { cards[n].remove(); delete cards[n]; delete maps[n]; } });
      const old = window._v || {};
      s.widgets.forEach(w => { if (old[w.name] !== w.version) draw(w); });
      window._v = Object.fromEntries(s.widgets.map(w => [w.name, w.version]));
      version = s.version;
    }
    document.getElementById('status').textContent = 'live';
    setTimeout(poll, 50);
  } catch (e) { document.getElementById('status').textContent = 'reconnecting'; setTimeout(poll, 2000); }
}
poll();
</script></body></html>)FHDASH";

// --- the safety of the server: who may ask what (see fhserver.h) ---------------------------------------------------------------

// a random token: 32 bytes of the random generator of the system, as hexadecimal
std::string NewToken()
{
    unsigned char b[32];
    if(RAND_bytes(b,(int)(sizeof(b))) != 1)
    {
        std::random_device rd;
        for(unsigned char & c : b) c = (unsigned char)(rd() & 0xFF);
    }
    static const char * hex = "0123456789abcdef";
    std::string t;
    for(unsigned char c : b) { t += hex[c >> 4]; t += hex[c & 15]; }
    return t;
}

// the same secret, compared in a time that does not tell where two texts differ
bool SameSecret(const std::string & a, const std::string & b)
{
    unsigned char d = (unsigned char)(a.size() != b.size());
    size_t n = std::max(a.size(),b.size());
    for(size_t i = 0; i < n; i++)
    {
        d |= (unsigned char)((i < a.size()? (unsigned char)(a[i]) : 0) ^ (i < b.size()? (unsigned char)(b[i]) : 0));
    }
    return d == 0;
}

// the bytes of an address (4 for IPv4, also for IPv4 in IPv6 as ::ffff:a.b.c.d; 16 for IPv6); empty when not one
std::vector<unsigned char> AddressBytes(const std::string & text)
{
    std::string a = text;
    if(!a.empty() && a.front() == '[' && a.back() == ']') a = a.substr(1,a.size() - 2);
    unsigned char b[16];
    if(inet_pton(AF_INET,a.c_str(),b) == 1)
    {
        return std::vector<unsigned char>(b,b + 4);
    }
    if(inet_pton(AF_INET6,a.c_str(),b) == 1)
    {
        static const unsigned char mapped[12] = {0,0,0,0,0,0,0,0,0,0,0xFF,0xFF};
        if(std::memcmp(b,mapped,12) == 0)
        {
            return std::vector<unsigned char>(b + 12,b + 16);
        }
        return std::vector<unsigned char>(b,b + 16);
    }
    return {};
}

// an address in a rule: one address, or a range (a.b.c.d/n, an IPv6 address/n)
bool AddressIn(const std::string & addr, const std::string & rule)
{
    std::vector<unsigned char> a = AddressBytes(addr);
    size_t slash = rule.find('/');
    std::vector<unsigned char> r = AddressBytes(rule.substr(0,slash));
    if(a.empty() || r.empty() || a.size() != r.size())
    {
        return false;
    }
    int bits = slash == std::string::npos? (int)(a.size() * 8) : std::atoi(rule.c_str() + slash + 1);
    bits = std::max(0,std::min(bits,(int)(a.size() * 8)));
    for(int i = 0; i < bits; i++)
    {
        int byte = i / 8, bit = 7 - i % 8;
        if(((a[(size_t)(byte)] >> bit) & 1) != ((r[(size_t)(byte)] >> bit) & 1)) return false;
    }
    return true;
}

bool IsLoopback(const std::string & addr)
{
    return AddressIn(addr,"127.0.0.0/8") || AddressIn(addr,"::1");
}

// the server listens on this computer only
bool LocalOnly()
{
    const std::string & b = S().opt.bind;
    return b == "localhost" || IsLoopback(b);
}

// the requests and wrong tokens of the addresses, for the limits
struct Client
{
    std::deque<double> requests, failures;
    double blocked_until = 0.0;
};
std::mutex g_ClientsMutex;
std::unordered_map<std::string,Client> g_Clients;
std::atomic<long> g_Refused{0};

double Now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// counts a request of an address; false when it is over its rate or blocked (for wrong tokens)
bool CountRequest(const std::string & addr)
{
    std::lock_guard<std::mutex> l(g_ClientsMutex);
    double t = Now();
    if(g_Clients.size() > 4096)
    {
        //(the addresses not seen for a while are forgotten)
        for(auto it = g_Clients.begin(); it != g_Clients.end();)
        {
            bool idle = (it->second.requests.empty() || t - it->second.requests.back() > 120.0) && it->second.blocked_until < t;
            it = idle? g_Clients.erase(it) : std::next(it);
        }
    }
    Client & c = g_Clients[addr];
    if(c.blocked_until > t)
    {
        return false;
    }
    while(!c.requests.empty() && t - c.requests.front() > 60.0) c.requests.pop_front();
    if((int)(c.requests.size()) >= std::max(10,S().opt.max_requests))
    {
        return false;
    }
    c.requests.push_back(t);
    return true;
}

// a wrong token of an address: blocked for 5 minutes after too many in a minute
void CountFailure(const std::string & addr)
{
    std::lock_guard<std::mutex> l(g_ClientsMutex);
    double t = Now();
    Client & c = g_Clients[addr];
    while(!c.failures.empty() && t - c.failures.front() > 60.0) c.failures.pop_front();
    c.failures.push_back(t);
    if((int)(c.failures.size()) >= std::max(1,S().opt.max_failures))
    {
        c.blocked_until = t + 300.0;
        c.failures.clear();
    }
}

// the token of the request: the header, or for reading also the query (?token=)
bool Authorized(const httplib::Request & req)
{
    const std::string & t = S().opt.token;
    if(t.empty())
    {
        return S().opt.open && LocalOnly();
    }
    std::string h = req.get_header_value("Authorization");
    if(h.rfind("Bearer ",0) == 0 && SameSecret(h.substr(7),t))
    {
        return true;
    }
    bool reading = req.method == "GET" || req.method == "HEAD";
    return reading && req.has_param("token") && SameSecret(req.get_param_value("token"),t);
}

std::string Lower(std::string s)
{
    for(char & c : s) c = (char)(std::tolower((unsigned char)(c)));
    return s;
}

// the name of the Host header without its port
std::string HostName(const std::string & host)
{
    std::string h = Lower(host);
    if(!h.empty() && h.front() == '[')
    {
        size_t e = h.find(']');
        return e == std::string::npos? h : h.substr(0,e + 1);
    }
    size_t c = h.find(':');
    return c == std::string::npos? h : h.substr(0,c);
}

// the server answers to this name (against DNS rebinding: the page of another name can not reach it)
bool HostAllowed(const std::string & host)
{
    const Options & o = S().opt;
    if(!LocalOnly() && o.hosts.empty())
    {
        return true;
    }
    std::string h = HostName(host);
    if(h.empty())
    {
        return false;
    }
    if(h == "localhost" || h == "127.0.0.1" || h == "[::1]" || h == Lower(o.bind) || h == "[" + Lower(o.bind) + "]")
    {
        return true;
    }
    for(const std::string & a : o.hosts)
    {
        if(h == Lower(a)) return true;
    }
    return false;
}

// a request that reads published data (tiles, maps, features, files), not one that runs the script
bool ReadsData(const httplib::Request & req)
{
    const std::string & p = req.path;
    return (req.method == "GET" || req.method == "HEAD" || req.method == "OPTIONS") &&
           (p.rfind("/tiles/",0) == 0 || p == "/wms" || p.rfind("/collections",0) == 0 || p == "/conformance" || p.rfind("/files/",0) == 0);
}

bool OriginListed(const std::string & origin)
{
    for(const std::string & a : S().opt.cors_origins)
    {
        if(Lower(a) == Lower(origin)) return true;
    }
    return false;
}

// a file under /files/ that is inside its published folder (no hidden files, no links out of the folder)
bool FileAllowed(const std::string & path)
{
    if(path.rfind("/files/",0) != 0)
    {
        return true;
    }
    std::string rest = path.substr(7);
    size_t slash = rest.find('/');
    std::string prefix = rest.substr(0,slash), inner = slash == std::string::npos? std::string() : rest.substr(slash + 1);
    std::string dir;
    {
        std::lock_guard<std::mutex> l(S().mu);
        auto it = S().folders.find(prefix);
        if(it == S().folders.end()) return true;
        dir = it->second;
    }
    std::stringstream ss(inner);
    std::string seg;
    while(std::getline(ss,seg,'/'))
    {
        if(!seg.empty() && (seg[0] == '.' || seg.find('\\') != std::string::npos || seg.find(':') != std::string::npos)) return false;
    }
    std::error_code ec;
    std::filesystem::path root = std::filesystem::weakly_canonical(fhutf8::U8Path(dir),ec);
    std::filesystem::path target = std::filesystem::weakly_canonical(fhutf8::U8Path(dir) / fhutf8::U8Path(inner),ec);
    if(ec)
    {
        return false;
    }
    std::string r = fhutf8::PathText(root), t = fhutf8::PathText(target);
    return t.size() >= r.size() && t.compare(0,r.size(),r) == 0 && (t.size() == r.size() || t[r.size()] == '/' || t[r.size()] == '\\');
}

httplib::Server::HandlerResponse Refuse(httplib::Response & res, int status, const std::string & why)
{
    long n = ++g_Refused;
    if(n <= 20 || n % 1000 == 0)
    {
        std::fprintf(stderr,"[server] refused (%d): %s\n",status,why.c_str());
    }
    res.status = status;
    res.set_content(why,"text/plain; charset=utf-8");
    return httplib::Server::HandlerResponse::Handled;
}

// the checks of every request, before it is routed
httplib::Server::HandlerResponse Guard(const httplib::Request & req, httplib::Response & res)
{
    const Options & o = S().opt;
    //answers that other pages can not frame, sniff or follow with the address of this one
    res.set_header("X-Content-Type-Options","nosniff");
    res.set_header("X-Frame-Options","DENY");
    res.set_header("Referrer-Policy","no-referrer");
    if(req.method != "GET" && req.method != "HEAD" && req.method != "POST" && req.method != "OPTIONS")
    {
        return Refuse(res,405,"Method not allowed");
    }
    //who may connect
    bool allowed = false;
    if(!o.allow.empty())
    {
        for(const std::string & a : o.allow) if(AddressIn(req.remote_addr,a)) { allowed = true; break; }
        allowed = allowed || IsLoopback(req.remote_addr);
    }else
    {
        allowed = !LocalOnly() || IsLoopback(req.remote_addr);
    }
    if(!allowed)
    {
        return Refuse(res,403,"This address may not connect");
    }
    if(!CountRequest(req.remote_addr))
    {
        res.set_header("Retry-After","60");
        return Refuse(res,429,"Too many requests");
    }
    if(!HostAllowed(req.get_header_value("Host")))
    {
        return Refuse(res,421,"Not a name of this server");
    }
    //web pages: the server itself, the listed origins; any page only for reading data with cors=true
    std::string origin = req.get_header_value("Origin");
    std::string site = req.get_header_value("Sec-Fetch-Site");
    //(the page of the server itself: under its own name, also through a proxy with https)
    std::string own = Lower(req.get_header_value("Host"));
    bool same = !origin.empty() && (Lower(origin) == "http://" + own || Lower(origin) == "https://" + own);
    bool listed = !origin.empty() && OriginListed(origin);
    bool foreign = (!origin.empty() && !same && origin != "null") || origin == "null" || site == "cross-site";
    if(listed)
    {
        res.set_header("Access-Control-Allow-Origin",origin);
        res.set_header("Vary","Origin");
        res.set_header("Access-Control-Allow-Headers","Authorization, Content-Type, Range");
        res.set_header("Access-Control-Allow-Methods","GET, HEAD, POST, OPTIONS");
    }else if(o.cors && ReadsData(req))
    {
        res.set_header("Access-Control-Allow-Origin","*");
        res.set_header("Access-Control-Allow-Headers","Authorization, Range");
        res.set_header("Access-Control-Allow-Methods","GET, HEAD, OPTIONS");
    }else if(foreign)
    {
        return Refuse(res,403,"Requests of other web pages are not allowed (cors_origins)");
    }
    if(req.method == "OPTIONS")
    {
        res.status = 204;
        return httplib::Server::HandlerResponse::Handled;
    }
    if(!Authorized(req))
    {
        CountFailure(req.remote_addr);
        return Refuse(res,401,"A token is needed");
    }
    if(!FileAllowed(req.path))
    {
        return Refuse(res,403,"Not a file of a published folder");
    }
    if(req.path.rfind("/api/",0) == 0 || req.path.rfind("/dash/",0) == 0)
    {
        res.set_header("Cache-Control","no-store");
    }
    return httplib::Server::HandlerResponse::Unhandled;
}

// --- the server ---------------------------------------------------------------------------------------------------------------

// the answer to a request, shared by the thread of the request and the script (a late answer goes nowhere)
struct Box
{
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
    int status = 503;
    std::string body = "The script does not serve requests now (it must wait in ServeWait)", type = "text/plain; charset=utf-8";
};

// a request for the script; waits for its answer (at most a minute)
void ToScript(const std::shared_ptr<Pending> & p, httplib::Response & res)
{
    std::shared_ptr<Box> box = std::make_shared<Box>();
    p->reply = [box](int s, const std::string & b, const std::string & t){ std::lock_guard<std::mutex> l(box->m); box->status = s; box->body = b; box->type = t; box->done = true; box->cv.notify_all(); };
    {
        std::lock_guard<std::mutex> l(S().mu);
        //(a script that does not keep up: no more requests pile up)
        if(S().queue.size() >= 256)
        {
            res.status = 503;
            res.set_header("Retry-After","5");
            res.set_content("The script is busy","text/plain; charset=utf-8");
            return;
        }
        S().queue.push_back(p);
    }
    S().queued.notify_all();
    std::unique_lock<std::mutex> l(box->m);
    if(!box->cv.wait_for(l,std::chrono::seconds(60),[&]{ return box->done || S().stopping.load(); }))
    {
        std::lock_guard<std::mutex> g(S().mu);
        auto & q = S().queue;
        q.erase(std::remove(q.begin(),q.end(),p),q.end());
    }
    res.status = box->status;
    res.set_content(box->body,box->type.c_str());
}

// the description of a collection of OGC API Features
json Collection(const std::string & id, const std::array<double,4> & b)
{
    json bbox = json::array();
    bbox.push_back(json::array({b[0],b[1],b[2],b[3]}));
    json spatial = json::object();
    spatial["bbox"] = bbox;
    json extent = json::object();
    extent["spatial"] = spatial;
    json link = json::object();
    link["rel"] = "items";
    link["type"] = "application/geo+json";
    link["href"] = "/collections/" + id + "/items";
    json c = json::object();
    c["id"] = id;
    c["title"] = id;
    c["extent"] = extent;
    c["links"] = json::array({link});
    return c;
}

void Routes(httplib::Server & s)
{
    s.set_pre_routing_handler([](const httplib::Request & req, httplib::Response & res){ return Guard(req,res); });
    s.Get("/",[](const httplib::Request & req, httplib::Response & res)
    {
        std::string tq = req.has_param("token")? "?token=" + Html(req.get_param_value("token")) : "";
        std::ostringstream o;
        o << "<!doctype html><html><head><meta charset=\"utf-8\"><title>FastHazard server</title><style>body{font:14px system-ui,sans-serif;margin:24px;max-width:860px}code{background:#8882;padding:1px 4px;border-radius:3px}</style></head><body><h2>FastHazard server</h2>";
        std::lock_guard<std::mutex> l(S().mu);
        o << "<h3>Dashboards</h3><ul>";
        for(auto & kv : S().dashes) o << "<li><a href=\"/dash/" << Html(kv.first) << tq << "\">" << Html(kv.second.title) << "</a></li>";
        o << "</ul><h3>Layers</h3><ul>";
        for(auto & kv : S().layers) o << "<li>" << Html(kv.first) << (kv.second.raster? " (map): <code>/tiles/" + Html(kv.first) + "/{z}/{x}/{y}.png</code>" : " (shapes): <code>/collections/" + Html(kv.first) + "/items</code>") << "</li>";
        o << "</ul><p>WMS for GIS programs: <code>/wms?SERVICE=WMS&amp;REQUEST=GetCapabilities</code>; OGC API Features: <code>/collections</code></p>";
        for(auto & kv : S().folders) o << "<p>Files: <code>/files/" << Html(kv.first) << "/</code></p>";
        o << "</body></html>";
        res.set_content(o.str(),"text/html; charset=utf-8");
    });
    s.Get(R"(/tiles/([^/]+)/(\d+)/(\d+)/(\d+)\.png)",[](const httplib::Request & req, httplib::Response & res)
    {
        std::shared_ptr<const Raster> r;
        {
            std::lock_guard<std::mutex> l(S().mu);
            auto it = S().layers.find(req.matches[1].str());
            if(it != S().layers.end()) r = it->second.raster;
        }
        if(!r) { res.status = 404; return; }
        int z = std::stoi(req.matches[2].str()), x = std::stoi(req.matches[3].str()), y = std::stoi(req.matches[4].str());
        if(z < 0 || z > 24) { res.status = 400; return; }
        double size = 2 * HALF / std::pow(2.0,z);
        double x0 = -HALF + x * size, y1 = HALF - y * size;
        std::string png = Png(Draw(*r,x0,y1 - size,x0 + size,y1,256,256,false),256,256);
        if(png.empty()) { res.status = 500; return; }
        res.set_header("Cache-Control","no-cache");
        res.set_content(png,"image/png");
    });
    s.Get("/wms",[](const httplib::Request & req, httplib::Response & res)
    {
        auto P = [&](const std::string & k)
        {
            for(auto & kv : req.params) { std::string a = kv.first; std::transform(a.begin(),a.end(),a.begin(),::toupper); if(a == k) return kv.second; }
            return std::string();
        };
        std::string rq = P("REQUEST");
        std::transform(rq.begin(),rq.end(),rq.begin(),::tolower);
        if(rq == "getcapabilities")
        {
            std::string host = "http://" + req.get_header_value("Host") + "/wms";
            std::ostringstream o;
            o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?><WMS_Capabilities version=\"1.3.0\" xmlns=\"http://www.opengis.net/wms\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">"
              << "<Service><Name>WMS</Name><Title>FastHazard</Title><OnlineResource xlink:href=\"" << Html(host) << "\"/></Service><Capability><Request>"
              << "<GetCapabilities><Format>text/xml</Format><DCPType><HTTP><Get><OnlineResource xlink:href=\"" << Html(host) << "?\"/></Get></HTTP></DCPType></GetCapabilities>"
              << "<GetMap><Format>image/png</Format><DCPType><HTTP><Get><OnlineResource xlink:href=\"" << Html(host) << "?\"/></Get></HTTP></DCPType></GetMap></Request>"
              << "<Exception><Format>XML</Format></Exception><Layer><Title>FastHazard</Title><CRS>EPSG:3857</CRS><CRS>EPSG:4326</CRS>";
            std::lock_guard<std::mutex> l(S().mu);
            for(auto & kv : S().layers)
            {
                if(!kv.second.raster) continue;
                const Raster & r = *kv.second.raster;
                o << "<Layer queryable=\"0\"><Name>" << Html(kv.first) << "</Name><Title>" << Html(kv.first) << "</Title><CRS>EPSG:3857</CRS><CRS>EPSG:4326</CRS>"
                  << "<EX_GeographicBoundingBox><westBoundLongitude>" << r.west << "</westBoundLongitude><eastBoundLongitude>" << r.east << "</eastBoundLongitude><southBoundLatitude>" << r.south << "</southBoundLatitude><northBoundLatitude>" << r.north << "</northBoundLatitude></EX_GeographicBoundingBox>"
                  << "<BoundingBox CRS=\"EPSG:4326\" minx=\"" << r.south << "\" miny=\"" << r.west << "\" maxx=\"" << r.north << "\" maxy=\"" << r.east << "\"/>"
                  << "<BoundingBox CRS=\"EPSG:3857\" minx=\"" << r.gt[0] << "\" miny=\"" << r.gt[3] + r.h * r.gt[5] << "\" maxx=\"" << r.gt[0] + r.w * r.gt[1] << "\" maxy=\"" << r.gt[3] << "\"/></Layer>";
            }
            o << "</Layer></Capability></WMS_Capabilities>";
            res.set_content(o.str(),"text/xml");
            return;
        }
        if(rq != "getmap") { res.status = 400; res.set_content("REQUEST is GetCapabilities or GetMap","text/plain"); return; }
        std::vector<double> bb;
        {
            std::stringstream ss(P("BBOX"));
            std::string t;
            while(std::getline(ss,t,',')) bb.push_back(std::atof(t.c_str()));
        }
        int w = std::atoi(P("WIDTH").c_str()), h = std::atoi(P("HEIGHT").c_str());
        std::string crs = P("CRS").empty()? P("SRS") : P("CRS");
        if(bb.size() != 4 || w <= 0 || h <= 0 || w > 4096 || h > 4096) { res.status = 400; res.set_content("BBOX, WIDTH and HEIGHT (at most 4096) are needed","text/plain"); return; }
        bool geo = crs == "EPSG:4326" || crs == "CRS:84";
        //(WMS 1.3.0 in EPSG:4326: latitude first)
        double x0 = bb[0], y0 = bb[1], x1 = bb[2], y1 = bb[3];
        if(crs == "EPSG:4326") { x0 = bb[1]; y0 = bb[0]; x1 = bb[3]; y1 = bb[2]; }
        if(!geo && crs != "EPSG:3857" && crs != "EPSG:900913") { res.status = 400; res.set_content("CRS is EPSG:3857 or EPSG:4326","text/plain"); return; }
        std::vector<unsigned char> img((size_t)(w) * h * 4,0);
        std::stringstream ls(P("LAYERS"));
        std::string name;
        while(std::getline(ls,name,','))
        {
            std::shared_ptr<const Raster> r;
            {
                std::lock_guard<std::mutex> l(S().mu);
                auto it = S().layers.find(name);
                if(it != S().layers.end()) r = it->second.raster;
            }
            if(!r) continue;
            std::vector<unsigned char> px = Draw(*r,x0,y0,x1,y1,w,h,geo);
            for(size_t i = 0; i < img.size(); i += 4)
            {
                double a = px[i + 3] / 255.0;
                if(a <= 0) continue;
                for(int k = 0; k < 3; k++) img[i + (size_t)(k)] = (unsigned char)(std::lround(px[i + (size_t)(k)] * a + img[i + (size_t)(k)] * (1 - a)));
                img[i + 3] = (unsigned char)(std::lround(255.0 * (a + img[i + 3] / 255.0 * (1 - a))));
            }
        }
        std::string png = Png(img,w,h);
        if(png.empty()) { res.status = 500; return; }
        res.set_content(png,"image/png");
    });
    s.Get("/collections",[](const httplib::Request &, httplib::Response & res)
    {
        json c = json::array();
        std::lock_guard<std::mutex> l(S().mu);
        for(auto & kv : S().layers)
        {
            if(kv.second.raster) continue;
            c.push_back(Collection(kv.first,kv.second.bounds));
        }
        res.set_content(json({{"collections",c},{"links",json::array()}}).dump(),"application/json");
    });
    s.Get("/conformance",[](const httplib::Request &, httplib::Response & res)
    {
        res.set_content(R"({"conformsTo":["http://www.opengis.net/spec/ogcapi-features-1/1.0/conf/core","http://www.opengis.net/spec/ogcapi-features-1/1.0/conf/geojson"]})","application/json");
    });
    s.Get(R"(/collections/([^/]+)/items)",[](const httplib::Request & req, httplib::Response & res)
    {
        std::lock_guard<std::mutex> l(S().mu);
        auto it = S().layers.find(req.matches[1].str());
        if(it == S().layers.end() || it->second.raster) { res.status = 404; return; }
        res.set_content(it->second.geojson,"application/geo+json");
    });
    s.Get(R"(/collections/([^/]+))",[](const httplib::Request & req, httplib::Response & res)
    {
        std::lock_guard<std::mutex> l(S().mu);
        auto it = S().layers.find(req.matches[1].str());
        if(it == S().layers.end() || it->second.raster) { res.status = 404; return; }
        res.set_content(Collection(it->first,it->second.bounds).dump(),"application/json");
    });
    auto api = [](const httplib::Request & req, httplib::Response & res)
    {
        std::string name = req.matches[1].str();
        {
            std::lock_guard<std::mutex> l(S().mu);
            if(!S().handlers.count(name)) { res.status = 404; res.set_content("No handler " + name,"text/plain"); return; }
        }
        auto p = std::make_shared<Pending>();
        p->kind = "handler";
        p->name = name;
        p->body = req.body;
        std::string q;
        for(auto & kv : req.params) if(kv.first != "token") q += (q.empty()? "" : "&") + kv.first + "=" + kv.second;
        p->query = q;
        ToScript(p,res);
    };
    s.Get(R"(/api/([A-Za-z0-9_\-]+))",api);
    s.Post(R"(/api/([A-Za-z0-9_\-]+))",api);
    s.Get(R"(/dash/([A-Za-z0-9_\-]+)/?)",[](const httplib::Request & req, httplib::Response & res)
    {
        {
            std::lock_guard<std::mutex> l(S().mu);
            if(!S().dashes.count(req.matches[1].str())) { res.status = 404; res.set_content("No dashboard","text/plain"); return; }
        }
        //(the page runs only its own script and Leaflet, and talks only to this server)
        res.set_header("Content-Security-Policy","default-src 'self'; script-src 'self' 'unsafe-inline' https://unpkg.com; style-src 'self' 'unsafe-inline' https://unpkg.com; "
                       "img-src 'self' data: https://tile.openstreetmap.org https://unpkg.com; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
        res.set_content(DashPage,"text/html; charset=utf-8");
    });
    s.Get(R"(/dash/([A-Za-z0-9_\-]+)/state)",[](const httplib::Request & req, httplib::Response & res)
    {
        std::string id = req.matches[1].str();
        long since = req.has_param("since")? std::atol(req.get_param_value("since").c_str()) : -1;
        std::unique_lock<std::mutex> l(S().mu);
        auto has = [&]{ auto it = S().dashes.find(id); return it == S().dashes.end() || it->second.version != since || S().stopping.load(); };
        //(long polling: at most 25 s for a change)
        S().changed.wait_for(l,std::chrono::seconds(25),has);
        auto it = S().dashes.find(id);
        if(it == S().dashes.end()) { res.status = 404; return; }
        json w = json::array();
        for(const Widget_ & x : it->second.widgets)
        {
            json data = x.data;
            //(maps: the type, bounds and style of their layers, as served now)
            if(x.kind == "map" && data.contains("layers")) for(json & l : data["layers"])
            {
                auto li = S().layers.find(l.value("name",""));
                if(li == S().layers.end()) continue;
                const Layer & L = li->second;
                l["type"] = L.raster? "raster" : "vector";
                l["bounds"] = {L.bounds[0],L.bounds[1],L.bounds[2],L.bounds[3]};
                if(!L.raster && !L.style.empty()) l["style"] = json::parse(L.style,nullptr,false);
            }
            w.push_back({{"name",x.name},{"kind",x.kind},{"data",data},{"width",x.width},{"version",x.version}});
        }
        res.set_header("Cache-Control","no-store");
        res.set_content(json({{"title",it->second.title},{"version",it->second.version},{"widgets",w}}).dump(),"application/json");
    });
    s.Post(R"(/dash/([A-Za-z0-9_\-]+)/control)",[](const httplib::Request & req, httplib::Response & res)
    {
        std::string id = req.matches[1].str();
        json j = json::parse(req.body,nullptr,false);
        if(j.is_discarded() || !j.contains("name")) { res.status = 400; return; }
        std::string name = j.value("name",""), value = j.contains("value")? (j["value"].is_string()? j["value"].get<std::string>() : j["value"].dump()) : "";
        {
            std::lock_guard<std::mutex> l(S().mu);
            if(!S().controls.count(id + "\n" + name)) { res.status = 404; res.set_content("No control " + name,"text/plain"); return; }
        }
        auto p = std::make_shared<Pending>();
        p->kind = "control";
        p->dash = id;
        p->name = name;
        p->value = value;
        ToScript(p,res);
    });
}

bool Start(const Options & o, std::string & err)
{
    Stop();
    State & st = S();
    st.stopping = false;
    st.opt = o;
    bool local = o.bind == "localhost" || IsLoopback(o.bind);
    if(o.token.empty() && o.open && !local)
    {
        err = "A server that other computers can reach needs a token";
        return false;
    }
    //(no token given: a random one, unless the server is open on this computer)
    if(o.token.empty() && !o.open)
    {
        st.opt.token = NewToken();
    }
    if(!o.token.empty() && o.token.size() < 16 && !local)
    {
        err = "The token of a server that other computers can reach has at least 16 characters";
        return false;
    }
    for(const std::string & a : o.allow)
    {
        if(AddressBytes(a.substr(0,a.find('/'))).empty())
        {
            err = "Not an address or a range of addresses: " + a;
            return false;
        }
    }
    {
        std::lock_guard<std::mutex> l(g_ClientsMutex);
        g_Clients.clear();
    }
    st.server = std::make_unique<httplib::Server>();
    httplib::Server & s = *st.server;
    int threads = std::max(2,std::min(64,o.threads));
    s.new_task_queue = [threads]{ return new httplib::ThreadPool((size_t)(threads)); };
    s.set_payload_max_length(16u << 20);
    s.set_read_timeout(30,0);
    s.set_write_timeout(30,0);
    s.set_keep_alive_max_count(100);
    s.set_keep_alive_timeout(5);
    Routes(s);
    {
        std::lock_guard<std::mutex> l(st.mu);
        for(auto & kv : st.folders) s.set_mount_point("/files/" + kv.first,kv.second);
    }
    if(!s.bind_to_port(o.bind,o.port)) { err = "The port " + std::to_string(o.port) + " can not be used (in use, or not allowed)"; st.server.reset(); return false; }
    st.thread = std::thread([&s]{ s.listen_after_bind(); });
    s.wait_until_ready();
    return true;
}

void Stop()
{
    State & st = S();
    if(st.server)
    {
        st.stopping = true;
        st.changed.notify_all();
        st.server->stop();
        st.changed.notify_all();
        if(st.thread.joinable()) st.thread.join();
        st.server.reset();
    }
    //(requests that wait for the script get an answer)
    std::deque<std::shared_ptr<Pending>> q;
    {
        std::lock_guard<std::mutex> l(st.mu);
        q.swap(st.queue);
    }
    for(auto & p : q) if(p->reply) p->reply(503,"The server stopped","text/plain");
}

bool Running() { return S().server && S().server->is_running(); }
std::string Token() { return Running()? S().opt.token : std::string(); }
std::string Url() { return Running()? "http://" + std::string(S().opt.bind == "0.0.0.0"? "localhost" : S().opt.bind) + ":" + std::to_string(S().opt.port) : std::string(); }

void PublishRaster(const std::string & name, std::shared_ptr<const Raster> r)
{
    std::lock_guard<std::mutex> l(S().mu);
    Layer & L = S().layers[name];
    L = Layer();
    L.raster = r;
    L.bounds = {r->west,r->south,r->east,r->north};
}
void PublishGeoJson(const std::string & name, const std::string & geojson, const std::string & style, const std::array<double,4> & bounds)
{
    std::lock_guard<std::mutex> l(S().mu);
    Layer & L = S().layers[name];
    L = Layer();
    L.geojson = geojson;
    L.style = style;
    L.bounds = bounds;
}
bool PublishFolder(const std::string & prefix, const std::string & dir, std::string & err)
{
    std::error_code ec;
    if(!std::filesystem::is_directory(fhutf8::U8Path(dir),ec)) { err = "No folder " + dir; return false; }
    for(char c : prefix) if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-')) { err = "The prefix has letters, digits, - and _"; return false; }
    std::lock_guard<std::mutex> l(S().mu);
    S().folders[prefix] = dir;
    if(S().server && !S().server->set_mount_point("/files/" + prefix,dir)) { err = "The folder can not be served"; return false; }
    return true;
}
bool Unpublish(const std::string & name) { std::lock_guard<std::mutex> l(S().mu); return S().layers.erase(name) > 0; }
std::vector<std::string> Published() { std::vector<std::string> v; std::lock_guard<std::mutex> l(S().mu); for(auto & kv : S().layers) v.push_back(kv.first); return v; }

bool Take(Pending & p, int wait_ms)
{
    std::unique_lock<std::mutex> l(S().mu);
    if(!S().queued.wait_for(l,std::chrono::milliseconds(wait_ms),[]{ return !S().queue.empty(); })) return false;
    std::shared_ptr<Pending> q = S().queue.front();
    S().queue.pop_front();
    p = *q;
    return true;
}

void AllowHandler(const std::string & name, bool on) { std::lock_guard<std::mutex> l(S().mu); if(on) S().handlers.insert(name); else S().handlers.erase(name); }
void AllowControl(const std::string & dash, const std::string & name, bool on) { std::lock_guard<std::mutex> l(S().mu); if(on) S().controls.insert(dash + "\n" + name); else S().controls.erase(dash + "\n" + name); }
void ClearScriptParts() { std::lock_guard<std::mutex> l(S().mu); S().handlers.clear(); S().controls.clear(); }

void Dashboard(const std::string & id, const std::string & title, const std::string & options)
{
    {
        std::lock_guard<std::mutex> l(S().mu);
        Dash & d = S().dashes[id];
        d.title = title;
        d.options = options;
        d.version = ++S().version;
    }
    S().changed.notify_all();
}
void Widget(const std::string & id, const std::string & name, const std::string & kind, const std::string & data, int width)
{
    {
        std::lock_guard<std::mutex> l(S().mu);
        Dash & d = S().dashes[id];
        if(d.title.empty()) d.title = id;
        json j = json::parse(data,nullptr,false);
        if(j.is_discarded()) j = json::object();
        long v = ++S().version;
        auto it = std::find_if(d.widgets.begin(),d.widgets.end(),[&](const Widget_ & w){ return w.name == name; });
        if(it == d.widgets.end()) { d.widgets.push_back(Widget_()); it = d.widgets.end() - 1; }
        it->name = name;
        it->kind = kind;
        it->data = j;
        it->width = std::max(1,std::min(4,width));
        it->version = v;
        d.version = v;
    }
    S().changed.notify_all();
}
bool RemoveWidget(const std::string & id, const std::string & name)
{
    bool found = false;
    {
        std::lock_guard<std::mutex> l(S().mu);
        auto it = S().dashes.find(id);
        if(it == S().dashes.end()) return false;
        auto & w = it->second.widgets;
        auto e = std::remove_if(w.begin(),w.end(),[&](const Widget_ & x){ return x.name == name; });
        found = e != w.end();
        w.erase(e,w.end());
        it->second.version = ++S().version;
    }
    S().changed.notify_all();
    return found;
}
bool HasDashboard(const std::string & id) { std::lock_guard<std::mutex> l(S().mu); return S().dashes.count(id) > 0; }

} // namespace fhserve
