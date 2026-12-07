#ifndef FULLFLOOD_LEAFPATH_H
#define FULLFLOOD_LEAFPATH_H

#include <cfloat>
#include <vector>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#endif

/*
 * @brief
 * Fast path of the cascading solver for "simple" leaf cells: leaf cells whose four neighbors are leaf cells of the same
 * level, inside the grid, not missing value, and not part of a cached supercell. In a refined area most active cells are
 * simple. The functions below give exactly the same results as the general functions (MomentumFluxGet,
 * DoMassMomentum3CascCalcCached, GetMinDT3Casc, SetMinDT3Casc and the copy of the new state): the same operations in the
 * same order, but without the recursive neighbor search, the cache checks and the indirection through the flowstates
 * vectors and maps.
 *
 * The leaves of every supercell are listed once per outer timestep (FFLeafPathList): the grid (subgriddify) and the
 * caches only change between outer timesteps, so the passes of the solver no longer walk the grid tree in every sub-step.
 * The leaves are listed in the order of the recursion of the general functions, so also the order of the timestep limit
 * of the step log is the same.
 * A cached supercell is not listed, it is always handled by the general functions.
 *
 * Leaves with a coarser or finer neighbor on some sides keep a list of the neighbor cells of those sides (in the order of
 * ForEach3CascNeighbor, see FFLeafTargetsRec), so these sides also use the fast flux. The simple leaves that step are
 * updated in batches of 8 (FFLeafBatchMassMomentum), in loops that the compiler vectorizes.
 * Tested to give byte-identical results to the general functions (water height, velocity, maxima, discharge, outflow
 * and rainfall totals), with and without local timestepping, caching, channels, missing values and an ocean boundary.
 */

//largest number of maps per level in flowstates
static const int FF_LEAFPATH_MAXFIELDS = 64;

//raw pointers to the maps of one level of the cascading grid
struct FFLevelView
{
    float * f[FF_LEAFPATH_MAXFIELDS];
    int s[FF_LEAFPATH_MAXFIELDS];  //row length of each map
    int nr = 0;
    int nc = 0;
};

#define FFV(v,k,r,c) ((v).f[k][(size_t)(r) * (size_t)((v).s[k]) + (size_t)(c)])

//leaf cell of a supercell (level, row and column at that level), and whether the fast path applies
struct FFLeaf
{
    int r;
    int c;
    unsigned char l;
    unsigned char tn[4];     //number of neighbor cells per side in the target list (sides with a FF_LEAF_TE.. bit)
    unsigned short simple;   //FF_LEAF_.. bits (see FFLeafEdgeMask)
    int toff;                //first neighbor cell in the target list
};

//neighbor cell along a side of a leaf where the neighbor is coarser or finer (as found by ForEach3CascNeighbor), with
//the size passed to the flux function
struct FFLeafTarget
{
    int r;
    int c;
    int l;
    float dy;
};

//leaves of all supercells, in compressed rows: the leaves of supercell j are leaves[offset[j]] to leaves[offset[j+1]-1]
//supercells that are missing value or cached have no leaves (generic is set for the cached ones)
struct FFLeafPath
{
    std::vector<FFLevelView> views;
    std::vector<int> offset;
    std::vector<FFLeaf> leaves;
    std::vector<char> generic;
    std::vector<float> dxl;      //cell size of every level, as passed down by the recursion of the general functions
    std::vector<int> count;      //number of leaves per supercell (work array)
    std::vector<int> tcount;     //number of targets per supercell (work array)
    std::vector<int> toffset;    //first target of every supercell
    std::vector<FFLeafTarget> targets;
};

inline void FFLeafPathViews(std::vector<std::vector<GeoMapf *>> &flowstates, std::vector<FFLevelView> &views)
{
    views.resize(flowstates.size());
    for(size_t l = 0; l < flowstates.size(); l++)
    {
        FFLevelView &v = views[l];
        v.nr = flowstates[l][0]->nrRows();
        v.nc = flowstates[l][0]->nrCols();
        for(int k = 0; k < FF_LEAFPATH_MAXFIELDS; k++)
        {
            v.f[k] = nullptr;
            v.s[k] = 0;
            if(k < (int)(flowstates[l].size()) && flowstates[l][k] != nullptr && flowstates[l][k]->nrRows() > 0)
            {
                v.f[k] = flowstates[l][k]->data[0];
                v.s[k] = flowstates[l][k]->nrCols();
            }
        }
    }
}

//is (r,c,l) inside a cached supercell
inline bool FFLeafInCache(const FFLevelView * views, int l, int r, int c)
{
    if(views[0].f[17] == nullptr)
    {
        return false;
    }
    int div = 1;
    for(int i = 0; i < l; i++)
    {
        div *= 3;
    }
    int rb = r/div;
    int cb = c/div;
    if(rb >= views[0].nr || cb >= views[0].nc)
    {
        return false;
    }
    return FFV(views[0],17,rb,cb) > 0.5f;
}

//which parts of the fast path apply to leaf (r,c,l)
//FF_LEAF_SELF: the leaf itself is inside the grid, not missing value and not part of a cached supercell
//FF_LEAF_E/W/S/N: the neighbor at that side is a leaf of the same level (the general neighbor search would call the flux
//function exactly once, with the neighbor itself), inside the grid, not missing value and not part of a cached supercell
//a leaf with all bits set (FF_LEAF_SIMPLE) is updated in batches, a leaf with FF_LEAF_SELF uses the fast flux for the
//sides with a bit set and the general neighbor search for the other sides, other leaves use the general functions
static const unsigned short FF_LEAF_E = 1;
static const unsigned short FF_LEAF_W = 2;
static const unsigned short FF_LEAF_S = 4;
static const unsigned short FF_LEAF_N = 8;
static const unsigned short FF_LEAF_SELF = 16;
static const unsigned short FF_LEAF_SIMPLE = 31;
//FF_LEAF_TE/TW/TS/TN: the neighbor at that side is coarser or finer, its cells are in the target list of the leaf (inside
//the grid, not missing value and not part of a cached supercell), the fast flux is used for each of them
static const unsigned short FF_LEAF_TE = 32;
static const unsigned short FF_LEAF_TW = 64;
static const unsigned short FF_LEAF_TS = 128;
static const unsigned short FF_LEAF_TN = 256;

/*
 * @brief
 * The neighbor cells along one side of leaf (r,c,l), in the order in which ForEach3CascNeighbor finds them (also the
 * cell size it passes on). Returns false when the general search is needed: a cell outside the grid, missing value or part
 * of a cached supercell (then include_edge and the cache matter), or more cells than fit in the buffer.
 */
inline bool FFLeafTargetsRec(const FFLevelView * views, int n_levels, int r2, int c2, int l2, int dxi, int dyi, float dxs, FFLeafTarget * out, int &n, int n_max)
{
    if(!(r2 > -1 && c2 > -1 && r2 < views[l2].nr && c2 < views[l2].nc))
    {
        return false;
    }
    if(pcr::isMV(FFV(views[l2],0,r2,c2)))
    {
        return false;
    }
    bool do_super = false;
    if(l2 > 0)
    {
        do_super = FFV(views[l2-1],2,r2/3,c2/3) < 0.5;
    }
    if(do_super)
    {
        return FFLeafTargetsRec(views,n_levels,(r2/3),(c2/3),l2-1,dxi,dyi,dxs*3.0,out,n,n_max);
    }else if(!(FFV(views[l2],2,r2,c2) > 0.5) || !(l2 < n_levels-1))
    {
        if(n >= n_max || FFLeafInCache(views,l2,r2,c2))
        {
            return false;
        }
        out[n].r = r2;
        out[n].c = c2;
        out[n].l = l2;
        out[n].dy = dxs;
        n++;
        return true;
    }
    float dxs3 = dxs/3.0;
    return FFLeafTargetsRec(views,n_levels,r2*3+1-dyi+dxi,c2*3+1-dxi+dyi,l2+1,dxi,dyi,dxs3,out,n,n_max) &&
           FFLeafTargetsRec(views,n_levels,r2*3+1-dyi,c2*3+1-dxi,l2+1,dxi,dyi,dxs3,out,n,n_max) &&
           FFLeafTargetsRec(views,n_levels,r2*3+1-dyi-dxi,c2*3+1-dxi-dyi,l2+1,dxi,dyi,dxs3,out,n,n_max);
}

inline unsigned short FFLeafEdgeMask(const FFLevelView * views, int n_levels, int l, int r, int c)
{
    if(pcr::isMV(FFV(views[l],0,r,c)))
    {
        return 0;
    }
    if(FFLeafInCache(views,l,r,c))
    {
        return 0;
    }
    unsigned short mask = FF_LEAF_SELF;
    const int dr[4] = {0,0,1,-1};
    const int dc[4] = {1,-1,0,0};
    const unsigned short bit[4] = {FF_LEAF_E,FF_LEAF_W,FF_LEAF_S,FF_LEAF_N};
    for(int i = 0; i < 4; i++)
    {
        int r2 = r + dr[i];
        int c2 = c + dc[i];
        if(r2 < 0 || c2 < 0 || r2 >= views[l].nr || c2 >= views[l].nc)
        {
            continue;
        }
        if(pcr::isMV(FFV(views[l],0,r2,c2)))
        {
            continue;
        }
        //the neighbor is part of a coarser leaf
        if(l > 0 && FFV(views[l-1],2,r2/3,c2/3) < 0.5)
        {
            continue;
        }
        //the neighbor is refined further
        if(FFV(views[l],2,r2,c2) > 0.5 && l < n_levels-1)
        {
            continue;
        }
        if(FFLeafInCache(views,l,r2,c2))
        {
            continue;
        }
        mask |= bit[i];
    }
    return mask;
}

