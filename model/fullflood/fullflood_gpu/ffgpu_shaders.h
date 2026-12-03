#ifndef FFGPU_SHADERS_H
#define FFGPU_SHADERS_H

/*
 * Compute shaders of the GPU solver of the dynamic flood model (see ffgpu_solver.h)
 *
 * The solver works on the finest grid (the cells of the elevation model), with the same flux, momentum, friction,
 * kinematic and boundary terms as the simple leaves of the CPU solver (FFLeafMassMomentum, FFLeafFlux, GetDUDT,
 * FFLeafMinDT and the open and ocean boundary of MomentumFluxGet). The order of the operations is the same. In C++ some
 * terms are computed in double precision (by the promotion of double literals such as 0.5 * GRAV); the type R holds
 * those terms: double with FFG_EXACT, float otherwise (faster, the results differ in the last digits).
 *
 * The grid is divided in tiles of 16 x 16 cells. Only active tiles are computed: tiles with water (now or in the last
 * step, so both state buffers agree for inactive tiles), with rain or inflow, or next to a tile with water at its edge.
 * A dry cell next to dry cells does not change in a step, so skipping inactive tiles gives the same result. The list of
 * active tiles is built on the GPU and used with indirect dispatches, the time loop runs without any transfer to the CPU:
 *
 *   per outer step:   structures (culverts, storm drains, reservoirs), activation of all tiles, timestep of the state
 *   per sub-step:     step (fluxes, mass and momentum) -> mark (timestep of the new state, active tiles of the next
 *                     step) -> finish (time, timestep, swap of the tile lists, arguments of the next dispatch)
 *   end of the step:  outputs (maxima, arrival time) and the sums for the mass balance
 */

#include <string>

namespace ffgpu
{

// shared by all kernels: the control block, the constants and helpers
inline std::string Common(bool exact)
{
    std::string s = "#version 430\n";
    s += exact? "#define R double\n" : "#define R float\n";
    s += R"(
#define GRAV 9.81
#define MVZ (-2.9e38)
#define TS 16

struct Ctrl
{
    double t;            // time within the outer step (s)
    double t_end;        // length of the outer step (s)
    double dt;           // timestep of the next (or current) sub-step
    double dtlast;
    double dtmin;        // user minimum timestep
    double courant;
    double time_sec;     // model time at the end of the outer step (for the arrival time)
    double stat_dtmin;
    double stat_dtmax;
    double stat_out;     // open boundary outflow volume of the outer step (m3)
    double stat_storage; // water volume (m3)
    double stat_qedge;   // discharge over the edge cells (m3/s)
    double stat_drain;   // volume drained by the storm water drainage (m3)
    double stat_cells;   // cell updates
    uint dtbits;         // smallest timestep of the cells (float bits, atomicMin)
    uint cur;            // list of the active tiles of this sub-step (0 or 1)
    uint parity;         // state buffer of this sub-step (0 or 1)
    uint gen;            // generation of the tile lists (stamps)
    uint done;
    uint pending;        // a step was taken with dt
    uint iters;
    uint count0;         // number of tiles in list 0
    uint count1;         // number of tiles in list 1
    uint sub;            // subgrid levels: the sub-step within the group of 2^u_lmax sub-steps
};

uniform int u_cols;
uniform int u_rows;
uniform int u_tx;        // tiles in x
uniform int u_ntiles;
uniform int u_n;         // cells
uniform float u_dx;      // cell size (as the CPU solver passes it to the finest level)
uniform float u_dxs;     // cell size of the structures and outputs (|cell size| of the elevation model)
uniform float u_rainfac;
uniform float u_srcfac;
uniform int u_ocean;
uniform float u_oceanlevel;
uniform float u_kin;
uniform float u_atthr;
uniform int u_mode;
uniform int u_haschan;
uniform int u_lmax;      // subgrid levels: level l steps every 2^l sub-steps with 2^l times the time step
uniform int u_lts;       // local timestepping (every cell its own timestep, as the CPU solver with do_sdt)   // the model has channels (water in the channels counts in the outputs)

bool IsMVZ(float z) { return z <= MVZ; }
uint ListCount(Ctrl c, uint k) { return k == 0u? c.count0 : c.count1; }
// work groups are dispatched in two dimensions (at most 65535 per dimension)
uint GroupIndex() { return gl_WorkGroupID.y * 65535u + gl_WorkGroupID.x; }
void SetArgs(inout uint a0, inout uint a1, uint n) { a0 = min(n,65535u); a1 = max(1u,(n + 65534u)/65535u); }
)";
    return s;
}

// one step of the cells of an active tile: fluxes over the four edges, mass and momentum (FFLeafMassMomentum)
inline std::string KernelStep(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };   // z, n, rain, source
layout(std430, binding = 1) buffer BState { vec4 W[]; };             // h, vx, vy (two buffers of u_n cells)
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BPart { double P[]; };            // per tile: outflow, storage, edge discharge

shared vec4 sW[18][18];
shared float sZ[18][18];
shared float sOut[256];

vec3 HLL(float h_L, float u_L, float v_L, float h_R, float u_R, float v_R)
{
    vec3 ret;
    float grav_h_L = float(R(GRAV) * R(h_L));
    float grav_h_R = float(R(GRAV) * R(h_R));
    float sqrt_grav_h_L = sqrt(grav_h_L);
    float sqrt_grav_h_R = sqrt(grav_h_R);
    float q_R = u_R * h_R;
    float q_L = u_L * h_L;
    float sc1 = min(u_L - sqrt_grav_h_L,u_R - sqrt_grav_h_R);
    float sc2 = max(u_L + sqrt_grav_h_L,u_R + sqrt_grav_h_R);
    float tmp = float(R(1.0)/R(max(0.1,sc2 - sc1)));
    float t1 = (min(sc2,0.0) - min(sc1,0.0)) * tmp;
    float t2 = float(R(1.0) - R(t1));
    float t3_1 = abs(sc1);
    float t3_2 = abs(sc2);
    float t3 = float(R(sc2 * t3_1 - sc1 * t3_2) * R(0.5) * R(tmp));
    ret.x = t1 * q_R + t2 * q_L - t3 * (h_R - h_L);
    ret.y = float(R(t1) * (R(q_R * u_R) + R(grav_h_R * h_R) * R(0.5)) + R(t2) * (R(q_L * u_L) + R(grav_h_L * h_L) * R(0.5)) - R(t3 * (q_R - q_L)));
    ret.z = t1 * q_R * v_R + t2 * q_L * v_L - t3 * (h_R * v_R - h_L * v_L);
    return ret;
}

// open boundary, normal depth (as FFOpenEdgeSlope and MomentumFluxGet of the CPU solver): the cell and its Manning n,
// set by main for the edge functions
int g_r = 0;
int g_c = 0;
float g_n = 0.03;

// the slope of the terrain inwards from an edge cell: a least-squares fit of the lowest elevation (the cell and its two
// neighbours across the transect) along max(500 m, 20 cells), at most 2 km, 17 samples; 1e-5 to 0.1 (1e-3: too short)
float OpenEdgeSlope(int r, int c, int dro, int dco, float dx)
{
    float adx = max(1e-3,abs(dx));
    float L = min(2000.0,max(500.0,20.0 * adx));
    int step = max(1,int(L/(16.0 * adx) + 0.5));
    float zs[17];
    float ss[17];
    int n = 0;
    for(int k = 0; k <= 16; k++)
    {
        int rr = r - dro * k * step;
        int cc = c - dco * k * step;
        if(rr < 0 || cc < 0 || rr >= u_rows || cc >= u_cols) break;
        float zmin = 3.0e38;
        for(int j = -1; j <= 1; j++)
        {
            int r3 = rr + dco * j;
            int c3 = cc + dro * j;
            if(r3 >= 0 && c3 >= 0 && r3 < u_rows && c3 < u_cols)
            {
                float zz = S[r3 * u_cols + c3].x;
                if(!IsMVZ(zz)) zmin = min(zmin,zz);
            }
        }
        if(zmin >= 3.0e38) break;
        zs[n] = zmin;
        ss[n] = float(k * step) * adx;
        n++;
    }
    if(n < 4) return 1e-3;
    float ms = 0.0, mz = 0.0;
    for(int k = 0; k < n; k++) { ms += ss[k]; mz += zs[k]; }
    ms /= float(n); mz /= float(n);
    float sxx = 0.0, sxz = 0.0;
    for(int k = 0; k < n; k++) { sxx += (ss[k] - ms) * (ss[k] - ms); sxz += (ss[k] - ms) * (zs[k] - mz); }
    float sl = sxx > 1e-12? sxz/sxx : 1e-3;
    if(isnan(sl) || isinf(sl)) sl = 1e-3;
    return clamp(sl,1e-5,0.1);
}

// the cell outside an open edge: the terrain continues with the slope inwards, and the depth is the normal depth of the
// outflow of the cell per unit width, between 0 and the depth of the cell, with the velocity that carries it
void OpenEdgeGhost(float h, float vx, float vy, float z, float dx, int ca, int ca2, out float z_x1, out float h_x1, out float vx_x1, out float vy_x1)
{
    int dro = ca == 2? ca2 : 0;
    int dco = ca == 1? ca2 : 0;
    float sb = OpenEdgeSlope(g_r,g_c,dro,dco,dx);
    float un = (ca == 1? vx : vy) * float(ca2);
    float qn = h * max(0.0,un);
    float hnorm = qn > 0.0? pow(max(1e-4,g_n) * qn/sqrt(sb),0.6) : 0.0;
    float hb = clamp(hnorm,0.0,h);
    float ub = hb > 1e-6? qn/hb : 0.0;
    z_x1 = z - sb * abs(dx);
    h_x1 = hb;
    if(ca == 1)
    {
        vx_x1 = float(ca2) * ub;
        vy_x1 = vy;
    }else
    {
        vy_x1 = float(ca2) * ub;
        vx_x1 = vx;
    }
}

// flux over one edge (MomentumFluxGet / FFLeafFlux for a neighbor of the same size)
void EdgeFlux(float h, float vx, float vy, float z, float dtf, float dx, bool outside, float z_x1, float h_x1, float vx_x1, float vy_x1, int ca, int ca2,
              inout float fx_center, inout float fy_center, inout float h_add, inout vec3 hll_x1, inout vec3 hll_x2, inout vec3 hll_y1, inout vec3 hll_y2,
              inout float sx_av, inout float sy_av, inout float outflow)
{
    float dxh = float(R(0.5) * R(abs(dx) + abs(dx)));
    float dx_w = min(abs(dx),abs(dx));
    bool is_open_edge = false;
    if(outside || IsMVZ(z_x1))
    {
        if(!outside && u_ocean != 0)
        {
            z_x1 = z;
            h_x1 = max(0.0,u_oceanlevel - z);
            vx_x1 = 0.0;
            vy_x1 = 0.0;
        }else
        {
            is_open_edge = true;
            OpenEdgeGhost(h,vx,vy,z,dx,ca,ca2,z_x1,h_x1,vx_x1,vy_x1);
        }
    }
    float zc_x1 = z_x1 < -99995.0? z : z_x1;
    float h_corr_x1 = max(0.0,(h_x1 - max(0.0,z - zc_x1)));
    float h_corr_x1b = max(0.0,(h - max(0.0,zc_x1 - z)));
    float vmax = float(R(1.0) * R(dxh)/R(max(1e-6,dtf)));
    vx_x1 = min(vmax,max(-vmax,vx_x1));
    vy_x1 = min(vmax,max(-vmax,vy_x1));
    float zh = z + h;
    float fr = min(1.0,h_x1/max(0.0001,h));
    float zh_x1 = fr * (zc_x1 + h_x1) + (1.0 - fr) * min(zh,zc_x1 + h_x1);
    float sx_zh_x1 = float(ca2) * min(0.5,max(-0.5,(zh_x1 - zh)/dxh));
    float sx_zh = min(1.0,max(-1.0,sx_zh_x1));
    float vxh = min(vmax,max(-vmax,vx));
    float vyh = min(vmax,max(-vmax,vy));
    if(ca == 2)
    {
        float temp = vy_x1; vy_x1 = vx_x1; vx_x1 = temp;
        temp = vyh; vyh = vxh; vxh = temp;
    }
    vec3 f = vec3(0.0);
    if(!(z_x1 < -99995.0))
    {
        f = ca2 == 1? HLL(h_corr_x1b,vxh,vyh,h_corr_x1,vx_x1,vy_x1) : HLL(h_corr_x1,vx_x1,vy_x1,h_corr_x1b,vxh,vyh);
    }
    float Cl = 0.25;
    float tx = dtf/dx;
    float flux_x1 = tx * (-float(ca2) * f.x);
    float rate_x1 = flux_x1/max(1e-12,dtf);
    float size_ratio = abs(dx)/max(1e-12,abs(dx));
    rate_x1 = max(-h * Cl/max(1e-12,dtf),min(h_x1 * size_ratio * Cl/max(1e-12,dtf),rate_x1));
    flux_x1 = rate_x1 * dtf;
    if(is_open_edge)
    {
        flux_x1 = min(0.0,flux_x1);
        outflow += -dx_w * flux_x1 * dx;
    }
    h_add = float(R(h_add) + R(1.0) * R(dx_w) * R(flux_x1));
    float f_centre = float(R(0.5) * R(GRAV) * R((z + h) - (z < zc_x1? min(zc_x1,z + h) : min(z,zc_x1 + h_x1))) * R(h_corr_x1 + h_corr_x1b));
    float f_hr = float(R(0.5) * R(GRAV) * R(h * h - h_corr_x1b * h_corr_x1b));
    if(ca == 1)
    {
        fx_center += dx_w * f_centre;
        sx_av += dx_w * sx_zh;
        if(ca2 == 1)
        {
            hll_x2.y = hll_x2.y + dx_w * (f.y + f_hr);
            hll_x2.z = hll_x2.z + dx_w * f.z;
        }else
        {
            hll_x1.y = hll_x1.y + dx_w * (f.y + f_hr);
            hll_x1.z = hll_x1.z + dx_w * f.z;
        }
    }else
    {
        fy_center += dx_w * f_centre;
        sy_av += dx_w * sx_zh;
        if(ca2 == 1)
        {
            hll_y2.y = hll_y2.y + dx_w * (f.y + f_hr);
            hll_y2.z = hll_y2.z + dx_w * f.z;
        }else
        {
            hll_y1.y = hll_y1.y + dx_w * (f.y + f_hr);
            hll_y1.z = hll_y1.z + dx_w * f.z;
        }
    }
}

