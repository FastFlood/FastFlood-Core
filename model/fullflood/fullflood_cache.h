#ifndef FULLFLOOD_CACHE_H
#define FULLFLOOD_CACHE_H

#include <map>

/*
 * Dynamic subgrid cache (on-the-fly subgrid) of supercells
 *
 * A supercell is cached when the last outer timestep showed that its subcells evolve as one: their water levels all
 * shifted by about the same amount, and their velocities as well. The cached supercell then keeps the water surface and
 * velocity pattern of its subcells, and only a uniform level shift and velocity shift are computed, with the timestep of
 * the supercell (see GetCacheBlockState and DoMassMomentumCachedSuperCell). This is a subgrid method of which the
 * subgrid relations (storage, edge conveyance, friction, terrain force) come from the fine solution itself at the moment
 * of caching, instead of from tables computed beforehand.
 *
 * Making and releasing a cache does not change the state of any subcell: at the moment of caching the shifts are zero,
 * and at release the subcells get exactly the state that was used for the edge fluxes. So there are no jumps in water
 * level, velocity or fluxes at either transition, and the output keeps the full detail of the subcells.
 *
 * A cache is released when the assumption no longer holds: the level rises or falls faster than allowed (a wave inside
 * the supercell), the velocity or level drifted far from the moment of caching, the wet area changed a lot, or the
 * supercell (almost) ran dry. After a release, the supercell is active for at least one outer timestep before it can be
 * cached again, so that the fine solution can update the pattern.
 */

inline int GetMaxSubGridLevelGT(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int gt)
{
    if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
    {
      return l;
    }
    if(l >= gt)
    {
        return l;
    }
    if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
    {
        int maxl = l;
        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
                maxl = std::max(maxl,GetMaxSubGridLevelGT(flowstates,r * 3 + r2,c*3 + c2,l+1, gt));
            }
        }
        return maxl;
    }else{
      return l;
    }
}

//total water height, x and y velocity at finest-level pixel (r1,c1) of an active (not cached) part of the grid
//(cells that are not a leaf hold no water, so the sum over the levels is the value of the leaf)
inline void GetPixelState(std::vector<std::vector<GeoMapf *>> &flowstates, int r1, int c1, float &h, float &ux, float &uy)
{
    h = 0.0;
    ux = 0.0;
    uy = 0.0;
    int r3 = r1*3;
    int c3 = c1*3;
    for(int i = flowstates.size() -1; i > -1 ; i--)
    {
        r3 = r3/3;
        c3 = c3/3;
        if(r3 < flowstates[i][0]->nrRows() && c3 < flowstates[i][0]->nrCols())
        {
            h += flowstates[i][4]->data[r3][c3];
            ux += flowstates[i][5]->data[r3][c3];
            uy += flowstates[i][6]->data[r3][c3];
        }
    }
}

/*
 * @brief
 * Do two neighboring wet subcells (bed z, water height h) belong to the same body of water for the cache?
 * Their water levels must differ by less than half the smaller water height. A change of level then travels between them
 * as a pressure wave, as the shift assumes. A thin film running down a slope (sheet flow from rain, with a step in water
 * level between cells larger than its depth) is not part of the river or lake next to it: raising the river level does not
 * raise the film, so the film must not shift with the river (it is frozen instead).
 */
inline bool CacheLevelsConnected(float z1, float h1, float z2, float h2)
{
    return std::fabs((z1 + h1) - (z2 + h2)) <= 0.5f * std::min(h1,h2);
}

/*
 * @brief
 * Make the cache of supercell (r,c) from the current state of its subcells (see GetCacheBlockState for the storage).
 * The wet subcells are grouped into connected bodies of water (through wet neighbors inside the supercell with about the
 * same water level, see CacheLevelsConnected). The largest (by volume) is the pool that shifts, the others are frozen.
 * max_rate is the largest rate of level change (m/s) for which the pattern was found to hold, max_dl and max_du the
 * largest level and velocity shift (see CheckCacheShiftPattern).
 * With stream, the cache is made in stream mode: the pool is the connected wet body with the largest discharge (wet
 * neighbors are connected whatever their levels, the water flows from one to the next), and max_rate and max_dl are the
 * largest rate of change and change of the scale factor (see CheckCacheStreamPattern).
 */