//list the leaves of supercell (r,c) in the order of the recursion of the general functions
inline void FFLeafPathAdd(const FFLevelView * views, int n_levels, const std::vector<float> &dxl, int l, int r, int c, FFLeaf * out, int &n, FFLeafTarget * tout, int &nt, bool count_only)
{
    if(!(r > -1 && c > -1 && r < views[l].nr && c < views[l].nc))
    {
        return;
    }
    if(FFV(views[l],2,r,c) > 0.5f && l < n_levels-1)
    {
        for(int r2 = 0; r2 < 3; r2++)
        {
            for(int c2 = 0; c2 < 3; c2++)
            {
                FFLeafPathAdd(views,n_levels,dxl,l+1,r * 3 + r2,c * 3 + c2,out,n,tout,nt,count_only);
            }
        }
        return;
    }
    unsigned short mask = FFLeafEdgeMask(views,n_levels,l,r,c);
    unsigned char tn[4] = {0,0,0,0};
    int toff = nt;
    if((mask & FF_LEAF_SELF) && mask != FF_LEAF_SIMPLE)
    {
        //sides with a coarser or finer neighbor (the directions as in DoMassMomentum3CascCalcCached)
        const int dr[4] = {0,0,1,-1};
        const int dc[4] = {1,-1,0,0};
        const unsigned short bit[4] = {FF_LEAF_E,FF_LEAF_W,FF_LEAF_S,FF_LEAF_N};
        const unsigned short tbit[4] = {FF_LEAF_TE,FF_LEAF_TW,FF_LEAF_TS,FF_LEAF_TN};
        for(int i = 0; i < 4; i++)
        {
            if(mask & bit[i])
            {
                continue;
            }
            FFLeafTarget buf[32];
            int nb = 0;
            if(FFLeafTargetsRec(views,n_levels,r + dr[i],c + dc[i],l,dc[i],dr[i],dxl[l],buf,nb,32) && nb > 0)
            {
                mask |= tbit[i];
                tn[i] = (unsigned char)(nb);
                if(!count_only)
                {
                    for(int k = 0; k < nb; k++)
                    {
                        tout[nt + k] = buf[k];
                    }
                }
                nt += nb;
            }
        }
    }
    if(!count_only)
    {
        FFLeaf &lf = out[n];
        lf.r = r;
        lf.c = c;
        lf.l = (unsigned char)(l);
        lf.simple = mask;
        lf.toff = toff;
        for(int i = 0; i < 4; i++)
        {
            lf.tn[i] = tn[i];
        }
    }
    n++;
}

//make the leaf lists of all supercells (in parallel, first the counts, then the lists)
inline void FFLeafPathList(std::vector<std::vector<GeoMapf *>> &flowstates, float dx, FFLeafPath &lp)
{
    FFLeafPathViews(flowstates,lp.views);
    const FFLevelView * views = lp.views.data();
    int n_levels = (int)(flowstates.size());
    int nr0 = views[0].nr;
    int nc0 = views[0].nc;
    int n_super = nr0 * nc0;

    lp.dxl.resize(n_levels);
    lp.dxl[0] = dx;
    for(int l = 1; l < n_levels; l++)
    {
        lp.dxl[l] = lp.dxl[l-1]/ 3.0;
    }

    lp.count.assign(n_super,0);
    lp.tcount.assign(n_super,0);
    lp.generic.assign(n_super,0);
    lp.offset.assign(n_super + 1,0);
    lp.toffset.assign(n_super + 1,0);

    GetTPool().parallel_for(0,n_super,[&](int j){
        int r = j / nc0;
        int c = j % nc0;
        if(pcr::isMV(FFV(views[0],0,r,c)))
        {
            return;
        }
        if(views[0].f[17] != nullptr && FFV(views[0],17,r,c) > 0.5f)
        {
            lp.generic[j] = 1;
            return;
        }
        int n = 0;
        int nt = 0;
        FFLeafPathAdd(views,n_levels,lp.dxl,0,r,c,nullptr,n,nullptr,nt,true);
        lp.count[j] = n;
        lp.tcount[j] = nt;
    });
    GetTPool().waitext();

    for(int j = 0; j < n_super; j++)
    {
        lp.offset[j+1] = lp.offset[j] + lp.count[j];
        lp.toffset[j+1] = lp.toffset[j] + lp.tcount[j];
    }
    lp.leaves.resize(lp.offset[n_super]);
    lp.targets.resize(std::max(1,lp.toffset[n_super]));

    GetTPool().parallel_for(0,n_super,[&](int j){
        if(lp.count[j] == 0)
        {
            return;
        }
        int r = j / nc0;
        int c = j % nc0;
        int n = 0;
        int nt = lp.toffset[j];
        FFLeafPathAdd(views,n_levels,lp.dxl,0,r,c,lp.leaves.data() + lp.offset[j],n,lp.targets.data(),nt,false);
    });
    GetTPool().waitext();
}

/*
 * @brief
 * Flux over one edge of a simple leaf (see MomentumFluxGet), the neighbor (r2,c2) is a leaf of the same level, inside the
 * grid, not missing value and not part of a cached supercell
 */
inline void FFLeafFlux(const FFLevelView * views, double tglob, int l, int r, int c, float _dt, float dx,
                       float h,float vx,float vy,float z,float n,
                       float &fx_center,float &fy_center,
                       float &h_add, LSMVector3 & hll_x1, LSMVector3 & hll_x2, LSMVector3 & hll_y1, LSMVector3 & hll_y2,
                       float & sx_av, float & sy_av,
                       int r2, int c2, int l2, float dy, int ca, int ca2)
{
    const bool sdt = views[l].f[21] != nullptr;

    float dxh = 0.5*(std::fabs(dy) + std::fabs(dx));
    float dx_w = std::min(std::fabs(dy),std::fabs(dx));

    //does this neighbor have a timestep? (it is not part of a cached supercell, so its own timestep is used)
    if(sdt)
    {
        float dt_other = FFV(views[l2],13,r2,c2);
        if(dt_other < 1e-12f)
        {
            //the neighbor skips this timestep: reuse the edge flux it computed for its own last timestep
            int i_m, i_y, i_z, i_s;
            GetFluxStoreSlots(ca,-ca2,i_m,i_y,i_z,i_s);

            float m_in = -FFV(views[l2],i_m,r2,c2);
            float f_y = FFV(views[l2],i_y,r2,c2);
            float f_z = FFV(views[l2],i_z,r2,c2);
            float s_e = FFV(views[l2],i_s,r2,c2);

            h_add += dx_w * m_in * _dt/std::max(1e-12f,dx);

            float f_hr_e = 0.0;
            float z_nb_e = FFV(views[l2],0,r2,c2);
            if(!pcr::isMV(z_nb_e))
            {
                float h_star_e = std::max(0.0f,h - std::max(0.0f,z_nb_e - z));
                f_hr_e = 0.5f * GRAV * (h*h - h_star_e*h_star_e);
            }

            if(ca==1)
            {
                sx_av += dx_w*s_e;
                if(ca2 == 1)
                {
                    hll_x2.y = hll_x2.y+ dx_w * (f_y + f_hr_e);
                    hll_x2.z = hll_x2.z+ dx_w * f_z;
                }else
                {
                    hll_x1.y = hll_x1.y+ dx_w * (f_y + f_hr_e);
                    hll_x1.z = hll_x1.z+ dx_w * f_z;
                }
            }else if(ca == 2)
            {
                sy_av += dx_w*s_e;
                if(ca2 == 1)
                {
                    hll_y2.y = hll_y2.y+ dx_w * (f_y + f_hr_e);
                    hll_y2.z = hll_y2.z+ dx_w * f_z;
                }else
                {
                    hll_y1.y = hll_y1.y+ dx_w * (f_y + f_hr_e);
                    hll_y1.z = hll_y1.z+ dx_w * f_z;
                }
            }

            int j_m, j_y, j_z, j_s;
            GetFluxStoreSlots(ca,ca2,j_m,j_y,j_z,j_s);
            float w_e = dx_w/std::max(1e-12f,dx);
            FFV(views[l],j_m,r,c) += w_e * m_in;
            FFV(views[l],j_y,r,c) += w_e * f_y;
            FFV(views[l],j_z,r,c) += w_e * f_z;
            FFV(views[l],j_s,r,c) += w_e * s_e;
            return;
        }
    }

    float z_x1 = FFV(views[l2],0,r2,c2);
    float h_x1 = FFV(views[l2],4,r2,c2);
    float vx_x1 = FFV(views[l2],5,r2,c2);
    float vy_x1 = FFV(views[l2],6,r2,c2);

    float dtlo = _dt;
    if(views[l2].f[13] != nullptr)
    {
        dtlo = std::max(dtlo,FFV(views[l2],13,r2,c2));
    }

    //go back in time a bit for the neigbor (local timestepping)
    if(sdt)
    {
        float dt_frac_r = std::min(1.0,std::max(0.0,(FFV(views[l2],12,r2,c2)-tglob))/std::max(1e-12f,FFV(views[l2],34,r2,c2)));
        h_x1 = std::max(0.0f,h_x1-FFV(views[l2],34,r2,c2) * FFV(views[l2],14,r2,c2) * dt_frac_r);
        vx_x1 -= FFV(views[l2],34,r2,c2)*FFV(views[l2],15,r2,c2) * dt_frac_r;
        vy_x1 -= FFV(views[l2],34,r2,c2)*FFV(views[l2],16,r2,c2) * dt_frac_r;
    }

    float zc_x1 = z_x1 < -99995? z : z_x1;

    float h_corr_x1 =  std::max(0.0f,(h_x1 - std::max(0.0f,z - zc_x1)));
    float h_corr_x1b =  std::max(0.0f,(h - std::max(0.0f,zc_x1-z)));

    float dxh_v = dxh;
    float vmax = 1.0 * dxh_v/std::max(1e-6f,std::max(dtlo,_dt));

    vx_x1 = std::min(vmax,std::max(-vmax,vx_x1));
    vy_x1 = std::min(vmax,std::max(-vmax,vy_x1));
    float zh = z + h;
    float zh_x1 =std::min(1.0f,h_x1/std::max(0.0001f,h)) * (zc_x1 + h_x1) + (1.0f-std::min(1.0f,h_x1/std::max(0.0001f,h)))*std::min(zh,zc_x1 + h_x1);

    float sx_zh_x1 =((float)(ca2))*std::min((float)(0.5),std::max((float)(-0.5),(float)((zh_x1-zh)/dxh)));

    float sx_zh = std::min(1.0f,std::max(-1.0f,sx_zh_x1));

    float vxh = std::min(vmax,std::max(-vmax,vx));
    float vyh = std::min(vmax,std::max(-vmax,vy));

    if(ca == 2)
    {
        float temp = vy_x1;
        vy_x1 = vx_x1;
        vx_x1= temp;

        temp = vyh;
        vyh = vxh;
        vxh = temp;
    }

    LSMVector3 hll_x1h;

    if(ca2 == 1)
    {
        hll_x1h = z_x1 < -99995? LSMVector3(0.0,0.0,0.0):F_HLL2FL(h_corr_x1b,vxh,vyh,h_corr_x1,vx_x1,vy_x1);
    }else{
        hll_x1h = z_x1 < -99995? LSMVector3(0.0,0.0,0.0):F_HLL2FL(h_corr_x1,vx_x1,vy_x1,h_corr_x1b,vxh,vyh);
    }

    //positivity limit per edge (see MomentumFluxGet)
    float C = 0.25;
    float tx = _dt/(dx);
    float flux_x1 = (float)(tx*(- ((float)(ca2))*hll_x1h.x));

    float h_lim = h;
    float h_lim_x1 = h_x1;
    float dt_x1 = _dt;
    if(sdt)
    {
        float dt_nb = FFV(views[l2],13,r2,c2);
        if(dt_nb > 1e-12f)
        {
            dt_x1 = dt_nb;
        }
    }
    float rate_x1 = flux_x1/std::max(1e-12f,(float)(_dt));
    float size_ratio = std::fabs(dy)/std::max(1e-12f,std::fabs(dx));
    rate_x1 = std::max(-h_lim * C/std::max(1e-12f,(float)(_dt)),std::min(h_lim_x1 * size_ratio * C/std::max(1e-12f,dt_x1),rate_x1));
    flux_x1 = rate_x1 * _dt;

    h_add += 1.0*dx_w *(flux_x1);

    float f_centre = 0.5 * GRAV*((z+h) - (z<zc_x1?std::min(zc_x1,z + h) : std::min(z,zc_x1 + h_x1)))*(h_corr_x1 + h_corr_x1b);

    //hydrostatic reconstruction source term (see MomentumFluxGet)
    float f_hr = 0.5f * GRAV * (h*h - h_corr_x1b*h_corr_x1b);

    if(ca==1)
    {
      fx_center += dx_w * f_centre;

      if(ca2 == 1)
      {
        sx_av += dx_w*sx_zh;
        hll_x2.y = hll_x2.y+ dx_w * (hll_x1h.y + f_hr);
        hll_x2.z = hll_x2.z+ dx_w * hll_x1h.z;
      }else{
        sx_av += dx_w*sx_zh;
        hll_x1.y = hll_x1.y+dx_w * (hll_x1h.y + f_hr);
        hll_x1.z = hll_x1.z+dx_w * hll_x1h.z;
      }
    }else if(ca == 2)
    {
      fy_center += dx_w * f_centre;
      if(ca2 == 1)
      {
        sy_av += dx_w*sx_zh;
        hll_y2.y = hll_y2.y+dx_w * (hll_x1h.y + f_hr);
        hll_y2.z = hll_y2.z+dx_w * hll_x1h.z;
      }else{
        sy_av += dx_w*sx_zh;
        hll_y1.y = hll_y1.y+dx_w * (hll_x1h.y + f_hr);
        hll_y1.z = hll_y1.z+dx_w * hll_x1h.z;
      }
    }

    //store the flux over this edge, so that a neighbor that skips a timestep can reuse it
    if(sdt)
    {
        int i_m, i_y, i_z, i_s;
        GetFluxStoreSlots(ca,ca2,i_m,i_y,i_z,i_s);
        float w_e = dx_w/std::max(1e-12f,dx);

        FFV(views[l],i_m,r,c) += w_e * flux_x1 * dx/std::max(1e-12f,_dt);
        FFV(views[l],i_y,r,c) += w_e * hll_x1h.y;
        FFV(views[l],i_z,r,c) += w_e * hll_x1h.z;
        FFV(views[l],i_s,r,c) += w_e * sx_zh;
    }
}

