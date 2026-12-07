#ifndef FHIMAGELAYER_H
#define FHIMAGELAYER_H

/*
 * A layer with a color image on a geographic extent: a composite of three (or four) bands of a raster (red, green,
 * blue and optionally alpha), each band stretched between its 2nd and 98th percentile (or a given range).
 */

#include "../../../common/defines.h"

#if FF_HAS_VISUAL

#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "mapgeolayer.h"
#include "rasterlayerdrawutils.h"
#include "../../../geospatial/map/map.h"
#include "../../../util/Image.h"

class FHImageLayer : public MapGeoLayer
{
    std::shared_ptr<Image> m_Image;
    std::shared_ptr<GLTexture> m_Texture;
    BoundingBox m_Extent;
    int m_Cols = 0, m_Rows = 0;
    double m_Lo = std::nan(""), m_Hi = std::nan("");   // the range of all bands (not a number: stretched)
    std::vector<const GeoMapf *> m_Sources;               // the bands it was made of (the data of the catalog)

public:
    // how the values become colors: the stretch of the bands, then gamma, contrast, brightness and saturation (the alpha
    // band is not changed)
    struct Adjust
    {
        int stretch = 0;             // 0 as opened (the range of the file, or 2 to 98 %), 1 2 to 98 %, 2 minimum to maximum, 3 0 to 255
        float brightness = 0.0f;     // -1 to 1
        float contrast = 1.0f;       // 0 to 3
        float gamma = 1.0f;          // 0.2 to 5
        float saturation = 1.0f;     // 0 (grey) to 2
        bool operator==(const Adjust & o) const { return stretch == o.stretch && brightness == o.brightness && contrast == o.contrast && gamma == o.gamma && saturation == o.saturation; }
        bool operator!=(const Adjust & o) const { return !(*this == o); }
    };
    Adjust m_Adjust;
    // the range the file gave (0 and 255 for images of bytes; not a number: none)
    bool HasFixedRange() const { return std::isfinite(m_Lo) && std::isfinite(m_Hi) && m_Hi > m_Lo; }

private:
    // the range of a band from its minimum to its maximum
    static void MinMax(const GeoMapf * m, double & lo, double & hi)
    {
        lo = 1e300; hi = -1e300;
        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {
                float x = m->data[r][c];
                if(!pcr::isMV(x) && std::isfinite(x)) { lo = std::min(lo,(double)(x)); hi = std::max(hi,(double)(x)); }
            }
        }
        if(!(hi >= lo)) { lo = 0.0; hi = 1.0; }
        if(!(hi > lo)) hi = lo + 1.0;
    }

    // the range of a band between two percentiles (no data left out)
    static void Stretch(const GeoMapf * m, double & lo, double & hi)
    {
        std::vector<float> v;
        int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols()/250000.0)));
        for(int r = 0; r < m->nrRows(); r += step)
        {
            for(int c = 0; c < m->nrCols(); c += step)
            {
                float x = m->data[r][c];
                if(!pcr::isMV(x) && std::isfinite(x))
                {
                    v.push_back(x);
                }
            }
        }
        if(v.empty())
        {
            lo = 0.0;
            hi = 1.0;
            return;
        }
        std::sort(v.begin(),v.end());
        lo = v[(size_t)(0.02 * (v.size() - 1))];
        hi = v[(size_t)(0.98 * (v.size() - 1))];
        if(!(hi > lo))
        {
            hi = lo + 1.0;
        }
    }

