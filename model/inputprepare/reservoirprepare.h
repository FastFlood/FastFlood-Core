#ifndef FF_RESERVOIRPREPARE_H
#define FF_RESERVOIRPREPARE_H

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../util/textnumber.h"

/*
 * Reservoirs from dam locations (global dam data), for the reservoir input of the flood models: a point on the river,
 * a storage capacity (m3) and an inflow capacity (m3/s).
 *
 * The dam data is used with these attributes (the first one found):
 * - storage: "capacity" (m3), or "CAP_MCM", "CAP_MAX", "CAP_REP" (million m3)
 * - when there is no storage: reservoir area "AREA_SKM", "AREA_MAX", "AREA_REP" (km2) and dam height "DAM_HGT_M",
 *   "DAM_HEIGHT", "height" (m), storage = area * height / 3 (a wedge shaped lake)
 * Dams without a storage estimate are skipped. Only part of the storage is available for a flood, most reservoirs are
 * partly filled: flood_fraction (FF_DAM_FLOOD_STORAGE_FRACTION by default). The inflow capacity is 0: all inflow is stored
 * until the flood storage is full, after that everything passes.
 */

//part of the reservoir storage that is available to store a flood
static const double FF_DAM_FLOOD_STORAGE_FRACTION = 0.1;
//search radius (m) for the river cell of a dam
static const double FF_DAM_SNAP_DISTANCE = 300.0;
//smallest drainage area (km2) for a dam on a river
static const double FF_DAM_MIN_DRAINAGE_AREA = 1.0;

//reservoir input lists, as in the model input
struct FFReservoirList
{
    std::vector<float> reservoir_qmax;
    std::vector<float> reservoir_points;      //column, row for each point
    std::vector<float> reservoir_slengths;    //number of points of each reservoir
    std::vector<float> reservoir_ptype;
    std::vector<float> reservoir_incap;       //m3/s
    std::vector<float> reservoir_capacity;    //m3
};

//numeric value of the first attribute of names that the layer has (false if none, or not a number)
inline bool FFGetNumericAttribute(ShapeLayer * lay, Feature * f, const std::vector<std::string> &names, double &value, std::string &name_found)
{
    for(size_t i = 0; i < names.size(); i++)
    {
        int idx = lay->GetAttributeIndex(names[i]);
        if(idx < 0)
        {
            continue;
        }
        std::string s = lay->GetAttributeValue(idx,f);
        double v = 0.0;
        if(TryParseNumber(s,v) && std::isfinite(v))
        {
            value = v;
            name_found = names[i];
            return true;
        }
    }
    return false;
}

//storage of a dam (m3), from capacity, or from reservoir area and dam height; 0 when not known
inline double FFDamStorage(ShapeLayer * lay, Feature * f)
{
    double v = 0.0;
    std::string n;
    if(FFGetNumericAttribute(lay,f,{"capacity"},v,n) && v > 0.0)
    {
        return v;
    }
    if(FFGetNumericAttribute(lay,f,{"CAP_MCM","cap_mcm","CAP_MAX","cap_max","CAP_REP","cap_rep"},v,n) && v > 0.0)
    {
        return v * 1.0e6;
    }
    double area = 0.0;
    double height = 0.0;
    if(FFGetNumericAttribute(lay,f,{"AREA_SKM","area_skm","AREA_MAX","area_max","AREA_REP","area_rep"},area,n) && area > 0.0
            && FFGetNumericAttribute(lay,f,{"DAM_HGT_M","dam_hgt_m","DAM_HEIGHT","dam_height","height"},height,n) && height > 0.0)
    {
        return area * 1.0e6 * height / 3.0;
    }
    return 0.0;
}

/*
 * @brief
 * Reservoirs for the dams in dams: each dam is placed on the cell with the largest drainage area within FF_DAM_SNAP_DISTANCE
 * (drainage in cells, as the accumulated flow of a map of ones), if that drainage area is at least FF_DAM_MIN_DRAINAGE_AREA.
 * ref gives the grid and projection, dx the cell size in meters. Dams without projection are taken as pseudo-mercator
 * (as the vector tiles).
 */