/*
 * @brief
 * Mass and momentum update of a simple leaf (see DoMassMomentum3CascCalcCached)
 */
inline void FFLeafMassMomentum(const FFLevelView * views, double tglob, double _dt, float dx, int r, int c, int l,
                               float rain_fac, float src_fac, float kinematic_frac)
{
    const bool sdt = views[l].f[21] != nullptr;

    LSMVector3 hll_x1;
    LSMVector3 hll_y1;
    LSMVector3 hll_x2;
    LSMVector3 hll_y2;

    float h_add = 0.0;
    float fx_center = 0.0;
    float fy_center= 0.0;
    float sx_av = 0.0;
    float sy_av = 0.0;

    float z = FFV(views[l],0,r,c);
    float h = FFV(views[l],4,r,c);
    float vx = FFV(views[l],5,r,c);
    float vy = FFV(views[l],6,r,c);
    float n = FFV(views[l],3,r,c);

    if(sdt)
    {
        //go back in time to tglob
        float dt_frac_r = std::min(1.0,std::max(0.0,(FFV(views[l],12,r,c)-tglob))/std::max(1e-12f,FFV(views[l],34,r,c)));
        h = std::max(0.0f, h - FFV(views[l],34,r,c)* FFV(views[l],14,r,c) * dt_frac_r);
        vx -= FFV(views[l],34,r,c)*FFV(views[l],15,r,c) * dt_frac_r;
        vy -= FFV(views[l],34,r,c)*FFV(views[l],16,r,c) * dt_frac_r;

        //boundary outflow diagnostics
        if(views[l].f[51] != nullptr && views[l].f[52] != nullptr)
        {
            FFV(views[l],51,r,c) -= FFV(views[l],52,r,c) * dt_frac_r;
            FFV(views[l],52,r,c) = 0.0;
        }

        //this cell rewrites its stored edge fluxes, so first clear them (see ResetFluxStoreSide)
        const int slots[16] = {24,25,26,40, 21,22,23,38, 30,31,32,45, 27,28,29,43};
        for(int i = 0; i < 16; i++)
        {
            FFV(views[l],slots[i],r,c) = 0.0;
        }
    }

    //the four edges, in the order of the general function
    FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r,c+1,l,dx,1,1);
    FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r,c-1,l,dx,1,-1);
    FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r+1,c,l,dx,2,1);
    FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r-1,c,l,dx,2,-1);

    sx_av = sx_av/dx;
    sy_av = sy_av/dx;
    h_add = h_add/dx;

    //rainfall plus discharge boundary conditions (see GetCellSourceRate)
    double raindhdt = rain_fac * FFV(views[l],10,r,c)/(3600000.0);
    if(views[l].f[50] != nullptr)
    {
        raindhdt += src_fac * FFV(views[l],50,r,c)/(3600000.0);
    }
    double dhdt = GetDHDT(raindhdt, h_add/(_dt));

    double hn = h + dhdt * _dt;
    hn= std::min(1e4,std::max(0.0,hn));
    if(!std::isfinite(hn))
    {
        hn =0.0;
    }

    LSMVector2 dudt = GetDUDT(n,h,hn, dx,_dt,vx,vy,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,fx_center,fy_center,kinematic_frac);

    float vxn = vx + _dt * dudt.x;
    float vyn = vy + _dt * dudt.y;

    FFV(views[l],7,r,c) = hn;
    FFV(views[l],8,r,c) = vxn;
    FFV(views[l],9,r,c) = vyn;

    if(sdt)
    {
        FFV(views[l],35,r,c) = dhdt;
        FFV(views[l],36,r,c) = dudt.x;
        FFV(views[l],37,r,c) = dudt.y;
    }
}

/*
 * @brief
 * Required timestep of a simple leaf (see GetMinDT3Casc)
 */
inline double FFLeafMinDT(const FFLevelView * views, double tglob, double courant, double _dt, float dx, int r, int c, int l,
                          double dtmin, FFDtLimit * lim)
{
    double dt_req_final = _dt;

    float z = FFV(views[l],0,r,c);
    float h = FFV(views[l],4,r,c);
    float vx = FFV(views[l],5,r,c);
    float vy = FFV(views[l],6,r,c);

    const int dr[4] = {0,0,1,-1};
    const int dc[4] = {1,-1,0,0};
    const int ca[4] = {5,5,6,6};
    for(int i = 0; i < 4; i++)
    {
        int r2 = r + dr[i];
        int c2 = c + dc[i];
        float h_x1 = FFV(views[l],4,r2,c2);
        float vh = FFV(views[l],ca[i],r2,c2);

        float vmax = 50.0;

        //the fastest signal crossing this face (see GetMinDT3Casc)
        float h_wave = std::max(0.0f,std::max(h,h_x1));
        float c_wave = std::sqrt(9.81f * h_wave);

        float v_self = std::min(vmax,(float)std::sqrt(vx*vx + vy * vy));
        float v_nb = std::min(vmax,std::fabs(vh));
        float s_wave = std::max(v_self,v_nb) + c_wave;

        double dt_req = courant * dx/( std::min(1000.0f,std::max(0.01f,s_wave)));
        dt_req_final = std::min(dt_req_final,dt_req);
    }
    (void)(z);

    double dt_floor = std::min(dtmin, FF_MAX_COURANT * dt_req_final/std::max(1e-6,courant));
    dt_req_final = std::max(dt_floor,dt_req_final);

    if(lim != nullptr && dt_req_final < lim->dt)
    {
        lim->dt = dt_req_final;
        lim->l = l;
        lim->r = r;
        lim->c = c;
        lim->h = FFV(views[l],4,r,c);
        lim->v = std::sqrt(FFV(views[l],5,r,c)*FFV(views[l],5,r,c) + FFV(views[l],6,r,c)*FFV(views[l],6,r,c));
    }

    if(views[l].f[21] != nullptr)
    {
        double dtleftn = std::max(0.0,(_dt)- FFV(views[l],12,r,c));
        FFV(views[l],13,r,c) = std::min(dtleftn,dt_req_final);
    }

    return dt_req_final;
}

