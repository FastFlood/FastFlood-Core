#ifndef MAPPMTILESLAYER_H
#define MAPPMTILESLAYER_H

#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "mapgeolayer.h"
#include "mapwebtilelayer.h"
#include "../../shaders/utilshaders.h"
#include "../../io/pmtiles.h"
#include <unordered_map>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <set>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <map>
#include <tuple>
#include <functional>

class MapPMTilesLayer : public MapGeoLayer
{
public:
    static constexpr int PMT_MAX_CACHE = 512;

    struct Vertex2D
    {
        float x, y;
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;   // the color of the feature it belongs to (see FeatureColors)
        float nx = 0.0f, ny = 0.0f;                      // lines: the unit normal, times the half width in the shader
    };

    // the style the tiles are built with (a copy of the style of the layer, for the threads that build the tiles)
    struct StyleSnap
    {
        bool source_colors = true;       // the colors of the layers of the archive by their names (map styles of basemaps)
        ColorF fill, line, point;
        bool fill_on = true;
        std::string attr;                // color by this attribute (empty: one color)
        bool numeric = true;             // numbers: the gradient over [vmin, vmax]; text: a color per class
        double vmin = 0.0, vmax = 1.0;
        ColorGradient grad;
        bool extrude = false;            // the shapes stand up in 3D (from the style); else heights found in the data
        std::string ext_attr;
        double ext_height = 10.0, ext_scale = 1.0;
    };

    struct Vertex3D
    {
        float x, y, z;
        float nx, ny, nz;
        float r, g, b;
    };

    struct TileEntry
    {
        int z = 0, x = 0, y = 0;
        // 0=queued, 1=loading, 2=decoded, 3=ready, 4=empty/failed; a new style: 5=to rebuild, 6=rebuilding,
        // 7=rebuilt (5-7 are still drawn with the geometry of the former style until the new one is uploaded)
        int state = 0;
        int style_version = -1;   // the style its geometry was built with
        uint64_t last_used = 0;

        std::vector<Vertex2D> fill_verts;
        std::vector<Vertex2D> line_verts;
        std::vector<Vertex2D> point_verts;   // points: drawn as round dots
        std::vector<Vertex3D> extrude_verts;
        std::shared_ptr<ShapeFile> features;  // the features of the tile (when kept, for a click on them)

        GLuint vao_fill = 0, vbo_fill = 0;
        GLuint vao_line = 0, vbo_line = 0;
        GLuint vao_point = 0, vbo_point = 0;
        GLuint vao_3d = 0, vbo_3d = 0;
        int count_fill = 0;
        int count_line = 0;
        int count_point = 0;
        int count_3d = 0;
    };

private:
    std::shared_ptr<PMTiles::TileArchive> m_Archive;
    std::string m_HeightAttr;

    std::mutex m_Mutex;
    std::map<int64_t, std::shared_ptr<TileEntry>> m_Tiles;
    std::vector<int64_t> m_Queue;
    std::vector<std::tuple<int, int, int>> m_Needed;
    std::vector<std::thread> m_Workers;     // downloads and decodes tiles, several at once
    std::condition_variable m_Wake;
    bool m_Stop = false;
    uint64_t m_Frame = 0;

    StyleSnap m_Snap;                       // the style of the tiles (guarded by m_Mutex)
    int m_StyleVersion = 0;
    std::string m_SnapKey;
    std::string m_AutoAttr;                 // the automatic range of the colors of an attribute (from the tiles loaded)
    bool m_AutoValid = false, m_AutoNumeric = true;
    double m_AutoMin = 0.0, m_AutoMax = 1.0;
    std::vector<std::pair<std::string,bool>> m_AttrCache;   // the attributes of the features (name, numbers)
    uint64_t m_AttrFrame = 0;

    GLuint m_Prog2D = 0;
    GLuint m_Prog3D = 0;
    GLuint m_ProgPoint = 0;

    static inline int64_t TileKey(int z, int x, int y)
    {
        return ((int64_t)(z) << 48) | ((int64_t)(x) << 24) | (int64_t)(y);
    }

    static bool TryParseDouble(const std::string & s, double & out)
    {
        if(s.empty()) return false;
        char * end = nullptr;
        out = std::strtod(s.c_str(), &end);
        return end != s.c_str() && std::isfinite(out);
    }

    static bool ReadFeatureHeight(ShapeLayer * lay, int fi, const std::string & preferred, double & out_h, double & out_min_h)
    {
        out_h = 0.0;
        out_min_h = 0.0;
        auto read_attr = [&](const char * name, double & dst) -> bool
        {
            if(!name || !*name) return false;
            int idx = lay->GetAttributeIndex(name);
            if(idx < 0) return false;
            AttributeList * al = lay->GetAttributeList(idx);
            if(!al) return false;
            double v = 0.0;
            if(TryParseDouble(al->GetValueAsString(fi), v) && v > 0.0)
            {
                dst = v;
                return true;
            }
            return false;
        };

        if(!preferred.empty() && read_attr(preferred.c_str(), out_h))
        {
            read_attr("min_height", out_min_h);
            return true;
        }
        static const char * height_names[] = {
            "height", "render_height", "building:height", "h", "roof_height", "z", "elev", "elevation"
        };
        for(const char * hn : height_names)
        {
            if(read_attr(hn, out_h))
            {
                if(!read_attr("min_height", out_min_h)) read_attr("render_min_height", out_min_h);
                return true;
            }
        }
        static const char * level_names[] = { "building:levels", "levels" };
        for(const char * ln : level_names)
        {
            double lv = 0.0;
            if(read_attr(ln, lv) && lv > 0.0)
            {
                out_h = lv * 3.0;
                double min_lv = 0.0;
                if(read_attr("building:min_level", min_lv) || read_attr("min_level", min_lv))
                {
                    out_min_h = min_lv * 3.0;
                }
                return true;
            }
        }
        // Fallback: any numeric attribute containing "height" or "elev"
        for(size_t ai = 0; ai < lay->GetAttributeCount(); ai++)
        {
            std::string an = lay->GetAttributeName(ai);
            std::string low = an;
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            if(low.find("height") != std::string::npos || low.find("elev") != std::string::npos)
            {
                if(low.find("min") == std::string::npos && read_attr(an.c_str(), out_h))
                {
                    return true;
                }
            }
        }
        return false;
    }