inline void MakeSuperCellCache(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx, float max_rate, float max_dl, float max_du, bool stream = false)
{
    //collect the subcells
    struct FFCacheLeaf
    {
        int l, r, c;
        float a, z, h, vx, vy;
        bool valid;
    };
    std::vector<FFCacheLeaf> leaves;
    std::map<long long,int> index;
    ForEachSubCell(r,c,0,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        FFCacheLeaf lf;
        lf.l = l2;
        lf.r = r2;
        lf.c = c2;
        lf.a = dy*dy;
        lf.z = flowstates[l2][0]->data[r2][c2];
        lf.valid = !pcr::isMV(lf.z);
        lf.h = lf.valid? flowstates[l2][4]->data[r2][c2] : 0.0f;
        lf.vx = flowstates[l2][5]->data[r2][c2];
        lf.vy = flowstates[l2][6]->data[r2][c2];
        index[(((long long)(l2)) << 42) + (((long long)(r2)) << 21) + ((long long)(c2))] = (int)(leaves.size());
        leaves.push_back(lf);
    });
    int n = (int)(leaves.size());

    //neighbors inside the supercell
    std::vector<std::vector<int>> nb(n);
    for(int i = 0; i < n; i++)
    {
        if(!leaves[i].valid)
        {
            continue;
        }
        int l2 = leaves[i].l;
        int r2 = leaves[i].r;
        int c2 = leaves[i].c;
        float dy = std::fabs(dx)/((float)(std::pow(3.0,l2)));
        auto nblambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            int div = 1;
            for(int k = 0; k < l3; k++)
            {
                div *= 3;
            }
            if(r3 < 0 || c3 < 0 || r3/div != r || c3/div != c)
            {
                return;
            }
            auto it = index.find((((long long)(l3)) << 42) + (((long long)(r3)) << 21) + ((long long)(c3)));
            if(it != index.end() && leaves[it->second].valid)
            {
                nb[i].push_back(it->second);
            }
        };
        ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2,c2+1,l2,1,0,false, nblambda,1,1);
        ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2,c2-1,l2,-1,0,false, nblambda,1,-1);
        ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2+1,c2,l2,0,1,false, nblambda,2,1);
        ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2-1,c2,l2,0,-1,false, nblambda,2,-1);
    }

    //connected bodies of water, the largest is the pool
    std::vector<int> comp(n,-1);
    std::vector<double> comp_vol;
    for(int i = 0; i < n; i++)
    {
        if(!leaves[i].valid || !(leaves[i].h > FF_CACHE_HWET) || comp[i] > -1)
        {
            continue;
        }
        int id = (int)(comp_vol.size());
        double v = 0.0;
        std::vector<int> stack = {i};
        comp[i] = id;
        while(!stack.empty())
        {
            int k = stack.back();
            stack.pop_back();
            v += leaves[k].a * leaves[k].h * (stream? std::sqrt(leaves[k].vx*leaves[k].vx + leaves[k].vy*leaves[k].vy) : 1.0f);
            for(int j : nb[k])
            {
                if(comp[j] < 0 && leaves[j].h > FF_CACHE_HWET && (stream || CacheLevelsConnected(leaves[k].z,leaves[k].h,leaves[j].z,leaves[j].h)))
                {
                    comp[j] = id;
                    stack.push_back(j);
                }
            }
        }
        comp_vol.push_back(v);
    }
    int pool = -1;
    for(int i = 0; i < (int)(comp_vol.size()); i++)
    {
        if(pool < 0 || comp_vol[i] > comp_vol[pool])
        {
            pool = i;
        }
    }

    double a_valid = 0.0;
    double a_wet = 0.0;
    double vol = 0.0;
    double S_pool = 0.0;
    for(int i = 0; i < n; i++)
    {
        FFCacheLeaf &lf = leaves[i];
        float &s = flowstates[lf.l][7]->data[lf.r][lf.c];
        float &u0x = flowstates[lf.l][8]->data[lf.r][lf.c];
        float &u0y = flowstates[lf.l][9]->data[lf.r][lf.c];
        if(!lf.valid)
        {
            s = FF_CACHE_SBLOCKED;
            u0x = 0.0;
            u0y = 0.0;
            continue;
        }
        a_valid += lf.a;
        vol += lf.a * std::max(0.0f,lf.h);
        if(stream)
        {
            //stream mode: the pool stores its depth h0, everything else is dry or frozen
            if(lf.h > FF_CACHE_HWET && comp[i] == pool)
            {
                s = lf.h;
                u0x = lf.vx;
                u0y = lf.vy;
                a_wet += lf.a;
                S_pool += lf.a * lf.h;
            }else if(lf.h > FF_CACHE_HWET)
            {
                s = FF_CACHE_SBLOCKED;
                u0x = lf.h;
                u0y = FF_CACHE_FROZEN;
            }else
            {
                s = 0.0;
                u0x = 0.0;
                u0y = 0.0;
            }
            continue;
        }
        if(lf.h > FF_CACHE_HWET && comp[i] == pool)
        {
            //pool: the water height is the level shift above -h
            s = -lf.h;
            u0x = lf.vx;
            u0y = lf.vy;
            a_wet += lf.a;
        }else if(lf.h > FF_CACHE_HWET)
        {
            //not connected to the pool: frozen
            s = FF_CACHE_SBLOCKED;
            u0x = lf.h;
            u0y = FF_CACHE_FROZEN;
        }else
        {
            //dry: gets wet when the water level of its highest neighbor in the pool rises above its bed
            float level_nb = -1e30f;
            for(int j : nb[i])
            {
                if(comp[j] == pool && pool > -1)
                {
                    level_nb = std::max(level_nb,leaves[j].z + leaves[j].h);
                }
            }
            s = level_nb > -1e29f? std::max(0.0f,lf.z - level_nb) : FF_CACHE_SBLOCKED;
            u0x = 0.0;
            u0y = 0.0;
        }
    }

    float hbar = (float)(vol/std::max(1e-12,a_valid));
    float fw = (float)(a_wet/std::max(1e-12,a_valid));

    flowstates[0][17]->data[r][c] = stream? 2.0f : 1.0f;
    flowstates[0][4]->data[r][c] = hbar;
    flowstates[0][7]->data[r][c] = hbar;
    flowstates[0][5]->data[r][c] = 0.0;
    flowstates[0][6]->data[r][c] = 0.0;
    flowstates[0][8]->data[r][c] = 0.0;
    flowstates[0][9]->data[r][c] = 0.0;
    flowstates[0][53]->data[r][c] = stream? 1.0f : 0.0f;
    flowstates[0][54]->data[r][c] = stream? 1.0f : 0.0f;
    flowstates[0][55]->data[r][c] = fw;
    flowstates[0][56]->data[r][c] = fw;
    flowstates[0][18]->data[r][c] = (float)(a_valid);
    flowstates[0][19]->data[r][c] = max_dl;
    flowstates[0][20]->data[r][c] = stream? 1.0f : 0.0f;
    flowstates[0][49]->data[r][c] = stream? (float)(S_pool) : max_du;
    flowstates[0][57]->data[r][c] = max_rate;
    if(HasCacheTilt(flowstates))
    {
        flowstates[0][58]->data[r][c] = 0.0;
        flowstates[0][59]->data[r][c] = 0.0;
        flowstates[0][60]->data[r][c] = 0.0;
    }

    if(flowstates[0][21] != nullptr)
    {
        //no time history yet (the time of all cells is reset at the start of each outer timestep)
        flowstates[0][13]->data[r][c] = 0.0;
        flowstates[0][14]->data[r][c] = 0.0;
        flowstates[0][15]->data[r][c] = 0.0;
        flowstates[0][16]->data[r][c] = 0.0;
        flowstates[0][35]->data[r][c] = 0.0;
        flowstates[0][36]->data[r][c] = 0.0;
        flowstates[0][37]->data[r][c] = 0.0;
        flowstates[0][34]->data[r][c] = 0.0;
        flowstates[0][46]->data[r][c] = 0.0;
    }
}

//rebuild the water height and velocity of all subcells of cached supercell (r,c) from the current supercell state
//(for output, grid adaptation, statistics and the channel exchange; the solver itself always rebuilds on the fly)
inline void MaterializeSuperCellCache(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx)
{
    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,0.0,false);
    ForEachSubCell(r,c,0,flowstates,dx,[&bs](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            return;
        }
        float h, vx, vy;
        GetCacheLeafState(flowstates,l2,r2,c2,bs,h,vx,vy);
        flowstates[l2][4]->data[r2][c2] = h;
        flowstates[l2][5]->data[r2][c2] = vx;
        flowstates[l2][6]->data[r2][c2] = vy;
    });
}

/*
 * @brief
 * Take changes made to the subcells of a cached supercell from outside the 2D solver (the channel exchange) into the
 * supercell state: the volume and momentum of the subcells give the new level and velocity shift.
 * The subcells must have been rebuilt (MaterializeSuperCellCache) before these changes were made.
 */