bool IsNormal(float x)
{
    return !isnan(x) && !isinf(x) && abs(x) >= 1.17549435e-38;
}

float Pow43(float hn)
{
    return hn > 0.0? pow(hn,float(4.0/3.0)) : 0.0;
}

float KinematicWeight(float hn, float dx)
{
    float threshold = min(0.1,0.01 * dx);
    float kinfac = 0.0;
    if(hn < threshold)
    {
        kinfac = max(0.0,(threshold - hn)/(0.025 * dx));
    }
    if(u_kin > 0.0)
    {
        float h_kin = u_kin * dx;
        kinfac = max(kinfac,min(1.0,max(0.0,(2.0 * h_kin - hn)/max(1e-9,h_kin))));
    }
    return min(1.0,kinfac);
}

void main()
{
    Ctrl c = C;
    uint li = GroupIndex();
    if(li >= ListCount(c,c.cur))
    {
        return;
    }
    uint tile = L[c.cur * uint(u_ntiles) + li];
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    int base = int(c.parity) * u_n;
    int nbase = (1 - int(c.parity)) * u_n;
    int lid = int(gl_LocalInvocationIndex);

    //the state of the tile and its edge cells
    for(int k = lid; k < 18 * 18; k += 256)
    {
        int lr = k/18;
        int lc = k - lr * 18;
        int gr = t_y * TS + lr - 1;
        int gc = t_x * TS + lc - 1;
        if(gr >= 0 && gc >= 0 && gr < u_rows && gc < u_cols)
        {
            int i = gr * u_cols + gc;
            sW[lr][lc] = W[base + i];
            sZ[lr][lc] = S[i].x;
        }else
        {
            sW[lr][lc] = vec4(0.0);
            sZ[lr][lc] = MVZ * 1.01;
        }
    }
    barrier();

    int lx = int(gl_LocalInvocationID.x);
    int ly = int(gl_LocalInvocationID.y);
    int r = t_y * TS + ly;
    int col = t_x * TS + lx;
    float outflow = 0.0;
    if(r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        vec4 st = S[i];
        float z = st.x;
        if(!IsMVZ(z))
        {
            double dtd = c.dt;
            float dtf = float(dtd);
            float dx = u_dx;
            vec4 w = sW[ly + 1][lx + 1];
            float h = w.x;
            float vx = w.y;
            float vy = w.z;
            float n = st.y;
            g_r = r; g_c = col; g_n = n;

            vec3 hll_x1 = vec3(0.0);
            vec3 hll_y1 = vec3(0.0);
            vec3 hll_x2 = vec3(0.0);
            vec3 hll_y2 = vec3(0.0);
            float h_add = 0.0;
            float fx_center = 0.0;
            float fy_center = 0.0;
            float sx_av = 0.0;
            float sy_av = 0.0;

            //east, west, south, north (the order of the CPU solver)
            const int dr[4] = int[4](0,0,1,-1);
            const int dc[4] = int[4](1,-1,0,0);
            const int cas[4] = int[4](1,1,2,2);
            const int ca2s[4] = int[4](1,-1,1,-1);
            for(int e = 0; e < 4; e++)
            {
                int r2 = r + dr[e];
                int c2 = col + dc[e];
                bool outside = r2 < 0 || c2 < 0 || r2 >= u_rows || c2 >= u_cols;
                vec4 w2 = sW[ly + 1 + dr[e]][lx + 1 + dc[e]];
                float z2 = sZ[ly + 1 + dr[e]][lx + 1 + dc[e]];
                EdgeFlux(h,vx,vy,z,dtf,dx,outside,z2,w2.x,w2.y,w2.z,cas[e],ca2s[e],fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,outflow);
            }

            sx_av = sx_av/dx;
            sy_av = sy_av/dx;
            h_add = h_add/dx;

            //rain and inflow (GetCellSourceRate), GetDHDT takes floats
            double raindhdt = double(u_rainfac * st.z)/3600000.0;
            raindhdt += double(u_srcfac * st.w)/3600000.0;
            float rainf = float(raindhdt);
            float hrate = float(double(h_add)/dtd);
            double dhdt = double(rainf + hrate);
            double hnd = double(h) + dhdt * dtd;
            hnd = min(1e4,max(0.0,hnd));
            if(isnan(hnd) || isinf(hnd))
            {
                hnd = 0.0;
            }
            float hn = float(hnd);

            //momentum (GetDUDT)
            float txm = float(R(dtd)/R(dx));
            float qxn = h * vx - (txm/dx) * (hll_x2.y - hll_x1.y) - (txm/dx) * (hll_y2.z - hll_y1.z);
            float qyn = h * vy - (txm/dx) * (hll_x2.z - hll_x1.z) - (txm/dx) * (hll_y2.y - hll_y1.y);
            float vsq = sqrt(vx * vx + vy * vy);
            float nsq1 = float((R(0.001) + R(n)) * (R(0.001) + R(n)) * R(GRAV)/R(max(0.01,Pow43(hn))));
            float nsq = float(R(nsq1) * R(vsq) * R(dtd));
            const float eps_h = 0.0001;
            float hn_d = max(0.0,hn);
            float h4 = hn_d * hn_d * hn_d * hn_d;
            float h_div = sqrt(h4 + max(h4,eps_h * eps_h * eps_h * eps_h))/(1.41421356 * max(1e-12,hn_d));
            float vxn = 0.0;
            float vyn = 0.0;
            if(hn_d > 1e-12)
            {
                vxn = (qxn/(1.0 + nsq))/h_div;
                vyn = (qyn/(1.0 + nsq))/h_div;
            }
            float kinfac = KinematicWeight(hn,dx);
            if(kinfac > 0.0)
            {
                float gx = 0.5 * sx_av;
                float gy = 0.5 * sy_av;
                float s = sqrt(gx * gx + gy * gy);
                vec2 vkin = vec2(0.0);
                if(hn > 0.0 && s > 1e-9)
                {
                    float v = pow(hn,float(2.0/3.0)) * sqrt(s)/(0.001 + n);
                    vkin = vec2(-v * gx/s,-v * gy/s);
                }
                vxn = kinfac * vkin.x + vxn * (1.0 - kinfac);
                vyn = kinfac * vkin.y + vyn * (1.0 - kinfac);
            }
            vxn = min(25.0,max(-25.0,vxn));
            vyn = min(25.0,max(-25.0,vyn));
            if(!IsNormal(vxn)) vxn = 0.0;
            if(!IsNormal(vyn)) vyn = 0.0;
            float dudtx = float(R(vxn - vx)/R(dtd));
            float dudty = float(R(vyn - vy)/R(dtd));
            float vxnew = float(R(vx) + R(dtd) * R(dudtx));
            float vynew = float(R(vy) + R(dtd) * R(dudty));
            W[nbase + i] = vec4(hn,vxnew,vynew,0.0);
        }else
        {
            W[nbase + i] = vec4(0.0);
        }
    }
    //outflow through the open boundary of this tile (only this work group writes the tile)
    sOut[lid] = outflow;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sOut[lid] += sOut[lid + s];
        }
        barrier();
    }
    if(lid == 0 && sOut[0] != 0.0)
    {
        P[tile * 4u] += double(sOut[0]);
    }
}
)";
}

// the timestep of the new state of the active tiles (FFLeafMinDT) and the active tiles of the next sub-step
// u_mode 0: the state of this sub-step (before the first step), 1: the new state
inline std::string KernelMark(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BTile { uint T[]; };
layout(std430, binding = 5) buffer BAux { vec4 AX[]; };    // local timestepping: t, dt, dt of the last step, its outflow; then dh/dt, du/dt
layout(std430, binding = 6) readonly buffer BTT { float TT[]; };   // earliest time of the cells of a tile

shared float sDt[256];
shared uint sFlags;

// a tile steps in this sub-step when it, or a neighbor tile, is behind the time limit (is_due of the CPU solver)
bool IsDue(int t_x, int t_y, double t_lim)
{
    int t = t_y * u_tx + t_x;
    if(double(TT[t]) <= t_lim) return true;
    if(t_x > 0 && double(TT[t - 1]) <= t_lim) return true;
    if(t_x < u_tx - 1 && double(TT[t + 1]) <= t_lim) return true;
    if(t_y > 0 && double(TT[t - u_tx]) <= t_lim) return true;
    if(t + u_tx < u_ntiles && double(TT[t + u_tx]) <= t_lim) return true;
    return false;
}

void Mark(uint t, uint g, uint nxt)
{
    if(atomicExchange(T[t],g) != g)
    {
        uint k = nxt == 0u? atomicAdd(C.count0,1u) : atomicAdd(C.count1,1u);
        L[nxt * uint(u_ntiles) + k] = t;
    }
}

void main()
{
    uint cur = C.cur;
    uint par = C.parity;
    uint g = C.gen + 1u;
    double courant = C.courant;
    double dtmin = C.dtmin;
    double dtouter = C.t_end;
    uint li = GroupIndex();
    if(li >= (cur == 0u? C.count0 : C.count1))
    {
        return;
    }
    uint tile = L[cur * uint(u_ntiles) + li];
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    int nb = u_mode == 0? int(par) * u_n : (1 - int(par)) * u_n;   //the state to look at
    int ob = u_mode == 0? (1 - int(par)) * u_n : int(par) * u_n;   //the other buffer
    int lid = int(gl_LocalInvocationIndex);
    if(lid == 0)
    {
        sFlags = 0u;
    }
    barrier();

    int lx = int(gl_LocalInvocationID.x);
    int ly = int(gl_LocalInvocationID.y);
    int r = t_y * TS + ly;
    int col = t_x * TS + lx;
    double dt_req_final = dtouter;
    float dx = u_dx;
    //local timestepping: the time of the next sub-step (this kernel runs before the time advances)
    bool due = true;
    if(u_lts != 0)
    {
        double tglob = u_mode == 0? C.t : C.t + C.dt;
        double dtl = u_mode == 0? C.dtlast : C.dt;
        due = IsDue(t_x,t_y,tglob + 1.5 * dtl);
    }
    if(due && r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        vec4 st = S[i];
        if(!IsMVZ(st.x))
        {
            vec4 w = W[nb + i];
            float h = w.x;
            float vx = w.y;
            float vy = w.z;
            uint f = 0u;
            //(the activity of the tile, also below for tiles that are not due)
            if(h > 0.0 || W[ob + i].x > 0.0 || u_rainfac * st.z > 0.0 || u_srcfac * st.w > 0.0)
            {
                f |= 1u;
            }
            if(h > 0.0)
            {
                if(lx == 0) f |= 2u;
                if(lx == TS - 1) f |= 4u;
                if(ly == 0) f |= 8u;
                if(ly == TS - 1) f |= 16u;
            }
            if(f != 0u)
            {
                atomicOr(sFlags,f);
            }
            const int dr[4] = int[4](0,0,1,-1);
            const int dc[4] = int[4](1,-1,0,0);
            for(int e = 0; e < 4; e++)
            {
                int r2 = r + dr[e];
                int c2 = col + dc[e];
                if(r2 < 0 || c2 < 0 || r2 >= u_rows || c2 >= u_cols)
                {
                    continue;
                }
                int i2 = r2 * u_cols + c2;
                float h_x1 = 0.0;
                float vh = 0.0;
                if(!IsMVZ(S[i2].x))
                {
                    vec4 w2 = W[nb + i2];
                    h_x1 = w2.x;
                    vh = e < 2? w2.y : w2.z;
                }
                float vmax = 50.0;
                float h_wave = max(0.0,max(h,h_x1));
                float c_wave = sqrt(9.81 * h_wave);
                float v_self = min(vmax,sqrt(vx * vx + vy * vy));
                float v_nb = min(vmax,abs(vh));
                float s_wave = max(v_self,v_nb) + c_wave;
                double dt_req = double(R(courant) * R(dx)/R(min(1000.0,max(0.01,s_wave))));
                dt_req_final = min(dt_req_final,dt_req);
            }
            double dt_floor = min(dtmin,0.5 * dt_req_final/max(1e-6,courant));
            dt_req_final = max(dt_floor,dt_req_final);
            if(u_lts != 0)
            {
                double dtleftn = max(0.0,dtouter - double(AX[i].x));
                AX[i].y = float(min(dtleftn,dt_req_final));
                double tglob = u_mode == 0? C.t : C.t + C.dt;
                dt_req_final = min(dt_req_final,max(0.0,dtouter - tglob));
            }
        }
    }
    if(!due && r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        vec4 st = S[i];
        if(!IsMVZ(st.x))
        {
            float h = W[nb + i].x;
            uint f = 0u;
            if(h > 0.0 || W[ob + i].x > 0.0 || u_rainfac * st.z > 0.0 || u_srcfac * st.w > 0.0) f |= 1u;
            if(h > 0.0)
            {
                if(lx == 0) f |= 2u;
                if(lx == TS - 1) f |= 4u;
                if(ly == 0) f |= 8u;
                if(ly == TS - 1) f |= 16u;
            }
            if(f != 0u) atomicOr(sFlags,f);
        }
    }
    sDt[lid] = due? float(dt_req_final) : 3.0e38;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sDt[lid] = min(sDt[lid],sDt[lid + s]);
        }
        barrier();
    }
    if(lid == 0)
    {
        atomicMin(C.dtbits,floatBitsToUint(sDt[0]));
        uint fl = sFlags;
        uint nxt = 1u - cur;
        if((fl & 1u) != 0u)
        {
            Mark(tile,g,nxt);
        }
        if((fl & 2u) != 0u && t_x > 0) Mark(tile - 1u,g,nxt);
        if((fl & 4u) != 0u && t_x < u_tx - 1) Mark(tile + 1u,g,nxt);
        if((fl & 8u) != 0u && t_y > 0) Mark(tile - uint(u_tx),g,nxt);
        if((fl & 16u) != 0u && int(tile) + u_tx < u_ntiles) Mark(tile + uint(u_tx),g,nxt);
    }
}
)";
}