/*
 * @brief
 * Does a simple leaf step in this sub-step, and with which timestep (see SetMinDT3Casc)
 */
inline void FFLeafSetDT(const FFLevelView * views, double tglob, double dttot, double _dt, int r, int c, int l, double dtmin, float * ref_sp)
{
    bool has_self_dt = tglob + 1.0 * _dt > (FFV(views[l],12,r,c));
    bool has_neighbor_dt = false;

    const int dr[4] = {0,0,1,-1};
    const int dc[4] = {1,-1,0,0};
    for(int i = 0; i < 4; i++)
    {
        if(tglob + 1.0 * _dt > (FFV(views[l],12,r + dr[i],c + dc[i])))
        {
            has_neighbor_dt = true;
        }
    }

    float t_initialguess = FFV(views[l],13,r,c);
    if(has_self_dt)
    {
        FFV(views[l],13,r,c) = std::min(dttot,std::max((double)dtmin,std::min(dttot - tglob,(double)FFV(views[l],13,r,c))));
        *ref_sp = 1.0;
    }else if(has_neighbor_dt)
    {
        double dt_catchup = std::max(dtmin,std::min(dttot-tglob,(double)FFV(views[l],12,r,c)) - std::min(dttot,tglob));
        FFV(views[l],13,r,c) = std::min(dt_catchup,std::max(dtmin,(double)t_initialguess));
        *ref_sp = 1.0;
    }else
    {
        FFV(views[l],13,r,c) = 0.0;
    }
}

/*
 * @brief
 * Mass and momentum update of a leaf with only some simple sides (FF_LEAF_SELF set, see FFLeafEdgeMask): the simple sides
 * use FFLeafFlux, the other sides the general neighbor search with MomentumFluxGet, in the order of the general function
 * (see DoMassMomentum3CascCalcCached)
 */
inline void FFLeafMassMomentumMixed(const FFLevelView * views, std::vector<std::vector<GeoMapf *>> &flowstates, double tglob, double _dt, float dx, int r, int c, int l,
                                    unsigned short mask, const FFLeafTarget * tg, const unsigned char * tn, bool do_ocean, float ocean_level, float rain_fac, float src_fac, float kinematic_frac)
{
    const bool sdt = views[l].f[21] != nullptr;

    LSMVector3 hll_x1;
    LSMVector3 hll_y1;
    LSMVector3 hll_x2;
    LSMVector3 hll_y2;

    float h_add = 0.0;
    float fx_center = 0.0;
    float fy_center= 0.0;
    float sx_av = 0.0;
    float sy_av = 0.0;

    float z = FFV(views[l],0,r,c);
    float h = FFV(views[l],4,r,c);
    float vx = FFV(views[l],5,r,c);
    float vy = FFV(views[l],6,r,c);
    float n = FFV(views[l],3,r,c);

    if(sdt)
    {
        float dt_frac_r = std::min(1.0,std::max(0.0,(FFV(views[l],12,r,c)-tglob))/std::max(1e-12f,FFV(views[l],34,r,c)));
        h = std::max(0.0f, h - FFV(views[l],34,r,c)* FFV(views[l],14,r,c) * dt_frac_r);
        vx -= FFV(views[l],34,r,c)*FFV(views[l],15,r,c) * dt_frac_r;
        vy -= FFV(views[l],34,r,c)*FFV(views[l],16,r,c) * dt_frac_r;

        if(views[l].f[51] != nullptr && views[l].f[52] != nullptr)
        {
            FFV(views[l],51,r,c) -= FFV(views[l],52,r,c) * dt_frac_r;
            FFV(views[l],52,r,c) = 0.0;
        }
    }

    auto mmlambda = [tglob, l, r,c,_dt,dx,  &flowstates,&fx_center, do_ocean, ocean_level, &fy_center, h,vx,vy,z,n,&h_add,&hll_x1,&hll_y1, &hll_x2, &hll_y2, &sx_av, &sy_av](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        MomentumFluxGet(tglob, l, r, c, _dt, dx, flowstates,
                        do_ocean, ocean_level, h, vx, vy, z, n,
                        fx_center , fy_center ,
                        h_add, hll_x1 , hll_x2 , hll_y1 , hll_y2 ,
                        sx_av , sy_av ,
                        r2, c2, l2, dy, ca, ca2);
    };

    if(sdt)
    {
        const int slots[16] = {24,25,26,40, 21,22,23,38, 30,31,32,45, 27,28,29,43};
        for(int i = 0; i < 16; i++)
        {
            FFV(views[l],slots[i],r,c) = 0.0;
        }
    }

    if(mask & FF_LEAF_E)
    {
        FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r,c+1,l,dx,1,1);
    }else if(mask & FF_LEAF_TE)
    {
        for(int k = 0; k < tn[0]; k++)
        {
            const FFLeafTarget &t = tg[k];
            FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,t.r,t.c,t.l,t.dy,1,1);
        }
    }else
    {
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c+1,l,1,0,true, mmlambda,1,1);
    }
    tg += tn[0];
    if(mask & FF_LEAF_W)
    {
        FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r,c-1,l,dx,1,-1);
    }else if(mask & FF_LEAF_TW)
    {
        for(int k = 0; k < tn[1]; k++)
        {
            const FFLeafTarget &t = tg[k];
            FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,t.r,t.c,t.l,t.dy,1,-1);
        }
    }else
    {
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c-1,l,-1,0,true, mmlambda,1,-1);
    }
    tg += tn[1];
    if(mask & FF_LEAF_S)
    {
        FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r+1,c,l,dx,2,1);
    }else if(mask & FF_LEAF_TS)
    {
        for(int k = 0; k < tn[2]; k++)
        {
            const FFLeafTarget &t = tg[k];
            FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,t.r,t.c,t.l,t.dy,2,1);
        }
    }else
    {
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r+1,c,l,0,1,true, mmlambda,2,1);
    }
    tg += tn[2];
    if(mask & FF_LEAF_N)
    {
        FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,r-1,c,l,dx,2,-1);
    }else if(mask & FF_LEAF_TN)
    {
        for(int k = 0; k < tn[3]; k++)
        {
            const FFLeafTarget &t = tg[k];
            FFLeafFlux(views,tglob,l,r,c,_dt,dx,h,vx,vy,z,n,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,t.r,t.c,t.l,t.dy,2,-1);
        }
    }else
    {
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r-1,c,l,0,-1,true, mmlambda,2,-1);
    }
    tg += tn[3];

    sx_av = sx_av/dx;
    sy_av = sy_av/dx;
    h_add = h_add/dx;

    double raindhdt = rain_fac * FFV(views[l],10,r,c)/(3600000.0);
    if(views[l].f[50] != nullptr)
    {
        raindhdt += src_fac * FFV(views[l],50,r,c)/(3600000.0);
    }
    double dhdt = GetDHDT(raindhdt, h_add/(_dt));

    double hn = h + dhdt * _dt;
    hn= std::min(1e4,std::max(0.0,hn));
    if(!std::isfinite(hn))
    {
        hn =0.0;
    }

    LSMVector2 dudt = GetDUDT(n,h,hn, dx,_dt,vx,vy,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,fx_center,fy_center,kinematic_frac);

    float vxn = vx + _dt * dudt.x;
    float vyn = vy + _dt * dudt.y;

    FFV(views[l],7,r,c) = hn;
    FFV(views[l],8,r,c) = vxn;
    FFV(views[l],9,r,c) = vyn;

    if(sdt)
    {
        FFV(views[l],35,r,c) = dhdt;
        FFV(views[l],36,r,c) = dudt.x;
        FFV(views[l],37,r,c) = dudt.y;
    }
}

/*
 * @brief
 * Required timestep of a leaf with only some simple sides (see GetMinDT3Casc, FFLeafMinDT)
 */