    static void AppendPolygon(LSMPolygon * sp, double h0, double h1, bool extrude,
                              std::vector<Vertex2D> & fills, std::vector<Vertex2D> & lines, std::vector<Vertex3D> & ext3d, const double * tile = nullptr)
    {
        if(!sp) return;
        Ring * ext_ring = sp->GetExtRing();
        if(!ext_ring || ext_ring->GetVertexCount() < 3) return;

        // 2D outline + 3D walls
        auto emit_ring = [&](Ring * ring)
        {
            if(!ring) return;
            double * v = ring->GetVertexData();
            int nv = ring->GetVertexCount();
            if(nv < 2) return;
            for(int i = 0; i < nv; i++)
            {
                int j = (i + 1) % nv;
                float x0 = (float)v[2 * i + 0], y0 = (float)v[2 * i + 1];
                float x1 = (float)v[2 * j + 0], y1 = (float)v[2 * j + 1];
                //(an edge along the cut of the tile is not an edge of the shape: no outline there)
                bool cut = false;
                if(tile != nullptr)
                {
                    double eps = (tile[2] - tile[0]) * 1e-3;
                    for(int k = 0; k < 4 && !cut; k++)
                    {
                        bool vertical = (k % 2) == 0;
                        double b = tile[k];
                        cut = vertical? (std::fabs(x0 - b) < eps && std::fabs(x1 - b) < eps) : (std::fabs(y0 - b) < eps && std::fabs(y1 - b) < eps);
                    }
                }
                if(!cut)
                {
                    lines.push_back({x0, y0});
                    lines.push_back({x1, y1});
                }
                if(extrude && h1 > h0)
                {
                    float dx = x1 - x0, dy = y1 - y0;
                    float len = std::sqrt(dx * dx + dy * dy);
                    float nx = len > 1e-6f ? (dy / len) : 0.0f;
                    float ny = len > 1e-6f ? (-dx / len) : 1.0f;
                    float z0 = (float)h0, z1 = (float)h1;
                    float cr = 0.82f, cg = 0.84f, cb = 0.88f;
                    ext3d.push_back({x0, y0, z0, nx, ny, 0.0f, cr, cg, cb});
                    ext3d.push_back({x1, y1, z0, nx, ny, 0.0f, cr, cg, cb});
                    ext3d.push_back({x1, y1, z1, nx, ny, 0.0f, cr, cg, cb});
                    ext3d.push_back({x0, y0, z0, nx, ny, 0.0f, cr, cg, cb});
                    ext3d.push_back({x1, y1, z1, nx, ny, 0.0f, cr, cg, cb});
                    ext3d.push_back({x0, y0, z1, nx, ny, 0.0f, cr, cg, cb});
                }
            }
        };

        emit_ring(ext_ring);
        for(int ir = 0; ir < sp->GetIntRingCount(); ir++)
        {
            emit_ring(sp->GetIntRing(ir));
        }

        // Triangulated 2D fill + 3D roof
        LSMMultiPolygon * mp = sp->Triangulate();
        if(mp)
        {
            for(int ti = 0; ti < mp->GetPolygonCount(); ti++)
            {
                LSMPolygon * tri = mp->GetPolygon(ti);
                Ring * r = tri ? tri->GetExtRing() : nullptr;
                if(r && r->GetVertexCount() >= 3)
                {
                    double * tv = r->GetVertexData();
                    for(int k = 0; k < 3; k++)
                    {
                        float tx = (float)tv[2 * k + 0];
                        float ty = (float)tv[2 * k + 1];
                        fills.push_back({tx, ty});
                        if(extrude && h1 > h0)
                        {
                            ext3d.push_back({tx, ty, (float)h1, 0.0f, 0.0f, 1.0f, 0.92f, 0.93f, 0.95f});
                        }
                    }
                }
            }
            mp->Destroy();
            delete mp;
        }
    }