// end of a sub-step: the time, the timestep of the next sub-step, the swap of the tile lists and the dispatch arguments
inline std::string KernelFinish(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 1) in;
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 5) buffer BArgs { uint A[]; };

void main()
{
    if(C.done != 0u)
    {
        A[0] = 0u; A[1] = 1u; A[2] = 1u;
        return;
    }
    if(C.pending != 0u)
    {
        double dtleft_before = max(0.0,C.t_end - C.t);
        if(C.dt < 0.999 * dtleft_before || C.iters == 0u)
        {
            C.stat_dtmin = min(C.stat_dtmin,C.dt);
        }
        C.stat_dtmax = max(C.stat_dtmax,C.dt);
        C.t = C.t + C.dt;
        C.dtlast = C.dt;
        C.iters = C.iters + 1u;
        C.parity = 1u - C.parity;
        C.pending = 0u;
        C.sub = (C.sub + 1u) % (1u << uint(u_lmax));
    }
    //the tiles marked for the next sub-step become the current list
    uint nxt = 1u - C.cur;
    C.cur = nxt;
    C.gen = C.gen + 1u;
    if(nxt == 0u) C.count1 = 0u; else C.count0 = 0u;
    uint n = nxt == 0u? C.count0 : C.count1;

    double dtleft = max(0.0,C.t_end - C.t);
    if(!(C.t < C.t_end) || n == 0u && dtleft <= 0.0)
    {
        C.done = 1u;
        A[0] = 0u; A[1] = 1u; A[2] = 1u;
        return;
    }
    if(C.sub == 0u)
    {
        //(with subgrid levels: a new time step at the start of a group of sub-steps, so all levels end together)
        double ng = double(1u << uint(u_lmax));
        double dt = double(uintBitsToFloat(C.dtbits));
        dt = min(dt,C.t_end);
        dt = min(dtleft,dt);
        dt = min(1.5 * C.dtlast,dt);
        dt = min(dtleft/ng,dt);
        C.dt = dt;
        C.dtbits = floatBitsToUint(3.0e38);
    }
    C.pending = 1u;
    C.stat_cells += double(n) * 256.0;
    uint a0, a1;
    SetArgs(a0,a1,n);
    A[0] = a0; A[1] = a1; A[2] = 1u;
}
)";
}

// all tiles: active when they have water (in either state buffer) or rain or inflow; the list of this sub-step
inline std::string KernelActivate(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BTile { uint T[]; };

shared uint sAct;

void main()
{
    uint tile = GroupIndex();
    if(tile >= uint(u_ntiles))
    {
        return;
    }
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    if(gl_LocalInvocationIndex == 0u)
    {
        sAct = 0u;
    }
    barrier();
    int r = t_y * TS + int(gl_LocalInvocationID.y);
    int col = t_x * TS + int(gl_LocalInvocationID.x);
    if(r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        vec4 st = S[i];
        if(!IsMVZ(st.x) && (W[i].x > 0.0 || W[u_n + i].x > 0.0 || u_rainfac * st.z > 0.0 || u_srcfac * st.w > 0.0))
        {
            sAct = 1u;
        }
    }
    barrier();
    if(gl_LocalInvocationIndex == 0u && sAct != 0u)
    {
        uint cur = C.cur;
        T[tile] = C.gen;
        uint k = cur == 0u? atomicAdd(C.count0,1u) : atomicAdd(C.count1,1u);
        L[cur * uint(u_ntiles) + k] = tile;
    }
}
)";
}

// the dispatch arguments of the current list (after the activation)
inline std::string KernelArgs(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 1) in;
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 5) buffer BArgs { uint A[]; };
void main()
{
    uint n = C.cur == 0u? C.count0 : C.count1;
    uint a0, a1;
    SetArgs(a0,a1,n);
    A[0] = a0; A[1] = a1; A[2] = 1u;
}
)";
}

// maxima, arrival time and the sums of the mass balance at the end of an outer step (the output loop of the CPU step)
inline std::string KernelOutputs(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BPart { double P[]; };
layout(std430, binding = 5) readonly buffer BChan { vec2 CH[]; };  // water height and discharge of the channel per cell
layout(std430, binding = 6) buffer BOutA { vec4 OA[]; };   // hmax, vmax, vx and vy at vmax
layout(std430, binding = 7) buffer BOutB { vec2 OB[]; };   // qmax, arrival time
uniform int u_all;

shared float sSt[256];
shared float sQe[256];

bool OutOrMV(int r, int c)
{
    return r < 0 || c < 0 || r >= u_rows || c >= u_cols || IsMVZ(S[r * u_cols + c].x);
}

void main()
{
    uint li = GroupIndex();
    //u_all: every tile (the subgrid solver, its tiles are coarse), otherwise the active tiles
    if(u_all != 0? li >= uint(u_ntiles) : li >= (C.cur == 0u? C.count0 : C.count1))
    {
        return;
    }
    uint tile = u_all != 0? li : L[C.cur * uint(u_ntiles) + li];
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    int base = int(C.parity) * u_n;
    int lid = int(gl_LocalInvocationIndex);
    int r = t_y * TS + int(gl_LocalInvocationID.y);
    int col = t_x * TS + int(gl_LocalInvocationID.x);
    float storage = 0.0;
    float qedge = 0.0;
    float dx = u_dxs;
    if(r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        if(!IsMVZ(S[i].x))
        {
            vec4 w = W[base + i];
            float h = w.x;
            float vx = w.y;
            float vy = w.z;
            vec2 ch = u_haschan != 0? CH[i] : vec2(0.0);
            float h2d = h;
            h = h + ch.x;
            vec4 oa = OA[i];
            vec2 ob = OB[i];
            oa.x = max(oa.x,h);
            float v_mag = sqrt(vx * vx + vy * vy);
            if(h > 0.01 && v_mag > oa.y)
            {
                oa.y = v_mag;
                oa.z = vx;
                oa.w = vy;
            }
            float q_cell = h * dx * v_mag + ch.y;
            ob.x = max(ob.x,q_cell);
            if(h > u_atthr && ob.y == 0.0)
            {
                ob.y = max(1e-6,float(C.time_sec/3600.0));
            }
            OA[i] = oa;
            OB[i] = ob;
            storage = h2d * u_dx * u_dx;
            if(r == 0 || r == u_rows - 1 || col == 0 || col == u_cols - 1 || OutOrMV(r - 1,col) || OutOrMV(r + 1,col) || OutOrMV(r,col + 1) || OutOrMV(r,col - 1))
            {
                qedge = h * abs(vx) * dx + h * abs(vy) * dx;
            }
        }
    }
    sSt[lid] = storage;
    sQe[lid] = qedge;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sSt[lid] += sSt[lid + s];
            sQe[lid] += sQe[lid + s];
        }
        barrier();
    }
    if(lid == 0)
    {
        P[tile * 4u + 1u] = double(sSt[0]);
        P[tile * 4u + 2u] = double(sQe[0]);
    }
}
)";
}

// the sums over all tiles (outflow, storage, edge discharge) and the storm water drainage, into the control block
inline std::string KernelReduce(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 4) readonly buffer BPart { double P[]; };
layout(std430, binding = 5) readonly buffer BDrain { double D[]; };
uniform int u_ndrain;

shared double sA[256];
shared double sB[256];
shared double sC[256];
shared double sD[256];

void main()
{
    int lid = int(gl_LocalInvocationIndex);
    double a = 0.0, b = 0.0, c = 0.0, d = 0.0;
    for(int t = lid; t < u_ntiles; t += 256)
    {
        a += P[t * 4];
        b += P[t * 4 + 1];
        c += P[t * 4 + 2];
    }
    for(int t = lid; t < u_ndrain; t += 256)
    {
        d += D[t];
    }
    sA[lid] = a; sB[lid] = b; sC[lid] = c; sD[lid] = d;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sA[lid] += sA[lid + s];
            sB[lid] += sB[lid + s];
            sC[lid] += sC[lid + s];
            sD[lid] += sD[lid + s];
        }
        barrier();
    }
    if(lid == 0)
    {
        C.stat_out = sA[0];
        C.stat_storage = sB[0];
        C.stat_qedge = sC[0];
        C.stat_drain = sD[0];
    }
}
)";
}

// culverts, in their order (FlowStructures): water from the inlet zone to the outlet zone, from the level difference
inline std::string KernelCulverts(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 1) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BCulv { float CV[]; };     // per culvert: q, efficiency
layout(std430, binding = 4) readonly buffer BZone { int ZO[]; };      // per culvert: in start, in end, out start, out end
layout(std430, binding = 5) readonly buffer BZPix { int ZP[]; };      // cell indices of the zones
layout(std430, binding = 6) buffer BCulvOut { float CO[]; };          // per culvert: largest discharge, largest model capacity
uniform int u_nculv;
uniform float u_sdt;

void main()
{
    int base = int(C.parity) * u_n;
    double dt = double(u_sdt);
    double dx = double(u_dxs);
    double a = dx * dx;
    for(int k = 0; k < u_nculv; k++)
    {
        int i0 = ZO[k * 4], i1 = ZO[k * 4 + 1], o0 = ZO[k * 4 + 2], o1 = ZO[k * 4 + 3];
        if(i1 <= i0 || o1 <= o0)
        {
            continue;
        }
        double eta_in = -1e30;
        double v_in = 0.0;
        double a_in = 0.0;
        for(int j = i0; j < i1; j++)
        {
            int p = ZP[j];
            float h = W[base + p].x;
            if(h > 0.001)
            {
                eta_in = max(eta_in,double(S[p].x + h));
                v_in += a * double(h);
                a_in += a;
            }
        }
        if(!(v_in > 0.0))
        {
            continue;
        }
        double eta_out = -1e30;
        double z_out_min = 1e30;
        double a_out = 0.0;
        for(int j = o0; j < o1; j++)
        {
            int p = ZP[j];
            float z = S[p].x;
            float h = W[base + p].x;
            a_out += a;
            z_out_min = min(z_out_min,double(z));
            if(h > 0.001)
            {
                eta_out = max(eta_out,double(z + h));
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
        double q_cap = double(CV[k * 2]) * double(CV[k * 2 + 1]);
        double q_head = q_cap * sqrt(dh/0.5);
        double v_eq = dh * a_in * a_out/(a_in + a_out);
        double v_lim = min(0.5 * v_in,0.5 * v_eq);
        double v = min(min(q_head,q_cap) * dt,v_lim);
        if(!(v > 0.0) || isinf(v) || isnan(v))
        {
            continue;
        }
        double frac = v/v_in;
        for(int j = i0; j < i1; j++)
        {
            int p = ZP[j];
            float h = W[base + p].x;
            if(h > 0.001)
            {
                W[base + p].x = float(double(h) * (1.0 - frac));
            }
        }
        double dh_out = v/a_out;
        for(int j = o0; j < o1; j++)
        {
            int p = ZP[j];
            W[base + p].x = W[base + p].x + float(dh_out);
        }
        CO[k * 2] = max(CO[k * 2],float(v/dt));
        CO[k * 2 + 1] = max(CO[k * 2 + 1],float(min(q_head * dt,v_lim)/dt));
    }
}
)";
}

