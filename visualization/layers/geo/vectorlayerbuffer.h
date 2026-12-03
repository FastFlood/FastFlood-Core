#ifndef VECTORLAYERBUFFER_H
#define VECTORLAYERBUFFER_H

/*
 * The drawing of shapes in memory on the map (fhvectordraw.h): the meshes are made from the shapes once and made again
 * when the shapes change (a version given by the caller), when the map gets another coordinate system, or when the
 * colors from an attribute change (attribute, range or gradient).
 * Used for the vector layers in memory, and for the parts of a large layer that are drawn from memory (the working set
 * while editing, the features changed since its display cache was made).
 */

#include "defines.h"
#if FF_HAS_VISUAL

#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <vector>
#include "../maplayerstyle.h"
#include "shape/shapefile.h"
#include "shape/vectorgeometrylist.h"
#include "../../../util/textnumber.h"
#include "fhvectordraw.h"

class VectorShapesDraw
{
    std::unique_ptr<FHVectorDraw> m_Draw;
    uint64_t m_Version = 0;
    std::string m_Crs;
    std::string m_ColorKey;
    bool m_Empty = true;

public:
    // the range of an attribute when the style has none (empty: the range of the values of these shapes)
    using RangeOf = std::function<bool(const std::string &, double &, double &)>;

    void Invalidate() { m_Draw.reset(); }

    // the key of the colors of a style (attribute, range, gradient)
    static std::string ColorKey(const MapLayerStyle & st, double vmin, double vmax)
    {
        const std::string & attr = st.m_FillStyle.m_AttributeName;
        if(attr.empty()) return "";
        std::string key = attr + "|" + std::to_string(vmin) + "|" + std::to_string(vmax);
        for(size_t k = 0; k < st.m_FillStyle.m_ColorGradient1.m_Gradient_Stops.size(); k++)
        {
            const ColorF & c = st.m_FillStyle.m_ColorGradient1.m_Gradient_Colors[k];
            key += "|" + std::to_string(st.m_FillStyle.m_ColorGradient1.m_Gradient_Stops[k]) + "," + std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b) + "," + std::to_string(c.a);
        }
        return key;
    }

    // the values of an attribute for every feature of the first layer (NaN where it is not a number), and their range
    static bool AttributeValues(ShapeFile * sf, const std::string & attr, std::vector<float> & values, double & mn, double & mx)
    {
        values.clear();
        mn = 1e300;
        mx = -1e300;
        if(attr.empty() || sf == nullptr || sf->GetLayerCount() == 0) return false;
        ShapeLayer * sl = sf->GetLayer(0);
        int ai = sl->GetAttributeListIndex(attr);
        if(ai < 0) return false;
        values.reserve((size_t)(sl->GetFeatureCount()));
        for(int k = 0; k < sl->GetFeatureCount(); k++)
        {
            float f = std::numeric_limits<float>::quiet_NaN();
            TryParseNumber(sl->GetAttributeValue(ai,k),f);
            values.push_back(f);
            if(std::isfinite(f))
            {
                mn = std::min(mn,(double)(f));
                mx = std::max(mx,(double)(f));
            }
        }
        return true;
    }

    // draws the shapes (in the coordinate system from) into the target, view: the extent of the map (in map)
    void Draw(ShapeFile * sf, const GeoProjection & from, uint64_t version, std::shared_ptr<GLMSAARenderTarget> target, const BoundingBox & view,
              MapLayerStyle & st, GeoProjection map, const RangeOf & range = nullptr)
    {
        if(sf == nullptr || !target) return;
        //(the colors from an attribute: the range of the style, else the one given, else that of the values)
        const std::string & attr = st.m_FillStyle.m_AttributeName;
        double vmin = st.m_FillStyle.m_Range.GetMin(), vmax = st.m_FillStyle.m_Range.GetMax();
        bool has_range = vmax > vmin;
        if(!attr.empty() && !has_range && range)
        {
            double a, b;
            if(range(attr,a,b)) { vmin = a; vmax = b > a? b : a + 1.0; has_range = true; }
        }
        std::string crs = map.GetWKT();
        std::string key = ColorKey(st,vmin,vmax);
        if(!m_Draw || version != m_Version || crs != m_Crs || key != m_ColorKey)
        {
            std::vector<float> values;
            double mn, mx;
            if(AttributeValues(sf,attr,values,mn,mx) && !has_range && mx >= mn)
            {
                vmin = mn;
                vmax = mx > mn? mx : mn + 1.0;
            }
            std::shared_ptr<GLGeometryList> gl = sf->GetLayerCount() > 0? std::shared_ptr<GLGeometryList>(sf->GetLayer(0)->GetGLGeometryList()) : std::make_shared<GLGeometryList>();
            //(no transformation between equal coordinate systems: it can swap or garble axes)
            GeoProjection f = from;
            if(!f.IsEqualTo(map) && !f.IsGeneric() && !map.IsGeneric())
            {
                std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(f,map);
                if(tr && !tr->IsGeneric()) gl->Transform(tr.get());
            }
            m_Draw = std::make_unique<FHVectorDraw>();
            m_Draw->Build(*gl,values.empty()? nullptr : &values,&st.m_FillStyle.m_ColorGradient1,vmin,vmax);
            m_Empty = sf->GetFeatureCount() == 0;
            m_Version = version;
            m_Crs = crs;
            m_ColorKey = key;
        }
        if(!m_Empty) m_Draw->Draw(target,view,st);
    }
};

#endif
#endif // VECTORLAYERBUFFER_H