inline double FFLeafMinDTMixed(const FFLevelView * views, std::vector<std::vector<GeoMapf *>> &flowstates, double tglob, double courant, double _dt, float dx, int r, int c, int l,
                               unsigned short mask, const FFLeafTarget * tg, const unsigned char * tn, double dtmin, FFDtLimit * lim)
{
    double dt_req_final = _dt;

    //one side (see the lambda of GetMinDT3Casc)
    auto dtlambda = [&](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        if(!(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->nrRows() && c2 < flowstates[l2][0]->nrCols()))
        {
            return;
        }
        float z = flowstates[l][0]->data[r][c];
        float z_x1 = z;
        float h = flowstates[l][4]->data[r][c];
        float h_x1 = h;
        float vx = flowstates[l][5]->data[r][c];
        float vy = flowstates[l][6]->data[r][c];

        if(pcr::isMV(z))
        {
          h = 0;
          vx= 0;
          vy = 0;
        }

        float vh = 0.0;
        if(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->Rows() && c2 < flowstates[l2][0]->Cols() )
        {
          z_x1 = flowstates[l2][0]->data[r2][c2];
          h_x1 = flowstates[l2][4]->data[r2][c2];
          vh = flowstates[l2][ca]->data[r2][c2];

          int rb2 = 0;
          int cb2 = 0;
          if(IsInCachedSuperCell(flowstates,l2,r2,c2,rb2,cb2))
          {
              FFCacheBlockState bs2 = GetCacheBlockState(flowstates,rb2,cb2,tglob,false);
              float vxc, vyc;
              GetCacheLeafState(flowstates,l2,r2,c2,bs2,h_x1,vxc,vyc);
              vh = ca == 5? vxc : vyc;
          }
        }
        (void)(z_x1);

        float vmax = 50.0;
        float h_wave = std::max(0.0f,std::max(h,h_x1));
        float c_wave = std::sqrt(9.81f * h_wave);

        float v_self = std::min(vmax,(float)std::sqrt(vx*vx + vy * vy));
        float v_nb = std::min(vmax,std::fabs(vh));
        float s_wave = std::max(v_self,v_nb) + c_wave;

        double dt_req = courant * dx/( std::min(1000.0f,std::max(0.01f,s_wave)));
        dt_req_final = std::min(dt_req_final,dt_req);
    };

    //one simple side, or one cell of the target list
    auto dtfast = [&](int r2, int c2, int l2, int ca)
    {
        float h = FFV(views[l],4,r,c);
        float vx = FFV(views[l],5,r,c);
        float vy = FFV(views[l],6,r,c);
        float h_x1 = FFV(views[l2],4,r2,c2);
        float vh = FFV(views[l2],ca,r2,c2);

        float vmax = 50.0;
        float h_wave = std::max(0.0f,std::max(h,h_x1));
        float c_wave = std::sqrt(9.81f * h_wave);

        float v_self = std::min(vmax,(float)std::sqrt(vx*vx + vy * vy));
        float v_nb = std::min(vmax,std::fabs(vh));
        float s_wave = std::max(v_self,v_nb) + c_wave;

        double dt_req = courant * dx/( std::min(1000.0f,std::max(0.01f,s_wave)));
        dt_req_final = std::min(dt_req_final,dt_req);
    };

    if(mask & FF_LEAF_E) { dtfast(r,c+1,l,5); } else if(mask & FF_LEAF_TE) { for(int k = 0; k < tn[0]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l,5); } } else { ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c+1,l,1,0,false, dtlambda,5,0); }
    tg += tn[0];
    if(mask & FF_LEAF_W) { dtfast(r,c-1,l,5); } else if(mask & FF_LEAF_TW) { for(int k = 0; k < tn[1]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l,5); } } else { ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c-1,l,-1,0,false, dtlambda,5,0); }
    tg += tn[1];
    if(mask & FF_LEAF_S) { dtfast(r+1,c,l,6); } else if(mask & FF_LEAF_TS) { for(int k = 0; k < tn[2]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l,6); } } else { ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r+1,c,l,0,1,false, dtlambda,6,0); }
    tg += tn[2];
    if(mask & FF_LEAF_N) { dtfast(r-1,c,l,6); } else if(mask & FF_LEAF_TN) { for(int k = 0; k < tn[3]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l,6); } } else { ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r-1,c,l,0,-1,false, dtlambda,6,0); }
    tg += tn[3];

    double dt_floor = std::min(dtmin, FF_MAX_COURANT * dt_req_final/std::max(1e-6,courant));
    dt_req_final = std::max(dt_floor,dt_req_final);

    if(lim != nullptr && dt_req_final < lim->dt)
    {
        lim->dt = dt_req_final;
        lim->l = l;
        lim->r = r;
        lim->c = c;
        lim->h = FFV(views[l],4,r,c);
        lim->v = std::sqrt(FFV(views[l],5,r,c)*FFV(views[l],5,r,c) + FFV(views[l],6,r,c)*FFV(views[l],6,r,c));
    }

    if(views[l].f[21] != nullptr)
    {
        double dtleftn = std::max(0.0,(_dt)- FFV(views[l],12,r,c));
        FFV(views[l],13,r,c) = std::min(dtleftn,dt_req_final);
    }

    return dt_req_final;
}

/*
 * @brief
 * Does a leaf with only some simple sides step in this sub-step (see SetMinDT3Casc, FFLeafSetDT)
 */
inline void FFLeafSetDTMixed(const FFLevelView * views, std::vector<std::vector<GeoMapf *>> &flowstates, double tglob, double dttot, double _dt, int r, int c, int l,
                             unsigned short mask, const FFLeafTarget * tg, const unsigned char * tn, double dtmin, float * ref_sp)
{
    bool has_self_dt = tglob + 1.0 * _dt > (FFV(views[l],12,r,c));
    bool has_neighbor_dt = false;

    auto dtlambda = [&](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        if(!(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->nrRows() && c2 < flowstates[l2][0]->nrCols()))
        {
            return;
        }
        bool has_self_dt_nb = tglob + 1.0 * _dt > (flowstates[l2][12]->data[r2][c2]);
        if(has_self_dt_nb)
        {
            has_neighbor_dt = true;
        }
    };
    auto dtfast = [&](int r2, int c2, int l2)
    {
        if(tglob + 1.0 * _dt > (FFV(views[l2],12,r2,c2)))
        {
            has_neighbor_dt = true;
        }
    };

    if(mask & FF_LEAF_E) { dtfast(r,c+1,l); } else if(mask & FF_LEAF_TE) { for(int k = 0; k < tn[0]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l); } } else { ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r,c+1,l,1,0,false, dtlambda,5,0); }
    tg += tn[0];
    if(mask & FF_LEAF_W) { dtfast(r,c-1,l); } else if(mask & FF_LEAF_TW) { for(int k = 0; k < tn[1]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l); } } else { ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r,c-1,l,-1,0,false, dtlambda,5,0); }
    tg += tn[1];
    if(mask & FF_LEAF_S) { dtfast(r+1,c,l); } else if(mask & FF_LEAF_TS) { for(int k = 0; k < tn[2]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l); } } else { ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r+1,c,l,0,1,false, dtlambda,6,0); }
    tg += tn[2];
    if(mask & FF_LEAF_N) { dtfast(r-1,c,l); } else if(mask & FF_LEAF_TN) { for(int k = 0; k < tn[3]; k++) { dtfast(tg[k].r,tg[k].c,tg[k].l); } } else { ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r-1,c,l,0,-1,false, dtlambda,6,0); }
    tg += tn[3];

    float t_initialguess = FFV(views[l],13,r,c);
    if(has_self_dt)
    {
        FFV(views[l],13,r,c) = std::min(dttot,std::max((double)dtmin,std::min(dttot - tglob,(double)FFV(views[l],13,r,c))));
        *ref_sp = 1.0;
    }else if(has_neighbor_dt)
    {
        double dt_catchup = std::max(dtmin,std::min(dttot-tglob,(double)FFV(views[l],12,r,c)) - std::min(dttot,tglob));
        FFV(views[l],13,r,c) = std::min(dt_catchup,std::max(dtmin,(double)t_initialguess));
        *ref_sp = 1.0;
    }else
    {
        FFV(views[l],13,r,c) = 0.0;
    }
}

/*
 * @brief
 * Copy the new state of a leaf (not part of a cached supercell) into the current state (see the copy pass of the solver)
 */
inline void FFLeafCopy(const FFLevelView * views, int r, int c, int l, double &n_upd, float &t_min)
{
    if(views[l].f[21] == nullptr || FFV(views[l],13,r,c) > 1e-12f)
    {
        n_upd += 1.0;
    }
    FFV(views[l],4,r,c) = FFV(views[l],7,r,c); //H
    FFV(views[l],5,r,c) = FFV(views[l],8,r,c); //Ux
    FFV(views[l],6,r,c) = FFV(views[l],9,r,c); //Uy
    if(views[l].f[21] != nullptr)
    {
        FFV(views[l],14,r,c) = FFV(views[l],35,r,c);
        FFV(views[l],15,r,c) = FFV(views[l],36,r,c);
        FFV(views[l],16,r,c) = FFV(views[l],37,r,c);
        FFV(views[l],12,r,c) = FFV(views[l],33,r,c);
        FFV(views[l],34,r,c) = FFV(views[l],46,r,c);
        if(!pcr::isMV(FFV(views[l],0,r,c)))
        {
            t_min = std::min(t_min,FFV(views[l],12,r,c));
        }
        FFV(views[l],13,r,c) = 0.0;
    }
}


#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("no-math-errno","no-trapping-math")
#endif

//std::min and std::max: (b < a)? b : a and (a < b)? b : a
template<typename T> inline T ffb_min(T a, T b)
{
    return (b < a)? b : a;
}
template<typename T> inline T ffb_max(T a, T b)
{
    return (a < b)? b : a;
}
#if defined(__GNUC__) || defined(__clang__)
inline float ffb_fabs(float a)
{
    return __builtin_fabsf(a);
}
inline double ffb_fabs(double a)
{
    return __builtin_fabs(a);
}
inline float ffb_sqrt(float a)
{
    return __builtin_sqrtf(a);
}
#else
inline float ffb_fabs(float a)
{
    return std::fabs(a);
}
inline double ffb_fabs(double a)
{
    return std::fabs(a);
}
inline float ffb_sqrt(float a)
{
    return std::sqrt(a);
}
#endif

//square roots of an array: the vector instruction where available (the same correctly rounded result as std::sqrt),
//loops with a square root do not vectorize as long as the square root may set errno
inline void ffb_sqrt_n(const float * in, float * out, int n)
{
    int i = 0;
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
    for(; i + 4 <= n; i += 4)
    {
        _mm_storeu_ps(out + i,_mm_sqrt_ps(_mm_loadu_ps(in + i)));
    }
#endif
    for(; i < n; i++)
    {
        out[i] = std::sqrt(in[i]);
    }
}