    // the fill and line color of a layer of a vector tile archive by its name (the layers of OpenStreetMap basemaps), the
    // colors of the style of the layer for other names
    void LayerColors(const std::string & name_in, ColorF & fill, ColorF & line) const
    {
        std::string n = name_in;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char ch){ return (char)std::tolower(ch); });
        auto has = [&n](const char * k){ return n.find(k) != std::string::npos; };
        fill = m_FillColor;
        line = m_LineColor;
        if(has("water") || has("ocean") || has("river") || has("lake") || has("sea"))
        {
            fill = ColorF(0.62f, 0.78f, 0.93f, 0.95f); line = ColorF(0.45f, 0.62f, 0.85f, 0.9f);
        }else if(has("earth") || has("land") && !has("landuse") && !has("landcover"))
        {
            fill = ColorF(0.95f, 0.94f, 0.90f, 0.55f); line = ColorF(0.0f, 0.0f, 0.0f, 0.0f);
        }else if(has("landuse") || has("landcover") || has("natural") || has("park") || has("forest") || has("green") || has("wood"))
        {
            fill = ColorF(0.74f, 0.87f, 0.70f, 0.55f); line = ColorF(0.0f, 0.0f, 0.0f, 0.0f);
        }else if(has("building"))
        {
            fill = ColorF(0.86f, 0.80f, 0.73f, 0.95f); line = ColorF(0.66f, 0.60f, 0.54f, 0.9f);
        }else if(has("transit") || has("rail"))
        {
            fill = ColorF(0.0f, 0.0f, 0.0f, 0.0f); line = ColorF(0.55f, 0.42f, 0.68f, 0.9f);
        }else if(has("road") || has("transport") || has("street") || has("highway") || has("path"))
        {
            fill = ColorF(0.0f, 0.0f, 0.0f, 0.0f); line = ColorF(0.45f, 0.45f, 0.48f, 0.95f);
        }else if(has("boundar") || has("admin"))
        {
            fill = ColorF(0.0f, 0.0f, 0.0f, 0.0f); line = ColorF(0.62f, 0.45f, 0.66f, 0.8f);
        }else if(has("physical_line"))
        {
            fill = ColorF(0.0f, 0.0f, 0.0f, 0.0f); line = ColorF(0.45f, 0.62f, 0.85f, 0.9f);
        }
    }

    void BuildTileGeometry(const std::shared_ptr<TileEntry> & entry, const std::shared_ptr<ShapeFile> & sf, const StyleSnap & st)
    {
        if(!sf) return;
        //the extent of the tile in web mercator (minx, miny, maxx, maxy as tile[0], tile[1], tile[2], tile[3])
        double tb[4];
        {
            double world_min = -20037508.342789, world_size = 40075016.685578;
            double ts = world_size / (double)(1 << entry->z);
            tb[0] = world_min + entry->x * ts;
            tb[2] = tb[0] + ts;
            tb[3] = -world_min - entry->y * ts;
            tb[1] = tb[3] - ts;
        }
        for(int li = 0; li < sf->GetLayerCount(); li++)
        {
            ShapeLayer * lay = sf->GetLayer(li);
            if(!lay) continue;
            ColorF lfc, llc;
            LayerColors(lay->GetName(), lfc, llc);
            int attr_idx = st.attr.empty()? -1 : lay->GetAttributeIndex(st.attr);
            int ext_idx = st.ext_attr.empty()? -1 : lay->GetAttributeIndex(st.ext_attr);
            for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
            {
                Feature * f = lay->GetFeature(fi);
                if(!f) continue;
                //the colors of this feature (its vertices get them after they were added)
                ColorF fc, lc, pc;
                FeatureColors(st, lay, fi, attr_idx, lfc, llc, fc, lc, pc);
                size_t f0 = entry->fill_verts.size(), l0 = entry->line_verts.size(), p0 = entry->point_verts.size(), e0 = entry->extrude_verts.size();
                double h = 0.0, min_h = 0.0;
                bool has_h = false;
                if(st.extrude)
                {
                    //(the height of the style: an attribute times the scale, or one height)
                    h = st.ext_height;
                    if(ext_idx >= 0)
                    {
                        AttributeList * al = lay->GetAttributeList(ext_idx);
                        double v = 0.0;
                        h = (al && TryParseDouble(al->GetValueAsString(fi), v))? v * st.ext_scale : 0.0;
                    }
                    has_h = h > 0.0;
                }else
                {
                    has_h = ReadFeatureHeight(lay, fi, m_HeightAttr, h, min_h);
                }
                for(int si = 0; si < f->GetShapeCount(); si++)
                {
                    LSMShape * s = f->GetShape(si);
                    if(!s) continue;
                    int type = s->GetType();
                    if(type == LISEM_SHAPE_POLYGON)
                    {
                        AppendPolygon((LSMPolygon *)s, min_h, h, has_h, entry->fill_verts, entry->line_verts, entry->extrude_verts, tb);
                    }else if(type == LISEM_SHAPE_MULTIPOLYGON)
                    {
                        LSMMultiPolygon * mp = (LSMMultiPolygon *)s;
                        for(int pi = 0; pi < mp->GetPolygonCount(); pi++)
                        {
                            AppendPolygon(mp->GetPolygon(pi), min_h, h, has_h, entry->fill_verts, entry->line_verts, entry->extrude_verts, tb);
                        }
                    }else if(type == LISEM_SHAPE_POINT || type == LISEM_SHAPE_MULTIPOINT)
                    {
                        //(a dot at the point, or at every point of a multipoint, in the point color of the feature)
                        if(type == LISEM_SHAPE_POINT)
                        {
                            LSMPoint * pt = (LSMPoint *)s;
                            entry->point_verts.push_back({(float)pt->GetX(), (float)pt->GetY(), pc.r, pc.g, pc.b, pc.a});
                        }else
                        {
                            int nv = s->GetVertexCount();
                            for(int k = 0; k < nv; k++)
                            {
                                LSMVector2 v = s->GetVertex(k);
                                entry->point_verts.push_back({(float)v.x, (float)v.y, pc.r, pc.g, pc.b, pc.a});
                            }
                        }
                    }else if(type == LISEM_SHAPE_LINE)
                    {
                        LSMLine * ln = (LSMLine *)s;
                        double * v = ln->GetVertexData();
                        int nv = ln->GetVertexCount();
                        for(int k = 0; k + 1 < nv; k++)
                        {
                            entry->line_verts.push_back({(float)v[2 * k], (float)v[2 * k + 1]});
                            entry->line_verts.push_back({(float)v[2 * (k + 1)], (float)v[2 * (k + 1) + 1]});
                        }
                    }else if(type == LISEM_SHAPE_MULTILINE)
                    {
                        LSMMultiLine * ml = (LSMMultiLine *)s;
                        for(int lni = 0; lni < ml->GetLineCount(); lni++)
                        {
                            LSMLine * ln = ml->GetLine(lni);
                            if(!ln) continue;
                            double * v = ln->GetVertexData();
                            int nv = ln->GetVertexCount();
                            for(int k = 0; k + 1 < nv; k++)
                            {
                                entry->line_verts.push_back({(float)v[2 * k], (float)v[2 * k + 1]});
                                entry->line_verts.push_back({(float)v[2 * (k + 1)], (float)v[2 * (k + 1) + 1]});
                            }
                        }
                    }
                }
                //the colors of the feature: the fill of polygons (none when the fill is off), the line (outlines and
                //lines; lines colored by an attribute take its color), the points, and the blocks of 3D (walls darker)
                bool is_line_feature = l0 < entry->line_verts.size() && f0 == entry->fill_verts.size();
                ColorF lcol = (is_line_feature && attr_idx >= 0)? pc : lc;
                if(!st.fill_on) entry->fill_verts.resize(f0);
                for(size_t i = f0; i < entry->fill_verts.size(); i++) { auto & v = entry->fill_verts[i]; v.r = fc.r; v.g = fc.g; v.b = fc.b; v.a = fc.a; }
                for(size_t i = l0; i < entry->line_verts.size(); i++) { auto & v = entry->line_verts[i]; v.r = lcol.r; v.g = lcol.g; v.b = lcol.b; v.a = lcol.a; }
                for(size_t i = p0; i < entry->point_verts.size(); i++) { auto & v = entry->point_verts[i]; v.r = pc.r; v.g = pc.g; v.b = pc.b; v.a = pc.a; }
                if(!st.source_colors || attr_idx >= 0)
                {
                    ColorF bc = fc.a > 0.01f? fc : lcol;
                    for(size_t i = e0; i < entry->extrude_verts.size(); i++)
                    {
                        auto & v = entry->extrude_verts[i];
                        float k = v.nz > 0.5f? 1.0f : 0.85f;
                        v.r = bc.r * k; v.g = bc.g * k; v.b = bc.b * k;
                    }
                }
            }
        }
        LinesToQuads(entry->line_verts);
    }

    // the colors of a feature: by an attribute (numbers on the gradient, text a color per class), the colors of the layer
    // of the archive (source_colors), or the colors of the style
    void FeatureColors(const StyleSnap & st, ShapeLayer * lay, int fi, int attr_idx, const ColorF & lfc, const ColorF & llc,
                       ColorF & fc, ColorF & lc, ColorF & pc) const
    {
        if(st.source_colors)
        {
            fc = lfc; lc = llc; pc = m_PointColor;
        }else
        {
            fc = st.fill; lc = st.line; pc = st.point;
        }
        if(attr_idx < 0) return;
        AttributeList * al = lay->GetAttributeList(attr_idx);
        if(!al) return;
        std::string sv = al->GetValueAsString(fi);
        ColorF c;
        double v = 0.0;
        if(st.numeric)
        {
            if(!TryParseDouble(sv, v))
            {
                //(no value: a faint grey)
                fc = ColorF(0.6f, 0.6f, 0.6f, 0.25f * st.fill.a); pc = ColorF(0.6f, 0.6f, 0.6f, 0.5f);
                return;
            }
            double t = st.vmax > st.vmin? (v - st.vmin) / (st.vmax - st.vmin) : 0.5;
            ColorGradient g = st.grad;
            c = g.ColorAt((float)std::clamp(t, 0.0, 1.0));
        }else
        {
            //(a color per class: a hash of the text on a palette of distinct colors)
            static const float pal[12][3] = {{0.12f,0.47f,0.71f},{1.0f,0.50f,0.05f},{0.17f,0.63f,0.17f},{0.84f,0.15f,0.16f},
                                             {0.58f,0.40f,0.74f},{0.55f,0.34f,0.29f},{0.89f,0.47f,0.76f},{0.50f,0.50f,0.50f},
                                             {0.74f,0.74f,0.13f},{0.09f,0.75f,0.81f},{0.65f,0.81f,0.89f},{0.98f,0.60f,0.60f}};
            size_t hv = std::hash<std::string>{}(sv) % 12;
            c = ColorF(pal[hv][0], pal[hv][1], pal[hv][2], 1.0f);
        }
        fc = ColorF(c.r, c.g, c.b, c.a * std::max(0.05f, (float)st.fill.a));
        pc = ColorF(c.r, c.g, c.b, c.a);
    }

    // the line segments (pairs of vertices) as two triangles each, with the normal of the segment (the shader widens them
    // to the line width in pixels)
    static void LinesToQuads(std::vector<Vertex2D> & lines)
    {
        std::vector<Vertex2D> q;
        q.reserve(lines.size() * 3);
        for(size_t i = 0; i + 1 < lines.size(); i += 2)
        {
            Vertex2D a = lines[i], b = lines[i + 1];
            float dx = b.x - a.x, dy = b.y - a.y;
            float len = std::sqrt(dx * dx + dy * dy);
            if(!(len > 0.0f)) continue;
            float nx = -dy / len, ny = dx / len;
            Vertex2D ap = a, am = a, bp = b, bm = b;
            ap.nx = nx; ap.ny = ny; am.nx = -nx; am.ny = -ny;
            bp.nx = nx; bp.ny = ny; bm.nx = -nx; bm.ny = -ny;
            q.push_back(ap); q.push_back(am); q.push_back(bp);
            q.push_back(bp); q.push_back(am); q.push_back(bm);
        }
        lines.swap(q);
    }

    static bool Drawable(const std::shared_ptr<TileEntry> & e)
    {
        return e->state == 3 || e->state == 5 || e->state == 6 || e->state == 7;
    }

    // the range of the values of an attribute in the features of the tiles loaded; numbers or text
    bool ComputeAutoRange(const std::string & attr)
    {
        double mn = 1e300, mx = -1e300;
        long long nnum = 0, nval = 0;
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(auto & kv : m_Tiles)
        {
            ShapeFile * sf = kv.second->features.get();
            if(!sf) continue;
            for(int li = 0; li < sf->GetLayerCount(); li++)
            {
                ShapeLayer * lay = sf->GetLayer(li);
                int idx = lay? lay->GetAttributeIndex(attr) : -1;
                if(idx < 0) continue;
                AttributeList * al = lay->GetAttributeList(idx);
                if(!al) continue;
                for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
                {
                    std::string v = al->GetValueAsString(fi);
                    if(v.empty()) continue;
                    nval++;
                    double d;
                    if(TryParseDouble(v, d))
                    {
                        nnum++;
                        mn = std::min(mn, d);
                        mx = std::max(mx, d);
                    }
                }
            }
        }
        if(nval == 0) return false;
        m_AutoNumeric = nnum >= 0.8 * nval && mx >= mn;
        m_AutoMin = m_AutoNumeric? mn : 0.0;
        m_AutoMax = m_AutoNumeric? (mx > mn? mx : mn + 1.0) : 1.0;
        return true;
    }

    // the style of the layer to the tiles: a changed style builds the tiles again (in the threads); the old geometry stays
    // on the map until the new one is there
    void UpdateStyle()
    {
        StyleSnap n;
        n.attr = m_Style.m_FillStyle.m_AttributeName;
        n.source_colors = m_SourceLayerColors && n.attr.empty();
        n.fill = m_Style.m_FillStyle.m_Color1;
        n.line = m_Style.m_LineStyle.m_Color1;
        n.point = ColorF(n.fill.r, n.fill.g, n.fill.b, std::max(0.6f, (float)n.fill.a));
        n.fill_on = m_Style.m_FillStyle.m_PatternKind != 4;
        n.grad = m_Style.m_FillStyle.m_ColorGradient1;
        if(n.grad.m_Gradient_Colors.size() < 2 || n.grad.m_Gradient_Stops.size() != n.grad.m_Gradient_Colors.size())
        {
            n.grad.m_Gradient_Stops = {0.0f, 0.5f, 1.0f};
            n.grad.m_Gradient_Colors = {ColorF(0.17f, 0.32f, 0.65f, 1.0f), ColorF(0.99f, 0.88f, 0.56f, 1.0f), ColorF(0.84f, 0.15f, 0.16f, 1.0f)};
        }
        if(!n.attr.empty())
        {
            if(n.attr != m_AutoAttr)
            {
                m_AutoAttr = n.attr;
                m_AutoValid = false;
            }
            if(!m_AutoValid) m_AutoValid = ComputeAutoRange(n.attr);
            n.numeric = m_AutoNumeric;
            const Interval & r = m_Style.m_FillStyle.m_Range;
            if(r.m_max > r.m_min)
            {
                n.vmin = r.m_min; n.vmax = r.m_max; n.numeric = true;
            }else
            {
                n.vmin = m_AutoMin; n.vmax = m_AutoMax;
            }
        }
        n.extrude = m_Style.m_Extrude3D;
        n.ext_attr = m_Style.m_ExtrudeAttribute;
        n.ext_height = m_Style.m_ExtrudeHeight;
        n.ext_scale = m_Style.m_ExtrudeScale;
        std::ostringstream k;
        k << n.source_colors << '|' << n.fill.r << ',' << n.fill.g << ',' << n.fill.b << ',' << n.fill.a << '|' << n.line.r << ','
          << n.line.g << ',' << n.line.b << ',' << n.line.a << '|' << n.fill_on << '|' << n.attr << '|' << n.numeric << '|' << n.vmin
          << ',' << n.vmax << '|' << n.extrude << '|' << n.ext_attr << '|' << n.ext_height << ',' << n.ext_scale << '|';
        for(size_t i = 0; i < n.grad.m_Gradient_Stops.size(); i++)
        {
            const ColorF & c = n.grad.m_Gradient_Colors[i];
            k << n.grad.m_Gradient_Stops[i] << ':' << c.r << ',' << c.g << ',' << c.b << ',' << c.a << ';';
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(k.str() != m_SnapKey)
        {
            m_SnapKey = k.str();
            m_Snap = n;
            m_StyleVersion++;
        }
        //the tiles of an older style are built again: those in view first
        std::set<int64_t> queued(m_Queue.begin(), m_Queue.end());
        std::vector<int64_t> later;
        for(auto & kv : m_Tiles)
        {
            auto & e = kv.second;
            if(e->state == 3 && e->features && e->style_version != m_StyleVersion) e->state = 5;
            if(e->state == 5 && !queued.count(kv.first)) later.push_back(kv.first);
        }
        if(later.empty()) return;
        std::set<int64_t> in_view;
        for(const auto & t : m_Needed) in_view.insert(TileKey(std::get<0>(t), std::get<1>(t), std::get<2>(t)));
        std::stable_sort(later.begin(), later.end(), [&](int64_t a, int64_t b){ return in_view.count(a) > in_view.count(b); });
        m_Queue.insert(m_Queue.end(), later.begin(), later.end());
        if(m_Workers.empty())
        {
            for(int i = 0; i < 8; i++) m_Workers.emplace_back(&MapPMTilesLayer::WorkerLoop, this);
        }
        m_Wake.notify_all();
    }

    void WorkerLoop()
    {
        while(true)
        {
            std::shared_ptr<TileEntry> target;
            StyleSnap snap;
            int version = 0;
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_Wake.wait(lock, [this](){ return m_Stop || !m_Queue.empty(); });
                if(m_Stop) return;
                while(!m_Queue.empty())
                {
                    int64_t k = m_Queue.front();
                    m_Queue.erase(m_Queue.begin());
                    auto it = m_Tiles.find(k);
                    if(it != m_Tiles.end() && (it->second->state == 0 || it->second->state == 5))
                    {
                        it->second->state = it->second->state == 0? 1 : 6;
                        target = it->second;
                        break;
                    }
                }
                if(target)
                {
                    snap = m_Snap;
                    version = m_StyleVersion;
                }
            }
            if(!target) continue;

            if(target->state == 6)
            {
                //a new style: the geometry again from the features of the tile
                target->fill_verts.clear(); target->line_verts.clear(); target->point_verts.clear(); target->extrude_verts.clear();
                BuildTileGeometry(target, target->features, snap);
                std::lock_guard<std::mutex> lock(m_Mutex);
                target->style_version = version;
                target->state = 7;
                continue;
            }
            std::vector<uint8_t> bytes;
            bool ok = m_Archive->GetTile(target->z, target->x, target->y, bytes);
            if(ok && !bytes.empty())
            {
                std::shared_ptr<ShapeFile> sf = PMTiles::TileArchive::DecodeMVTTile(bytes, target->z, target->x, target->y);
                BuildTileGeometry(target, sf, snap);
                //(the features are kept: for a click on them and to build the tile again with another style)
                target->features = sf;
            }
            std::lock_guard<std::mutex> lock(m_Mutex);
            target->style_version = version;
            target->state = (target->fill_verts.empty() && target->line_verts.empty() && target->point_verts.empty() && target->extrude_verts.empty()) ? 4 : 2;
        }
    }

    void ReleaseTileGL(const std::shared_ptr<TileEntry> & e)
    {
        if(e->vao_fill) { glad_glDeleteVertexArrays(1, &e->vao_fill); e->vao_fill = 0; }
        if(e->vbo_fill) { glad_glDeleteBuffers(1, &e->vbo_fill); e->vbo_fill = 0; }
        if(e->vao_line) { glad_glDeleteVertexArrays(1, &e->vao_line); e->vao_line = 0; }
        if(e->vbo_line) { glad_glDeleteBuffers(1, &e->vbo_line); e->vbo_line = 0; }
        if(e->vao_point) { glad_glDeleteVertexArrays(1, &e->vao_point); e->vao_point = 0; }
        if(e->vbo_point) { glad_glDeleteBuffers(1, &e->vbo_point); e->vbo_point = 0; }
        if(e->vao_3d)   { glad_glDeleteVertexArrays(1, &e->vao_3d);   e->vao_3d = 0; }
        if(e->vbo_3d)   { glad_glDeleteBuffers(1, &e->vbo_3d);   e->vbo_3d = 0; }
    }

    void ProcessUploadsAndEvict()
    {
        std::vector<std::shared_ptr<TileEntry>> to_upload;
        std::vector<std::shared_ptr<TileEntry>> to_free;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(auto & kv : m_Tiles)
            {
                if(kv.second->state == 2 || kv.second->state == 7) to_upload.push_back(kv.second);
            }
            if((int)m_Tiles.size() > PMT_MAX_CACHE)
            {
                std::vector<std::pair<uint64_t, int64_t>> old;
                for(auto & kv : m_Tiles)
                {
                    if(kv.second->state != 0 && kv.second->state != 1 && kv.second->state != 6 && kv.second->last_used + 2 < m_Frame)
                    {
                        old.push_back({kv.second->last_used, kv.first});
                    }
                }
                std::sort(old.begin(), old.end());
                size_t rem = std::min(old.size(), m_Tiles.size() - PMT_MAX_CACHE);
                for(size_t i = 0; i < rem; i++)
                {
                    to_free.push_back(m_Tiles[old[i].second]);
                    m_Tiles.erase(old[i].second);
                }
            }
        }
        for(auto & e : to_free) ReleaseTileGL(e);
        for(auto & e : to_upload)
        {
            //(a tile built again: its former buffers go)
            ReleaseTileGL(e);
            e->count_fill = e->count_line = e->count_point = e->count_3d = 0;
            auto upload_buf = [](GLuint & vao, GLuint & vbo, const void * data, size_t bytes, bool is3d)
            {
                if(bytes == 0) return;
                glad_glGenVertexArrays(1, &vao);
                glad_glGenBuffers(1, &vbo);
                glad_glBindVertexArray(vao);
                glad_glBindBuffer(GL_ARRAY_BUFFER, vbo);
                glad_glBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STATIC_DRAW);
                if(!is3d)
                {
                    glad_glEnableVertexAttribArray(0);
                    glad_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void *)0);
                    glad_glEnableVertexAttribArray(1);
                    glad_glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void *)offsetof(Vertex2D, r));
                    glad_glEnableVertexAttribArray(2);
                    glad_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void *)offsetof(Vertex2D, nx));
                }else
                {
                    glad_glEnableVertexAttribArray(0);
                    glad_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void *)offsetof(Vertex3D, x));
                    glad_glEnableVertexAttribArray(1);
                    glad_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void *)offsetof(Vertex3D, nx));
                    glad_glEnableVertexAttribArray(2);
                    glad_glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void *)offsetof(Vertex3D, r));
                }
                glad_glBindVertexArray(0);
            };
            upload_buf(e->vao_fill, e->vbo_fill, e->fill_verts.data(), e->fill_verts.size() * sizeof(Vertex2D), false);
            e->count_fill = (int)e->fill_verts.size();
            e->fill_verts.clear();

            upload_buf(e->vao_line, e->vbo_line, e->line_verts.data(), e->line_verts.size() * sizeof(Vertex2D), false);
            e->count_line = (int)e->line_verts.size();
            e->line_verts.clear();

            upload_buf(e->vao_point, e->vbo_point, e->point_verts.data(), e->point_verts.size() * sizeof(Vertex2D), false);
            e->count_point = (int)e->point_verts.size();
            e->point_verts.clear();

            upload_buf(e->vao_3d, e->vbo_3d, e->extrude_verts.data(), e->extrude_verts.size() * sizeof(Vertex3D), true);
            e->count_3d = (int)e->extrude_verts.size();
            e->extrude_verts.clear();

            std::lock_guard<std::mutex> lock(m_Mutex);
            e->state = 3;
        }
    }

    void RequestVisibleTiles(GeoWindowState s, const BoundingBox & bbload)
    {
        double res_x = std::fabs(bbload.GetSizeX()) / std::max(1.0f, s.map_scr_pixwidth);
        double world_size = 40075016.685578;
        int z = m_Archive->MinZoom();
        double best_diff = 1e30;
        for(int tz = m_Archive->MinZoom(); tz <= m_Archive->MaxZoom(); tz++)
        {
            double tile_px = world_size / ((double)(1 << tz) * 256.0);
            double diff = std::max(res_x / tile_px, tile_px / std::max(1e-9, res_x));
            if(diff < best_diff) { best_diff = diff; z = tz; }
        }

        int n = 1 << z;
        double world_min = -20037508.342789;
        double tile_size = world_size / n;
        int tx0 = std::max(0, std::min(n - 1, (int)std::floor((bbload.GetMinX() - world_min) / tile_size)));
        int tx1 = std::max(0, std::min(n - 1, (int)std::floor((bbload.GetMaxX() - world_min) / tile_size)));
        int ty0 = std::max(0, std::min(n - 1, (int)std::floor((-world_min - bbload.GetMaxY()) / tile_size)));
        int ty1 = std::max(0, std::min(n - 1, (int)std::floor((-world_min - bbload.GetMinY()) / tile_size)));

        std::vector<std::tuple<int, int, int>> needed;
        for(int x = tx0; x <= tx1; x++)
        {
            for(int y = ty0; y <= ty1; y++)
            {
                needed.push_back({z, x, y});
            }
        }

        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Needed.swap(needed);
        m_Frame++;
        for(int64_t k : m_Queue)
        {
            auto it = m_Tiles.find(k);
            if(it != m_Tiles.end() && it->second->state == 0) m_Tiles.erase(it);
        }
        m_Queue.clear();
        for(const auto & t : m_Needed)
        {
            int tz = std::get<0>(t), tx = std::get<1>(t), ty = std::get<2>(t);
            int64_t k = TileKey(tz, tx, ty);
            auto it = m_Tiles.find(k);
            if(it == m_Tiles.end())
            {
                auto e = std::make_shared<TileEntry>();
                e->z = tz; e->x = tx; e->y = ty;
                e->state = 0;
                e->last_used = m_Frame;
                m_Tiles[k] = e;
                m_Queue.push_back(k);
            }else
            {
                it->second->last_used = m_Frame;
            }
        }
        if(!m_Queue.empty())
        {
            //the tiles in the middle of the view first
            double cxm = 0.5 * (bbload.GetMinX() + bbload.GetMaxX()), cym = 0.5 * (bbload.GetMinY() + bbload.GetMaxY());
            auto dist = [&](int64_t k)
            {
                auto it = m_Tiles.find(k);
                if(it == m_Tiles.end()) return 1e300;
                double tcx = world_min + (it->second->x + 0.5) * tile_size, tcy = -world_min - (it->second->y + 0.5) * tile_size;
                return (tcx - cxm) * (tcx - cxm) + (tcy - cym) * (tcy - cym);
            };
            std::stable_sort(m_Queue.begin(), m_Queue.end(), [&](int64_t a, int64_t b){ return dist(a) < dist(b); });
            if(m_Workers.empty())
            {
                for(int i = 0; i < 8; i++) m_Workers.emplace_back(&MapPMTilesLayer::WorkerLoop, this);
            }
            m_Wake.notify_all();
        }
    }

    void EnsureShaders()
    {
        if(m_Prog2D == 0)
        {
            const char * vs2d = R"(#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec4 col;
layout(location = 2) in vec2 nrm;
uniform vec4 ext;
uniform float hw;   // lines: half the width in map units (0: fills)
out vec4 vCol;
void main() {
    vCol = col;
    vec2 p = pos + nrm * hw;
    float nx = (p.x - ext.x) / max(1e-6, ext.z - ext.x) * 2.0 - 1.0;
    float ny = (p.y - ext.y) / max(1e-6, ext.w - ext.y) * 2.0 - 1.0;
    gl_Position = vec4(nx, ny, 0.0, 1.0);
})";
            const char * fs2d = R"(#version 330 core
uniform vec4 uColor;
in vec4 vCol;
out vec4 FragColor;
void main() { FragColor = vCol * uColor; })";
            m_Prog2D = initShadersFromStrings(vs2d, fs2d);
        }
        if(m_ProgPoint == 0)
        {
            const char * vsp = R"(#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec4 col;
uniform vec4 ext;
uniform float psize;
out vec4 vCol;
void main() {
    vCol = col;
    float nx = (pos.x - ext.x) / max(1e-6, ext.z - ext.x) * 2.0 - 1.0;
    float ny = (pos.y - ext.y) / max(1e-6, ext.w - ext.y) * 2.0 - 1.0;
    gl_Position = vec4(nx, ny, 0.0, 1.0);
    gl_PointSize = psize;
})";
            const char * fsp = R"(#version 330 core