// storm water drainage: every cell with a capacity drains the water on it, up to that rate
inline std::string KernelDrains(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 1) buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BIdx { int SI[]; };
layout(std430, binding = 4) readonly buffer BCap { float SC[]; };
layout(std430, binding = 5) buffer BTot { float ST[]; };
layout(std430, binding = 6) buffer BDrain { double D[]; };
uniform int u_nsdc;
uniform float u_sdt;
shared double sV[256];

void main()
{
    int k = int(GroupIndex()) * 256 + int(gl_LocalInvocationIndex);
    int lid = int(gl_LocalInvocationIndex);
    double v = 0.0;
    if(k < u_nsdc)
    {
        int base = int(C.parity) * u_n;
        int p = SI[k];
        float cap = SC[k];
        float h = W[base + p].x;
        if(cap > 0.0 && h > 0.0)
        {
            double a_px = double(u_dxs) * double(u_dxs);
            v = min(double(cap)/3600000.0 * double(u_sdt) * a_px,double(h) * a_px);
            W[base + p].x = float(max(0.0,double(h) - v/a_px));
            ST[k] += float(v/a_px);
        }
    }
    sV[lid] = v;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sV[lid] += sV[lid + s];
        }
        barrier();
    }
    if(lid == 0)
    {
        D[GroupIndex()] = sV[0];
    }
}
)";
}

// reservoirs: of the water in the reservoir zone at most the pass capacity flows on, the rest is stored until full
// (one work group per reservoir)
inline std::string KernelReservoirs(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 1) buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) buffer BRes { float RV[]; };          // per reservoir: volume, stored volume, pass volume (m3/s), inflow
layout(std430, binding = 4) readonly buffer BROff { int RO[]; };  // first pixel of every reservoir (n + 1)
layout(std430, binding = 5) readonly buffer BRPix { int RP[]; };
uniform float u_sdt;
shared double sV[256];
shared double sFrac;

void main()
{
    int k = int(gl_WorkGroupID.x);
    int lid = int(gl_LocalInvocationIndex);
    int base = int(C.parity) * u_n;
    double room = max(0.0,double(RV[k * 4]) - double(RV[k * 4 + 1]));
    if(!(room > 0.0))
    {
        return;
    }
    double a = double(u_dxs) * double(u_dxs);
    double v = 0.0;
    for(int j = RO[k] + lid; j < RO[k + 1]; j += 256)
    {
        float h = W[base + RP[j]].x;
        if(h > 0.0)
        {
            v += a * double(h);
        }
    }
    sV[lid] = v;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sV[lid] += sV[lid + s];
        }
        barrier();
    }
    if(lid == 0)
    {
        double v_zone = sV[0];
        double v_pass = max(0.0,double(RV[k * 4 + 2])) * double(u_sdt);
        double vs = min(room,max(0.0,v_zone - v_pass));
        sFrac = 0.0;
        if(vs > 0.0 && v_zone > 0.0)
        {
            sFrac = vs/v_zone;
            RV[k * 4 + 1] += float(vs);
            RV[k * 4 + 3] += float(vs);
        }
    }
    barrier();
    double frac = sFrac;
    if(frac > 0.0)
    {
        for(int j = RO[k] + lid; j < RO[k + 1]; j += 256)
        {
            int p = RP[j];
            float h = W[base + p].x;
            if(h > 0.0)
            {
                W[base + p].x = float(double(h) * (1.0 - frac));
            }
        }
    }
}
)";
}

// the water height of a list of cells into a compact buffer (u_mode 0), or back from it (u_mode 1): the cells that the
// channels exchange water with
inline std::string KernelGather(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 1) buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BIdx { int CI[]; };
layout(std430, binding = 4) buffer BVal { float CV[]; };
uniform int u_count;
void main()
{
    int k = int(GroupIndex()) * 256 + int(gl_LocalInvocationIndex);
    if(k >= u_count)
    {
        return;
    }
    int i = int(C.parity) * u_n + CI[k];
    if(u_mode == 0)
    {
        CV[k] = W[i].x;
    }else
    {
        W[i].x = CV[k];
    }
}
)";
}

// the water height and discharge of the channels into the cells of the channels (for the outputs)
inline std::string KernelChanSet(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 3) readonly buffer BIdx { int CI[]; };
layout(std430, binding = 4) readonly buffer BVal { vec2 CV[]; };
layout(std430, binding = 5) buffer BChan { vec2 CH[]; };
uniform int u_count;
void main()
{
    int k = int(GroupIndex()) * 256 + int(gl_LocalInvocationIndex);
    if(k < u_count)
    {
        CH[CI[k]] = CV[k];
    }
}
)";
}

// the outputs of the cells of the channels (also when the surface around them is dry, so their tile is not active)
inline std::string KernelChanOutputs(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BIdx { int CI[]; };
layout(std430, binding = 5) readonly buffer BChan { vec2 CH[]; };
layout(std430, binding = 6) buffer BOutA { vec4 OA[]; };
layout(std430, binding = 7) buffer BOutB { vec2 OB[]; };
uniform int u_count;
void main()
{
    int k = int(GroupIndex()) * 256 + int(gl_LocalInvocationIndex);
    if(k >= u_count)
    {
        return;
    }
    int i = CI[k];
    vec4 w = W[int(C.parity) * u_n + i];
    vec2 ch = CH[i];
    float h = w.x + ch.x;
    float vx = w.y;
    float vy = w.z;
    vec4 oa = OA[i];
    vec2 ob = OB[i];
    oa.x = max(oa.x,h);
    float v_mag = sqrt(vx * vx + vy * vy);
    if(h > 0.01 && v_mag > oa.y)
    {
        oa.y = v_mag;
        oa.z = vx;
        oa.w = vy;
    }
    ob.x = max(ob.x,h * u_dxs * v_mag + ch.y);
    if(h > u_atthr && ob.y == 0.0)
    {
        ob.y = max(1e-6,float(C.time_sec/3600.0));
    }
    OA[i] = oa;
    OB[i] = ob;
}
)";
}

// local timestepping, pass 2: which cells step in this sub-step and with which timestep (FFLeafSetDT); the flag of the
// tile (stepping or not) in P[tile * 4 + 3]
inline std::string KernelSetDt(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BPart { double P[]; };
layout(std430, binding = 5) buffer BAux { vec4 AX[]; };
layout(std430, binding = 6) readonly buffer BTT { float TT[]; };
shared uint sStep;

bool IsDue(int t_x, int t_y, double t_lim)
{
    int t = t_y * u_tx + t_x;
    if(double(TT[t]) <= t_lim) return true;
    if(t_x > 0 && double(TT[t - 1]) <= t_lim) return true;
    if(t_x < u_tx - 1 && double(TT[t + 1]) <= t_lim) return true;
    if(t_y > 0 && double(TT[t - u_tx]) <= t_lim) return true;
    if(t + u_tx < u_ntiles && double(TT[t + u_tx]) <= t_lim) return true;
    return false;
}

void main()
{
    uint li = GroupIndex();
    if(li >= (C.cur == 0u? C.count0 : C.count1))
    {
        return;
    }
    uint tile = L[C.cur * uint(u_ntiles) + li];
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    double tglob = C.t;
    double dt = C.dt;
    double dttot = C.t_end;
    double dtmin = dt;
    if(gl_LocalInvocationIndex == 0u)
    {
        sStep = 0u;
    }
    barrier();
    bool due = IsDue(t_x,t_y,tglob + 1.5 * C.dtlast);
    int r = t_y * TS + int(gl_LocalInvocationID.y);
    int col = t_x * TS + int(gl_LocalInvocationID.x);
    if(due && r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        if(!IsMVZ(S[i].x))
        {
            vec4 a = AX[i];
            bool has_self_dt = tglob + 1.0 * dt > double(a.x);
            bool has_neighbor_dt = false;
            const int dr[4] = int[4](0,0,1,-1);
            const int dc[4] = int[4](1,-1,0,0);
            for(int e = 0; e < 4; e++)
            {
                int r2 = r + dr[e], c2 = col + dc[e];
                if(r2 >= 0 && c2 >= 0 && r2 < u_rows && c2 < u_cols && !IsMVZ(S[r2 * u_cols + c2].x) && tglob + 1.0 * dt > double(AX[r2 * u_cols + c2].x))
                {
                    has_neighbor_dt = true;
                }
            }
            float guess = a.y;
            if(has_self_dt)
            {
                AX[i].y = float(min(dttot,max(dtmin,min(dttot - tglob,double(a.y)))));
                atomicOr(sStep,1u);
            }else if(has_neighbor_dt)
            {
                double dt_catchup = max(dtmin,min(dttot - tglob,double(a.x)) - min(dttot,tglob));
                AX[i].y = float(min(dt_catchup,max(dtmin,double(guess))));
                atomicOr(sStep,1u);
            }else
            {
                AX[i].y = 0.0;
            }
        }
    }
    barrier();
    if(gl_LocalInvocationIndex == 0u)
    {
        P[tile * 4u + 3u] = sStep != 0u? 1.0 : 0.0;
    }
}
)";
}