/*
 * @brief
 * Mass and momentum update of a batch of simple leaves of the same level, that all step in this sub-step.
 * The edge fluxes are computed for all cells of the batch at once, in loops over the cells (lanes) without branches, so
 * that the compiler can use vector instructions (SSE/AVX). Both the normal flux and the reuse of the stored flux of a
 * neighbor that skips the timestep (local timestepping) are computed, and selected per cell. The arithmetic is the same
 * as in FFLeafFlux, operation by operation, including the conversions between float and double, so the results are
 * identical. The update of the cells (friction and velocity, GetDUDT) is done per cell with the general functions.
 */

static const int FF_LEAFBATCH = 8;

//the loops over the cells of a batch only vectorize when the compiler may assume that floating point operations do not
//trap and do not set errno. This is set for the batch functions only (the values are the same, only errno and the
//floating point exception flags are not maintained). The global flag -fno-math-errno is not used: it changes the
//results of other parts of the model.
//The batch functions use their own min, max, fabs and sqrt (the same definitions as std::min and std::max), since
//functions with other optimization options (std::min, std::max) are not inlined into them.
#define FF_LEAFBATCH_VECTORIZE

struct FFLeafBatch
{
    int n = 0;
    int l = 0;
    int r[FF_LEAFBATCH];
    int c[FF_LEAFBATCH];

    //timestep of each cell, as float (flux) and double (cell update)
    float dt[FF_LEAFBATCH];
    double ddt[FF_LEAFBATCH];

    //state of the cells (moved back to tglob with local timestepping)
    float z[FF_LEAFBATCH];
    float h[FF_LEAFBATCH];
    float vx[FF_LEAFBATCH];
    float vy[FF_LEAFBATCH];
    float nm[FF_LEAFBATCH];

    //accumulated flux terms
    float h_add[FF_LEAFBATCH];
    float fx_center[FF_LEAFBATCH];
    float fy_center[FF_LEAFBATCH];
    float sx_av[FF_LEAFBATCH];
    float sy_av[FF_LEAFBATCH];
    float hx1y[FF_LEAFBATCH];
    float hx1z[FF_LEAFBATCH];
    float hx2y[FF_LEAFBATCH];
    float hx2z[FF_LEAFBATCH];
    float hy1y[FF_LEAFBATCH];
    float hy1z[FF_LEAFBATCH];
    float hy2y[FF_LEAFBATCH];
    float hy2z[FF_LEAFBATCH];

    //neighbor of the current edge
    float nz[FF_LEAFBATCH];
    float nh[FF_LEAFBATCH];
    float nvx[FF_LEAFBATCH];
    float nvy[FF_LEAFBATCH];
    float ndt[FF_LEAFBATCH];
    float n12[FF_LEAFBATCH];
    float n34[FF_LEAFBATCH];
    float n14[FF_LEAFBATCH];
    float n15[FF_LEAFBATCH];
    float n16[FF_LEAFBATCH];
    float nsm[FF_LEAFBATCH];
    float nsy[FF_LEAFBATCH];
    float nsz[FF_LEAFBATCH];
    float nss[FF_LEAFBATCH];

    //sources and work arrays of the cell update
    float rain[FF_LEAFBATCH];
    float src[FF_LEAFBATCH];
    float hnf[FF_LEAFBATCH];
    float p43[FF_LEAFBATCH];
    float vxn[FF_LEAFBATCH];
    float vyn[FF_LEAFBATCH];
    float kinfac[FF_LEAFBATCH];
    float dhdt[FF_LEAFBATCH];

    //intermediate values of the edge flux (before and after the square roots)
    float t_hx1[FF_LEAFBATCH];
    float t_zc[FF_LEAFBATCH];
    float t_hc[FF_LEAFBATCH];
    float t_hcb[FF_LEAFBATCH];
    float t_sx[FF_LEAFBATCH];
    float t_hL[FF_LEAFBATCH];
    float t_uL[FF_LEAFBATCH];
    float t_vL[FF_LEAFBATCH];
    float t_hR[FF_LEAFBATCH];
    float t_uR[FF_LEAFBATCH];
    float t_vR[FF_LEAFBATCH];
    float t_gL[FF_LEAFBATCH];
    float t_gR[FF_LEAFBATCH];
    float t_sL[FF_LEAFBATCH];
    float t_sR[FF_LEAFBATCH];

    //stored flux of this cell for the current edge
    float om[FF_LEAFBATCH];
    float oy[FF_LEAFBATCH];
    float oz[FF_LEAFBATCH];
    float os[FF_LEAFBATCH];
};