public:
    // bands: red, green, blue (and alpha); all the same size. lo and hi: the range of all bands (0 and 255 for images of
    // bytes, the real colors); not a number: each band stretched between its 2nd and 98th percentile
    inline FHImageLayer(const std::vector<GeoMapf *> & bands, double fixed_lo = std::nan(""), double fixed_hi = std::nan("")) : MapGeoLayer(GeoProjection::FromString(bands[0]->projectionstring()),
        BoundingBox(bands[0]->west(),bands[0]->west() + bands[0]->nrCols() * bands[0]->cellSizeX(),bands[0]->north(),bands[0]->north() + bands[0]->nrRows() * bands[0]->cellSizeY()))
    {
        GeoMapf * m0 = bands[0];
        m_Cols = m0->nrCols();
        m_Rows = m0->nrRows();
        m_Extent = BoundingBox(m0->west(),m0->west() + m_Cols * m0->cellSizeX(),m0->north(),m0->north() + m_Rows * m0->cellSizeY());
        m_Lo = fixed_lo;
        m_Hi = fixed_hi;
        m_Sources.assign(bands.begin(),bands.end());
        Bake(bands);
        m_IsGeo = true;
        //(drawn in its own colors: the style has no colors or range of values, only the opacity)
        m_Style.m_IsRGB = true;
    }

    // the bands it was made of, in their order (red, green, blue, alpha): its data, also after the layer was renamed
    const std::vector<const GeoMapf *> & Sources() const { return m_Sources; }

    // the pixels of the bands (again, after the bands were edited): the texture is made again when it is drawn
    void Bake(const std::vector<GeoMapf *> & bands)
    {
        double fixed_lo = m_Lo, fixed_hi = m_Hi;
        std::vector<double> lo(4,0.0), hi(4,1.0);
        const Adjust a = m_Adjust;
        for(size_t b = 0; b < bands.size() && b < 4; b++)
        {
            //(the alpha band: as it was opened)
            bool alpha = b == 3;
            int mode = alpha? 0 : a.stretch;
            if(mode == 3)
            {
                lo[b] = 0.0;
                hi[b] = 255.0;
            }else if(mode == 2)
            {
                MinMax(bands[b],lo[b],hi[b]);
            }else if(mode == 0 && HasFixedRange())
            {
                lo[b] = fixed_lo;
                hi[b] = fixed_hi;
            }else
            {
                Stretch(bands[b],lo[b],hi[b]);
            }
        }
        bool adjust = a.brightness != 0.0f || a.contrast != 1.0f || a.gamma != 1.0f;
        bool saturate = a.saturation != 1.0f && bands.size() >= 3;
        float inv_gamma = 1.0f / std::max(0.05f,a.gamma);
        unsigned char * data = (unsigned char *)(std::malloc((size_t)(m_Cols) * m_Rows * 4));
        for(int r = 0; r < m_Rows; r++)
        {
            for(int c = 0; c < m_Cols; c++)
            {
                unsigned char * px = data + ((size_t)(r) * m_Cols + c) * 4;
                bool mv = false;
                for(int b = 0; b < 4; b++)
                {
                    if(b < (int)(bands.size()))
                    {
                        float x = bands[b]->data[r][c];
                        if(pcr::isMV(x) || !std::isfinite(x))
                        {
                            mv = true;
                            px[b] = 0;
                            continue;
                        }
                        double t = std::max(0.0,std::min(1.0,(x - lo[b])/(hi[b] - lo[b])));
                        if(adjust && b < 3)
                        {
                            t = std::pow(t,(double)(inv_gamma));
                            t = (t - 0.5) * a.contrast + 0.5 + a.brightness;
                            t = std::max(0.0,std::min(1.0,t));
                        }
                        px[b] = (unsigned char)(t * 255.0 + 0.5);
                    }else
                    {
                        px[b] = 255;
                    }
                }
                if(mv)
                {
                    px[3] = 0;
                }else if(saturate)
                {
                    float lum = 0.299f * px[0] + 0.587f * px[1] + 0.114f * px[2];
                    for(int k = 0; k < 3; k++) px[k] = (unsigned char)(std::max(0.0f,std::min(255.0f,lum + (px[k] - lum) * a.saturation)) + 0.5f);
                }
            }
        }
        m_Image = std::make_shared<Image>(data,4,(unsigned int)(m_Cols),(unsigned int)(m_Rows));
    }
    void Update(const std::vector<GeoMapf *> & bands)
    {
        if(bands.empty() || bands[0]->nrRows() != m_Rows || bands[0]->nrCols() != m_Cols)
        {
            return;
        }
        Bake(bands);
        m_Texture.reset();
    }

    inline virtual std::string GetTypeName() override { return "imagelayer"; }

    virtual void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm) override
    {
        if(!m_Texture && m_Image)
        {
            m_Texture = rm->GetTextureRGBA8FromImage(m_Image);
        }
        if(!m_Texture)
        {
            return;
        }
        BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
        std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
        if(tf && !tf->IsGeneric() && tf->IsCreated())
        {
            bbload = tf->GetBoundingBoxTarget();
        }
        MapLayerStyle style = m_Style;
        style.m_IsRGB = true;
        double dx = m_Extent.GetSizeX()/std::max(1,m_Cols), dy = m_Extent.GetSizeY()/std::max(1,m_Rows);
        DrawRasterBufferToScreen(RenderTargetMain2D,m_Texture,m_Extent,bbload,style,rm,Interval(0.0,1.0),m_Extent,tf,false,
                                 m_Cols,m_Rows,dx,dy,s.map_scr_pixwidth,s.map_scr_pixheight,
                                 BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly));
    }
};

#endif // FF_HAS_VISUAL
#endif // FHIMAGELAYER_H