// local timestepping, pass 3: mass and momentum of the cells that step (FFLeafMassMomentum and FFLeafFlux with sdt): a
// cell first goes back to the time of this sub-step (the part of its last step beyond it is undone), a neighbor that does
// not step gives the edge flux it stored, the others are also taken back in time
inline std::string KernelStepSdt(bool exact)
{
    std::string k = KernelStep(exact);
    //the buffers of local timestepping
    std::string decl = R"(layout(std430, binding = 4) buffer BPart { double P[]; };            // per tile: outflow, storage, edge discharge)";
    size_t at = k.find(decl);
    k.replace(at,decl.size(),R"(layout(std430, binding = 4) buffer BPart { double P[]; };            // per tile: outflow, storage, edge discharge, stepping
layout(std430, binding = 5) readonly buffer BAux { vec4 AX[]; };     // t, dt, dt of the last step, its outflow (N); dh/dt, du/dt (N)
layout(std430, binding = 6) buffer BAuxN { vec4 AN[]; };             // the new values (N + N)
layout(std430, binding = 7) buffer BFlux { vec4 FS[]; };             // stored edge fluxes: 4 sides per cell (mass, momentum, momentum, slope))");
    //the flux function with local timestepping replaces the simple one
    std::string f0 = "// flux over one edge (MomentumFluxGet / FFLeafFlux for a neighbor of the same size)";
    at = k.find(f0);
    k.insert(at,R"(
// flux over one edge with local timestepping (FFLeafFlux with sdt); side: 0 east, 1 west, 2 south, 3 north
void EdgeFluxSdt(float h, float vx, float vy, float z, float dtf, float dx, bool outside, int i2, int side, float z_x1, float h_x1, float vx_x1, float vy_x1, int ca, int ca2,
                 double tglob, inout vec4 store,
                 inout float fx_center, inout float fy_center, inout float h_add, inout vec3 hll_x1, inout vec3 hll_x2, inout vec3 hll_y1, inout vec3 hll_y2,
                 inout float sx_av, inout float sy_av, inout float outflow)
{
    float dxh = float(R(0.5) * R(abs(dx) + abs(dx)));
    float dx_w = min(abs(dx),abs(dx));
    float dtlo = dtf;
    float dt_x1 = dtf;
    bool inside = !outside && !IsMVZ(z_x1);
    if(inside)
    {
        vec4 an = AX[i2];
        float dt_other = an.y;
        if(dt_other < 1e-12)
        {
            //the neighbor skips this sub-step: the edge flux it stored for its own last step
            int opp = side == 0? 1 : (side == 1? 0 : (side == 2? 3 : 2));
            vec4 fs = FS[i2 * 4 + opp];
            float m_in = -fs.x;
            float f_y = fs.y;
            float f_z = fs.z;
            float s_e = fs.w;
            h_add += dx_w * m_in * dtf/max(1e-12,dx);
            float h_star_e = max(0.0,h - max(0.0,z_x1 - z));
            float f_hr_e = float(R(0.5) * R(GRAV) * R(h * h - h_star_e * h_star_e));
            if(ca == 1)
            {
                sx_av += dx_w * s_e;
                if(ca2 == 1) { hll_x2.y = hll_x2.y + dx_w * (f_y + f_hr_e); hll_x2.z = hll_x2.z + dx_w * f_z; }
                else { hll_x1.y = hll_x1.y + dx_w * (f_y + f_hr_e); hll_x1.z = hll_x1.z + dx_w * f_z; }
            }else
            {
                sy_av += dx_w * s_e;
                if(ca2 == 1) { hll_y2.y = hll_y2.y + dx_w * (f_y + f_hr_e); hll_y2.z = hll_y2.z + dx_w * f_z; }
                else { hll_y1.y = hll_y1.y + dx_w * (f_y + f_hr_e); hll_y1.z = hll_y1.z + dx_w * f_z; }
            }
            float w_e = dx_w/max(1e-12,dx);
            store += vec4(w_e * m_in,w_e * f_y,w_e * f_z,w_e * s_e);
            return;
        }
        dtlo = max(dtlo,dt_other);
        //the neighbor at the time of this sub-step
        vec4 dn = AX[u_n + i2];
        float frac = float(min(1.0,max(0.0,double(an.x) - tglob)/max(1e-12,double(an.z))));
        h_x1 = max(0.0,h_x1 - an.z * dn.x * frac);
        vx_x1 -= an.z * dn.y * frac;
        vy_x1 -= an.z * dn.z * frac;
        dt_x1 = dt_other;
    }
    bool is_open_edge = false;
    if(outside || IsMVZ(z_x1))
    {
        if(!outside && u_ocean != 0)
        {
            z_x1 = z; h_x1 = max(0.0,u_oceanlevel - z); vx_x1 = 0.0; vy_x1 = 0.0;
        }else
        {
            is_open_edge = true;
            OpenEdgeGhost(h,vx,vy,z,dx,ca,ca2,z_x1,h_x1,vx_x1,vy_x1);
        }
    }
    float zc_x1 = z_x1 < -99995.0? z : z_x1;
    float h_corr_x1 = max(0.0,(h_x1 - max(0.0,z - zc_x1)));
    float h_corr_x1b = max(0.0,(h - max(0.0,zc_x1 - z)));
    float vmax = float(R(1.0) * R(dxh)/R(max(1e-6,max(dtlo,dtf))));
    vx_x1 = min(vmax,max(-vmax,vx_x1));
    vy_x1 = min(vmax,max(-vmax,vy_x1));
    float zh = z + h;
    float fr = min(1.0,h_x1/max(0.0001,h));
    float zh_x1 = fr * (zc_x1 + h_x1) + (1.0 - fr) * min(zh,zc_x1 + h_x1);
    float sx_zh_x1 = float(ca2) * min(0.5,max(-0.5,(zh_x1 - zh)/dxh));
    float sx_zh = min(1.0,max(-1.0,sx_zh_x1));
    float vxh = min(vmax,max(-vmax,vx));
    float vyh = min(vmax,max(-vmax,vy));
    if(ca == 2)
    {
        float temp = vy_x1; vy_x1 = vx_x1; vx_x1 = temp;
        temp = vyh; vyh = vxh; vxh = temp;
    }
    vec3 f = vec3(0.0);
    if(!(z_x1 < -99995.0))
    {
        f = ca2 == 1? HLL(h_corr_x1b,vxh,vyh,h_corr_x1,vx_x1,vy_x1) : HLL(h_corr_x1,vx_x1,vy_x1,h_corr_x1b,vxh,vyh);
    }
    float Cl = 0.25;
    float tx = dtf/dx;
    float flux_x1 = tx * (-float(ca2) * f.x);
    float rate_x1 = flux_x1/max(1e-12,dtf);
    float size_ratio = abs(dx)/max(1e-12,abs(dx));
    rate_x1 = max(-h * Cl/max(1e-12,dtf),min(h_x1 * size_ratio * Cl/max(1e-12,dt_x1),rate_x1));
    flux_x1 = rate_x1 * dtf;
    if(is_open_edge)
    {
        flux_x1 = min(0.0,flux_x1);
        outflow += -dx_w * flux_x1 * dx;
    }
    h_add = float(R(h_add) + R(1.0) * R(dx_w) * R(flux_x1));
    float f_centre = float(R(0.5) * R(GRAV) * R((z + h) - (z < zc_x1? min(zc_x1,z + h) : min(z,zc_x1 + h_x1))) * R(h_corr_x1 + h_corr_x1b));
    float f_hr = float(R(0.5) * R(GRAV) * R(h * h - h_corr_x1b * h_corr_x1b));
    if(ca == 1)
    {
        fx_center += dx_w * f_centre;
        sx_av += dx_w * sx_zh;
        if(ca2 == 1) { hll_x2.y = hll_x2.y + dx_w * (f.y + f_hr); hll_x2.z = hll_x2.z + dx_w * f.z; }
        else { hll_x1.y = hll_x1.y + dx_w * (f.y + f_hr); hll_x1.z = hll_x1.z + dx_w * f.z; }
    }else
    {
        fy_center += dx_w * f_centre;
        sy_av += dx_w * sx_zh;
        if(ca2 == 1) { hll_y2.y = hll_y2.y + dx_w * (f.y + f_hr); hll_y2.z = hll_y2.z + dx_w * f.z; }
        else { hll_y1.y = hll_y1.y + dx_w * (f.y + f_hr); hll_y1.z = hll_y1.z + dx_w * f.z; }
    }
    float w_e = dx_w/max(1e-12,dx);
    store += vec4(w_e * flux_x1 * dx/max(1e-12,dtf),w_e * f.y,w_e * f.z,w_e * sx_zh);
}

)");
    //the update of a cell: only cells that step, back to the time of the sub-step first
    std::string a = R"(        if(!IsMVZ(z))
        {
            double dtd = c.dt;)";
    at = k.find(a);
    k.replace(at,a.size(),R"(        vec4 ax = AX[i];
        bool tile_steps = P[tile * 4u + 3u] > 0.5;
        if(!IsMVZ(z) && tile_steps && ax.y > 1e-12)
        {
            double tglob = c.t;
            double dtd = double(ax.y);)");
    //the state of the cell at the time of the sub-step
    a = R"(            float n = st.y;
)";
    at = k.find(a,at);
    k.replace(at,a.size(),R"(            float n = st.y;
            vec4 dd = AX[u_n + i];
            float frac_r = float(min(1.0,max(0.0,double(ax.x) - tglob)/max(1e-12,double(ax.z))));
            h = max(0.0,h - ax.z * dd.x * frac_r);
            vx -= ax.z * dd.y * frac_r;
            vy -= ax.z * dd.z * frac_r;
            outflow -= ax.w * frac_r;
            float outflow_cell = 0.0;
)");
    a = R"(                EdgeFlux(h,vx,vy,z,dtf,dx,outside,z2,w2.x,w2.y,w2.z,cas[e],ca2s[e],fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,outflow);)";
    at = k.find(a,at);
    k.replace(at,a.size(),R"(                vec4 store = vec4(0.0);
                int i2 = outside? 0 : r2 * u_cols + c2;
                EdgeFluxSdt(h,vx,vy,z,dtf,dx,outside,i2,e,z2,w2.x,w2.y,w2.z,cas[e],ca2s[e],tglob,store,fx_center,fy_center,h_add,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,outflow_cell);
                FS[i * 4 + e] = store;)");
    a = R"(            W[nbase + i] = vec4(hn,vxnew,vynew,0.0);
        }else)";
    at = k.find(a,at);
    k.replace(at,a.size(),R"(            W[nbase + i] = vec4(hn,vxnew,vynew,0.0);
            outflow += outflow_cell;
            AN[i] = vec4(float(tglob + dtd),ax.y,outflow_cell,0.0);
            AN[u_n + i] = vec4(float(dhdt),dudtx,dudty,0.0);
        }else if(!IsMVZ(z))
        {
            //not stepping: the state stays
            W[nbase + i] = sW[ly + 1][lx + 1];
        }else)");
    return k;
}

// local timestepping, pass 4: the new values of the cells that stepped become the current ones, and the earliest time of
// the tile (FFLeafCopy)
inline std::string KernelCopySdt(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BList { uint L[]; };
layout(std430, binding = 4) readonly buffer BPart { double P[]; };
layout(std430, binding = 5) buffer BAux { vec4 AX[]; };
layout(std430, binding = 6) readonly buffer BAuxN { vec4 AN[]; };
layout(std430, binding = 7) buffer BTT { float TT[]; };
shared float sT[256];
void main()
{
    uint li = GroupIndex();
    if(li >= (C.cur == 0u? C.count0 : C.count1))
    {
        return;
    }
    uint tile = L[C.cur * uint(u_ntiles) + li];
    if(!(P[tile * 4u + 3u] > 0.5))
    {
        return;
    }
    int t_x = int(tile) % u_tx;
    int t_y = int(tile) / u_tx;
    int lid = int(gl_LocalInvocationIndex);
    int r = t_y * TS + int(gl_LocalInvocationID.y);
    int col = t_x * TS + int(gl_LocalInvocationID.x);
    float tmin = 3.0e38;
    if(r < u_rows && col < u_cols)
    {
        int i = r * u_cols + col;
        if(!IsMVZ(S[i].x))
        {
            vec4 a = AX[i];
            if(a.y > 1e-12)
            {
                vec4 an = AN[i];
                a.x = an.x;
                a.z = an.y;
                a.w = an.z;
                AX[u_n + i] = AN[u_n + i];
            }
            a.y = 0.0;
            AX[i] = a;
            tmin = a.x;
        }
    }
    sT[lid] = tmin;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sT[lid] = min(sT[lid],sT[lid + s]);
        }
        barrier();
    }
    if(lid == 0)
    {
        TT[tile] = sT[0];
    }
}
)";
}

// local timestepping: the local time of every cell back to 0 at the start of an outer step
inline std::string KernelResetTimes(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 5) buffer BAux { vec4 AX[]; };
void main()
{
    uint k = GroupIndex() * 256u + gl_LocalInvocationIndex;
    if(k < uint(u_n))
    {
        AX[k].x = 0.0;
    }
}
)";
}

// --- subgrid ------------------------------------------------------------------------------------------------------------
//
// The subgrid solver computes on cells of N x N cells of the elevation model (pixels), with what the pixels tell about
// storage and conveyance. N differs per tile: a tile covers u_F x u_F pixels (16 cells of the coarsest size) and has one
// level N; it is computed as blocks of 16 x 16 cells (one work group each), so a fine tile has more blocks. Inside a
// block everything is a regular grid; only at the edges of a block the neighbor cells are looked up from their pixel.
//  - the volume of a cell at a water level is the sum over its pixels of level - z, for the pixels whose spill height
//    (the height to cross from the main pool of the cell) is below the level: a levee or wall inside a cell separates
//    the pixels behind it until the water is over its crest. The level of a volume is exact, the mass is conserved,
//  - the flow over a face uses the depths over the sills of the pixels along it (the higher pixel across the face, a
//    ridge just behind it, and the spill heights of both pixels), so ditches and streets narrower than a cell stay
//    connected and levees block,
//  - where a cell meets finer cells, the face is split in the faces of the finer cells: each part is computed with the
//    same values by both cells (the finer cell's sills), so what leaves one cell enters the other,
//  - fluxes: HLL with the hydrostatic reconstruction of Audusse (a lake at rest stays at rest over any sill), at most a
//    quarter of the upstream volume per face in a step; friction: Manning with the conveyance of the pixel depths,
//  - the state per cell: x the mean depth of the wet part (time step, activity), y and z the velocity of the water, w the
//    volume per area (the variable that is stepped),
//  - the pixel grid is rebuilt for the structures, channels and outputs: the water surface follows the terrain for thin
//    flow and the levels of the neighbors for ponded water, shifted so the pixels hold exactly the volume of the cell;
//    changes of the pixel depths (structures, channels) go back into the volume of the cells.
// Buffers: BT holds the tiles (level, first block, blocks per side) and then the blocks (tile, position, offset of the
// storage pairs, offset of the sills) in G (one float buffer: pairs of spill height and elevation, sorted, then the
// sills of the four faces of every cell).