template<int CA, int CA2, bool SDT, bool HAS13>
FF_LEAFBATCH_VECTORIZE inline void FFLeafBatchEdge(const FFLevelView * views, double tglob, float dx, FFLeafBatch &b)
{
    const bool sdt = SDT;
    const bool has13 = HAS13;
    const int l = b.l;
    const int n = b.n;
    const int dr = CA == 2? CA2 : 0;
    const int dc = CA == 1? CA2 : 0;

    //slots of the stored flux: the side of the neighbor that faces this cell, and the own side
    int i_m, i_y, i_z, i_s;
    GetFluxStoreSlots(CA,-CA2,i_m,i_y,i_z,i_s);
    int j_m, j_y, j_z, j_s;
    GetFluxStoreSlots(CA,CA2,j_m,j_y,j_z,j_s);

    //gather the neighbors
    for(int i = 0; i < n; i++)
    {
        int r2 = b.r[i] + dr;
        int c2 = b.c[i] + dc;
        b.nz[i] = FFV(views[l],0,r2,c2);
        b.nh[i] = FFV(views[l],4,r2,c2);
        b.nvx[i] = FFV(views[l],5,r2,c2);
        b.nvy[i] = FFV(views[l],6,r2,c2);
        b.ndt[i] = has13? FFV(views[l],13,r2,c2) : 0.0f;
        if(sdt)
        {
            b.n12[i] = FFV(views[l],12,r2,c2);
            b.n34[i] = FFV(views[l],34,r2,c2);
            b.n14[i] = FFV(views[l],14,r2,c2);
            b.n15[i] = FFV(views[l],15,r2,c2);
            b.n16[i] = FFV(views[l],16,r2,c2);
            b.nsm[i] = FFV(views[l],i_m,r2,c2);
            b.nsy[i] = FFV(views[l],i_y,r2,c2);
            b.nsz[i] = FFV(views[l],i_z,r2,c2);
            b.nss[i] = FFV(views[l],i_s,r2,c2);
        }else
        {
            b.n12[i] = 0.0f;
            b.n34[i] = 1.0f;
            b.n14[i] = 0.0f;
            b.n15[i] = 0.0f;
            b.n16[i] = 0.0f;
            b.nsm[i] = 0.0f;
            b.nsy[i] = 0.0f;
            b.nsz[i] = 0.0f;
            b.nss[i] = 0.0f;
        }
    }

    const float dy = dx;
    const float ca2f = (float)(CA2);

    for(int i = 0; i < n; i++)
    {
        const float h = b.h[i];
        const float vx = b.vx[i];
        const float vy = b.vy[i];
        const float z = b.z[i];
        const float _dt = b.dt[i];

        float dxh = 0.5*(ffb_fabs(dy) + ffb_fabs(dx));

        //normal flux
        float z_x1 = b.nz[i];
        float h_x1 = b.nh[i];
        float vx_x1 = b.nvx[i];
        float vy_x1 = b.nvy[i];

        float dtlo = HAS13? ffb_max(_dt,b.ndt[i]) : _dt;

        //go back in time a bit for the neighbor (without local timestepping the fraction is 0, and nothing changes)
        float dt_frac_r = SDT? (float)(ffb_min(1.0,ffb_max(0.0,(b.n12[i]-tglob))/ffb_max(1e-12f,b.n34[i]))) : 0.0f;
        float h_x1_b = ffb_max(0.0f,h_x1-b.n34[i] * b.n14[i] * dt_frac_r);
        float vx_x1_b = vx_x1 - b.n34[i]*b.n15[i] * dt_frac_r;
        float vy_x1_b = vy_x1 - b.n34[i]*b.n16[i] * dt_frac_r;
        h_x1 = SDT? h_x1_b : h_x1;
        vx_x1 = SDT? vx_x1_b : vx_x1;
        vy_x1 = SDT? vy_x1_b : vy_x1;

        float zc_x1 = z_x1 < -99995? z : z_x1;

        float h_corr_x1 =  ffb_max(0.0f,(h_x1 - ffb_max(0.0f,z - zc_x1)));
        float h_corr_x1b =  ffb_max(0.0f,(h - ffb_max(0.0f,zc_x1-z)));

        float dxh_v = dxh;
        float vmax = 1.0 * dxh_v/ffb_max(1e-6f,ffb_max(dtlo,_dt));

        vx_x1 = ffb_min(vmax,ffb_max(-vmax,vx_x1));
        vy_x1 = ffb_min(vmax,ffb_max(-vmax,vy_x1));
        float zh = z + h;
        float zh_x1 =ffb_min(1.0f,h_x1/ffb_max(0.0001f,h)) * (zc_x1 + h_x1) + (1.0f-ffb_min(1.0f,h_x1/ffb_max(0.0001f,h)))*ffb_min(zh,zc_x1 + h_x1);

        float sx_zh_x1 =ca2f*ffb_min((float)(0.5),ffb_max((float)(-0.5),(float)((zh_x1-zh)/dxh)));

        float sx_zh = ffb_min(1.0f,ffb_max(-1.0f,sx_zh_x1));

        float vxh = ffb_min(vmax,ffb_max(-vmax,vx));
        float vyh = ffb_min(vmax,ffb_max(-vmax,vy));

        if(CA == 2)
        {
            float temp = vy_x1;
            vy_x1 = vx_x1;
            vx_x1= temp;

            temp = vyh;
            vyh = vxh;
            vxh = temp;
        }

        //HLL flux (see F_HLL2FL), left and right depend on the side of the edge
        float h_L = CA2 == 1? h_corr_x1b : h_corr_x1;
        float u_L = CA2 == 1? vxh : vx_x1;
        float v_L = CA2 == 1? vyh : vy_x1;
        float h_R = CA2 == 1? h_corr_x1 : h_corr_x1b;
        float u_R = CA2 == 1? vx_x1 : vxh;
        float v_R = CA2 == 1? vy_x1 : vyh;

        float grav_h_L = GRAV*h_L;
        float grav_h_R = GRAV*h_R;

        b.t_hx1[i] = h_x1;
        b.t_zc[i] = zc_x1;
        b.t_hc[i] = h_corr_x1;
        b.t_hcb[i] = h_corr_x1b;
        b.t_sx[i] = sx_zh;
        b.t_hL[i] = h_L;
        b.t_uL[i] = u_L;
        b.t_vL[i] = v_L;
        b.t_hR[i] = h_R;
        b.t_uR[i] = u_R;
        b.t_vR[i] = v_R;
        b.t_gL[i] = grav_h_L;
        b.t_gR[i] = grav_h_R;
    }

    ffb_sqrt_n(b.t_gL,b.t_sL,n);
    ffb_sqrt_n(b.t_gR,b.t_sR,n);

    for(int i = 0; i < n; i++)
    {
        const float h = b.h[i];
        const float z = b.z[i];
        const float _dt = b.dt[i];

        float dx_w = ffb_min(ffb_fabs(dy),ffb_fabs(dx));

        //reuse of the stored flux of a neighbor that skips this timestep
        bool reuse = sdt && (b.ndt[i] < 1e-12f);
        float m_in = -b.nsm[i];
        float f_ye = b.nsy[i];
        float f_ze = b.nsz[i];
        float s_e = b.nss[i];
        float h_add_r = b.h_add[i];
        h_add_r += dx_w * m_in * _dt/ffb_max(1e-12f,dx);
        float z_nb_e = b.nz[i];
        float h_star_e = ffb_max(0.0f,h - ffb_max(0.0f,z_nb_e - z));
        float f_hr_e = 0.5f * GRAV * (h*h - h_star_e*h_star_e);

        float z_x1 = b.nz[i];
        float h_x1 = b.t_hx1[i];
        float zc_x1 = b.t_zc[i];
        float h_corr_x1 = b.t_hc[i];
        float h_corr_x1b = b.t_hcb[i];
        float sx_zh = b.t_sx[i];
        float h_L = b.t_hL[i];
        float u_L = b.t_uL[i];
        float v_L = b.t_vL[i];
        float h_R = b.t_hR[i];
        float u_R = b.t_uR[i];
        float v_R = b.t_vR[i];
        float grav_h_L = b.t_gL[i];
        float grav_h_R = b.t_gR[i];
        float sqrt_grav_h_L = b.t_sL[i];
        float sqrt_grav_h_R = b.t_sR[i];

        float q_R = u_R*h_R;
        float q_L = u_L*h_L;

        float sc1 = ffb_min((float)(u_L - sqrt_grav_h_L),(float)(u_R - sqrt_grav_h_R));
        float sc2 = ffb_max((float)(u_L + sqrt_grav_h_L),(float)(u_R + sqrt_grav_h_R));
        float tmp = 1.0/ffb_max((float)0.1,(float)(sc2-sc1));
        float t1 = (ffb_min((float)(sc2),(float)(0.)) - ffb_min((float)(sc1),(float)(0.)))*tmp;
        float t2 = 1.0 - t1;
        float t3_1 = ffb_fabs((float)(sc1));
        float t3_2 = ffb_fabs((float)(sc2));
        float t3 =(sc2* t3_1 - sc1* t3_2)*0.5*tmp;

        float hll_x = t1*q_R + t2*q_L - t3*(h_R - h_L);
        float hll_y = t1*(q_R*u_R + grav_h_R*h_R*0.5) + t2*(q_L*u_L + grav_h_L*h_L*0.5) - t3*(q_R - q_L);
        float hll_z = t1*q_R*v_R + t2*q_L*v_L - t3*(h_R*v_R - h_L*v_L);
        bool no_bed = z_x1 < -99995;
        hll_x = no_bed? 0.0f : hll_x;
        hll_y = no_bed? 0.0f : hll_y;
        hll_z = no_bed? 0.0f : hll_z;

        //positivity limit per edge (see MomentumFluxGet)
        float C = 0.25;
        float tx = _dt/(dx);
        float flux_x1 = (float)(tx*(- ca2f*hll_x));

        float h_lim = h;
        float h_lim_x1 = h_x1;
        float dt_x1 = (SDT && b.ndt[i] > 1e-12f)? b.ndt[i] : _dt;
        float rate_x1 = flux_x1/ffb_max(1e-12f,(float)(_dt));
        float size_ratio = ffb_fabs(dy)/ffb_max(1e-12f,ffb_fabs(dx));
        rate_x1 = ffb_max(-h_lim * C/ffb_max(1e-12f,(float)(_dt)),ffb_min(h_lim_x1 * size_ratio * C/ffb_max(1e-12f,dt_x1),rate_x1));
        flux_x1 = rate_x1 * _dt;

        float h_add_f = b.h_add[i];
        h_add_f += 1.0*dx_w *(flux_x1);

        float f_centre = 0.5 * GRAV*((z+h) - (z<zc_x1?ffb_min(zc_x1,z + h) : ffb_min(z,zc_x1 + h_x1)))*(h_corr_x1 + h_corr_x1b);
        float f_hr = 0.5f * GRAV * (h*h - h_corr_x1b*h_corr_x1b);

        float w_e = dx_w/ffb_max(1e-12f,dx);

        //select the flux of this edge (all values are computed first, the selection itself does no arithmetic, so the
        //loop has no branches)
        b.h_add[i] = reuse? h_add_r : h_add_f;
        float my_r = f_ye + f_hr_e;
        float my_f = hll_y + f_hr;
        float my = reuse? my_r : my_f;
        float mz = reuse? f_ze : hll_z;
        float ms = reuse? s_e : sx_zh;
        if(CA == 1)
        {
            float fxc = b.fx_center[i] + dx_w * f_centre;
            b.fx_center[i] = reuse? b.fx_center[i] : fxc;
            b.sx_av[i] += dx_w*ms;
            if(CA2 == 1)
            {
                b.hx2y[i] = b.hx2y[i] + dx_w * my;
                b.hx2z[i] = b.hx2z[i] + dx_w * mz;
            }else
            {
                b.hx1y[i] = b.hx1y[i] + dx_w * my;
                b.hx1z[i] = b.hx1z[i] + dx_w * mz;
            }
        }else
        {
            float fyc = b.fy_center[i] + dx_w * f_centre;
            b.fy_center[i] = reuse? b.fy_center[i] : fyc;
            b.sy_av[i] += dx_w*ms;
            if(CA2 == 1)
            {
                b.hy2y[i] = b.hy2y[i] + dx_w * my;
                b.hy2z[i] = b.hy2z[i] + dx_w * mz;
            }else
            {
                b.hy1y[i] = b.hy1y[i] + dx_w * my;
                b.hy1z[i] = b.hy1z[i] + dx_w * mz;
            }
        }

        //stored flux of this edge (the slots were cleared, so the value is 0 + the flux)
        float om = 0.0f;
        float oy = 0.0f;
        float oz = 0.0f;
        float os = 0.0f;
        float om_r = w_e * m_in;
        float om_f = w_e * flux_x1 * dx/ffb_max(1e-12f,_dt);
        float oy_r = w_e * f_ye;
        float oy_f = w_e * hll_y;
        float oz_r = w_e * f_ze;
        float oz_f = w_e * hll_z;
        float os_r = w_e * s_e;
        float os_f = w_e * sx_zh;
        om += reuse? om_r : om_f;
        oy += reuse? oy_r : oy_f;
        oz += reuse? oz_r : oz_f;
        os += reuse? os_r : os_f;
        b.om[i] = om;
        b.oy[i] = oy;
        b.oz[i] = oz;
        b.os[i] = os;
    }

    if(sdt)
    {
        for(int i = 0; i < n; i++)
        {
            FFV(views[l],j_m,b.r[i],b.c[i]) = b.om[i];
            FFV(views[l],j_y,b.r[i],b.c[i]) = b.oy[i];
            FFV(views[l],j_z,b.r[i],b.c[i]) = b.oz[i];
            FFV(views[l],j_s,b.r[i],b.c[i]) = b.os[i];
        }
    }
}

/*
 * @brief
 * Update of the cells of a batch: new water height, friction and velocity (see FFLeafMassMomentum, GetDHDT, GetDUDT,
 * GetKinematicWeight and GetKinematicVelocity), the same arithmetic per cell, in loops without branches.
 * The power functions are evaluated per cell with the same calls as in GetDUDT and GetKinematicVelocity.
 */
