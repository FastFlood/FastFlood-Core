#ifndef FULLFLOOD_STRUCTURES_H
#define FULLFLOOD_STRUCTURES_H

#include <vector>
#include <algorithm>
#include <cmath>

/*
 * Culverts and reservoirs in the dynamic model
 *
 * The steady model routes water along a flow network, so all water from upstream passes the single inlet cell of a
 * culvert or reservoir. In the 2D model that does not hold: water ponds next to the inlet, and an inlet that is not
 * exactly the lowest cell misses most of the flow. Therefore the exchange works on zones, as in models with a flat water
 * level per (subgrid) cell such as 3Di:
 * - culverts: the inlet zone (the cells around the inlet, moved to the lowest cell near the given inlet when the culvert
 *   is set, see SetCulverts) has the water level of its highest wet cell, the pond against the embankment. The discharge
 *   follows from the level difference with the outlet zone, Q = q_max * f * sqrt(dh / FF_CULVERT_DESIGN_HEAD), at most
 *   q_max * f (q_max the capacity and f the efficiency fraction, as in the steady model). The water is taken from the
 *   inlet zone in proportion to the water in each cell, and spread over the outlet zone.
 * - reservoirs: as in the steady model, the flow through a reservoir passes up to its pass capacity, the excess is
 *   stored until the reservoir is full. Here: of the water in the reservoir zone, at most the pass capacity times the
 *   timestep stays (and flows on), the rest is stored, as long as the reservoir is not full.
 * - storm water drainage: every finest cell with a drainage capacity (mm/h, the same rate as the steady model uses for the
 *   urban storm water drainage) drains the water on it, up to that rate. Unlike in the steady model, where the drainage
 *   only takes the rain that falls on the cell (as extra infiltration), the inlets here also take the water that flows
 *   in from upstream, as street inlets do. The drained water leaves the model (sewer outflow, counted in the mass
 *   balance as outflow).
 * The exchange works on the leaf cells of the nested grid that contain the zone cells (a coarse leaf counts as a whole,
 * one water level), once per outer timestep, after the channel exchange. Changes to cells of cached supercells are taken
 * into the supercell state afterwards (FlowGridCacheFold). Mass is conserved: the transfer is limited to half the water
 * in the inlet zone, and to half the volume that would equalize both levels, so the levels can not cross.
 */

//head difference at which a culvert carries its full capacity (m)
static const float FF_CULVERT_DESIGN_HEAD = 0.5f;
//radius of the inlet and outlet zones of a culvert (finest cells)
static const int FF_CULVERT_ZONE_IN = 2;
static const int FF_CULVERT_ZONE_OUT = 1;

//a leaf cell of the nested grid
struct FFLeafRef
{
    int l = 0;
    int r = 0;
    int c = 0;
    bool operator<(const FFLeafRef &o) const
    {
        return l != o.l? l < o.l : (r != o.r? r < o.r : c < o.c);
    }
    bool operator==(const FFLeafRef &o) const
    {
        return l == o.l && r == o.r && c == o.c;
    }
};