inline std::string SGCommon()
{
    return R"(
uniform int u_F;         // pixels per tile side
uniform int u_TX;        // tiles in x
uniform int u_ntt;       // tiles
uniform int u_fcols;     // pixel grid
uniform int u_frows;
uniform int u_fn;
uniform int u_nmin;      // the finest level (pixels per cell side)
#define BIGZ 3.0e38
#define SGK 32           // levels of the tables of cells larger than 16 x 16 pixels

// the cell that holds a pixel (-1 outside the model), and its level
int CellAt(int fx, int fy, out int N)
{
    N = 1;
    if(fx < 0 || fy < 0 || fx >= u_fcols || fy >= u_frows)
    {
        return -1;
    }
    int tx = fx / u_F;
    int ty = fy / u_F;
    uvec4 ti = BT[ty * u_TX + tx];
    N = int(ti.x);
    int bps = int(ti.z);
    int lx = (fx - tx * u_F) / N;
    int ly = (fy - ty * u_F) / N;
    uint b = ti.y + uint((ly / 16) * bps + lx / 16);
    return int(b * 256u + uint((ly % 16) * 16 + lx % 16));
}

// the first pixel of a cell, its level, and the offsets of its storage pairs and sills in G
void CellInfo(uint ci, out int N, out int fx0, out int fy0, out uint szb, out uint sfb)
{
    uint b = ci / 256u;
    uint local = ci % 256u;
    uvec4 bi = BT[uint(u_ntt) + b];
    uvec4 ti = BT[bi.x];
    N = int(ti.x);
    int tx = int(bi.x) % u_TX;
    int ty = int(bi.x) / u_TX;
    int bx = int(bi.y & 0xffffu);
    int by = int(bi.y >> 16);
    int lx = int(local % 16u);
    int ly = int(local / 16u);
    fx0 = tx * u_F + (bx * 16 + lx) * N;
    fy0 = ty * u_F + (by * 16 + ly) * N;
    szb = bi.z + local * uint(N > 16? 4 * SGK : 2 * N * N);
    sfb = bi.w + local * uint(4 * N);
}

// the water level of a volume per area (and the wet fraction): the pixels join in the order of their spill height, a
// pixel holds level - z; at a spill height the level stays until the pixels behind it are filled to it
float SGEta(uint szb, int m, float dbar, out float wet)
{
    if(m > 256)
    {
        //a large cell: a table of levels (level, volume per area, conveyance, wet fraction)
        float D = dbar;
        wet = 0.0;
        if(D <= 0.0)
        {
            return G[szb];
        }
        int lo = 0, hi = SGK - 1;
        if(D >= G[szb + uint(4 * hi + 1)])
        {
            float wk = G[szb + uint(4 * hi + 3)];
            wet = wk;
            return G[szb + uint(4 * hi)] + (D - G[szb + uint(4 * hi + 1)])/max(1e-3,wk);
        }
        while(hi - lo > 1)
        {
            int mid = (lo + hi)/2;
            if(G[szb + uint(4 * mid + 1)] <= D) lo = mid; else hi = mid;
        }
        float d0 = G[szb + uint(4 * lo + 1)], d1 = G[szb + uint(4 * hi + 1)];
        float t = d1 > d0? (D - d0)/(d1 - d0) : 1.0;
        wet = mix(G[szb + uint(4 * lo + 3)],G[szb + uint(4 * hi + 3)],t);
        return mix(G[szb + uint(4 * lo)],G[szb + uint(4 * hi)],t);
    }
    float s0 = G[szb];
    float z0 = G[szb + 1u];
    wet = 0.0;
    float D = dbar * float(m);
    if(D <= 0.0 || s0 >= 1.0e37)
    {
        return z0;
    }
    float s = 0.0;
    float eta = z0;
    for(int k = 0; k < m; k++)
    {
        float sk = G[szb + uint(2 * k)];
        if(sk >= 1.0e37)
        {
            break;
        }
        s += G[szb + uint(2 * k + 1)];
        eta = max(sk,(D + s)/float(k + 1));
        wet = float(k + 1)/float(m);
        float snext = k + 1 < m? G[szb + uint(2 * k + 2)] : BIGZ;
        if(eta <= snext)
        {
            break;
        }
    }
    return eta;
}

// conveyance depth: mean of the pixel depths to the power 5/3 (over the whole cell)
float SGConv(uint szb, int m, float eta)
{
    if(m > 256)
    {
        int hi = SGK - 1;
        float etop = G[szb + uint(4 * hi)];
        if(eta >= etop)
        {
            float c = G[szb + uint(4 * hi + 2)];
            return pow(pow(max(0.0,c),0.6) + (eta - etop),5.0/3.0);
        }
        if(eta <= G[szb])
        {
            return 0.0;
        }
        int lo = 0;
        while(hi - lo > 1)
        {
            int mid = (lo + hi)/2;
            if(G[szb + uint(4 * mid)] <= eta) lo = mid; else hi = mid;
        }
        float e0 = G[szb + uint(4 * lo)], e1 = G[szb + uint(4 * hi)];
        float t = e1 > e0? (eta - e0)/(e1 - e0) : 1.0;
        return mix(G[szb + uint(4 * lo + 2)],G[szb + uint(4 * hi + 2)],t);
    }
    float s = 0.0;
    for(int k = 0; k < m; k++)
    {
        if(G[szb + uint(2 * k)] > eta)
        {
            break;
        }
        float d = eta - G[szb + uint(2 * k + 1)];
        if(d > 0.0) s += pow(d,5.0/3.0);
    }
    return s/float(m);
}

// mean depth over the sills of a face (0 east, 1 west, 2 south, 3 north) of N pixels
float SGFace(uint sfb, int N, int face, float eta)
{
    uint b = sfb + uint(face * N);
    float s = 0.0;
    for(int k = 0; k < N; k++)
    {
        s += max(0.0,eta - G[b + uint(k)]);
    }
    return s/float(N);
}
)";
}

