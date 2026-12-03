#ifndef FHSERVER_H
#define FHSERVER_H

/*
 * A web server in the program (cpp-httplib, external/httplib, in fhserver.cpp): maps and shapes of a script for web
 * maps, GIS programs and dashboards made in the script.
 *  - map tiles: /tiles/<name>/{z}/{x}/{y}.png (XYZ, web mercator), and WMS 1.3.0 (/wms: GetCapabilities, GetMap in
 *    EPSG:3857 or EPSG:4326) for QGIS and ArcGIS
 *  - features: OGC API Features (/collections, /collections/<name>/items as GeoJSON, in longitude and latitude)
 *  - files: a folder served read-only with range requests (cloud optimized GeoTIFFs), under /files/<prefix>/
 *  - handlers: /api/<name> runs a function of the script with the body and query of the request (GET or POST)
 *  - dashboards: /dash/<id>: a page with maps, values, charts, tables, text and controls (sliders, buttons, choices)
 *    that the script fills; changes reach the open pages within a second, and controls call functions of the script
 * The functions of the script run on the thread of the script while it waits in ServeWait (which also runs the
 * schedules of fhscheduler.h); requests wait for it at most a minute.
 * Safety (every request goes through these checks, in fhserver.cpp, Guard):
 *  - a token for every request: the one given, else a random one made at the start (Token(); open=true serves this
 *    computer without one). It comes in the header "Authorization: Bearer <token>", or for reading (GET) also as
 *    ?token=<token> (tiles in web maps and GIS programs); it is compared in constant time, and an address that gives
 *    wrong tokens too often is blocked for a while,
 *  - who may connect: this computer only, unless bound to another address (public=true); then the addresses and
 *    ranges of allow (a.b.c.d/n, IPv6) when given,
 *  - which names the server answers to: localhost (against DNS rebinding: a web page can not reach the server under
 *    a name of its own), the address it is bound to, and the names of hosts (a proxy),
 *  - requests of web pages: only of the server itself (the dashboards), of the origins of cors_origins, and for
 *    reading data only of any page with cors=true; handlers and controls of other pages are refused,
 *  - limits: the methods GET, HEAD, POST and OPTIONS, 16 MB per request, a rate per address, at most 256 requests
 *    waiting for the script; files only inside the published folders (no hidden files, no links out of them),
 *  - only data that the script publishes is served; nothing of the script runs but the handlers and controls it
 *    registers; the answers carry headers that stop other pages from framing or sniffing them, and the dashboards a
 *    content security policy.
 * No HTTPS: for access from other computers use a proxy with HTTPS (nginx, Caddy) in front of it.
 */

#include <string>
#include <vector>
#include <memory>
#include <array>
#include <functional>

namespace fhserve
{

struct Options
{
    std::string bind = "127.0.0.1";
    int port = 8080;
    std::string token;                       // empty: a random token is made (unless open)
    bool open = false;                       // no token, for this computer only (refused for other addresses)
    bool cors = false;                       // any web page may read tiles, maps, features and files (not handlers)
    std::vector<std::string> cors_origins;   // web pages (https://example.org) that may also use handlers and controls
    std::vector<std::string> allow;          // the addresses that may connect (a.b.c.d, a.b.c.d/n, IPv6); empty: see above
    std::vector<std::string> hosts;          // more names the server answers to (the name of a proxy)
    int threads = 8;
    int max_failures = 10;                   // wrong tokens of an address per minute before it is blocked (5 minutes)
    int max_requests = 3000;                 // requests of an address per minute
};

// a raster in web mercator (EPSG:3857) with its colors
struct Raster
{
    std::vector<float> v;                  // w x h, rows from the north; NaN: no value
    int w = 0, h = 0;
    double gt[6] = {0,1,0,0,0,-1};          // geotransform (EPSG:3857)
    std::vector<std::array<unsigned char,4>> lut;   // 256 colors from vmin to vmax
    double vmin = 0, vmax = 1;
    double west = 0, south = 0, east = 0, north = 0;   // longitude and latitude
};

bool Start(const Options & o, std::string & err);
void Stop();
bool Running();
std::string Url();
std::string Token();      // the token of the requests (given or made at the start; empty when open)

void PublishRaster(const std::string & name, std::shared_ptr<const Raster> r);
void PublishGeoJson(const std::string & name, const std::string & geojson, const std::string & style, const std::array<double,4> & bounds);
bool PublishFolder(const std::string & prefix, const std::string & dir, std::string & err);
bool Unpublish(const std::string & name);
std::vector<std::string> Published();

// requests for the script: a handler (/api/<name>) or a control of a dashboard
struct Pending
{
    std::string kind, name, dash, body, query, value;
    std::function<void(int,const std::string &,const std::string &)> reply;   // status, body, content type
};
bool Take(Pending & p, int wait_ms);
void AllowHandler(const std::string & name, bool on);
void AllowControl(const std::string & dash, const std::string & name, bool on);
void ClearScriptParts();

// dashboards: widgets with JSON data (kinds: value, text, chart, table, map, slider, button, select)
void Dashboard(const std::string & id, const std::string & title, const std::string & options);
void Widget(const std::string & id, const std::string & name, const std::string & kind, const std::string & json, int width);
bool RemoveWidget(const std::string & id, const std::string & name);
bool HasDashboard(const std::string & id);

} // namespace fhserve

#endif // FHSERVER_H