inline void FoldSuperCellCache(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx)
{
    double vol = 0.0;
    double mx = 0.0;
    double my = 0.0;
    double s_min = 1e30;
    double vol_frozen = 0.0;
    ForEachSubCell(r,c,0,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            return;
        }
        double a = dy*dy;
        float h = flowstates[l2][4]->data[r2][c2];
        vol += a * h;
        if(IsCacheLeafFrozen(flowstates,l2,r2,c2))
        {
            //a change to frozen water goes to the pool
            vol_frozen += a * flowstates[l2][8]->data[r2][c2];
            return;
        }
        mx += a * h * flowstates[l2][5]->data[r2][c2];
        my += a * h * flowstates[l2][6]->data[r2][c2];
        s_min = std::min(s_min,(double)(flowstates[l2][7]->data[r2][c2]));
    });
    vol = std::max(vol,vol_frozen);
    double vol_pool = vol - vol_frozen;

    double a_valid = flowstates[0][18]->data[r][c];
    if(IsCacheStreamMode(flowstates,r,c))
    {
        //stream mode: the scale factor follows from the pool volume, the velocities from the scale factor
        double S = flowstates[0][49]->data[r][c];
        float a = S > 1e-12? (float)(std::pow(vol_pool/S,1.0/FF_CACHE_STREAM_P)) : 0.0f;
        float hbar_s = (float)(vol/std::max(1e-12,a_valid));
        flowstates[0][4]->data[r][c] = hbar_s;
        flowstates[0][7]->data[r][c] = hbar_s;
        flowstates[0][53]->data[r][c] = a;
        flowstates[0][54]->data[r][c] = a;
        return;
    }
    float tx = 0.0f;
    float ty = 0.0f;
    if(HasCacheTilt(flowstates))
    {
        tx = flowstates[0][58]->data[r][c];
        ty = flowstates[0][59]->data[r][c];
    }
    float dl = SolveCacheLevelShift(flowstates,r,c,dx,vol_pool,flowstates[0][53]->data[r][c],s_min,a_valid,tx,ty);

    double px0 = 0.0;
    double py0 = 0.0;
    double a_wet = 0.0;
    ForEachSubCell(r,c,0,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            return;
        }
        float hn = std::max(0.0f,dl + GetCacheTiltAt(tx,ty,l2,r2,c2,r,c) - flowstates[l2][7]->data[r2][c2]);
        if(hn > 0.0f)
        {
            double a = dy*dy;
            a_wet += a;
            px0 += a * hn * flowstates[l2][8]->data[r2][c2];
            py0 += a * hn * flowstates[l2][9]->data[r2][c2];
        }
    });

    float dux = vol_pool > 1e-9? (float)((mx - px0)/vol_pool) : 0.0f;
    float duy = vol_pool > 1e-9? (float)((my - py0)/vol_pool) : 0.0f;
    float hbar = (float)(vol/std::max(1e-12,a_valid));
    float fw = (float)(a_wet/std::max(1e-12,a_valid));

    flowstates[0][4]->data[r][c] = hbar;
    flowstates[0][7]->data[r][c] = hbar;
    flowstates[0][5]->data[r][c] = dux;
    flowstates[0][8]->data[r][c] = dux;
    flowstates[0][6]->data[r][c] = duy;
    flowstates[0][9]->data[r][c] = duy;
    flowstates[0][53]->data[r][c] = dl;
    flowstates[0][54]->data[r][c] = dl;
    flowstates[0][55]->data[r][c] = fw;
    flowstates[0][56]->data[r][c] = fw;
}

//release the cache of supercell (r,c): the subcells get the rebuilt state and are active again
//cooldown is the number of outer timesteps before the supercell can be cached again
inline void ReleaseSuperCellCache(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx, int cooldown = 1)
{
    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,0.0,false);
    ForEachSubCell(r,c,0,flowstates,dx,[&bs](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        float h = 0.0;
        float vx = 0.0;
        float vy = 0.0;
        if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            GetCacheLeafState(flowstates,l2,r2,c2,bs,h,vx,vy);
        }
        flowstates[l2][4]->data[r2][c2] = h;
        flowstates[l2][5]->data[r2][c2] = vx;
        flowstates[l2][6]->data[r2][c2] = vy;
        flowstates[l2][7]->data[r2][c2] = h;
        flowstates[l2][8]->data[r2][c2] = vx;
        flowstates[l2][9]->data[r2][c2] = vy;
    });

    flowstates[0][17]->data[r][c] = 0.0;
    //the supercell is refined, so it holds no water itself
    for(int i = 4; i < 10; i++)
    {
        flowstates[0][i]->data[r][c] = 0.0;
    }
    flowstates[0][53]->data[r][c] = 0.0;
    flowstates[0][54]->data[r][c] = 0.0;
    flowstates[0][55]->data[r][c] = 0.0;
    flowstates[0][56]->data[r][c] = 0.0;
    flowstates[0][18]->data[r][c] = 0.0;
    flowstates[0][19]->data[r][c] = 0.0;
    flowstates[0][49]->data[r][c] = 0.0;
    flowstates[0][57]->data[r][c] = 0.0;
    if(HasCacheTilt(flowstates))
    {
        flowstates[0][58]->data[r][c] = 0.0;
        flowstates[0][59]->data[r][c] = 0.0;
        flowstates[0][60]->data[r][c] = 0.0;
    }
    //wait at least one outer timestep before caching again
    flowstates[0][20]->data[r][c] = (float)(std::max(1,cooldown));
    if(flowstates[0][21] != nullptr)
    {
        flowstates[0][14]->data[r][c] = 0.0;
        flowstates[0][15]->data[r][c] = 0.0;
        flowstates[0][16]->data[r][c] = 0.0;
        flowstates[0][35]->data[r][c] = 0.0;
        flowstates[0][36]->data[r][c] = 0.0;
        flowstates[0][37]->data[r][c] = 0.0;
    }
}

/*
 * @brief
 * Test if supercell (r,c) can be cached: did its subcells evolve as one over the last outer timestep (_dt)?
 * HCache, UXCache and UYCache hold the state at the finest level at the previous check.
 * From that old state, the shift pattern is made (as MakeSuperCellCache does), and the current volume and momentum are
 * put into it. If the result matches the current state of every pixel within the tolerance, the pattern holds:
 * - water height: rms error below crit * mean wet depth + 2 mm
 * - unit discharge: rms error below 2 * crit * rms unit discharge + 0.002 m2/s
 * max_rate returns the rate of level change for which the cache stays valid (see CheckCacheifyUnDo).
 * score returns the largest error relative to its tolerance (below 1 when the pattern holds).
 * max_dl and max_du return the level and velocity shift for which it stays valid: twice what was observed over the last
 * outer timestep, but at least 3 * crit times the mean wet depth and mean velocity (at least 0.25 m/s). Beyond what was
 * observed, the pattern is not tested, so the cache is then released and the pattern renewed.
 */