uniform vec4 uColor;
uniform float psize;
in vec4 vCol;
out vec4 FragColor;
void main() {
    //a round dot with a white edge, smooth at the border
    float d = length(gl_PointCoord - vec2(0.5)) * psize;
    float r = 0.5 * psize;
    float a = clamp(r - d, 0.0, 1.0);
    if(a <= 0.0) discard;
    vec3 c = mix(vCol.rgb, vec3(1.0), clamp(d - (r - 2.5), 0.0, 1.0));
    FragColor = vec4(c, vCol.a * uColor.a * a);
})";
            m_ProgPoint = initShadersFromStrings(vsp, fsp);
        }
        if(m_Prog3D == 0)
        {
            const char * vs3d = R"(#version 330 core
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 nrm;
layout(location = 2) in vec3 col;
uniform mat4 mvp;
uniform vec2 center_m;
uniform float kscale;
uniform sampler2D htex;   // terrain heights (m) over hext, the shapes stand on it
uniform vec4 hext;
uniform float hon;
uniform float hexag;
uniform float hc;
out vec3 vNrm;
out vec3 vCol;
const float R = 6378137.0;
void main() {
    float ground = 0.0;
    vec2 huv = vec2((pos.x - hext.x)/(hext.z - hext.x),(hext.w - pos.y)/(hext.w - hext.y));
    if(hon > 0.5 && huv.x >= 0.0 && huv.x <= 1.0 && huv.y >= 0.0 && huv.y <= 1.0)
    {
        ground = (texture(htex,huv).r - hc) * hexag;
    }
    vec3 p = vec3((pos.x - center_m.x) * kscale, (pos.y - center_m.y) * kscale, (pos.z * max(1.0,hexag * hon + (1.0 - hon)) + ground) / R);
    vNrm = nrm;
    vCol = col;
    gl_Position = mvp * vec4(p, 1.0);
})";
            const char * fs3d = R"(#version 330 core