FF_LEAFBATCH_VECTORIZE inline void FFLeafBatchUpdate(const FFLevelView * views, double tglob, float dx, float rain_fac, float src_fac, float kinematic_frac, bool has_src, FFLeafBatch &b)
{
    const int l = b.l;
    const int n = b.n;
    const bool sdt = views[l].f[21] != nullptr;

    //new water height
    for(int i = 0; i < n; i++)
    {
        const double _dt = b.ddt[i];
        float h = b.h[i];
        float h_add = b.h_add[i]/dx;
        b.sx_av[i] = b.sx_av[i]/dx;
        b.sy_av[i] = b.sy_av[i]/dx;

        double raindhdt = rain_fac * b.rain[i]/(3600000.0);
        double raindhdt_s = raindhdt + src_fac * b.src[i]/(3600000.0);
        raindhdt = has_src? raindhdt_s : raindhdt;

        //GetDHDT(float rain, float h_rate)
        float rain_f = (float)(raindhdt);
        float h_rate = (float)(h_add/(_dt));
        double dhdt = (double)(rain_f + h_rate);

        double hn = h + dhdt * _dt;
        hn= ffb_min(1e4,ffb_max(0.0,hn));
        hn = (ffb_fabs(hn) <= DBL_MAX)? hn : 0.0;

        b.dhdt[i] = (float)(dhdt);
        b.hnf[i] = (float)(hn);
    }

    //friction term (the power function per cell, the same call as in GetDUDT)
    for(int i = 0; i < n; i++)
    {
        b.p43[i] = GetDUDTPow43(b.hnf[i]);
    }

    //the square roots of the velocity update (see below)
    for(int i = 0; i < n; i++)
    {
        const float vx = b.vx[i];
        const float vy = b.vy[i];
        const float eps_h = 0.0001f;
        float hn_d = ffb_max(0.0f,(float)(b.hnf[i]));
        float h4 = hn_d*hn_d*hn_d*hn_d;
        b.t_gL[i] = (float)(vx * vx + vy * vy);
        b.t_gR[i] = h4 + ffb_max(h4,eps_h*eps_h*eps_h*eps_h);
    }
    ffb_sqrt_n(b.t_gL,b.t_sL,n);
    ffb_sqrt_n(b.t_gR,b.t_sR,n);

    //velocity from the discharge (see GetDUDT)
    for(int i = 0; i < n; i++)
    {
        const double _dt = b.ddt[i];
        const float h = b.h[i];
        const float vx = b.vx[i];
        const float vy = b.vy[i];
        const float nm = b.nm[i];
        const float hn = b.hnf[i];

        float tx = _dt/dx;
        float qxn = h * vx - (tx/dx)*(b.hx2y[i] - b.hx1y[i]) - (tx/dx)*(b.hy2z[i] - b.hy1z[i]);
        float qyn = h * vy - (tx/dx)*(b.hx2z[i] - b.hx1z[i]) - (tx/dx)*(b.hy2y[i] - b.hy1y[i]);

        float vsq = b.t_sL[i];
        float nsq1 = (0.001+nm)*(0.001+nm)*GRAV/ffb_max(0.01f,b.p43[i]);
        float nsq = nsq1*vsq*_dt;

        const float eps_h = 0.0001f;
        float hn_d = ffb_max(0.0f,(float)(hn));
        float h4 = hn_d*hn_d*hn_d*hn_d;
        float h_div = b.t_sR[i]/(1.41421356f * ffb_max(1e-12f,hn_d));
        float vxn_w = (float)((qxn/(1.0f+nsq)))/h_div;
        float vyn_w = (float)((qyn/(1.0f+nsq)))/h_div;
        bool wet = hn_d > 1e-12f;
        b.vxn[i] = wet? vxn_w : 0.0f;
        b.vyn[i] = wet? vyn_w : 0.0f;

        //GetKinematicWeight
        float threshold = ffb_min(0.1f,0.01f * dx);
        float kin_base = ffb_max(0.0f,(threshold - hn) / (0.025f * dx));
        float kinfac = (hn < threshold)? kin_base : 0.0f;
        float h_kin = kinematic_frac * dx;
        float kin_frac = ffb_max(kinfac,ffb_min(1.0f,ffb_max(0.0f,(2.0f * h_kin - hn)/ffb_max(1e-9f,h_kin))));
        kinfac = (kinematic_frac > 0.0f)? kin_frac : kinfac;
        b.kinfac[i] = ffb_min(1.0f,kinfac);
    }

    //thin flow towards the kinematic wave velocity, only for the cells that need it (see GetKinematicVelocity)
    for(int i = 0; i < n; i++)
    {
        float kinfac = b.kinfac[i];
        if(kinfac > 0.0f)
        {
            LSMVector2 v_kin = GetKinematicVelocity(b.nm[i],b.hnf[i],b.sx_av[i],b.sy_av[i]);
            b.vxn[i] = kinfac * v_kin.x + b.vxn[i]*(1.0f-kinfac);
            b.vyn[i] = kinfac * v_kin.y + b.vyn[i]*(1.0f-kinfac);
        }
    }

    //limits and the new velocity
    for(int i = 0; i < n; i++)
    {
        const double _dt = b.ddt[i];
        const float vx = b.vx[i];
        const float vy = b.vy[i];

        float vxn = ffb_min(25.0f,ffb_max(-25.0f,b.vxn[i]));
        float vyn = ffb_min(25.0f,ffb_max(-25.0f,b.vyn[i]));
        //std::isnormal: not zero, subnormal, infinite or nan
        bool normal_x = ffb_fabs(vxn) >= FLT_MIN && ffb_fabs(vxn) <= FLT_MAX;
        bool normal_y = ffb_fabs(vyn) >= FLT_MIN && ffb_fabs(vyn) <= FLT_MAX;
        vxn = normal_x? vxn : 0.0f;
        vyn = normal_y? vyn : 0.0f;

        //LSMVector2((vxn-vx)/_dt, (vyn-vy)/_dt)
        float dudt_x = (float)((vxn-vx)/_dt);
        float dudt_y = (float)((vyn-vy)/_dt);

        b.vxn[i] = vx + _dt * dudt_x;
        b.vyn[i] = vy + _dt * dudt_y;
        b.sx_av[i] = dudt_x;
        b.sy_av[i] = dudt_y;
    }

    //write the new state
    for(int i = 0; i < n; i++)
    {
        const int r = b.r[i];
        const int c = b.c[i];
        FFV(views[l],7,r,c) = b.hnf[i];
        FFV(views[l],8,r,c) = b.vxn[i];
        FFV(views[l],9,r,c) = b.vyn[i];

        if(sdt)
        {
            FFV(views[l],35,r,c) = b.dhdt[i];
            FFV(views[l],36,r,c) = b.sx_av[i];
            FFV(views[l],37,r,c) = b.sy_av[i];
            FFV(views[l],33,r,c) = tglob + FFV(views[l],13,r,c);
            FFV(views[l],46,r,c) = FFV(views[l],13,r,c);
        }
    }
}

inline void FFLeafBatchMassMomentum(const FFLevelView * views, double tglob, float dx, float rain_fac, float src_fac, float kinematic_frac, FFLeafBatch &b)
{
    const int l = b.l;
    const int n = b.n;
    const bool sdt = views[l].f[21] != nullptr;
    const bool has13 = views[l].f[13] != nullptr;

    for(int i = 0; i < n; i++)
    {
        const int r = b.r[i];
        const int c = b.c[i];
        b.z[i] = FFV(views[l],0,r,c);
        float h = FFV(views[l],4,r,c);
        float vx = FFV(views[l],5,r,c);
        float vy = FFV(views[l],6,r,c);
        b.nm[i] = FFV(views[l],3,r,c);
        if(sdt)
        {
            float dt_frac_r = ffb_min(1.0,ffb_max(0.0,(FFV(views[l],12,r,c)-tglob))/ffb_max(1e-12f,FFV(views[l],34,r,c)));
            h = ffb_max(0.0f, h - FFV(views[l],34,r,c)* FFV(views[l],14,r,c) * dt_frac_r);
            vx -= FFV(views[l],34,r,c)*FFV(views[l],15,r,c) * dt_frac_r;
            vy -= FFV(views[l],34,r,c)*FFV(views[l],16,r,c) * dt_frac_r;

            if(views[l].f[51] != nullptr && views[l].f[52] != nullptr)
            {
                FFV(views[l],51,r,c) -= FFV(views[l],52,r,c) * dt_frac_r;
                FFV(views[l],52,r,c) = 0.0;
            }
        }
        b.h[i] = h;
        b.vx[i] = vx;
        b.vy[i] = vy;
        b.rain[i] = FFV(views[l],10,r,c);
        b.src[i] = views[l].f[50] != nullptr? FFV(views[l],50,r,c) : 0.0f;
        b.h_add[i] = 0.0f;
        b.fx_center[i] = 0.0f;
        b.fy_center[i] = 0.0f;
        b.sx_av[i] = 0.0f;
        b.sy_av[i] = 0.0f;
        b.hx1y[i] = 0.0f;
        b.hx1z[i] = 0.0f;
        b.hx2y[i] = 0.0f;
        b.hx2z[i] = 0.0f;
        b.hy1y[i] = 0.0f;
        b.hy1z[i] = 0.0f;
        b.hy2y[i] = 0.0f;
        b.hy2z[i] = 0.0f;
    }

    //the four edges, in the order of the general function
    if(sdt && has13)
    {
        FFLeafBatchEdge<1,1,true,true>(views,tglob,dx,b);
        FFLeafBatchEdge<1,-1,true,true>(views,tglob,dx,b);
        FFLeafBatchEdge<2,1,true,true>(views,tglob,dx,b);
        FFLeafBatchEdge<2,-1,true,true>(views,tglob,dx,b);
    }else if(sdt)
    {
        FFLeafBatchEdge<1,1,true,false>(views,tglob,dx,b);
        FFLeafBatchEdge<1,-1,true,false>(views,tglob,dx,b);
        FFLeafBatchEdge<2,1,true,false>(views,tglob,dx,b);
        FFLeafBatchEdge<2,-1,true,false>(views,tglob,dx,b);
    }else if(has13)
    {
        FFLeafBatchEdge<1,1,false,true>(views,tglob,dx,b);
        FFLeafBatchEdge<1,-1,false,true>(views,tglob,dx,b);
        FFLeafBatchEdge<2,1,false,true>(views,tglob,dx,b);
        FFLeafBatchEdge<2,-1,false,true>(views,tglob,dx,b);
    }else
    {
        FFLeafBatchEdge<1,1,false,false>(views,tglob,dx,b);
        FFLeafBatchEdge<1,-1,false,false>(views,tglob,dx,b);
        FFLeafBatchEdge<2,1,false,false>(views,tglob,dx,b);
        FFLeafBatchEdge<2,-1,false,false>(views,tglob,dx,b);
    }

    FFLeafBatchUpdate(views,tglob,dx,rain_fac,src_fac,kinematic_frac,views[l].f[50] != nullptr,b);
    b.n = 0;
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif // FULLFLOOD_LEAFPATH_H