inline bool CheckCacheShiftPattern(double _dt, std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache, int r, int c, float dx_block, float crit, float &max_rate, float &max_dl, float &max_du, double &score)
{
    int lf = flowstates.size()-1;
    int n = 1;
    for(int i = 0; i < lf; i++)
    {
        n *= 3;
    }
    GeoMapf * Z = flowstates[lf][0];
    int nn = n*n;
    std::vector<float> s(nn,FF_CACHE_SBLOCKED);
    std::vector<float> s_sorted;
    std::vector<float> ho(nn,0.0f), uxo(nn,0.0f), uyo(nn,0.0f), hn(nn,0.0f), uxn(nn,0.0f), uyn(nn,0.0f);
    std::vector<char> valid(nn,0);
    s_sorted.reserve(nn);

    for(int i = 0; i < n; i++)
    {
        for(int j = 0; j < n; j++)
        {
            int r1 = r*n + i;
            int c1 = c*n + j;
            if(r1 < Z->nrRows() && c1 < Z->nrCols() && r1 < HCache->nrRows() && c1 < HCache->nrCols())
            {
                if(!pcr::isMV(Z->data[r1][c1]))
                {
                    int k = i*n + j;
                    valid[k] = 1;
                    ho[k] = HCache->data[r1][c1];
                    uxo[k] = UXCache->data[r1][c1];
                    uyo[k] = UYCache->data[r1][c1];
                    GetPixelState(flowstates,r1,c1,hn[k],uxn[k],uyn[k]);
                }
            }
        }
    }

    //connected bodies of water in the old state, the largest (by volume) is the pool (as in MakeSuperCellCache)
    std::vector<int> comp(nn,-1);
    std::vector<double> comp_vol;
    {
        const int di[4] = {1,-1,0,0};
        const int dj[4] = {0,0,1,-1};
        for(int k0 = 0; k0 < nn; k0++)
        {
            if(!valid[k0] || !(ho[k0] > FF_CACHE_HWET) || comp[k0] > -1)
            {
                continue;
            }
            int id = (int)(comp_vol.size());
            double v = 0.0;
            std::vector<int> stack = {k0};
            comp[k0] = id;
            while(!stack.empty())
            {
                int k = stack.back();
                stack.pop_back();
                v += ho[k];
                int i = k/n;
                int j = k%n;
                for(int d = 0; d < 4; d++)
                {
                    int i2 = i + di[d];
                    int j2 = j + dj[d];
                    if(i2 > -1 && j2 > -1 && i2 < n && j2 < n)
                    {
                        int k2 = i2*n + j2;
                        if(valid[k2] && comp[k2] < 0 && ho[k2] > FF_CACHE_HWET && CacheLevelsConnected(Z->data[r*n+i][c*n+j],ho[k],Z->data[r*n+i2][c*n+j2],ho[k2]))
                        {
                            comp[k2] = id;
                            stack.push_back(k2);
                        }
                    }
                }
            }
            comp_vol.push_back(v);
        }
    }
    int pool = -1;
    for(int i = 0; i < (int)(comp_vol.size()); i++)
    {
        if(pool < 0 || comp_vol[i] > comp_vol[pool])
        {
            pool = i;
        }
    }
    std::vector<char> frozen(nn,0);

    //shift pattern of the old state
    double vol = 0.0;
    double mx = 0.0;
    double my = 0.0;
    double nv = 0.0;
    double a_wet = 0.0;
    double q2 = 0.0;
    double q_abs = 0.0;
    double q_thin = 0.0;
    //below this water height the active cells blend their velocity towards the kinematic wave velocity (see GetDUDT)
    //that part of the physics is not in the cached update, so supercells where thin water carries much of the flow
    //(sheet flow from rain on a slope) are not cached
    double h_kin = std::min(0.1,0.01 * std::fabs(dx_block)/((double)(n)));
    for(int i = 0; i < n; i++)
    {
        for(int j = 0; j < n; j++)
        {
            int k = i*n + j;
            if(!valid[k])
            {
                continue;
            }
            if(ho[k] > FF_CACHE_HWET && comp[k] == pool)
            {
                s[k] = -ho[k];
            }else if(ho[k] > FF_CACHE_HWET)
            {
                s[k] = FF_CACHE_SBLOCKED;
                frozen[k] = 1;
            }else
            {
                float z = Z->data[r*n+i][c*n+j];
                float level_nb = -1e30f;
                const int di[4] = {1,-1,0,0};
                const int dj[4] = {0,0,1,-1};
                for(int d = 0; d < 4; d++)
                {
                    int i2 = i + di[d];
                    int j2 = j + dj[d];
                    if(i2 > -1 && j2 > -1 && i2 < n && j2 < n)
                    {
                        int k2 = i2*n + j2;
                        if(valid[k2] && ho[k2] > FF_CACHE_HWET && comp[k2] == pool)
                        {
                            level_nb = std::max(level_nb,Z->data[r*n+i2][c*n+j2] + ho[k2]);
                        }
                    }
                }
                s[k] = level_nb > -1e29f? std::max(0.0f,z - level_nb) : FF_CACHE_SBLOCKED;
            }
            s_sorted.push_back(s[k]);
            nv += 1.0;
            vol += hn[k];
            mx += hn[k]*uxn[k];
            my += hn[k]*uyn[k];
            q2 += hn[k]*hn[k]*(uxn[k]*uxn[k] + uyn[k]*uyn[k]);
            double qk = hn[k] * std::sqrt(uxn[k]*uxn[k] + uyn[k]*uyn[k]);
            q_abs += qk;
            if(hn[k] < h_kin)
            {
                q_thin += qk;
            }
            if(hn[k] > FF_CACHE_HWET)
            {
                a_wet += 1.0;
            }
        }
    }
    if(nv < 1.0 || !(vol > 0.0) || a_wet < 1.0)
    {
        return false;
    }
    double h_scale = vol/a_wet;
    //very thin water is left to the active cells (wetting fronts, rain on dry land)
    //(the share of discharge in thin water scales with the tolerance: 10% at the default crit of 0.05)
    if(h_scale < 0.01 || q_thin > 2.0 * crit * q_abs + 1e-6 * nv)
    {
        return false;
    }

    //level shift that holds the current volume, velocity shift that holds the current momentum
    double vol_o = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(valid[k])
        {
            vol_o += ho[k];
        }
    }
    //frozen water stays as it was, the pool holds the rest
    double vol_frozen = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(valid[k] && frozen[k])
        {
            vol_frozen += ho[k];
        }
    }
    double vol_pool = std::max(0.0,vol - vol_frozen);
    float dl = GetLevelForVolume(s_sorted.data(),(int)(s_sorted.size()),(float)(vol_pool));
    double px0 = 0.0;
    double py0 = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(valid[k])
        {
            float hp = std::max(0.0f,dl - s[k]);
            if(hp > 0.0f)
            {
                px0 += hp * uxo[k];
                py0 += hp * uyo[k];
            }
        }
    }
    double dux = vol_pool > 1e-9? (mx - px0)/vol_pool : 0.0;
    double duy = vol_pool > 1e-9? (my - py0)/vol_pool : 0.0;

    //compare with the actual current state
    double eh2 = 0.0;
    double eq2 = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(!valid[k])
        {
            continue;
        }
        float hp = frozen[k]? ho[k] : std::max(0.0f,dl - s[k]);
        double qxp = (hp > 0.0f && !frozen[k])? hp * (uxo[k] + dux) : 0.0;
        double qyp = (hp > 0.0f && !frozen[k])? hp * (uyo[k] + duy) : 0.0;
        double eh = hn[k] - hp;
        double eqx = hn[k]*uxn[k] - qxp;
        double eqy = hn[k]*uyn[k] - qyp;
        eh2 += eh*eh;
        eq2 += eqx*eqx + eqy*eqy;
    }
    double e_h = std::sqrt(eh2/nv);
    double e_q = std::sqrt(eq2/nv);
    double q_scale = std::sqrt(q2/nv);

    double tol_h = crit * h_scale + 0.002;
    double tol_q = 2.0 * crit * q_scale + 0.002;
    score = std::max(e_h/tol_h,e_q/tol_q);
    if(!(e_h <= tol_h && e_q <= tol_q))
    {
        return false;
    }

    //largest allowed rate of level change: the error of the pattern grows with the rate of change, so the observed rate
    //can be exceeded as much as the error allows, but at least the rate for which a gravity wave keeps the water level
    //in the supercell level within the tolerance, and at most four times that
    double rate_obs = std::fabs(vol - vol_o)/(std::max(1.0,a_wet) * std::max(1e-6,_dt));
    double t_wave = std::sqrt(nv/((double)(nn))) * std::fabs(dx_block)/std::sqrt(9.81 * std::max(0.01,h_scale));
    double rate_wave = tol_h/std::max(1e-6,t_wave);
    double rate_err = rate_obs * tol_h/std::max(1e-6,e_h);
    max_rate = (float)(std::max(rate_wave,std::min(4.0 * rate_wave,rate_err)));

    double dl_obs = std::fabs(vol - vol_o)/std::max(1.0,a_wet);
    double du_obs = std::sqrt(dux*dux + duy*duy);
    double u_mean = std::sqrt(mx*mx + my*my)/vol;
    max_dl = (float)(std::max(2.0 * dl_obs,3.0 * crit * h_scale + 0.005));
    max_du = (float)(std::max(2.0 * du_obs,3.0 * crit * std::max(0.25,u_mean)));
    return true;
}