// one step of the cells of an active block
inline std::string KernelSGStep(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };   // lowest z (missing: all pixels missing), n, rain, source
layout(std430, binding = 1) buffer BState { vec4 W[]; };             // wet depth, vx, vy, volume per area
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BPart { double P[]; };
layout(std430, binding = 5) readonly buffer BG { float G[]; };
layout(std430, binding = 6) readonly buffer BBT { uvec4 BT[]; };
layout(std430, binding = 7) buffer BFR { vec4 FR[]; };               // per cell and face: the flux of a coarser neighbor's step
)" + SGCommon() + R"(
shared vec4 sW[18][18];
shared float sEta[18][18];
shared int sCi[18][18];
shared int sN[18][18];
shared float sOut[256];

// HLL flux over a face, normal velocity u, tangential v: mass, normal and tangential momentum (per unit width)
vec3 HLLF(float hL, float uL, float vL, float hR, float uR, float vR)
{
    float cL = sqrt(GRAV * hL);
    float cR = sqrt(GRAV * hR);
    float qL = uL * hL;
    float qR = uR * hR;
    float s1 = min(uL - cL,uR - cR);
    float s2 = max(uL + cL,uR + cR);
    vec3 fL = vec3(qL,qL * uL + 0.5 * GRAV * hL * hL,qL * vL);
    vec3 fR = vec3(qR,qR * uR + 0.5 * GRAV * hR * hR,qR * vR);
    if(s1 >= 0.0) return fL;
    if(s2 <= 0.0) return fR;
    if(s2 - s1 < 1e-9) return 0.5 * (fL + fR);
    vec3 uLv = vec3(hL,qL,hL * vL);
    vec3 uRv = vec3(hR,qR,hR * vR);
    return (s2 * fL - s1 * fR + s1 * s2 * (uRv - uLv))/(s2 - s1);
}

// the flux over (a part of) a face, from the values of the cells west/north (L) and east/south (R) of it, the same for
// both cells: mass, normal and tangential momentum per unit width, and the depths over the sills on both sides
vec3 FaceFlux(float etaL, float etaR, vec2 velL, vec2 velR, float dL, float dR, float dxL, float dxR, uint sfb, int Np, int face,
              bool xface, float dt, out float hL, out float hR)
{
    hL = SGFace(sfb,Np,face,etaL);
    hR = SGFace(sfb,Np,face,etaR);
    float vmax = min(dxL,dxR)/max(1e-6,dt);
    velL = clamp(velL,vec2(-vmax),vec2(vmax));
    velR = clamp(velR,vec2(-vmax),vec2(vmax));
    float unL = xface? velL.x : velL.y;
    float utL = xface? velL.y : velL.x;
    float unR = xface? velR.x : velR.y;
    float utR = xface? velR.y : velR.x;
    vec3 f = vec3(0.0);
    if(hL > 0.0 || hR > 0.0)
    {
        f = HLLF(hL,unL,utL,hR,unR,utR);
    }
    //at most a quarter of the upstream volume over a face in a step
    float fmax = f.x > 0.0? 0.25 * dL * dxL/max(1e-12,dt) : 0.25 * dR * dxR/max(1e-12,dt);
    if(abs(f.x) > fmax)
    {
        f *= fmax/abs(f.x);
    }
    return f;
}

// open boundary, normal depth (as OpenEdgeSlope of the grid kernels): the slope of the lowest elevation of the cells along
// a transect inwards from pixel (fx, fy), max(500 m, 20 pixels), at most 2 km, 17 samples; 1e-5 to 0.1 (1e-3: too short)
float SGOpenEdgeSlope(int fx, int fy, int dro, int dco, float dxp)
{
    float adx = max(1e-3,abs(dxp));
    float L = min(2000.0,max(500.0,20.0 * adx));
    int step = max(1,int(L/(16.0 * adx) + 0.5));
    float zs[17];
    float ss[17];
    int n = 0;
    for(int k = 0; k <= 16; k++)
    {
        int px = fx - dco * k * step;
        int py = fy - dro * k * step;
        int Nk;
        int ci = CellAt(px,py,Nk);
        if(ci < 0) break;
        float zz = S[ci].x;
        if(IsMVZ(zz)) break;
        zs[n] = zz;
        ss[n] = float(k * step) * adx;
        n++;
    }
    if(n < 4) return 1e-3;
    float ms = 0.0, mz = 0.0;
    for(int k = 0; k < n; k++) { ms += ss[k]; mz += zs[k]; }
    ms /= float(n); mz /= float(n);
    float sxx = 0.0, sxz = 0.0;
    for(int k = 0; k < n; k++) { sxx += (ss[k] - ms) * (ss[k] - ms); sxz += (ss[k] - ms) * (zs[k] - mz); }
    float sl = sxx > 1e-12? sxz/sxx : 1e-3;
    if(isnan(sl) || isinf(sl)) sl = 1e-3;
    return clamp(sl,1e-5,0.1);
}

void main()
{
    Ctrl c = C;
    uint li = GroupIndex();
    if(li >= ListCount(c,c.cur))
    {
        return;
    }
    uint blk = L[c.cur * uint(u_ntiles) + li];
    int base = int(c.parity) * u_n;
    int nbase = (1 - int(c.parity)) * u_n;
    int lid = int(gl_LocalInvocationIndex);

    //the cells of the block and the neighbor cells around it (looked up from their pixel)
    int NB, bx0, by0;
    uint szb0, sfb0;
    CellInfo(blk * 256u,NB,bx0,by0,szb0,sfb0);
    //the level of the block: it steps every 2^level sub-steps, with 2^level times the time step
    int lev = findMSB(uint(max(1,NB / max(1,u_nmin))));
    if((c.sub % (1u << uint(lev))) != 0u)
    {
        W[nbase + int(blk * 256u) + lid] = W[base + int(blk * 256u) + lid];
        return;
    }
    float dt = float(c.dt) * float(1 << lev);
    for(int k = lid; k < 18 * 18; k += 256)
    {
        int lr = k/18;
        int lc = k - lr * 18;
        int ci = -1;
        int Nn = NB;
        bool corner = (lr == 0 || lr == 17) && (lc == 0 || lc == 17);
        if(!corner)
        {
            if(lr >= 1 && lr <= 16 && lc >= 1 && lc <= 16)
            {
                ci = int(blk * 256u) + (lr - 1) * 16 + (lc - 1);
            }else
            {
                int ox = bx0 + (clamp(lc,1,16) - 1) * NB;
                int oy = by0 + (clamp(lr,1,16) - 1) * NB;
                int fx = lc == 0? ox - 1 : (lc == 17? ox + NB : ox);
                int fy = lr == 0? oy - 1 : (lr == 17? oy + NB : oy);
                ci = CellAt(fx,fy,Nn);
            }
        }
        bool ok = ci >= 0 && !IsMVZ(S[ci].x);
        sCi[lr][lc] = ok? ci : -1;
        sN[lr][lc] = Nn;
        if(ok)
        {
            vec4 w = W[base + ci];
            sW[lr][lc] = w;
            int Nc;
            uint szb;
            if(uint(ci) / 256u == blk)
            {
                //a cell of this block: the offsets of the block
                Nc = NB;
                szb = szb0 + (uint(ci) % 256u) * uint(NB > 16? 4 * SGK : 2 * NB * NB);
            }else
            {
                int fx0, fy0;
                uint sfb;
                CellInfo(uint(ci),Nc,fx0,fy0,szb,sfb);
            }
            float wet;
            sEta[lr][lc] = SGEta(szb,Nc * Nc,w.w,wet);
        }else
        {
            sW[lr][lc] = vec4(0.0);
            sEta[lr][lc] = 0.0;
        }
    }
    barrier();

    int lx = int(gl_LocalInvocationID.x);
    int ly = int(gl_LocalInvocationID.y);
    int i = int(blk * 256u) + ly * 16 + lx;
    float outflow = 0.0;
    if(sCi[ly + 1][lx + 1] >= 0)
    {
        vec4 st = S[i];
        int N, fx0, fy0;
        uint szb, sfb;
        CellInfo(uint(i),N,fx0,fy0,szb,sfb);
        float dx = u_dx * float(N);
        vec4 w = sW[ly + 1][lx + 1];
        float d = w.w;
        float u = w.y;
        float v = w.z;
        float eta = sEta[ly + 1][lx + 1];
        float dm = 0.0, mx = 0.0, my = 0.0;

        //east, west, south, north
        const int dr[4] = int[4](0,0,1,-1);
        const int dc[4] = int[4](1,-1,0,0);
        const int opp[4] = int[4](1,0,3,2);
        for(int e = 0; e < 4; e++)
        {
            bool xface = e < 2;
            bool self_left = e == 0 || e == 2;   //the cell is west (north) of the face
            float sgn = self_left? 1.0 : -1.0;   //outward along the axis
            int ny = ly + 1 + dr[e];
            int nx = lx + 1 + dc[e];
            int Nn = sN[ny][nx];
            if(sCi[ny][nx] >= 0 && Nn < N)
            {
                //finer neighbor cells: the face in parts, each with the sills of the finer cell
                int k = N / Nn;
                for(int j = 0; j < k; j++)
                {
                    int fx = e == 0? fx0 + N : (e == 1? fx0 - 1 : fx0 + j * Nn);
                    int fy = e == 2? fy0 + N : (e == 3? fy0 - 1 : fy0 + j * Nn);
                    int Nj;
                    int cj = CellAt(fx,fy,Nj);
                    if(cj < 0 || IsMVZ(S[cj].x)) continue;
                    vec4 wj = W[base + cj];
                    int Nq, qx0, qy0;
                    uint qszb, qsfb;
                    CellInfo(uint(cj),Nq,qx0,qy0,qszb,qsfb);
                    float wq;
                    float etaj = SGEta(qszb,Nq * Nq,wj.w,wq);
                    float dxj = u_dx * float(Nq);
                    float hL, hR;
                    vec3 f = self_left? FaceFlux(eta,etaj,vec2(u,v),wj.yz,d,wj.w,dx,dxj,qsfb,Nq,opp[e],xface,dt,hL,hR)
                                      : FaceFlux(etaj,eta,wj.yz,vec2(u,v),wj.w,d,dxj,dx,qsfb,Nq,opp[e],xface,dt,hL,hR);
                    float frac = float(Nq)/float(N);
                    float hs = self_left? hL : hR;
                    dm += -sgn * f.x * frac;
                    float mn = -sgn * (f.y - 0.5 * GRAV * hs * hs) * frac;
                    float mt = -sgn * f.z * frac;
                    if(xface) { mx += mn; my += mt; } else { my += mn; mx += mt; }
                }
                continue;
            }
            float eta_o, d_o, dx_o;
            vec2 vel_o;
            bool open = false;
            float dtf = dt;
            if(sCi[ny][nx] >= 0 && Nn > N)
            {
                //a coarser neighbor: the flux of its step (computed by both cells the same, with its time step) for all
                //the sub-steps of its interval
                int ln = findMSB(uint(max(1,Nn / max(1,u_nmin))));
                if((c.sub % (1u << uint(ln))) != 0u)
                {
                    vec4 fr = FR[i * 4 + e];
                    dm += fr.x;
                    if(xface) { mx += fr.y; my += fr.z; } else { my += fr.y; mx += fr.z; }
                    continue;
                }
                dtf = float(c.dt) * float(1 << ln);
            }
            if(sCi[ny][nx] >= 0)
            {
                vec4 wo = sW[ny][nx];
                eta_o = sEta[ny][nx];
                vel_o = wo.yz;
                d_o = wo.w;
                dx_o = u_dx * float(Nn);
            }else
            {
                int fx = e == 0? fx0 + N : (e == 1? fx0 - 1 : fx0);
                int fy = e == 2? fy0 + N : (e == 3? fy0 - 1 : fy0);
                bool outside = fx < 0 || fy < 0 || fx >= u_fcols || fy >= u_frows;
                dx_o = dx;
                if(u_ocean != 0 && !outside)
                {
                    eta_o = u_oceanlevel;
                    vel_o = vec2(0.0);
                    d_o = 1.0e30;
                }else
                {
                    //open boundary, normal depth: outside, the terrain continues with the slope inwards from the edge
                    //(SGOpenEdgeSlope) and the depth is the normal depth of the outflow of this cell per unit width,
                    //between 0 and the depth of this cell (it was the same state outside, which had no slope to drive the
                    //outflow, so the water piled up behind the edge)
                    open = true;
                    int dro_e = e == 2? 1 : (e == 3? -1 : 0);
                    int dco_e = e == 0? 1 : (e == 1? -1 : 0);
                    float sb = SGOpenEdgeSlope(fx0 + N/2,fy0 + N/2,dro_e,dco_e,u_dx);
                    float un = (xface? u : v) * sgn;
                    float qn = d * max(0.0,un);
                    float nb = 0.001 + st.y;
                    float dnorm = qn > 0.0? pow(nb * qn/sqrt(sb),0.6) : 0.0;
                    float db = clamp(dnorm,0.0,d);
                    float ub = db > 1e-6? min(25.0,qn/db) : 0.0;
                    eta_o = eta - (d - db) - sb * dx;
                    d_o = db;
                    vel_o = vec2(u,v);
                    if(xface) vel_o.x = sgn * ub; else vel_o.y = sgn * ub;
                }
            }
            float hL, hR;
            vec3 f = self_left? FaceFlux(eta,eta_o,vec2(u,v),vel_o,d,d_o,dx,dx_o,sfb,N,e,xface,dtf,hL,hR)
                              : FaceFlux(eta_o,eta,vel_o,vec2(u,v),d_o,d,dx_o,dx,sfb,N,e,xface,dtf,hL,hR);
            if(open)
            {
                f.x = self_left? max(0.0,f.x) : min(0.0,f.x);
            }
            float hs = self_left? hL : hR;
            dm += -sgn * f.x;
            float mn = -sgn * (f.y - 0.5 * GRAV * hs * hs);
            float mt = -sgn * f.z;
            if(xface) { mx += mn; my += mt; } else { my += mn; mx += mt; }
            if(sCi[ny][nx] >= 0 && Nn > N)
            {
                FR[i * 4 + e] = vec4(-sgn * f.x,mn,mt,0.0);
            }
            if(open)
            {
                outflow += sgn * f.x * dt * dx;
            }
        }

        //mass, with rain and inflow
        float src = float(double(u_rainfac * st.z + u_srcfac * st.w)/3600000.0);
        float dn = max(0.0,d + dt/dx * dm + dt * src);
        //momentum, friction with the conveyance of the pixel depths (implicit)
        float qx = d * u + dt/dx * mx;
        float qy = d * v + dt/dx * my;
        float wet;
        int m = N * N;
        float etan = SGEta(szb,m,dn,wet);
        float hc = SGConv(szb,m,etan);
        float nn = 0.001 + st.y;
        float qa = sqrt(qx * qx + qy * qy);
        float fac = 1.0 + dt * GRAV * nn * nn * qa * dn/max(1e-12,hc * hc);
        qx = qx/fac;
        qy = qy/fac;
        float hw = wet > 0.0? dn/wet : 0.0;
        float un = 0.0, vn = 0.0;
        if(dn > 1e-7 && hw > 1e-5)
        {
            un = clamp(qx/dn,-25.0,25.0);
            vn = clamp(qy/dn,-25.0,25.0);
        }
        if(isnan(un) || isinf(un)) un = 0.0;
        if(isnan(vn) || isinf(vn)) vn = 0.0;
        if(isnan(dn) || isinf(dn)) { dn = 0.0; hw = 0.0; }
        W[nbase + i] = vec4(hw,un,vn,dn);
    }else
    {
        W[nbase + i] = vec4(0.0);
    }
    sOut[lid] = outflow;
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sOut[lid] += sOut[lid + s];
        }
        barrier();
    }
    if(lid == 0 && sOut[0] != 0.0)
    {
        P[blk * 4u] += double(sOut[0]);
    }
}
)";
}

// the time step of the new state of the active blocks and the active blocks of the next sub-step
// u_mode 0: the state of this sub-step (before the first step), 1: the new state
inline std::string KernelSGMark(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BTile { uint T[]; };
layout(std430, binding = 5) readonly buffer BG { float G[]; };
layout(std430, binding = 6) readonly buffer BBT { uvec4 BT[]; };
)" + SGCommon() + R"(
shared float sDt[256];
shared uint sFlags;

void Mark(uint t, uint g, uint nxt)
{
    if(atomicExchange(T[t],g) != g)
    {
        uint k = nxt == 0u? atomicAdd(C.count0,1u) : atomicAdd(C.count1,1u);
        L[nxt * uint(u_ntiles) + k] = t;
    }
}

void main()
{
    uint cur = C.cur;
    uint par = C.parity;
    uint g = C.gen + 1u;
    double courant = C.courant;
    double dtmin = C.dtmin;
    double dtouter = C.t_end;
    uint li = GroupIndex();
    if(li >= (cur == 0u? C.count0 : C.count1))
    {
        return;
    }
    uint blk = L[cur * uint(u_ntiles) + li];
    int nb = u_mode == 0? int(par) * u_n : (1 - int(par)) * u_n;
    int ob = u_mode == 0? (1 - int(par)) * u_n : int(par) * u_n;
    int lid = int(gl_LocalInvocationIndex);
    if(lid == 0)
    {
        sFlags = 0u;
    }
    barrier();
    int lx = int(gl_LocalInvocationID.x);
    int ly = int(gl_LocalInvocationID.y);
    int i = int(blk * 256u) + ly * 16 + lx;
    double dt_req_final = dtouter;
    vec4 st = S[i];
    int N, fx0, fy0;
    uint szb, sfb;
    CellInfo(uint(i),N,fx0,fy0,szb,sfb);
    if(!IsMVZ(st.x))
    {
        vec4 w = W[nb + i];
        float h = w.x;
        uint f = 0u;
        if(h > 0.0 || W[ob + i].x > 0.0 || u_rainfac * st.z > 0.0 || u_srcfac * st.w > 0.0) f |= 1u;
        if(h > 0.0)
        {
            if(lx == 0) f |= 2u;
            if(lx == 15) f |= 4u;
            if(ly == 0) f |= 8u;
            if(ly == 15) f |= 16u;
        }
        if(f != 0u) atomicOr(sFlags,f);
        float dx = u_dx * float(N);
        float v_self = min(50.0,length(w.yz));
        const int dr[4] = int[4](0,0,1,-1);
        const int dc[4] = int[4](1,-1,0,0);
        for(int e = 0; e < 4; e++)
        {
            int Nn = N;
            int cn;
            int ex = lx + dc[e], ey = ly + dr[e];
            if(ex >= 0 && ey >= 0 && ex < 16 && ey < 16)
            {
                cn = int(blk * 256u) + ey * 16 + ex;
            }else
            {
                int fx = e == 0? fx0 + N : (e == 1? fx0 - 1 : fx0);
                int fy = e == 2? fy0 + N : (e == 3? fy0 - 1 : fy0);
                cn = CellAt(fx,fy,Nn);
            }
            float h_x1 = 0.0, vh = 0.0;
            if(cn >= 0 && !IsMVZ(S[cn].x))
            {
                vec4 w2 = W[nb + cn];
                h_x1 = w2.x;
                vh = e < 2? w2.y : w2.z;
            }
            float c_wave = sqrt(9.81 * max(0.0,max(h,h_x1)));
            float s_wave = max(v_self,min(50.0,abs(vh))) + c_wave;
            float dxe = dx;   //(a cell steps with its own size; finer neighbors check their own)
            double dt_req = double(R(courant) * R(dxe)/R(min(1000.0,max(0.01,s_wave))));
            dt_req_final = min(dt_req_final,dt_req);
        }
        //(the minimum time step of the model goes with the size of the cell; the time step is given for the finest level,
        //a cell of level l steps with 2^l times it)
        double dtmin_c = dtmin * double(N)/double(max(1,u_nmin));
        double dt_floor = min(dtmin_c,0.5 * dt_req_final/max(1e-6,courant));
        dt_req_final = max(dt_floor,dt_req_final);
        dt_req_final = dt_req_final/double(1 << findMSB(uint(max(1,N / max(1,u_nmin)))));
    }
    sDt[lid] = float(dt_req_final);
    barrier();
    for(int s = 128; s > 0; s >>= 1)
    {
        if(lid < s)
        {
            sDt[lid] = min(sDt[lid],sDt[lid + s]);
        }
        barrier();
    }
    if(lid == 0)
    {
        atomicMin(C.dtbits,floatBitsToUint(sDt[0]));
        uint fl = sFlags;
        uint nxt = 1u - cur;
        if((fl & 1u) != 0u)
        {
            Mark(blk,g,nxt);
        }
        //the blocks along the sides with water at the edge (any level: every block that touches the side)
        int span = 16 * N;
        int step = 16 * max(1,u_nmin);
        for(int side = 0; side < 4; side++)
        {
            uint bit = side == 0? 2u : (side == 1? 4u : (side == 2? 8u : 16u));
            if((fl & bit) == 0u) continue;
            int bfx = fx0, bfy = fy0;   //the first pixel of the block (cell 0)
            for(int p = 0; p < span; p += step)
            {
                int fx = side == 0? bfx - 1 : (side == 1? bfx + span : bfx + p);
                int fy = side == 2? bfy - 1 : (side == 3? bfy + span : bfy + p);
                int Nn;
                int cn = CellAt(fx,fy,Nn);
                if(cn >= 0) Mark(uint(cn) / 256u,g,nxt);
            }
        }
    }
}
)";
}