in vec3 vNrm;
in vec3 vCol;
uniform float uAlpha;
out vec4 FragColor;
void main() {
    vec3 L = normalize(vec3(0.45, 0.35, 0.82));
    float diff = 0.45 + 0.55 * max(0.0, dot(normalize(vNrm), L));
    FragColor = vec4(vCol * diff, uAlpha);
})";
            m_Prog3D = initShadersFromStrings(vs3d, fs3d);
        }
    }

public:
    ColorF m_FillColor = ColorF(0.25f, 0.52f, 0.88f, 0.45f);
    ColorF m_LineColor = ColorF(0.15f, 0.35f, 0.65f, 0.90f);
    ColorF m_PointColor = ColorF(0.06f, 0.45f, 0.85f, 1.0f);
    float m_PointSize = 11.0f;           // pixels
    bool m_KeepFeatures = true;          // (the features of the tiles are always kept: clicks on them, other styles)

    // the feature nearest to a place (web mercator) within tol, in the tiles on the map; false when there is none
    bool FeatureAt(double x, double y, double tol, std::shared_ptr<ShapeFile> & sf, int & layer, int & feature)
    {
        std::vector<std::shared_ptr<TileEntry>> tiles;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(const auto & t : m_Needed)
            {
                auto it = m_Tiles.find(TileKey(std::get<0>(t), std::get<1>(t), std::get<2>(t)));
                if(it != m_Tiles.end() && it->second->features) tiles.push_back(it->second);
            }
        }
        double best = tol;
        bool found = false;
        LSMVector2 p((float)(x), (float)(y));
        for(const auto & e : tiles)
        {
            ShapeFile * s = e->features.get();
            for(int li = 0; li < s->GetLayerCount(); li++)
            {
                ShapeLayer * l = s->GetLayer(li);
                if(!l) continue;
                for(int fi = 0; fi < l->GetFeatureCount(); fi++)
                {
                    Feature * f = l->GetFeature(fi);
                    if(!f) continue;
                    for(int si = 0; si < f->GetShapeCount(); si++)
                    {
                        LSMShape * sh = f->GetShape(si);
                        if(!sh) continue;
                        double d;
                        if(sh->GetType() == LISEM_SHAPE_POINT || sh->GetType() == LISEM_SHAPE_MULTIPOINT)
                        {
                            LSMVector2 c = sh->GetClosestVertex(p);
                            d = std::hypot(c.x - x, c.y - y);
                        }else
                        {
                            d = sh->Contains(p, best)? 0.0 : 1e300;
                        }
                        if(d <= best)
                        {
                            best = d;
                            sf = e->features;
                            layer = li;
                            feature = fi;
                            found = true;
                        }
                    }
                }
            }
        }
        return found;
    }

    MapPMTilesLayer(std::shared_ptr<PMTiles::TileArchive> archive, const std::string & height_attr = "")
        : MapGeoLayer(GeoProjection::GetFromEPSG(3857), archive->GetBoundingBox3857()),
          m_Archive(std::move(archive)),
          m_HeightAttr(height_attr)
    {
        m_Style.m_transparency = 0.15;
        //(the style starts with the colors of the layer; the colors of the layers of the archive by their names are on
        //until colors or an attribute are chosen, see m_SourceLayerColors)
        m_Style.m_FillStyle.m_Color1 = m_FillColor;
        m_Style.m_LineStyle.m_Color1 = m_LineColor;
        m_Style.m_LineStyle.m_Size = 1.0f;
    }

    // vector tiles get the styles of vector layers in the interface (colors, by attribute, extrusion)
    std::string GetTypeName() override { return "pmtilesvectorlayer"; }

    // the tiles drawn now (zoom, column, row; rows from the north, XYZ), for the tile inspection
    std::vector<std::tuple<int, int, int>> NeededTiles()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Needed;
    }

    // the attributes of the features of the tiles loaded (name, and whether it holds numbers), refreshed now and then
    std::vector<std::pair<std::string,bool>> AttributeNames()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(!m_AttrCache.empty() && m_Frame < m_AttrFrame + 30) return m_AttrCache;
        m_AttrFrame = m_Frame;
        std::map<std::string, std::pair<int,int>> counts;   // name -> (numbers, values)
        int tiles = 0;
        for(auto & kv : m_Tiles)
        {
            ShapeFile * sf = kv.second->features.get();
            if(!sf) continue;
            if(++tiles > 64) break;
            for(int li = 0; li < sf->GetLayerCount(); li++)
            {
                ShapeLayer * lay = sf->GetLayer(li);
                if(!lay) continue;
                for(size_t ai = 0; ai < lay->GetAttributeCount(); ai++)
                {
                    std::string an = lay->GetAttributeName((int)(ai));
                    auto & c = counts[an];
                    AttributeList * al = lay->GetAttributeList((int)(ai));
                    if(!al) continue;
                    int nf = std::min(lay->GetFeatureCount(), 20);
                    for(int fi = 0; fi < nf; fi++)
                    {
                        std::string v = al->GetValueAsString(fi);
                        if(v.empty()) continue;
                        double d;
                        c.second++;
                        if(TryParseDouble(v, d)) c.first++;
                    }
                }
            }
        }
        m_AttrCache.clear();
        for(auto & kv : counts) m_AttrCache.push_back({kv.first, kv.second.second > 0 && kv.second.first >= 0.8 * kv.second.second});
        return m_AttrCache;
    }

    // the range of the colors found for the attribute (the tiles loaded when it was chosen); false while none is known
    bool AutoRange(double & mn, double & mx, bool & numeric) const
    {
        mn = m_AutoMin; mx = m_AutoMax; numeric = m_AutoNumeric;
        return m_AutoValid;
    }

    // the colors of the layers of the archive by their names (map styles of OpenStreetMap basemaps): on until colors or
    // an attribute are chosen in the style
    bool m_SourceLayerColors = true;

    ~MapPMTilesLayer() override
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
            m_Queue.clear();
        }
        m_Wake.notify_all();
        for(std::thread & t : m_Workers)
        {
            if(t.joinable()) t.join();
        }
    }

    void SetHeightAttribute(const std::string & attr) { m_HeightAttr = attr; }
    const std::string & HeightAttribute() const { return m_HeightAttr; }

    void OnDraw(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override
    {
        (void)s; (void)crsmanager; (void)rm;
        ProcessUploadsAndEvict();
    }

    void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D, GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override
    {
        (void)crsmanager; (void)rm;
        //(not in the wide outer drawing of the 3D view: its tiles are those of the detailed view)
        if(s.cascade) return;
        BoundingBox bbload(s.map_crs_tlx, s.map_crs_brx, s.map_crs_bry, s.map_crs_tly);
        RequestVisibleTiles(s, bbload);
        UpdateStyle();
        EnsureShaders();

        std::vector<std::shared_ptr<TileEntry>> draw_tiles;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            //tiles of another zoom level stand in for the tiles that are still loading (no empty map while zooming)
            std::vector<std::tuple<int,int,int>> missing;
            for(const auto & t : m_Needed)
            {
                auto it = m_Tiles.find(TileKey(std::get<0>(t), std::get<1>(t), std::get<2>(t)));
                if(it == m_Tiles.end() || (!Drawable(it->second) && it->second->state != 4)) missing.push_back(t);
            }
            if(!missing.empty())
            {
                for(auto & kv : m_Tiles)
                {
                    const auto & e = kv.second;
                    if(!Drawable(e)) continue;
                    bool covers = false;
                    for(const auto & t : missing)
                    {
                        int mz = std::get<0>(t), mx = std::get<1>(t), my = std::get<2>(t);
                        if(e->z == mz) continue;
                        //(the stand-in overlaps the missing tile)
                        if(e->z < mz)
                        {
                            int sh = mz - e->z;
                            covers = (mx >> sh) == e->x && (my >> sh) == e->y;
                        }else
                        {
                            int sh = e->z - mz;
                            covers = sh <= 2 && (e->x >> sh) == mx && (e->y >> sh) == my;
                        }
                        if(covers) break;
                    }
                    if(covers)
                    {
                        e->last_used = m_Frame;
                        draw_tiles.push_back(e);
                    }
                }
                //(coarse ones below)
                std::stable_sort(draw_tiles.begin(), draw_tiles.end(), [](const std::shared_ptr<TileEntry> & a, const std::shared_ptr<TileEntry> & b){ return a->z < b->z; });
            }
            for(const auto & t : m_Needed)
            {
                auto it = m_Tiles.find(TileKey(std::get<0>(t), std::get<1>(t), std::get<2>(t)));
                if(it != m_Tiles.end() && Drawable(it->second))
                {
                    draw_tiles.push_back(it->second);
                }
            }
        }
        if(draw_tiles.empty()) return;

        glad_glBindFramebuffer(GL_FRAMEBUFFER, RenderTargetMain2D->GetFrameBuffer());
        glad_glViewport(0, 0, RenderTargetMain2D->GetWidth(), RenderTargetMain2D->GetHeight());
        glad_glEnable(GL_BLEND);
        glad_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glad_glUseProgram(m_Prog2D);
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog2D, "ext"),
                         (float)bbload.GetMinX(), (float)bbload.GetMinY(),
                         (float)bbload.GetMaxX(), (float)bbload.GetMaxY());
        float op = std::clamp(1.0f - (float)m_Style.m_transparency, 0.0f, 1.0f);
        GLint loc_col = glad_glGetUniformLocation(m_Prog2D, "uColor");

        GLint loc_hw = glad_glGetUniformLocation(m_Prog2D, "hw");
        //the fills of all tiles, then the lines on top (as quads: the width of the style in pixels)
        glad_glUniform4f(loc_col, 1.0f, 1.0f, 1.0f, op);
        glad_glUniform1f(loc_hw, 0.0f);
        for(const auto & e : draw_tiles)
        {
            if(e->vao_fill && e->count_fill > 0)
            {
                glad_glBindVertexArray(e->vao_fill);
                glad_glDrawArrays(GL_TRIANGLES, 0, e->count_fill);
            }
        }
        double upp = std::fabs(bbload.GetMaxX() - bbload.GetMinX()) / std::max(1, RenderTargetMain2D->GetWidth());
        float lw = std::clamp((float)m_Style.m_LineStyle.m_Size, 0.5f, 40.0f);
        glad_glUniform1f(loc_hw, (float)(0.5 * lw * upp));
        for(const auto & e : draw_tiles)
        {
            if(e->vao_line && e->count_line > 0)
            {
                glad_glBindVertexArray(e->vao_line);
                glad_glDrawArrays(GL_TRIANGLES, 0, e->count_line);
            }
        }
        //the points on top, as round dots
        bool any_points = false;
        for(const auto & e : draw_tiles) any_points = any_points || (e->vao_point && e->count_point > 0);
        if(any_points)
        {
            glad_glEnable(GL_PROGRAM_POINT_SIZE);
            glad_glUseProgram(m_ProgPoint);
            glad_glUniform4f(glad_glGetUniformLocation(m_ProgPoint, "ext"),
                             (float)bbload.GetMinX(), (float)bbload.GetMinY(),
                             (float)bbload.GetMaxX(), (float)bbload.GetMaxY());
            glad_glUniform4f(glad_glGetUniformLocation(m_ProgPoint, "uColor"), 1.0f, 1.0f, 1.0f, std::max(op, 0.9f));
            glad_glUniform1f(glad_glGetUniformLocation(m_ProgPoint, "psize"), std::max(4.0f, m_PointSize));
            for(const auto & e : draw_tiles)
            {
                if(e->vao_point && e->count_point > 0)
                {
                    glad_glBindVertexArray(e->vao_point);
                    glad_glDrawArrays(GL_POINTS, 0, e->count_point);
                }
            }
            glad_glDisable(GL_PROGRAM_POINT_SIZE);
        }
        glad_glBindVertexArray(0);
        glad_glUseProgram(0);
    }

    // the terrain the extruded shapes stand on (texture 0: none)
    struct Terrain3D
    {
        unsigned int tex = 0;
        float ext[4] = {0,0,1,1};      // minx, miny, maxx, maxy (web mercator)
        float exaggeration = 1.0f;
        float center_height = 0.0f;
    };

    void Draw3DExtrusions(const float * mvp, double cx, double cy, double kscale, bool curved, double view_width, const Terrain3D & terrain)
    {
        if(curved || view_width > 2.0e5 || !IsActive()) return;
        EnsureShaders();
        std::vector<std::shared_ptr<TileEntry>> draw_tiles;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(const auto & t : m_Needed)
            {
                auto it = m_Tiles.find(TileKey(std::get<0>(t), std::get<1>(t), std::get<2>(t)));
                if(it != m_Tiles.end() && Drawable(it->second) && it->second->vao_3d && it->second->count_3d > 0)
                {
                    draw_tiles.push_back(it->second);
                }
            }
        }
        if(draw_tiles.empty()) return;

        glad_glUseProgram(m_Prog3D);
        glad_glUniformMatrix4fv(glad_glGetUniformLocation(m_Prog3D, "mvp"), 1, GL_FALSE, mvp);
        glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D, "center_m"), (float)cx, (float)cy);
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D, "kscale"), (float)kscale);
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D, "uAlpha"), std::clamp(1.0f - (float)m_Style.m_transparency, 0.0f, 1.0f));
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D, "hon"), terrain.tex != 0? 1.0f : 0.0f);
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D, "hexag"), terrain.exaggeration);
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D, "hc"), terrain.center_height);
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D, "hext"), terrain.ext[0], terrain.ext[1], terrain.ext[2], terrain.ext[3]);
        glad_glUniform1i(glad_glGetUniformLocation(m_Prog3D, "htex"), 1);
        glad_glActiveTexture(GL_TEXTURE1);
        glad_glBindTexture(GL_TEXTURE_2D, terrain.tex);
        glad_glActiveTexture(GL_TEXTURE0);
        for(const auto & e : draw_tiles)
        {
            glad_glBindVertexArray(e->vao_3d);
            glad_glDrawArrays(GL_TRIANGLES, 0, e->count_3d);
        }
        glad_glBindVertexArray(0);
        glad_glUseProgram(0);
    }

    void OnDraw3D(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { (void)s; (void)crsmanager; (void)rm; }
    void OnDrawGeoElevation(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { (void)s; (void)crsmanager; (void)rm; }
    void OnDraw3DTransparantLayer(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { (void)s; (void)crsmanager; (void)rm; }
    void OnDestroy(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override
    {
        (void)s; (void)crsmanager; (void)rm;
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(auto & kv : m_Tiles) ReleaseTileGL(kv.second);
        m_Tiles.clear();
    }
    void OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { UILayer::OnPrepare(crsmanager, rm); }
    void OnDrawLegend(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { (void)s; (void)crsmanager; (void)rm; }
    void OnCRSChanged(GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm) override { (void)s; (void)crsmanager; (void)rm; }
};

#endif // FF_HAS_VISUAL
#endif // MAPPMTILESLAYER_H