/*
 * @brief
 * Test if supercell (r,c) can be cached in stream mode: did its subcells evolve over the last outer timestep (_dt) as one
 * pattern scaled with the discharge (see GetCacheBlockState)? Same data and tolerances as CheckCacheShiftPattern.
 * The pool is the connected body of wet pixels with the largest discharge, other wet pixels are frozen.
 * From the old state and the current volume, the scale factor follows (a^p = pool volume / old pool volume), and the
 * predicted water height h0 a^p and unit discharge q0 a of every pixel are compared with the current state.
 * max_rate returns the largest rate of change of a (1/s): at least the rate for which the change of discharge stays within
 * the tolerance while a kinematic wave (speed 5/3 of the flow velocity) crosses the supercell. max_da the largest change of
 * a: twice what was observed, at least 3 * crit. score returns the largest error relative to its tolerance.
 * The flow must also pass through the supercell (outflow at least half the inflow), and the storage may grow by at most
 * 10% of the discharge through it (a draining supercell is not limited).
 */
inline bool CheckCacheStreamPattern(double _dt, std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache, int r, int c, float dx_block, float crit, float &max_rate, float &max_da, double &score)
{
    int lf = flowstates.size()-1;
    int n = 1;
    for(int i = 0; i < lf; i++)
    {
        n *= 3;
    }
    GeoMapf * Z = flowstates[lf][0];
    int nn = n*n;
    std::vector<float> ho(nn,0.0f), uxo(nn,0.0f), uyo(nn,0.0f), hn(nn,0.0f), uxn(nn,0.0f), uyn(nn,0.0f);
    std::vector<char> valid(nn,0);
    for(int i = 0; i < n; i++)
    {
        for(int j = 0; j < n; j++)
        {
            int r1 = r*n + i;
            int c1 = c*n + j;
            if(r1 < Z->nrRows() && c1 < Z->nrCols() && r1 < HCache->nrRows() && c1 < HCache->nrCols())
            {
                if(!pcr::isMV(Z->data[r1][c1]))
                {
                    int k = i*n + j;
                    valid[k] = 1;
                    ho[k] = HCache->data[r1][c1];
                    uxo[k] = UXCache->data[r1][c1];
                    uyo[k] = UYCache->data[r1][c1];
                    GetPixelState(flowstates,r1,c1,hn[k],uxn[k],uyn[k]);
                }
            }
        }
    }

    //connected bodies of wet pixels (old state), the pool carries the largest discharge
    std::vector<int> comp(nn,-1);
    std::vector<double> comp_q;
    const int di[4] = {1,-1,0,0};
    const int dj[4] = {0,0,1,-1};
    for(int k0 = 0; k0 < nn; k0++)
    {
        if(!valid[k0] || !(ho[k0] > FF_CACHE_HWET) || comp[k0] > -1)
        {
            continue;
        }
        int id = (int)(comp_q.size());
        double q = 0.0;
        std::vector<int> stack = {k0};
        comp[k0] = id;
        while(!stack.empty())
        {
            int k = stack.back();
            stack.pop_back();
            q += ho[k] * std::sqrt(uxo[k]*uxo[k] + uyo[k]*uyo[k]);
            int i = k/n;
            int j = k%n;
            for(int d = 0; d < 4; d++)
            {
                int i2 = i + di[d];
                int j2 = j + dj[d];
                if(i2 > -1 && j2 > -1 && i2 < n && j2 < n)
                {
                    int k2 = i2*n + j2;
                    if(valid[k2] && comp[k2] < 0 && ho[k2] > FF_CACHE_HWET)
                    {
                        comp[k2] = id;
                        stack.push_back(k2);
                    }
                }
            }
        }
        comp_q.push_back(q);
    }
    int pool = -1;
    for(int i = 0; i < (int)(comp_q.size()); i++)
    {
        if(pool < 0 || comp_q[i] > comp_q[pool])
        {
            pool = i;
        }
    }
    if(pool < 0)
    {
        return false;
    }

    double nv = 0.0;
    double S = 0.0;
    double vol_frozen = 0.0;
    double vol = 0.0;
    double a_wet = 0.0;
    double q2 = 0.0;
    double q_pool = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(!valid[k])
        {
            continue;
        }
        nv += 1.0;
        vol += hn[k];
        q2 += hn[k]*hn[k]*(uxn[k]*uxn[k] + uyn[k]*uyn[k]);
        if(hn[k] > FF_CACHE_HWET)
        {
            a_wet += 1.0;
        }
        if(ho[k] > FF_CACHE_HWET)
        {
            if(comp[k] == pool)
            {
                S += ho[k];
                q_pool += ho[k] * std::sqrt(uxo[k]*uxo[k] + uyo[k]*uyo[k]);
            }else
            {
                vol_frozen += ho[k];
            }
        }
    }
    double vol_pool = vol - vol_frozen;
    //a flowing pool is needed: water at rest is left to the level mode
    if(nv < 1.0 || !(S > 0.0) || !(vol_pool > 0.0) || a_wet < 1.0 || q_pool < 1e-4 * S)
    {
        return false;
    }
    double h_scale = vol/a_wet;
    if(h_scale < 0.002)
    {
        return false;
    }

    //the flow must already pass through the supercell, and its storage change must be small compared with that flow
    //(quasi-steady, the assumption behind the kinematic scaling). Otherwise, for example while a flood front is still
    //crossing the supercell, the pattern has no outflow yet and the scaled pool would pile up.
    //In- and outflow of the pool over the edge of the supercell (old state, per pixel width), and the storage change.
    double q_in = 0.0;
    double q_out = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(!valid[k] || comp[k] != pool || !(ho[k] > FF_CACHE_HWET))
        {
            continue;
        }
        int i = k/n;
        int j = k%n;
        double qn[4] = {0.0,0.0,0.0,0.0};
        if(j == 0)
        {
            qn[0] = -ho[k] * uxo[k];
        }
        if(j == n-1)
        {
            qn[1] = ho[k] * uxo[k];
        }
        if(i == 0)
        {
            qn[2] = -ho[k] * uyo[k];
        }
        if(i == n-1)
        {
            qn[3] = ho[k] * uyo[k];
        }
        for(int d = 0; d < 4; d++)
        {
            if(qn[d] > 0.0)
            {
                q_out += qn[d];
            }else
            {
                q_in -= qn[d];
            }
        }
    }
    //(per pixel width, in the same units: pixel volume change per second times pixel size)
    double dx_px = std::fabs(dx_block)/((double)(n));
    //(only a growing storage is limited: a draining supercell, such as a hillslope or stream after the rain, is exactly the
    //non-linear reservoir the scaling describes, outflow ~ storage^(1/p))
    double dvdt = (vol - (S + vol_frozen)) * dx_px/std::max(1e-6,_dt);
    //(10% at the default crit of 0.05: with 30%, the rising limb of a flash flood was delayed by about 20% and the peak
    //overshot by 10%. Both limits scale with the tolerance, outflow at least half the inflow at the default)
    if(!(q_out > 0.0) || q_out < q_in/(1.0 + 20.0 * crit) || dvdt > 2.0 * crit * std::max(q_in,q_out))
    {
        return false;
    }

    double ap = vol_pool/S;
    double a = std::pow(ap,1.0/FF_CACHE_STREAM_P);

    double eh2 = 0.0;
    double eq2 = 0.0;
    for(int k = 0; k < nn; k++)
    {
        if(!valid[k])
        {
            continue;
        }
        double hp = 0.0;
        double qxp = 0.0;
        double qyp = 0.0;
        if(ho[k] > FF_CACHE_HWET)
        {
            if(comp[k] == pool)
            {
                hp = ho[k] * ap;
                qxp = ho[k] * uxo[k] * a;
                qyp = ho[k] * uyo[k] * a;
            }else
            {
                hp = ho[k];
            }
        }
        double eh = hn[k] - hp;
        double eqx = hn[k]*uxn[k] - qxp;
        double eqy = hn[k]*uyn[k] - qyp;
        eh2 += eh*eh;
        eq2 += eqx*eqx + eqy*eqy;
    }
    double e_h = std::sqrt(eh2/nv);
    double e_q = std::sqrt(eq2/nv);
    double q_scale = std::sqrt(q2/nv);
    double tol_h = crit * h_scale + 0.002;
    double tol_q = 2.0 * crit * q_scale + 0.002;
    score = std::max(e_h/tol_h,e_q/tol_q);
    if(!(e_h <= tol_h && e_q <= tol_q))
    {
        return false;
    }

    //kinematic travel time through the supercell
    double v_mean = q_pool/S;
    double t_kin = std::sqrt(nv/((double)(nn))) * std::fabs(dx_block)/std::max(0.05,(5.0/3.0) * v_mean);
    double rate_kin = crit/std::max(1e-6,t_kin);
    double rate_obs = std::fabs(a - 1.0)/std::max(1e-6,_dt);
    double rate_err = rate_obs * std::max(1e-6,1.0/score);
    max_rate = (float)(std::max(rate_kin,std::min(4.0 * rate_kin,rate_err)));
    max_da = (float)(std::max(2.0 * std::fabs(a - 1.0),3.0 * crit));
    return true;
}