// all blocks: active when they have water (in either state buffer) or rain or inflow; the list of this sub-step
inline std::string KernelSGActivate(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };
layout(std430, binding = 1) readonly buffer BState { vec4 W[]; };
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) buffer BList { uint L[]; };
layout(std430, binding = 4) buffer BTile { uint T[]; };

shared uint sAct;

void main()
{
    uint blk = GroupIndex();
    if(blk >= uint(u_ntiles))
    {
        return;
    }
    if(gl_LocalInvocationIndex == 0u)
    {
        sAct = 0u;
    }
    barrier();
    uint i = blk * 256u + gl_LocalInvocationIndex;
    vec4 st = S[i];
    if(!IsMVZ(st.x) && (W[i].x > 0.0 || W[uint(u_n) + i].x > 0.0 || u_rainfac * st.z > 0.0 || u_srcfac * st.w > 0.0))
    {
        sAct = 1u;
    }
    barrier();
    if(gl_LocalInvocationIndex == 0u && sAct != 0u)
    {
        uint cur = C.cur;
        T[blk] = C.gen;
        uint k = cur == 0u? atomicAdd(C.count0,1u) : atomicAdd(C.count1,1u);
        L[cur * uint(u_ntiles) + k] = blk;
    }
}
)";
}

// the pixel grid from the cells (u_mode 0), or changes of the pixel depths into the cells (u_mode 1), or the cells from
// the pixel grid (u_mode 2, at the start); one thread per cell
inline std::string KernelSGFine(bool exact)
{
    return Common(exact) + R"(
layout(local_size_x = 256) in;
layout(std430, binding = 0) readonly buffer BStatic { vec4 S[]; };   // cells
layout(std430, binding = 1) buffer BState { vec4 W[]; };             // cells
layout(std430, binding = 2) buffer BCtrl { Ctrl C; };
layout(std430, binding = 3) readonly buffer BG { float G[]; };
layout(std430, binding = 4) buffer BFine { vec4 WF[]; };             // pixel state (two buffers)
layout(std430, binding = 5) buffer BSum { vec4 SM[]; };              // sum of the pixel depths when the pixels were made, terrain slope x and y, bumps
layout(std430, binding = 6) readonly buffer BFStatic { vec4 SFZ[]; };// pixel static (w: spill height)
layout(std430, binding = 7) readonly buffer BBT { uvec4 BT[]; };
)" + SGCommon() + R"(
// the level of a pixel on the sloping water surface of its cell
float PixelLevel(float eta, float gx, float gy, int k, int N)
{
    return eta + gx * ((float(k % N) + 0.5)/float(N) - 0.5) + gy * ((float(k / N) + 0.5)/float(N) - 0.5);
}

void main()
{
    uint ci = GroupIndex() * 256u + gl_LocalInvocationIndex;
    if(ci >= uint(u_n))
    {
        return;
    }
    int par = int(C.parity);
    int cb = par * u_n + int(ci);
    int fb = par * u_fn;
    if(IsMVZ(S[ci].x))
    {
        return;
    }
    int N, fx0, fy0;
    uint szb, sfb;
    CellInfo(ci,N,fx0,fy0,szb,sfb);
    int m = N * N;
    if(u_mode == 0)
    {
        //the water level slopes: parallel to the terrain for thin flow, towards the levels of the connected neighbor
        //cells (wet, water over the sills between them) for ponded water; then it is shifted so the pixels hold exactly
        //the volume of the cell. No steps at the edges of the cells, and no water over levees.
        vec4 w = W[cb];
        float wet;
        float eta = SGEta(szb,m,w.w,wet);
        float T = w.w * float(m);
        float sum = 0.0;
        if(T <= 0.0)
        {
            for(int k = 0; k < m; k++)
            {
                int fx = fx0 + k % N, fy = fy0 + k / N;
                if(fx >= u_fcols || fy >= u_frows) continue;
                int fi = fy * u_fcols + fx;
                if(IsMVZ(SFZ[fi].x)) continue;
                WF[fb + fi] = vec4(0.0);
            }
            SM[ci].x = 0.0;
            return;
        }
        const int dr[4] = int[4](0,0,1,-1);
        const int dc[4] = int[4](1,-1,0,0);
        float dl[4], da[4];
        bool cn[4], wa[4];
        for(int e = 0; e < 4; e++)
        {
            cn[e] = false; wa[e] = false; dl[e] = 0.0; da[e] = 0.0;
            //the neighbor at the middle of the face
            int fx = e == 0? fx0 + N : (e == 1? fx0 - 1 : fx0 + N / 2);
            int fy = e == 2? fy0 + N : (e == 3? fy0 - 1 : fy0 + N / 2);
            int Nn;
            int ni = CellAt(fx,fy,Nn);
            if(ni < 0 || IsMVZ(S[ni].x)) continue;
            vec4 wn = W[par * u_n + ni];
            if(wn.w <= 0.0) continue;
            int Nq, qx0, qy0;
            uint qszb, qsfb;
            CellInfo(uint(ni),Nq,qx0,qy0,qszb,qsfb);
            float wt;
            float etan = SGEta(qszb,Nq * Nq,wn.w,wt);
            //(the level difference per size of this cell: the centers are (N + Nn)/2 pixels apart)
            float scale = float(N)/(0.5 * float(N + Nq));
            wa[e] = true;
            da[e] = (etan - eta) * scale;
            if(SGFace(sfb,N,e,min(eta,etan)) > 0.0)
            {
                cn[e] = true;
                dl[e] = (etan - eta) * scale;
            }
        }
        //the slope towards the connected neighbors (minmod of the two sides, half of one side alone)
        float gx = 0.0, gy = 0.0;
        float de = dl[0], dw = -dl[1];
        if(cn[0] && cn[1]) gx = (de * dw > 0.0)? (abs(de) < abs(dw)? de : dw) : 0.0;
        else if(cn[0]) gx = 0.5 * de;
        else if(cn[1]) gx = 0.5 * dw;
        float ds = dl[2], dn = -dl[3];
        if(cn[2] && cn[3]) gy = (ds * dn > 0.0)? (abs(ds) < abs(dn)? ds : dn) : 0.0;
        else if(cn[2]) gy = 0.5 * ds;
        else if(cn[3]) gy = 0.5 * dn;
        //thin flow (a water surface as steep as the terrain, on its flatter side) follows the terrain, ponded water the
        //neighbors; deep water is level
        vec4 pl = SM[ci];
        vec2 sp = vec2(wa[0]? da[0] : (wa[1]? -da[1] : 0.0),wa[2]? da[2] : (wa[3]? -da[3] : 0.0));
        vec2 sm = vec2(wa[1]? -da[1] : (wa[0]? da[0] : 0.0),wa[3]? -da[3] : (wa[2]? da[2] : 0.0));
        float gt = length(pl.yz);
        float phi = 1.0;
        if(gt > 1e-4)
        {
            float steep = min(dot(sp,pl.yz),dot(sm,pl.yz))/(gt * gt);
            phi = clamp(1.0 - steep,0.0,1.0);
        }
        phi = max(phi,clamp(w.w/max(1e-3,gt + pl.w) - 1.0,0.0,1.0));
        gx = (1.0 - phi) * pl.y + phi * gx;
        gy = (1.0 - phi) * pl.z + phi * gy;
        //the shift that keeps the volume (bisection, the volume grows with the shift)
        float lo = 3.0e38, hi = -3.0e38;
        for(int k = 0; k < m; k++)
        {
            int fx = fx0 + k % N, fy = fy0 + k / N;
            if(fx >= u_fcols || fy >= u_frows) continue;
            int fi = fy * u_fcols + fx;
            float z = SFZ[fi].x;
            if(IsMVZ(z)) continue;
            float el = PixelLevel(eta,gx,gy,k,N);
            lo = min(lo,z - el);
            hi = max(hi,z - el);
        }
        hi = hi + T;
        for(int it = 0; it < 32; it++)
        {
            float mid = 0.5 * (lo + hi);
            float vol = 0.0;
            for(int k = 0; k < m; k++)
            {
                int fx = fx0 + k % N, fy = fy0 + k / N;
                if(fx >= u_fcols || fy >= u_frows) continue;
                int fi = fy * u_fcols + fx;
                vec4 sf = SFZ[fi];
                if(IsMVZ(sf.x)) continue;
                float L = PixelLevel(eta,gx,gy,k,N) + mid;
                if(L >= sf.w) vol += max(0.0,L - sf.x);
            }
            if(vol < T) lo = mid; else hi = mid;
        }
        float shift = 0.5 * (lo + hi);
        //the conveyance of the pixel depths, for the velocities
        float hc = 0.0;
        for(int k = 0; k < m; k++)
        {
            int fx = fx0 + k % N, fy = fy0 + k / N;
            if(fx >= u_fcols || fy >= u_frows) continue;
            int fi = fy * u_fcols + fx;
            vec4 sf = SFZ[fi];
            if(IsMVZ(sf.x)) continue;
            float L = PixelLevel(eta,gx,gy,k,N) + shift;
            float h = L >= sf.w? max(0.0,L - sf.x) : 0.0;
            hc += pow(h,5.0/3.0);
        }
        hc = hc/float(m);
        for(int k = 0; k < m; k++)
        {
            int fx = fx0 + k % N, fy = fy0 + k / N;
            if(fx >= u_fcols || fy >= u_frows) continue;
            int fi = fy * u_fcols + fx;
            vec4 sf = SFZ[fi];
            if(IsMVZ(sf.x)) continue;
            float L = PixelLevel(eta,gx,gy,k,N) + shift;
            float h = L >= sf.w? max(0.0,L - sf.x) : 0.0;
            float uf = 0.0, vf = 0.0;
            if(h > 0.0 && hc > 1e-12)
            {
                float k23 = w.w * pow(h,2.0/3.0)/hc;
                uf = clamp(w.y * k23,-25.0,25.0);
                vf = clamp(w.z * k23,-25.0,25.0);
            }
            WF[fb + fi] = vec4(h,uf,vf,0.0);
            sum += h;
        }
        SM[ci].x = sum;
        return;
    }
    //the pixel depths now
    float sum = 0.0, sx = 0.0, sy = 0.0;
    for(int k = 0; k < m; k++)
    {
        int fx = fx0 + k % N, fy = fy0 + k / N;
        if(fx >= u_fcols || fy >= u_frows) continue;
        int fi = fy * u_fcols + fx;
        if(IsMVZ(SFZ[fi].x)) continue;
        vec4 wf = WF[fb + fi];
        sum += wf.x;
        sx += wf.x * wf.y;
        sy += wf.x * wf.z;
    }
    vec4 w = W[cb];
    if(u_mode == 1)
    {
        float dn = max(0.0,w.w + (sum - SM[ci].x)/float(m));
        if(w.w <= 0.0)
        {
            w.y = 0.0;
            w.z = 0.0;
        }
        w.w = dn;
    }else
    {
        w.w = sum/float(m);
        w.y = sum > 0.0? sx/sum : 0.0;
        w.z = sum > 0.0? sy/sum : 0.0;
    }
    float wet;
    SGEta(szb,m,w.w,wet);
    w.x = wet > 0.0? w.w/wet : 0.0;
    W[cb] = w;
    if(u_mode == 2)
    {
        W[(1 - par) * u_n + int(ci)] = w;
    }
}
)";
}

} // namespace ffgpu

#endif // FFGPU_SHADERS_H