inline FFReservoirList FFReservoirsFromDams(ShapeFile * dams, GeoMapf * ref, GeoMapf * drainage, double dx, double flood_fraction = FF_DAM_FLOOD_STORAGE_FRACTION)
{
    FFReservoirList res;
    if(dams == nullptr || ref == nullptr || drainage == nullptr)
    {
        return res;
    }
    GeoProjection pdams = dams->GetProjection();
    if(pdams.IsGeneric())
    {
        pdams = GeoProjection::GetFromEPSG(3857);
    }
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(pdams,GeoProjection::FromString(ref->projectionstring()));

    int window = std::max(2,(int)std::ceil(FF_DAM_SNAP_DISTANCE/std::max(1e-6,std::fabs(dx))));
    double cellarea_km2 = dx * dx / 1.0e6;
    int n_found = 0;
    int n_nostorage = 0;
    int n_noriver = 0;

    for(size_t l = 0; l < dams->GetLayerCount(); l++)
    {
        ShapeLayer * lay = dams->GetLayer(l);
        for(size_t i = 0; i < lay->GetFeatureCount(); i++)
        {
            Feature * f = lay->GetFeature(i);
            if(f->GetShapeCount() == 0)
            {
                continue;
            }
            double storage = FFDamStorage(lay,f);
            if(!(storage > 0.0))
            {
                n_nostorage++;
                continue;
            }
            LSMVector2 p = f->GetShape(0)->GetCentroid();
            if(tr)
            {
                p = tr->Transform(p);
            }
            int r0 = std::floor((p.y - ref->north())/ref->cellSizeY());
            int c0 = std::floor((p.x - ref->west())/ref->cellSizeX());
            if(r0 < 0 || c0 < 0 || r0 >= ref->nrRows() || c0 >= ref->nrCols())
            {
                continue;
            }

            //the river cell near the dam
            int r_best = -1;
            int c_best = -1;
            float da_best = 0.0;
            for(int r = std::max(0,r0 - window); r < std::min(drainage->nrRows(),r0 + window + 1); r++)
            {
                for(int c = std::max(0,c0 - window); c < std::min(drainage->nrCols(),c0 + window + 1); c++)
                {
                    float da = drainage->data[r][c];
                    if(!pcr::isMV(da) && da > da_best)
                    {
                        da_best = da;
                        r_best = r;
                        c_best = c;
                    }
                }
            }
            if(r_best < 0 || da_best * cellarea_km2 < FF_DAM_MIN_DRAINAGE_AREA)
            {
                n_noriver++;
                continue;
            }

            res.reservoir_qmax.push_back(0);
            res.reservoir_points.push_back(c_best);
            res.reservoir_points.push_back(r_best);
            res.reservoir_slengths.push_back(1);
            res.reservoir_ptype.push_back(0);
            res.reservoir_incap.push_back(0);
            res.reservoir_capacity.push_back(storage * flood_fraction);
            n_found++;
            FF::coutI << "Add reservoir for dam at r " << r_best << " c " << c_best << ", storage " << storage << " m3, flood storage " << storage * flood_fraction << " m3, drainage area " << da_best * cellarea_km2 << " km2" << std::endl;
        }
    }
    FF::coutI << "Reservoirs from dam data: " << n_found << " added, " << n_nostorage << " without storage data, " << n_noriver << " not on a river in the domain" << std::endl;
    return res;
}

//append the reservoirs of b to a
inline void FFAppendReservoirs(FFReservoirList &a, const FFReservoirList &b)
{
    a.reservoir_qmax.insert(a.reservoir_qmax.end(),b.reservoir_qmax.begin(),b.reservoir_qmax.end());
    a.reservoir_points.insert(a.reservoir_points.end(),b.reservoir_points.begin(),b.reservoir_points.end());
    a.reservoir_slengths.insert(a.reservoir_slengths.end(),b.reservoir_slengths.begin(),b.reservoir_slengths.end());
    a.reservoir_ptype.insert(a.reservoir_ptype.end(),b.reservoir_ptype.begin(),b.reservoir_ptype.end());
    a.reservoir_incap.insert(a.reservoir_incap.end(),b.reservoir_incap.begin(),b.reservoir_incap.end());
    a.reservoir_capacity.insert(a.reservoir_capacity.end(),b.reservoir_capacity.begin(),b.reservoir_capacity.end());
}

#endif // FF_RESERVOIRPREPARE_H