inline void CheckCacheifyDo(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache,float courant, int r, int c, int l,float scale_req, float cache_threshold_rel, bool do_ocean, float ocean_level, float rain_fac)
{
    if(flowstates[0][17]->data[r][c] > 0.5f)
    {
        return;
    }
    //just released: stay active for this outer timestep (or more, see ReleaseSuperCellCache), so that the pattern is
    //renewed by the fine solution
    if(flowstates[0][20]->data[r][c] > 0.5f)
    {
        flowstates[0][20]->data[r][c] = std::max(0.0f,flowstates[0][20]->data[r][c] - 1.0f);
        return;
    }

    //only supercells with fine (R3 or R1) subcells are worth caching
    int ml = GetMaxSubGridLevelGT(flowstates,r,c,0,2);
    if(ml < 2)
    {
        return;
    }

    //no cache where a discharge boundary condition enters: the inflow makes a local mound and flow pattern that
    //does not shift as one
    if(flowstates[0].size() > 50 && flowstates[0][50] != nullptr)
    {
        if(flowstates[0][50]->data[r][c] > 0.0f)
        {
            return;
        }
    }

    //both models of how the subcells evolve together are tested on the last outer timestep, the one that fits best is used
    //(a level shift for slow, deep water such as floodplains and lakes, a scaling with discharge for streams and sheet flow)
    float max_rate = 0.0;
    float max_dl = 0.0;
    float max_du = 0.0;
    double score_level = 1e30;
    bool ok_level = CheckCacheShiftPattern(_dt,flowstates,HCache,UXCache,UYCache,r,c,dx,cache_threshold_rel,max_rate,max_dl,max_du,score_level);

    float max_rate_s = 0.0;
    float max_da = 0.0;
    double score_stream = 1e30;
    bool ok_stream = CheckCacheStreamPattern(_dt,flowstates,HCache,UXCache,UYCache,r,c,dx,cache_threshold_rel,max_rate_s,max_da,score_stream);

    if(ok_level && (!ok_stream || score_level <= score_stream))
    {
        MakeSuperCellCache(flowstates,r,c,dx,max_rate,max_dl,max_du,false);
    }else if(ok_stream)
    {
        MakeSuperCellCache(flowstates,r,c,dx,max_rate_s,max_da,0.0f,true);
    }
}

//part of the tilt correction applied per cache check (the rest follows at the next checks, so the tilt can not overshoot)
//(0.5 was tested first: the tilt then lagged behind a changing river slope long enough for many supercells to fail the
//edge check, and they were released and cached again every few outer timesteps)
static const float FF_CACHE_TILT_RELAX = 0.8f;
//outer timesteps a supercell stays active after it was released for a step in water level over its edge
//(3 was tested: in a filling deep river the depth error then rose from 4.5 to 7.8 cm rms, without fewer cell updates)
static const int FF_CACHE_SEAM_COOLDOWN = 1;

//result of the edge comparison of a cached supercell (see CompareCacheEdges)
struct FFCacheEdgeFit
{
    int n = 0;           //number of wet faces
    float dtx = 0.0f;    //tilt correction, so the slope of its edge level matches the slope around the supercell (m)
    float dty = 0.0f;
    float seam = 0.0f;   //rms step in water level over the edge after the tilt correction (m)
};

/*
 * @brief
 * weighted least squares plane v = a + bx x + by y through points (x,y) (supercell units), with a small ridge on the
 * slopes, so a supercell that is wet along one edge only gets no tilt in the other direction
 */
inline void FitCachePlane(const std::vector<float> &x, const std::vector<float> &y, const std::vector<float> &v, const std::vector<float> &w, double &a, double &bx, double &by)
{
    double s0 = 0, sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, sv = 0, sxv = 0, syv = 0;
    for(size_t k = 0; k < v.size(); k++)
    {
        double wk = w[k];
        s0 += wk;
        sx += wk * x[k];
        sy += wk * y[k];
        sxx += wk * x[k] * x[k];
        syy += wk * y[k] * y[k];
        sxy += wk * x[k] * y[k];
        sv += wk * v[k];
        sxv += wk * x[k] * v[k];
        syv += wk * y[k] * v[k];
    }
    a = 0.0;
    bx = 0.0;
    by = 0.0;
    if(!(s0 > 0.0))
    {
        return;
    }
    double lam = 0.01 * s0;
    double m[3][3] = {{s0,sx,sy},{sx,sxx + lam,sxy},{sy,sxy,syy + lam}};
    double rhs[3] = {sv,sxv,syv};
    double det = m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1]) - m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0]) + m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
    if(!(std::fabs(det) > 1e-30))
    {
        a = sv/s0;
        return;
    }
    double sol[3];
    for(int k = 0; k < 3; k++)
    {
        double mk[3][3];
        for(int i = 0; i < 3; i++)
        {
            for(int j = 0; j < 3; j++)
            {
                mk[i][j] = j == k? rhs[i] : m[i][j];
            }
        }
        sol[k] = (mk[0][0]*(mk[1][1]*mk[2][2]-mk[1][2]*mk[2][1]) - mk[0][1]*(mk[1][0]*mk[2][2]-mk[1][2]*mk[2][0]) + mk[0][2]*(mk[1][0]*mk[2][1]-mk[1][1]*mk[2][0]))/det;
    }
    a = sol[0];
    bx = sol[1];
    by = sol[2];
}