//leaf cell that holds finest cell (rp,cp), false outside the grid or for missing values
inline bool GetLeafOfPixel(std::vector<std::vector<GeoMapf *>> &flowstates, int rp, int cp, FFLeafRef &lf)
{
    int nl = (int)(flowstates.size());
    GeoMapf * DEM = flowstates[nl-1][0];
    if(rp < 0 || cp < 0 || rp > DEM->Rows()-1 || cp > DEM->Cols()-1 || pcr::isMV(DEM->data[rp][cp]))
    {
        return false;
    }
    int size = 1;
    for(int i = 0; i < nl-1; i++)
    {
        size *= 3;
    }
    int l = 0;
    while(true)
    {
        int r = rp/size;
        int c = cp/size;
        if(r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
        {
            return false;
        }
        if(flowstates[l][2]->data[r][c] > 0.5f && l < nl-1)
        {
            l++;
            size /= 3;
            continue;
        }
        if(pcr::isMV(flowstates[l][0]->data[r][c]))
        {
            return false;
        }
        lf.l = l;
        lf.r = r;
        lf.c = c;
        return true;
    }
}

//area of a leaf cell (m2), dx the size of the finest cells
inline double GetLeafArea(std::vector<std::vector<GeoMapf *>> &flowstates, const FFLeafRef &lf, double dx)
{
    int nl = (int)(flowstates.size());
    double size = 1.0;
    for(int i = lf.l; i < nl-1; i++)
    {
        size *= 3.0;
    }
    return size * size * dx * dx;
}

//the distinct leaf cells that hold the finest cells within radius rad of (r0,c0)
inline void GetZoneLeaves(std::vector<std::vector<GeoMapf *>> &flowstates, int r0, int c0, int rad, std::vector<FFLeafRef> &leaves)
{
    leaves.clear();
    for(int dr = -rad; dr <= rad; dr++)
    {
        for(int dc = -rad; dc <= rad; dc++)
        {
            if(dr*dr + dc*dc > rad*rad)
            {
                continue;
            }
            FFLeafRef lf;
            if(GetLeafOfPixel(flowstates,r0 + dr,c0 + dc,lf))
            {
                leaves.push_back(lf);
            }
        }
    }
    std::sort(leaves.begin(),leaves.end());
    leaves.erase(std::unique(leaves.begin(),leaves.end()),leaves.end());
}

//the distinct leaf cells that hold a list of finest cells (row * cols + col)
inline void GetPixelListLeaves(std::vector<std::vector<GeoMapf *>> &flowstates, const std::vector<int> &pixels, std::vector<FFLeafRef> &leaves)
{
    leaves.clear();
    int nl = (int)(flowstates.size());
    int cols = flowstates[nl-1][0]->Cols();
    for(int p : pixels)
    {
        FFLeafRef lf;
        if(GetLeafOfPixel(flowstates,p / cols,p % cols,lf))
        {
            leaves.push_back(lf);
        }
    }
    std::sort(leaves.begin(),leaves.end());
    leaves.erase(std::unique(leaves.begin(),leaves.end()),leaves.end());
}

/*
 * @brief
 * Exchange of the culverts and reservoirs over outer timestep _dt (s), see above.
 * dx is the size of the finest cells (m). The leaf cells must hold the current state (cached supercells rebuilt).
 */
inline void FlowStructures(double _dt, double dx, std::vector<std::vector<GeoMapf *>> &flowstates, FF_FULLFLOODT &FULLFLOOD)
{
    if(!(_dt > 0.0))
    {
        return;
    }
    std::vector<FFLeafRef> zone_in;
    std::vector<FFLeafRef> zone_out;

    if(FULLFLOOD.do_culverts)
    {
        for(size_t i = 0; i < FULLFLOOD.CULVERT_Q.size(); i++)
        {
            GetZoneLeaves(flowstates,FULLFLOOD.CULVERT_RSI[i],FULLFLOOD.CULVERT_CSI[i],FF_CULVERT_ZONE_IN,zone_in);
            GetZoneLeaves(flowstates,FULLFLOOD.CULVERT_RT[i],FULLFLOOD.CULVERT_CT[i],FF_CULVERT_ZONE_OUT,zone_out);
            if(zone_in.empty() || zone_out.empty())
            {
                continue;
            }

            //inlet: the highest water level of the wet cells, and the water they hold
            double eta_in = -1e30;
            double v_in = 0.0;
            double a_in = 0.0;
            for(const FFLeafRef &lf : zone_in)
            {
                float h = flowstates[lf.l][4]->data[lf.r][lf.c];
                if(h > 0.001f)
                {
                    double a = GetLeafArea(flowstates,lf,dx);
                    eta_in = std::max(eta_in,(double)(flowstates[lf.l][0]->data[lf.r][lf.c] + h));
                    v_in += a * h;
                    a_in += a;
                }
            }
            if(!(v_in > 0.0))
            {
                continue;
            }

            //outlet: the highest water level of the wet cells, or the lowest bed when it is dry
            double eta_out = -1e30;
            double z_out_min = 1e30;
            double a_out = 0.0;
            for(const FFLeafRef &lf : zone_out)
            {
                float z = flowstates[lf.l][0]->data[lf.r][lf.c];
                float h = flowstates[lf.l][4]->data[lf.r][lf.c];
                a_out += GetLeafArea(flowstates,lf,dx);
                z_out_min = std::min(z_out_min,(double)(z));
                if(h > 0.001f)
                {
                    eta_out = std::max(eta_out,(double)(z + h));
                }
            }
            if(eta_out < -1e29)
            {
                eta_out = z_out_min;
            }
            double dh = eta_in - eta_out;
            if(!(dh > 0.0) || !(a_out > 0.0))
            {
                continue;
            }

            //discharge from the head difference, at most the capacity
            double q_cap = FULLFLOOD.CULVERT_Q[i] * FULLFLOOD.CULVERT_FRAC[i];
            double q_head = q_cap * std::sqrt(dh/FF_CULVERT_DESIGN_HEAD);
            double v_eq = dh * a_in * a_out/(a_in + a_out);
            double v_lim = std::min(0.5 * v_in,0.5 * v_eq);
            double v = std::min(std::min(q_head,q_cap) * _dt,v_lim);
            if(!(v > 0.0) || !std::isfinite(v))
            {
                continue;
            }

            //take from the inlet zone in proportion to the water in each cell, spread over the outlet zone
            double frac = v/v_in;
            for(const FFLeafRef &lf : zone_in)
            {
                float &h = flowstates[lf.l][4]->data[lf.r][lf.c];
                if(h > 0.001f)
                {
                    h = (float)(h * (1.0 - frac));
                }
            }
            double dh_out = v/a_out;
            for(const FFLeafRef &lf : zone_out)
            {
                flowstates[lf.l][4]->data[lf.r][lf.c] += (float)(dh_out);
            }

            FULLFLOOD.CULVERT_QTOT[i] = std::max(FULLFLOOD.CULVERT_QTOT[i],(float)(v/_dt));
            FULLFLOOD.CULVERT_QMAXMODEL[i] = std::max(FULLFLOOD.CULVERT_QMAXMODEL[i],(float)(std::min(q_head * _dt,v_lim)/_dt));
        }
    }

    if(FULLFLOOD.do_stormdrains && FULLFLOOD.SDC != nullptr)
    {
        //each finest cell takes at most the water on its own area from its leaf cell, so the leaf can not run dry below 0
        double drained = 0.0;
        double a_px = dx * dx;
        GeoMapf * SDC = FULLFLOOD.SDC;
        for(int r = 0; r < SDC->nrRows(); r++)
        {
            for(int c = 0; c < SDC->nrCols(); c++)
            {
                float cap = SDC->data[r][c];
                if(pcr::isMV(cap) || !(cap > 0.0f))
                {
                    continue;
                }
                FFLeafRef lf;
                if(!GetLeafOfPixel(flowstates,r,c,lf))
                {
                    continue;
                }
                float &h = flowstates[lf.l][4]->data[lf.r][lf.c];
                if(!(h > 0.0f))
                {
                    continue;
                }
                double a_leaf = GetLeafArea(flowstates,lf,dx);
                double v = std::min(((double)(cap))/3600000.0 * _dt * a_px,((double)(h)) * a_px);
                h = (float)(std::max(0.0,((double)(h)) - v/a_leaf));
                drained += v;
                if(FULLFLOOD.SDCTOT != nullptr)
                {
                    FULLFLOOD.SDCTOT->data[r][c] += (float)(v/a_px);
                }
            }
        }
        FULLFLOOD.drain_step = drained;
        FULLFLOOD.drain_total += drained;
    }

    if(FULLFLOOD.do_reservoirs)
    {
        for(size_t i = 0; i < FULLFLOOD.reservoircvols.size() && i < FULLFLOOD.reservoirpixels.size(); i++)
        {
            double room = std::max(0.0,(double)(FULLFLOOD.reservoirvols[i] - FULLFLOOD.reservoircvols[i]));
            if(!(room > 0.0))
            {
                continue;
            }
            GetPixelListLeaves(flowstates,FULLFLOOD.reservoirpixels[i],zone_in);
            double v_zone = 0.0;
            for(const FFLeafRef &lf : zone_in)
            {
                float h = flowstates[lf.l][4]->data[lf.r][lf.c];
                if(h > 0.0f)
                {
                    v_zone += GetLeafArea(flowstates,lf,dx) * h;
                }
            }
            double v_pass = std::max(0.0,(double)(FULLFLOOD.reservoirpassvols[i])) * _dt;
            double v = std::min(room,std::max(0.0,v_zone - v_pass));
            if(!(v > 0.0) || !(v_zone > 0.0))
            {
                continue;
            }
            double frac = v/v_zone;
            for(const FFLeafRef &lf : zone_in)
            {
                float &h = flowstates[lf.l][4]->data[lf.r][lf.c];
                if(h > 0.0f)
                {
                    h = (float)(h * (1.0 - frac));
                }
            }
            FULLFLOOD.reservoircvols[i] += (float)(v);
            FULLFLOOD.reservoirinflow[i] += (float)(v);
        }
    }
}

#endif // FULLFLOOD_STRUCTURES_H