/*
 * @brief
 * Compare the water level on both sides of the edge of cached supercell (r,c) in level mode, on all faces where both
 * sides are wet (the subcells must hold their rebuilt state, see MaterializeSuperCellCache).
 * A plane through the water levels just outside the edge gives the slope of the water surface around the supercell, a
 * plane through the levels of the edge subcells the slope of the supercell itself. The difference is the correction of
 * the tilt. Each plane is fitted at the positions of its own cells, so the normal difference in level between two
 * neighbors on a sloping surface does not count as a mismatch.
 * The seam is what remains after the tilt correction: the step in water level over each face, relative to the slope
 * around the supercell, as an rms over the faces (this includes a difference in mean level).
 */
inline FFCacheEdgeFit CompareCacheEdges(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx)
{
    FFCacheEdgeFit fit;
    std::vector<float> xi, yi, vi, xo, yo, vo, w;
    ForEach3CascEdgeP(0.0,dx,flowstates, r, c, 0, r,c,0,true,[&](int r2e,int c2e,int l2e,float dye, int cae, int ca2e){
        if(cae == 0)
        {
            return;
        }
        if(!(r2e > -1 && c2e > -1 && r2e < flowstates[l2e][0]->nrRows() && c2e < flowstates[l2e][0]->nrCols()))
        {
            return;
        }
        float z = flowstates[l2e][0]->data[r2e][c2e];
        if(pcr::isMV(z) || IsCacheLeafFrozen(flowstates,l2e,r2e,c2e))
        {
            return;
        }
        float h = flowstates[l2e][4]->data[r2e][c2e];
        if(!(h > FF_CACHE_HWET))
        {
            return;
        }
        float xe, ye;
        GetCacheRelPos(l2e,r2e,c2e,r,c,xe,ye);
        auto nblambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            if(!(r3 > -1 && c3 > -1 && r3 < flowstates[l3][0]->nrRows() && c3 < flowstates[l3][0]->nrCols()))
            {
                return;
            }
            float z3 = flowstates[l3][0]->data[r3][c3];
            if(pcr::isMV(z3))
            {
                return;
            }
            float h3 = flowstates[l3][4]->data[r3][c3];
            if(!(h3 > FF_CACHE_HWET))
            {
                return;
            }
            float x3, y3;
            GetCacheRelPos(l3,r3,c3,r,c,x3,y3);
            xi.push_back(xe);
            yi.push_back(ye);
            vi.push_back(z + h);
            xo.push_back(x3);
            yo.push_back(y3);
            vo.push_back(z3 + h3);
            w.push_back(std::min(std::fabs(dye),std::fabs(dyn)));
        };
        int ddx = cae == 1? ca2e : 0;
        int ddy = cae == 2? ca2e : 0;
        ForEach3CascNeighbor(0.0,dye,flowstates, r2e, c2e, l2e, r2e + ddy,c2e + ddx,l2e,ddx,ddy,true, nblambda,cae,ca2e);
    });

    fit.n = (int)(w.size());
    if(fit.n < 4)
    {
        return fit;
    }
    double ai, bxi, byi, ao, bxo, byo;
    FitCachePlane(xi,yi,vi,w,ai,bxi,byi);
    FitCachePlane(xo,yo,vo,w,ao,bxo,byo);
    fit.dtx = (float)(bxo - bxi);
    fit.dty = (float)(byo - byi);

    double e2 = 0.0;
    double ws = 0.0;
    for(int k = 0; k < fit.n; k++)
    {
        //level of the edge subcell after the tilt correction, against the level outside brought to its position
        double v_in = vi[k] + FF_CACHE_TILT_RELAX * (fit.dtx * xi[k] + fit.dty * yi[k]);
        double v_out = vo[k] - bxo * (xo[k] - xi[k]) - byo * (yo[k] - yi[k]);
        double e = v_out - v_in;
        e2 += w[k] * e * e;
        ws += w[k];
    }
    fit.seam = (float)(std::sqrt(e2/std::max(1e-12,ws)));
    return fit;
}

/*
 * @brief
 * Apply a tilt correction to cached supercell (r,c): the volume and momentum of the subcells stay the same, the level
 * shift and velocity shift follow from them with the new tilt (FoldSuperCellCache), then the subcells are rebuilt.
 * The total tilt is limited to half the mean wet depth (at least 10 cm).
 */
inline void ApplyCacheTilt(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx, float dtx, float dty)
{
    if(!HasCacheTilt(flowstates))
    {
        return;
    }
    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,0.0,false);
    float t_max = std::max(0.1f,0.5f * bs.heff);
    float tx = std::min(t_max,std::max(-t_max,bs.tx + FF_CACHE_TILT_RELAX * dtx));
    float ty = std::min(t_max,std::max(-t_max,bs.ty + FF_CACHE_TILT_RELAX * dty));
    if(!std::isfinite(tx) || !std::isfinite(ty))
    {
        return;
    }
    flowstates[0][58]->data[r][c] = tx;
    flowstates[0][59]->data[r][c] = ty;
    FoldSuperCellCache(flowstates,r,c,dx);
    MaterializeSuperCellCache(flowstates,r,c,dx);
}

/*
 * @brief
 * Test if the cache of supercell (r,c) must be released (see the description at the top of this file).
 * crit_change is the tolerance of the pattern (as used for caching), cache_threshold_rel the allowed drift.
 */
inline void CheckCacheifyUnDo(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache,float courant, int r, int c, int l,float scale_req, float cache_threshold_rel,bool do_ocean, float ocean_level, float rain_fac, float crit_change = 0.05f)
{
    if(flowstates[0][17]->data[r][c] < 0.5f)
    {
        return;
    }

    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,0.0,false);
    if(bs.stream)
    {
        //stream mode: the scale factor changes too fast, drifted beyond what was tested, or the pool ran dry
        float a = bs.dl;
        float a_last = flowstates[0][20]->data[r][c];
        flowstates[0][20]->data[r][c] = a;
        bool release_s = !(bs.hbar > 1e-6f) || !(a > 1e-3f);
        if(std::fabs(a - a_last)/std::max(1e-6f,(float)(_dt)) > flowstates[0][57]->data[r][c])
        {
            release_s = true;
        }
        if(std::fabs(a - 1.0f) > flowstates[0][19]->data[r][c])
        {
            release_s = true;
        }
        if(release_s)
        {
            ReleaseSuperCellCache(flowstates,r,c,dx);
        }
        return;
    }
    float max_dl = flowstates[0][19]->data[r][c];
    float max_du = flowstates[0][49]->data[r][c];
    float max_rate = flowstates[0][57]->data[r][c];
    float dl_last = flowstates[0][20]->data[r][c];
    flowstates[0][20]->data[r][c] = bs.dl;

    bool release = false;

    //(almost) dry: wetting and drying is left to the active cells
    if(bs.fw < 0.01f || bs.heff < 0.005f)
    {
        release = true;
    }

    //level changes faster than the pattern allows (a wave runs through the supercell)
    float rate = std::fabs(bs.dl - dl_last)/std::max(1e-6f,(float)(_dt));
    if(rate > max_rate)
    {
        release = true;
    }

    //level or velocity drifted beyond what was tested when the cache was made, the pattern needs renewing
    if(std::fabs(bs.dl) > max_dl)
    {
        release = true;
    }
    if(std::sqrt(bs.dux*bs.dux + bs.duy*bs.duy) > max_du)
    {
        release = true;
    }

    //wet area changed: part of the supercell that is wet now but was dry when the cache was made, or the other way around
    if(!release)
    {
        double a_valid = flowstates[0][18]->data[r][c];
        double a_change = 0.0;
        ForEachSubCell(r,c,0,flowstates,dx,[&a_change,&bs,r,c](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
            if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
            {
                return;
            }
            float s = flowstates[l2][7]->data[r2][c2];
            if((bs.dl + GetCacheTiltAt(bs.tx,bs.ty,l2,r2,c2,r,c) > s) != (0.0f > s))
            {
                a_change += dy*dy;
            }
        });
        if(a_change > 2.0 * cache_threshold_rel * a_valid)
        {
            release = true;
        }
    }

    if(release)
    {
        ReleaseSuperCellCache(flowstates,r,c,dx);
    }
}

static inline void FlowGridCachify(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache,float courant, float scale_req, double threshold_cache_rel,bool do_ocean, float ocean_level, float rain_fac)
{
    GeoMapf * DEM = flowstates[0][0];
    //every supercell only reads and changes its own cells, so this is done in parallel
    GetTPool().parallel_for(0,DEM->nrRows() * DEM->nrCols(),[&](int j){
        int r = j / DEM->nrCols();
        int c = j % DEM->nrCols();
        if(!pcr::isMV(DEM->data[r][c]))
        {
            CheckCacheifyDo(_dt,dx,flowstates,HCache, UXCache, UYCache,courant,r,c,0, scale_req, threshold_cache_rel, do_ocean, ocean_level, rain_fac);
        }
    });
    GetTPool().waitext();

    //keep the current state at the finest level for the next check
    //(the subcells of cached supercells hold their rebuilt state, see MaterializeSuperCellCache)
    GetTPool().parallel_for(0,HCache->nrRows(),[&](int r2)
    {
        for(int c2 = 0; c2 < HCache->nrCols(); c2++)
        {
            float h, ux, uy;
            GetPixelState(flowstates,r2,c2,h,ux,uy);
            int rb = r2;
            int cb = c2;
            if(IsInCachedSuperCell(flowstates,flowstates.size()-1,r2,c2,rb,cb))
            {
                //the supercell itself holds its mean water height and velocity shift, which are not part of the pixel
                h -= flowstates[0][4]->data[rb][cb];
                ux -= flowstates[0][5]->data[rb][cb];
                uy -= flowstates[0][6]->data[rb][cb];
            }
            HCache->data[r2][c2] = h;
            UXCache->data[r2][c2] = ux;
            UYCache->data[r2][c2] = uy;
        }
    });
    GetTPool().waitext();
}


static inline void FlowGridUnCachify(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * HCache, GeoMapf * UXCache, GeoMapf * UYCache,float courant , float scale_req, double threshold_cache_rel,bool do_ocean, float ocean_level, float rain_fac, float crit_change = 0.05f)
{
    GeoMapf * DEM = flowstates[0][0];

    //edges of the cached supercells in level mode: first compare all of them with the same (rebuilt) state, then release
    //those with a step in water level over their edge, and tilt the others to the slope of the water surface around them.
    //The allowed step is 0.3 times the tolerance of the pattern plus 5 mm: 2 cm at the default tolerance of 0.05
    //(the steps were visible as a faint tiling of the supercells in the water depth of deep rivers)
    if(HasCacheTilt(flowstates))
    {
        float seam_tol = 0.3f * crit_change + 0.005f;
        std::vector<int> blocks;
        for(int r = 0; r < DEM->nrRows(); r++)
        {
            for (int c = 0; c < DEM->nrCols(); c++)
            {
                if(flowstates[0][17]->data[r][c] > 0.5f && !IsCacheStreamMode(flowstates,r,c))
                {
                    blocks.push_back(r * DEM->nrCols() + c);
                }
            }
        }
        std::vector<FFCacheEdgeFit> fits(blocks.size());
        GetTPool().parallel_for(0,(int)(blocks.size()),[&](int k){
            fits[k] = CompareCacheEdges(flowstates,blocks[k] / DEM->nrCols(),blocks[k] % DEM->nrCols(),dx);
        });
        GetTPool().waitext();
        for(size_t k = 0; k < blocks.size(); k++)
        {
            int r = blocks[k] / DEM->nrCols();
            int c = blocks[k] % DEM->nrCols();
            if(fits[k].n < 4)
            {
                flowstates[0][60]->data[r][c] = 0.0;
                continue;
            }
            //a step over twice the tolerance, or over the tolerance at two checks in a row, releases the supercell.
            //A single smaller step gets the tilt correction and a second chance: releasing on every step above the tolerance
            //made many river supercells switch every two or three outer timesteps
            float &strikes = flowstates[0][60]->data[r][c];
            if(fits[k].seam > 2.0f * seam_tol || (fits[k].seam > seam_tol && strikes > 0.5f))
            {
                ReleaseSuperCellCache(flowstates,r,c,dx,FF_CACHE_SEAM_COOLDOWN);
                continue;
            }
            strikes = fits[k].seam > seam_tol? strikes + 1.0f : 0.0f;
            ApplyCacheTilt(flowstates,r,c,dx,fits[k].dtx,fits[k].dty);
        }
    }

    //every supercell only reads and changes its own cells, so this is done in parallel
    GetTPool().parallel_for(0,DEM->nrRows() * DEM->nrCols(),[&](int j){
        int r = j / DEM->nrCols();
        int c = j % DEM->nrCols();
        if(!pcr::isMV(DEM->data[r][c]))
        {
            CheckCacheifyUnDo(_dt,dx,flowstates, HCache, UXCache, UYCache,courant,r,c,0, scale_req, threshold_cache_rel, do_ocean, ocean_level, rain_fac, crit_change);
        }
    });
    GetTPool().waitext();
}

//rebuild the subcells of all cached supercells (after the 2D solver, before output and the next cache check)
static inline void FlowGridCacheMaterialize(float dx, std::vector<std::vector<GeoMapf *>> &flowstates)
{
    if(flowstates[0][17] == nullptr)
    {
        return;
    }
    GeoMapf * DEM = flowstates[0][0];
    GetTPool().parallel_for(0,DEM->nrRows() * DEM->nrCols(),[&](int j){
        int r = j / DEM->nrCols();
        int c = j % DEM->nrCols();
        if(flowstates[0][17]->data[r][c] > 0.5f)
        {
            MaterializeSuperCellCache(flowstates,r,c,dx);
        }
    });
    GetTPool().waitext();
}

//take changes made to the rebuilt subcells of cached supercells back into the supercell state (after the channel exchange)
static inline void FlowGridCacheFold(float dx, std::vector<std::vector<GeoMapf *>> &flowstates)
{
    if(flowstates[0][17] == nullptr)
    {
        return;
    }
    GeoMapf * DEM = flowstates[0][0];
    GetTPool().parallel_for(0,DEM->nrRows() * DEM->nrCols(),[&](int j){
        int r = j / DEM->nrCols();
        int c = j % DEM->nrCols();
        if(flowstates[0][17]->data[r][c] > 0.5f)
        {
            FoldSuperCellCache(flowstates,r,c,dx);
        }
    });
    GetTPool().waitext();
}


#endif // FULLFLOOD_CACHE_H
