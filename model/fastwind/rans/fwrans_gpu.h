#ifndef FWRANS_GPU_H
#define FWRANS_GPU_H

/**
 * The RANS wind solver (fwrans.h) on the GPU: the same pseudo-time iteration as RansSolver::Iterate, step for step, in
 * compute kernels through fhcompute (OpenGL 4.3 or WebGPU), in single precision. The grid, the start and the results
 * stay those of the RansSolver: Setup (and StartFrom) on the CPU, Solve here, then At, MaxDivergence etc. as always.
 *
 *   fwrans::RansSolver s; s.Setup(...);
 *   fwrans::RansGpu g;
 *   if(!g.Solve(s, device, progress, err)) ... (err: why not; the solver is then unchanged, solve on the CPU)
 *
 * Buffers: the state (u, v, w, p, k, epsilon, nu_t and the per-iteration local step and layer flux) twice, ping-pong;
 * the geometry (thickness, height above the ground, face slopes, roughness, buildings); four words for the reductions
 * (the residual and the divergence, reduced per work group and then in one, and the outflow scale).
 */

#include "fwrans.h"
#include "../../../common/gpu/fhcompute.h"
#include <cstring>

namespace fwrans
{

inline const char * RansGpuPrelude()
{
    return R"(#version 430
layout(local_size_x = 256) in;
layout(std430, binding = 0) buffer SB { float S[]; };
layout(std430, binding = 1) buffer NB { float N[]; };
layout(std430, binding = 2) readonly buffer GB { float G[]; };
layout(std430, binding = 3) buffer RB { float R[]; };
uniform int nx; uniform int ny; uniform int nz; uniform float dx; uniform float dy;
uniform int oU; uniform int oV; uniform int oW; uniform int oP; uniform int oK; uniform int oE; uniform int oN; uniform int oT; uniform int oO;
uniform int gDZ; uniform int gHA; uniform int gSX; uniform int gSY; uniform int gZ0; uniform int gSO;
uniform float ustar; uniform float z0in; uniform float uxin; uniform float uyin; uniform float beta; uniform float cs; uniform float cfl;
uniform float nu; uniform int freeze; uniform int nparts;
const float KAPPA = 0.41; const float CMU = 0.09; const float C1 = 1.44; const float C2 = 1.92; const float SIGK = 1.0; const float SIGE = 1.3;
int CI(int i) { return clamp(i, 0, nx - 1); }
int CJ(int j) { return clamp(j, 0, ny - 1); }
int CL(int l) { return clamp(l, 0, nz - 1); }
int C(int i, int j, int l) { return (l * ny + j) * nx + i; }
int UI(int i, int j, int l) { return (l * ny + j) * (nx + 1) + i; }
int VI(int i, int j, int l) { return (l * (ny + 1) + j) * nx + i; }
int WI(int i, int j, int l) { return (l * ny + j) * nx + i; }
float Dz(int i, int j, int l) { return G[gDZ + C(CI(i), CJ(j), CL(l))]; }
float Hag(int i, int j, int l) { return G[gHA + C(CI(i), CJ(j), CL(l))]; }
float SX(int i, int j, int l) { return G[gSX + WI(CI(i), CJ(j), l)]; }
float SY(int i, int j, int l) { return G[gSY + WI(CI(i), CJ(j), l)]; }
bool Solid(int i, int j, int l) { if(i < 0 || j < 0 || i >= nx || j >= ny || l < 0 || l >= nz) return false; return G[gSO + C(i, j, l)] > 0.5; }
float Profile(float zag) { zag = max(0.0, zag); return ustar / KAPPA * log((zag + z0in) / z0in); }
float Su(int i, int j, int l) { return S[oU + UI(i, j, l)]; }
float Sv(int i, int j, int l) { return S[oV + VI(i, j, l)]; }
float Sw(int i, int j, int l) { return S[oW + WI(i, j, l)]; }
float Nu(int i, int j, int l) { return N[oU + UI(i, j, l)]; }
float Nv(int i, int j, int l) { return N[oV + VI(i, j, l)]; }
float Nw(int i, int j, int l) { return N[oW + WI(i, j, l)]; }
float Om(int i, int j, int l) { return S[oO + WI(i, j, l)]; }
float Dt(int i, int j, int l) { return S[oT + C(i, j, l)]; }
float Pc(int i, int j, int l) { return S[oP + C(i, j, l)]; }
float nuc(int i, int j, int l) { return nu + S[oN + C(CI(i), CJ(j), CL(l))]; }
float ucS(int i, int j, int l) { return 0.5 * (Su(i, j, l) + Su(i + 1, j, l)); }
float vcS(int i, int j, int l) { return 0.5 * (Sv(i, j, l) + Sv(i, j + 1, l)); }
float wcS(int i, int j, int l) { return 0.5 * (Sw(i, j, l) + Sw(i, j, l + 1)); }
uint Gid() { return gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * gl_NumWorkGroups.x * gl_WorkGroupSize.x; }
)";
}

// 0. the local pseudo-time step of every cell and the volume flux through the layer faces (over cells and faces W)
inline const char * RansGpuPrepBody()
{
    return R"(
void main() {
 int id = int(Gid());
 int NC = nx * ny * nz, NW = nx * ny * (nz + 1);
 if(id < NC) {
  int i = id % nx, j = (id / nx) % ny, l = id / (nx * ny);
  float dz = Dz(i, j, l);
  float zx = SX(i, j, l), zy = SY(i, j, l);
  float uu = ucS(i, j, l), vv = vcS(i, j, l), ww = wcS(i, j, l);
  float a = (abs(uu) + cs) / dx + (abs(vv) + cs) / dy + (abs(ww) + abs(uu * zx) + abs(vv * zy) + cs * sqrt(1.0 + zx * zx + zy * zy)) / dz;
  a += 2.0 * nuc(i, j, l) * (1.0 / (dx * dx) + 1.0 / (dy * dy) + 1.0 / (dz * dz));
  S[oT + id] = cfl / a;
 }
 if(id < NW) {
  int i = id % nx, j = (id / nx) % ny, l = id / (nx * ny);
  float o = 0.0;
  if(l >= 1 && l < nz) {
   float uu = 0.25 * (Su(i, j, l - 1) + Su(i + 1, j, l - 1) + Su(i, j, l) + Su(i + 1, j, l));
   float vv = 0.25 * (Sv(i, j, l - 1) + Sv(i, j + 1, l - 1) + Sv(i, j, l) + Sv(i, j + 1, l));
   o = Sw(i, j, l) - uu * SX(i, j, l) - vv * SY(i, j, l);
  }
  S[oO + id] = o;
 }
}
)";
}

// 1. u at the faces in x (and 2. v at the faces in y: the same with the axes swapped)
inline const char * RansGpuUBody()
{
    return R"(
float press_u(int i, int j, int l) {
 float a = 0.5 * (Dz(i - 1, j, l) + Dz(i, j, l));
 float f = (Pc(i - 1, j, l) - Pc(i, j, l)) * a * dy;
 for(int ic = i - 1; ic <= i; ic++) for(int L = l; L <= l + 1; L++) {
  if(L < 1 || L > nz - 1) continue;
  f += -0.25 * SX(ic, j, L) * dx * dy * (Pc(ic, j, L - 1) - Pc(ic, j, L));
 }
 return f / (a * dx * dy);
}
float ground_sink(int i, int j, float uu, float vv) {
 i = CI(i); j = CJ(j);
 float zp = 0.5 * Dz(i, j, 0);
 float zr = G[gZ0 + j * nx + i];
 float sp = length(vec2(uu, vv));
 if(sp <= 1e-9) return 0.0;
 float us = KAPPA * sp / log((zp + zr) / zr);
 return us * us * uu / sp / Dz(i, j, 0);
}
float Ug(int ii, int jj, int ll, float uf) {
 if(ii < 0 || ii > nx || jj < 0 || jj >= ny) return uf;
 if(ll >= nz) return 2.0 * uxin * Profile(0.5 * (Hag(ii - 1, jj, nz - 1) + Hag(ii, jj, nz - 1)) + 0.5 * Dz(ii, jj, nz - 1)) - uf;
 if(ll < 0) return uf;
 if(Solid(ii - 1, jj, ll) || Solid(ii, jj, ll)) return -uf;
 return Su(ii, jj, ll);
}
void main() {
 int id = int(Gid());
 if(id >= (nx + 1) * ny * nz) return;
 int i = id % (nx + 1), j = (id / (nx + 1)) % ny, l = id / ((nx + 1) * ny);
 int ia = i - 1, ib = i;
 if(Solid(ia, j, l) || Solid(ib, j, l)) { N[oU + id] = 0.0; return; }
 if(i == 0 || i == nx) {
  int ic = i == 0 ? 0 : nx - 1;
  bool inflow = (i == 0 && uxin > 0.0) || (i == nx && uxin < 0.0);
  if(inflow) { N[oU + id] = uxin * Profile(Hag(ic, j, l)); return; }
  N[oU + id] = Su(i == 0 ? 1 : nx - 1, j, l);
  return;
 }
 float uf = Su(i, j, l);
 float vf = 0.25 * (Sv(ia, j, l) + Sv(ib, j, l) + Sv(ia, j + 1, l) + Sv(ib, j + 1, l));
 float omf = 0.25 * (Om(ia, j, l) + Om(ib, j, l) + Om(ia, j, l + 1) + Om(ib, j, l + 1));
 float ue = Ug(i + 1, j, l, uf), uw = Ug(i - 1, j, l, uf), un_ = Ug(i, j + 1, l, uf), us_ = Ug(i, j - 1, l, uf), ut = Ug(i, j, l + 1, uf), ub = Ug(i, j, l - 1, uf);
 float dzl = 0.5 * (Dz(ia, j, l) + Dz(ib, j, l));
 float dzt = l + 1 < nz ? 0.5 * (dzl + 0.5 * (Dz(ia, j, l + 1) + Dz(ib, j, l + 1))) : dzl;
 float dzb = l > 0 ? 0.5 * (dzl + 0.5 * (Dz(ia, j, l - 1) + Dz(ib, j, l - 1))) : dzl;
 float adv = (uf > 0.0 ? (uf - uw) / dx : (ue - uf) / dx) * uf
           + (vf > 0.0 ? (uf - us_) / dy : (un_ - uf) / dy) * vf
           + (omf > 0.0 ? (uf - ub) / dzb : (ut - uf) / dzt) * omf;
 float nE = nuc(ib, j, l), nW = nuc(ia, j, l);
 float nN = 0.25 * (nuc(ia, j, l) + nuc(ib, j, l) + nuc(ia, j + 1, l) + nuc(ib, j + 1, l));
 float nS = 0.25 * (nuc(ia, j, l) + nuc(ib, j, l) + nuc(ia, j - 1, l) + nuc(ib, j - 1, l));
 float nT = 0.25 * (nuc(ia, j, l) + nuc(ib, j, l) + nuc(ia, j, l + 1) + nuc(ib, j, l + 1));
 float nB = 0.25 * (nuc(ia, j, l) + nuc(ib, j, l) + nuc(ia, j, l - 1) + nuc(ib, j, l - 1));
 float dif = (nE * (ue - uf) - nW * (uf - uw)) / (dx * dx) + (nN * (un_ - uf) - nS * (uf - us_)) / (dy * dy) + (nT * (ut - uf) / dzt) / dzl;
 float sink = 0.0;
 if(l == 0) sink = 0.5 * (ground_sink(ia, j, uf, vf) + ground_sink(ib, j, uf, vf));
 else dif -= (nB * (uf - ub) / dzb) / dzl;
 float dt = min(Dt(CI(ia), j, l), Dt(CI(ib), j, l));
 N[oU + id] = uf + dt * (-adv + dif + press_u(i, j, l) - sink);
}
)";
}

inline const char * RansGpuVBody()
{
    return R"(
float press_v(int i, int j, int l) {
 float a = 0.5 * (Dz(i, j - 1, l) + Dz(i, j, l));
 float f = (Pc(i, j - 1, l) - Pc(i, j, l)) * a * dx;
 for(int jc = j - 1; jc <= j; jc++) for(int L = l; L <= l + 1; L++) {
  if(L < 1 || L > nz - 1) continue;
  f += -0.25 * SY(i, jc, L) * dx * dy * (Pc(i, jc, L - 1) - Pc(i, jc, L));
 }
 return f / (a * dx * dy);
}
float ground_sink(int i, int j, float uu, float vv) {
 i = CI(i); j = CJ(j);
 float zp = 0.5 * Dz(i, j, 0);
 float zr = G[gZ0 + j * nx + i];
 float sp = length(vec2(uu, vv));
 if(sp <= 1e-9) return 0.0;
 float us = KAPPA * sp / log((zp + zr) / zr);
 return us * us * vv / sp / Dz(i, j, 0);
}
float Vg(int ii, int jj, int ll, float vf) {
 if(jj < 0 || jj > ny || ii < 0 || ii >= nx) return vf;
 if(ll >= nz) return 2.0 * uyin * Profile(0.5 * (Hag(ii, jj - 1, nz - 1) + Hag(ii, jj, nz - 1)) + 0.5 * Dz(ii, jj, nz - 1)) - vf;
 if(ll < 0) return vf;
 if(Solid(ii, jj - 1, ll) || Solid(ii, jj, ll)) return -vf;
 return Sv(ii, jj, ll);
}
void main() {
 int id = int(Gid());
 if(id >= nx * (ny + 1) * nz) return;
 int i = id % nx, j = (id / nx) % (ny + 1), l = id / (nx * (ny + 1));
 int ja = j - 1, jb = j;
 if(Solid(i, ja, l) || Solid(i, jb, l)) { N[oV + id] = 0.0; return; }
 if(j == 0 || j == ny) {
  int jc = j == 0 ? 0 : ny - 1;
  bool inflow = (j == 0 && uyin > 0.0) || (j == ny && uyin < 0.0);
  if(inflow) { N[oV + id] = uyin * Profile(Hag(i, jc, l)); return; }
  N[oV + id] = Sv(i, j == 0 ? 1 : ny - 1, l);
  return;
 }
 float vf = Sv(i, j, l);
 float uf = 0.25 * (Su(i, ja, l) + Su(i + 1, ja, l) + Su(i, jb, l) + Su(i + 1, jb, l));
 float omf = 0.25 * (Om(i, ja, l) + Om(i, jb, l) + Om(i, ja, l + 1) + Om(i, jb, l + 1));
 float vn_ = Vg(i, j + 1, l, vf), vs = Vg(i, j - 1, l, vf), ve = Vg(i + 1, j, l, vf), vw = Vg(i - 1, j, l, vf), vt = Vg(i, j, l + 1, vf), vb = Vg(i, j, l - 1, vf);
 float dzl = 0.5 * (Dz(i, ja, l) + Dz(i, jb, l));
 float dzt = l + 1 < nz ? 0.5 * (dzl + 0.5 * (Dz(i, ja, l + 1) + Dz(i, jb, l + 1))) : dzl;
 float dzb = l > 0 ? 0.5 * (dzl + 0.5 * (Dz(i, ja, l - 1) + Dz(i, jb, l - 1))) : dzl;
 float adv = (uf > 0.0 ? (vf - vw) / dx : (ve - vf) / dx) * uf
           + (vf > 0.0 ? (vf - vs) / dy : (vn_ - vf) / dy) * vf
           + (omf > 0.0 ? (vf - vb) / dzb : (vt - vf) / dzt) * omf;
 float nN = nuc(i, jb, l), nS = nuc(i, ja, l);
 float nE = 0.25 * (nuc(i, ja, l) + nuc(i, jb, l) + nuc(i + 1, ja, l) + nuc(i + 1, jb, l));
 float nW = 0.25 * (nuc(i, ja, l) + nuc(i, jb, l) + nuc(i - 1, ja, l) + nuc(i - 1, jb, l));
 float nT = 0.25 * (nuc(i, ja, l) + nuc(i, jb, l) + nuc(i, ja, l + 1) + nuc(i, jb, l + 1));
 float nB = 0.25 * (nuc(i, ja, l) + nuc(i, jb, l) + nuc(i, ja, l - 1) + nuc(i, jb, l - 1));
 float dif = (nE * (ve - vf) - nW * (vf - vw)) / (dx * dx) + (nN * (vn_ - vf) - nS * (vf - vs)) / (dy * dy) + (nT * (vt - vf) / dzt) / dzl;
 float sink = 0.0;
 if(l == 0) sink = 0.5 * (ground_sink(i, ja, uf, vf) + ground_sink(i, jb, uf, vf));
 else dif -= (nB * (vf - vb) / dzb) / dzl;
 float dt = min(Dt(i, CJ(ja), l), Dt(i, CJ(jb), l));
 N[oV + id] = vf + dt * (-adv + dif + press_v(i, j, l) - sink);
}
)";
}

// the outflow balanced: one invocation sums the volume in and out through the side faces, then the scale (R[2])
inline const char * RansGpuFluxBody()
{
    return R"(
void main() {
 if(Gid() != 0u) return;
 float fin = 0.0, fout = 0.0;
 int nX = nz * ny, nY = nz * nx;
 for(int q = 0; q < nX + nY; q++) {
  if(q < nX) {
   int l = q / ny, j = q % ny;
   float a0 = Nu(0, j, l) * 0.5 * (Dz(-1, j, l) + Dz(0, j, l)) * dy, a1 = Nu(nx, j, l) * 0.5 * (Dz(nx - 1, j, l) + Dz(nx, j, l)) * dy;
   if(uxin < 0.0) fout -= a0; else fin += a0;
   if(uxin > 0.0) fout += a1; else fin -= a1;
  } else {
   int r = q - nX; int l = r / nx, i = r % nx;
   float a0 = Nv(i, 0, l) * 0.5 * (Dz(i, -1, l) + Dz(i, 0, l)) * dx, a1 = Nv(i, ny, l) * 0.5 * (Dz(i, ny - 1, l) + Dz(i, ny, l)) * dx;
   if(uyin < 0.0) fout -= a0; else fin += a0;
   if(uyin > 0.0) fout += a1; else fin -= a1;
  }
 }
 float sc = 1.0;
 if(fout > 1e-9 && fin > 0.0) sc = fin / fout;
 R[2] = sc;
}
)";
}

inline const char * RansGpuScaleBody()
{
    return R"(
void main() {
 int q = int(Gid());
 int nX = nz * ny, nY = nz * nx;
 if(q >= nX + nY) return;
 float sc = R[2];
 if(q < nX) {
  int l = q / ny, j = q % ny;
  if(uxin < 0.0) N[oU + UI(0, j, l)] *= sc;
  if(uxin > 0.0) N[oU + UI(nx, j, l)] *= sc;
 } else {
  int r = q - nX; int l = r / nx, i = r % nx;
  if(uyin < 0.0) N[oV + VI(i, 0, l)] *= sc;
  if(uyin > 0.0) N[oV + VI(i, ny, l)] *= sc;
 }
}
)";
}

// 3. w at the layer faces
inline const char * RansGpuWBody()
{
    return R"(
float Wg(int ii, int jj, int ll, float wf) {
 if(ii < 0 || ii >= nx || jj < 0 || jj >= ny) return wf;
 if(ll <= 0) return Sw(ii, jj, 0);
 if(ll >= nz) return 0.0;
 if(Solid(ii, jj, ll - 1) || Solid(ii, jj, ll)) return -wf;
 return Sw(ii, jj, ll);
}
void main() {
 int id = int(Gid());
 if(id >= nx * ny * (nz + 1)) return;
 int i = id % nx, j = (id / nx) % ny, l = id / (nx * ny);
 if(l == nz) { N[oW + id] = 0.0; return; }
 if(l == 0) { N[oW + id] = 0.5 * (Nu(i, j, 0) + Nu(i + 1, j, 0)) * SX(i, j, 0) + 0.5 * (Nv(i, j, 0) + Nv(i, j + 1, 0)) * SY(i, j, 0); return; }
 if(Solid(i, j, l - 1) || Solid(i, j, l)) { N[oW + id] = 0.0; return; }
 float wf = Sw(i, j, l);
 float uf = 0.25 * (Su(i, j, l - 1) + Su(i + 1, j, l - 1) + Su(i, j, l) + Su(i + 1, j, l));
 float vf = 0.25 * (Sv(i, j, l - 1) + Sv(i, j + 1, l - 1) + Sv(i, j, l) + Sv(i, j + 1, l));
 float omf = Om(i, j, l);
 float we = Wg(i + 1, j, l, wf), ww = Wg(i - 1, j, l, wf), wn_ = Wg(i, j + 1, l, wf), ws = Wg(i, j - 1, l, wf), wt = Wg(i, j, l + 1, wf), wb = Wg(i, j, l - 1, wf);
 float dzb = Dz(i, j, l - 1), dzt = Dz(i, j, l), dzf = 0.5 * (dzb + dzt);
 float adv = (uf > 0.0 ? (wf - ww) / dx : (we - wf) / dx) * uf
           + (vf > 0.0 ? (wf - ws) / dy : (wn_ - wf) / dy) * vf
           + (omf > 0.0 ? (wf - wb) / dzb : (wt - wf) / dzt) * omf;
 float nT = nuc(i, j, l), nB = nuc(i, j, l - 1);
 float nE = 0.25 * (nT + nB + nuc(i + 1, j, l) + nuc(i + 1, j, l - 1)), nW = 0.25 * (nT + nB + nuc(i - 1, j, l) + nuc(i - 1, j, l - 1));
 float nN = 0.25 * (nT + nB + nuc(i, j + 1, l) + nuc(i, j + 1, l - 1)), nS = 0.25 * (nT + nB + nuc(i, j - 1, l) + nuc(i, j - 1, l - 1));
 float dif = (nE * (we - wf) - nW * (wf - ww)) / (dx * dx) + (nN * (wn_ - wf) - nS * (wf - ws)) / (dy * dy) + (nT * (wt - wf) / dzt - nB * (wf - wb) / dzb) / dzf;
 float dpz = (Pc(i, j, l) - Pc(i, j, l - 1)) / dzf;
 float dt = min(Dt(i, j, l - 1), Dt(i, j, l));
 N[oW + id] = wf + dt * (-adv + dif - dpz);
}
)";
}

// the divergence of a cell from the velocities of the state N (shared by the pressure and the check)
inline const char * RansGpuDivergence()
{
    return R"(
float omegaN(int i, int j, int ll) {
 if(ll <= 0 || ll >= nz) return 0.0;
 float ua = 0.25 * (Nu(i, j, ll - 1) + Nu(i + 1, j, ll - 1) + Nu(i, j, ll) + Nu(i + 1, j, ll));
 float va = 0.25 * (Nv(i, j, ll - 1) + Nv(i, j + 1, ll - 1) + Nv(i, j, ll) + Nv(i, j + 1, ll));
 return Nw(i, j, ll) - ua * SX(i, j, ll) - va * SY(i, j, ll);
}
float DivN(int i, int j, int l) {
 float dz = Dz(i, j, l);
 float aE = i == nx - 1 ? dz : 0.5 * (dz + Dz(i + 1, j, l)), aW = i == 0 ? dz : 0.5 * (dz + Dz(i - 1, j, l));
 float aN = j == ny - 1 ? dz : 0.5 * (dz + Dz(i, j + 1, l)), aS = j == 0 ? dz : 0.5 * (dz + Dz(i, j - 1, l));
 float flux = (Nu(i + 1, j, l) * aE - Nu(i, j, l) * aW) * dy + (Nv(i, j + 1, l) * aN - Nv(i, j, l) * aS) * dx + (omegaN(i, j, l + 1) - omegaN(i, j, l)) * dx * dy;
 return flux / (dx * dy * dz);
}
)";
}

// 4. the pressure from the divergence of the new velocities
inline const char * RansGpuPBody()
{
    return R"(
void main() {
 int id = int(Gid());
 if(id >= nx * ny * nz) return;
 int i = id % nx, j = (id / nx) % ny, l = id / (nx * ny);
 if(G[gSO + id] > 0.5) { N[oP + id] = 0.0; return; }
 N[oP + id] = S[oP + id] - S[oT + id] * beta * DivN(i, j, l);
}
)";
}

// 5. k and epsilon
inline const char * RansGpuKEBody()
{
    return R"(
float cv(int ii, int jj, int ll, int comp) {
 ii = CI(ii); jj = CJ(jj); ll = CL(ll);
 if(G[gSO + C(ii, jj, ll)] > 0.5) return 0.0;
 return comp == 0 ? ucS(ii, jj, ll) : comp == 1 ? vcS(ii, jj, ll) : wcS(ii, jj, ll);
}
float Fg(int o, int c, int ii, int jj, int ll) {
 if(ii < 0 || jj < 0 || ii >= nx || jj >= ny || ll < 0 || ll >= nz) return S[o + c];
 int q = C(ii, jj, ll);
 if(G[gSO + q] > 0.5) return S[o + c];
 return S[o + q];
}
float nf(int c, float sig, int ii, int jj, int ll) {
 float nt = S[oN + c];
 if(ii < 0 || jj < 0 || ii >= nx || jj >= ny || ll < 0 || ll >= nz) return nu + nt / sig;
 int q = C(ii, jj, ll);
 if(G[gSO + q] > 0.5) return nu + nt / sig;
 return nu + 0.5 * (nt + S[oN + q]) / sig;
}
float adv_diff(int o, float sig, int c, int i, int j, int l, float uu, float vv, float omc, float dzk) {
 float f = S[o + c];
 float fe = Fg(o, c, i + 1, j, l), fw = Fg(o, c, i - 1, j, l), fn = Fg(o, c, i, j + 1, l), fs = Fg(o, c, i, j - 1, l), ft = Fg(o, c, i, j, l + 1), fb = Fg(o, c, i, j, l - 1);
 float dzt = l + 1 < nz ? Hag(i, j, l + 1) - Hag(i, j, l) : dzk, dzb = l > 0 ? Hag(i, j, l) - Hag(i, j, l - 1) : dzk;
 float adv = (uu > 0.0 ? (f - fw) / dx : (fe - f) / dx) * uu + (vv > 0.0 ? (f - fs) / dy : (fn - f) / dy) * vv
           + (omc > 0.0 ? (f - fb) / dzb : (ft - f) / dzt) * omc;
 float dif = (nf(c, sig, i + 1, j, l) * (fe - f) - nf(c, sig, i - 1, j, l) * (f - fw)) / (dx * dx) + (nf(c, sig, i, j + 1, l) * (fn - f) - nf(c, sig, i, j - 1, l) * (f - fs)) / (dy * dy)
           + (nf(c, sig, i, j, l + 1) * (ft - f) / dzt - nf(c, sig, i, j, l - 1) * (f - fb) / dzb) / dzk;
 return -adv + dif;
}
void main() {
 int c = int(Gid());
 if(c >= nx * ny * nz) return;
 int i = c % nx, j = (c / nx) % ny, l = c / (nx * ny);
 if(G[gSO + c] > 0.5 || freeze != 0) { N[oK + c] = S[oK + c]; N[oE + c] = S[oE + c]; return; }
 float uu = ucS(i, j, l), vv = vcS(i, j, l);
 bool boundary_in = (i == 0 && uxin > 0.0) || (i == nx - 1 && uxin < 0.0) || (j == 0 && uyin > 0.0) || (j == ny - 1 && uyin < 0.0);
 if(boundary_in || l == nz - 1) {
  float zag = max(Hag(i, j, l), 0.5 * Dz(i, j, l));
  N[oK + c] = ustar * ustar / sqrt(CMU);
  N[oE + c] = ustar * ustar * ustar / (KAPPA * (zag + z0in));
  return;
 }
 if(l == 0 || Solid(i, j, l - 1)) {
  float zp = 0.5 * Dz(i, j, l);
  float zr = G[gZ0 + j * nx + i];
  float sp = length(vec2(uu, vv));
  float us = KAPPA * sp / log((zp + zr) / zr);
  N[oK + c] = max(1e-6, us * us / sqrt(CMU));
  N[oE + c] = max(1e-9, us * us * us / (KAPPA * (zp + zr)));
  return;
 }
 float dzk = Dz(i, j, l);
 float g[9];
 for(int q = 0; q < 3; q++) {
  g[q * 3 + 0] = (cv(i + 1, j, l, q) - cv(i - 1, j, l, q)) / (2.0 * dx);
  g[q * 3 + 1] = (cv(i, j + 1, l, q) - cv(i, j - 1, l, q)) / (2.0 * dy);
  g[q * 3 + 2] = (cv(i, j, l + 1, q) - cv(i, j, l - 1, q)) / (Hag(i, j, min(l + 1, nz - 1)) - Hag(i, j, max(l - 1, 0)));
 }
 float S2 = 0.0;
 for(int a = 0; a < 3; a++) for(int b = 0; b < 3; b++) { float s = 0.5 * (g[a * 3 + b] + g[b * 3 + a]); S2 += 2.0 * s * s; }
 float prod = S[oN + c] * S2;
 float omc = 0.5 * (Om(i, j, l) + Om(i, j, l + 1));
 float dt = S[oT + c];
 float kk = S[oK + c], ee = S[oE + c];
 float knew = (kk + dt * (adv_diff(oK, SIGK, c, i, j, l, uu, vv, omc, dzk) + prod)) / (1.0 + dt * ee / kk);
 float enew = (ee + dt * (adv_diff(oE, SIGE, c, i, j, l, uu, vv, omc, dzk) + C1 * ee / kk * prod)) / (1.0 + dt * C2 * ee / kk);
 N[oK + c] = max(1e-8, knew);
 N[oE + c] = max(1e-10, enew);
}
)";
}

// the eddy viscosity of the new state
inline const char * RansGpuNutBody()
{
    return R"(
void main() {
 int c = int(Gid());
 if(c >= nx * ny * nz) return;
 N[oN + c] = min(CMU * N[oK + c] * N[oK + c] / N[oE + c], 1e4);
}
)";
}

// the checks (now and then): the largest acceleration of a horizontal velocity and divergence, every invocation a
// block of 256 indices into R[8 + 2 b] and R[9 + 2 b], then one invocation the blocks into R[0] and R[1]; S is the state
// before the step, N after it
inline const char * RansGpuCheckBody()
{
    return R"(
void main() {
 int b = int(Gid());
 if(b >= nparts) return;
 int NU = (nx + 1) * ny * nz, NV = nx * (ny + 1) * nz, NC = nx * ny * nz;
 float acc = 0.0, dv = 0.0;
 for(int id = b * 256; id < b * 256 + 256; id++) {
  if(id < NU) {
   int i = id % (nx + 1), j = (id / (nx + 1)) % ny, l = id / ((nx + 1) * ny);
   if(i >= 1 && i < nx) {
    float d = abs(N[oU + id] - S[oU + id]);
    if(d > 0.0) acc = max(acc, d / min(Dt(i - 1, j, l), Dt(i, j, l)));
   }
  }
  if(id < NV) {
   int i = id % nx, j = (id / nx) % (ny + 1), l = id / (nx * (ny + 1));
   if(j >= 1 && j < ny) {
    float d = abs(N[oV + id] - S[oV + id]);
    if(d > 0.0) acc = max(acc, d / min(Dt(i, j - 1, l), Dt(i, j, l)));
   }
  }
  if(id < NC && G[gSO + id] < 0.5) {
   int i = id % nx, j = (id / nx) % ny, l = id / (nx * ny);
   dv = max(dv, abs(DivN(i, j, l)));
  }
 }
 R[8 + 2 * b] = acc; R[9 + 2 * b] = dv;
}
)";
}

inline const char * RansGpuCheck2Body()
{
    return R"(
void main() {
 if(Gid() != 0u) return;
 float a = 0.0, d = 0.0;
 for(int q = 0; q < nparts; q++) { a = max(a, R[8 + 2 * q]); d = max(d, R[9 + 2 * q]); }
 R[0] = a; R[1] = d;
}
)";
}

class RansGpu
{
public:
    int check_every = 20;          // iterations between the checks of convergence (each reads 8 bytes back)
    std::string device_name;

    // solves s (set up, possibly started) to the steady state on the device; false with err when the GPU cannot (s
    // is then as it was). converged: as RansSolver::Solve
    bool Solve(RansSolver & s, fhcompute::Device & d, const std::function<bool(double)> & progress, std::string & err, bool * converged = nullptr)
    {
        if(converged) *converged = false;
        const size_t NU = (size_t)(s.nx + 1) * s.ny * s.nz, NV = (size_t)(s.nx) * (s.ny + 1) * s.nz, NW = (size_t)(s.nx) * s.ny * (s.nz + 1), NC = (size_t)(s.nx) * s.ny * s.nz;
        //the layout of a state buffer
        size_t oU = 0, oV = oU + NU, oW = oV + NV, oP = oW + NW, oK = oP + NC, oE = oK + NC, oN = oE + NC, oT = oN + NC, oO = oT + NC, nS = oO + NW;
        size_t ncol = (size_t)(s.nx) * s.ny;
        size_t gDZ = 0, gHA = gDZ + NC, gSX = gHA + NC, gSY = gSX + NW, gZ0 = gSY + NW, gSO = gZ0 + ncol, nG = gSO + NC;
        if(nS > (size_t)(1) << 31) { err = "The wind grid is too large for the GPU"; return false; }
        const fhcompute::Info & info = d.GetInfo();
        device_name = info.device;
        if(info.max_buffer_bytes > 0 && nS * sizeof(float) > info.max_buffer_bytes) { err = "The wind grid is larger than a GPU buffer"; return false; }
        std::vector<float> st(nS,0.0f), ge(nG,0.0f);
        auto put = [](std::vector<float> & dst, size_t off, const std::vector<double> & src) { for(size_t q = 0; q < src.size(); q++) dst[off + q] = (float)(src[q]); };
        put(st,oU,s.u); put(st,oV,s.v); put(st,oW,s.w); put(st,oP,s.p); put(st,oK,s.k); put(st,oE,s.e); put(st,oN,s.nut);
        put(ge,gDZ,s.dzc); put(ge,gHA,s.hagc); put(ge,gSX,s.sxf); put(ge,gSY,s.syf); put(ge,gZ0,s.z0);
        for(size_t q = 0; q < NC; q++) ge[gSO + q] = s.solid[q]? 1.0f : 0.0f;

        d.Begin();
        struct Guard
        {
            fhcompute::Device & d; std::vector<fhcompute::Buffer> b; std::vector<fhcompute::Kernel> k;
            ~Guard() { for(auto x : k) d.DestroyKernel(x); for(auto x : b) d.DestroyBuffer(x); d.End(); }
        } g{d,{},{}};
        fhcompute::Buffer bS = d.CreateBuffer(nS * sizeof(float),st.data()), bN = d.CreateBuffer(nS * sizeof(float),st.data());
        //(the reductions: 8 words, then two per work group of the checks)
        size_t ncheck = std::max(std::max(NU,NV),NC);
        int nparts = (int)((ncheck + 255) / 256);
        fhcompute::Buffer bG = d.CreateBuffer(nG * sizeof(float),ge.data()), bR = d.CreateBuffer((8 + 2 * (size_t)(nparts)) * sizeof(float),nullptr);
        g.b = {bS,bN,bG,bR};
        if(!bS || !bN || !bG || !bR) { err = "The GPU could not make the buffers of the wind grid"; return false; }
        std::vector<fhcompute::Kernel> K;
        for(const fhcompute::KernelSource & src : Sources())
        {
            fhcompute::Kernel k = d.CreateKernel(src,err);
            if(!k) return false;
            K.push_back(k);
            g.k.push_back(k);
        }
        const double beta = std::pow(s.P.beta_factor * s.P.speed,2.0);
        for(fhcompute::Kernel k : K)
        {
            d.SetInt(k,"nparts",nparts);
            d.SetInt(k,"nx",s.nx); d.SetInt(k,"ny",s.ny); d.SetInt(k,"nz",s.nz);
            d.SetFloat(k,"dx",(float)(s.dx)); d.SetFloat(k,"dy",(float)(s.dy));
            d.SetInt(k,"oU",(int)(oU)); d.SetInt(k,"oV",(int)(oV)); d.SetInt(k,"oW",(int)(oW)); d.SetInt(k,"oP",(int)(oP)); d.SetInt(k,"oK",(int)(oK));
            d.SetInt(k,"oE",(int)(oE)); d.SetInt(k,"oN",(int)(oN)); d.SetInt(k,"oT",(int)(oT)); d.SetInt(k,"oO",(int)(oO));
            d.SetInt(k,"gDZ",(int)(gDZ)); d.SetInt(k,"gHA",(int)(gHA)); d.SetInt(k,"gSX",(int)(gSX)); d.SetInt(k,"gSY",(int)(gSY));
            d.SetInt(k,"gZ0",(int)(gZ0)); d.SetInt(k,"gSO",(int)(gSO));
            d.SetFloat(k,"ustar",(float)(s.ustar)); d.SetFloat(k,"z0in",(float)(s.P.z0)); d.SetFloat(k,"uxin",(float)(s.Ux())); d.SetFloat(k,"uyin",(float)(s.Uy()));
            d.SetFloat(k,"beta",(float)(beta)); d.SetFloat(k,"cs",(float)(std::sqrt(beta))); d.SetFloat(k,"cfl",(float)(s.P.cfl));
            d.SetFloat(k,"nu",(float)(s.P.nu)); d.SetInt(k,"freeze",s.P.freeze_turbulence? 1 : 0);
        }
        auto groups = [](size_t n, uint32_t & gx, uint32_t & gy)
        {
            size_t g = (n + 255) / 256;
            gx = (uint32_t)(std::min<size_t>(g,65535)); gy = (uint32_t)((g + gx - 1) / gx);
        };
        auto run = [&](fhcompute::Kernel k, size_t n)
        {
            uint32_t gx, gy; groups(n,gx,gy);
            d.Dispatch(k,gx,gy);
            d.Barrier();
        };
        const size_t nbound = (size_t)(s.nz) * (s.ny + s.nx);
        bool conv = false, stopped = false;
        int it = 0;
        for(it = 0; it < s.P.max_iterations; it++)
        {
            d.Bind(0,bS); d.Bind(1,bN); d.Bind(2,bG); d.Bind(3,bR);
            run(K[0],std::max(NC,NW));
            run(K[1],NU);
            run(K[2],NV);
            uint32_t one = 1; (void)(one);
            d.Dispatch(K[3],1,1); d.Barrier();
            run(K[4],nbound);
            run(K[5],NW);
            run(K[6],NC);
            run(K[7],NC);
            run(K[8],NC);
            bool check = (it + 1) % check_every == 0 || it + 1 == s.P.max_iterations;
            if(check)
            {
                run(K[9],(size_t)(nparts));
                d.Dispatch(K[10],1,1); d.Barrier();
                float r[2];
                d.Read(bR,0,8,r);
                float acc = r[0], div = r[1];
                s.residual = acc * std::min(s.dx,s.dy) / (s.P.speed * s.P.speed);
                double divrel = div * std::min(s.dx,s.dy) / s.P.speed;
                if(!std::isfinite(s.residual) || !std::isfinite(divrel)) { err = "The wind solver on the GPU diverged"; it++; break; }
                if(it > 50 && s.residual < s.P.tolerance && divrel < s.P.tolerance) { conv = true; std::swap(bS,bN); it++; break; }
                if(progress && !progress((double)(it) / s.P.max_iterations)) { stopped = true; std::swap(bS,bN); it++; break; }
            }
            std::swap(bS,bN);
        }
        std::string e2;
        if(d.TakeError(e2)) { err = e2; return false; }
        if(!err.empty()) return false;
        //the state back into the solver
        d.Read(bS,0,nS * sizeof(float),st.data());
        auto get = [&](std::vector<double> & dst, size_t off) { for(size_t q = 0; q < dst.size(); q++) dst[q] = st[off + q]; };
        get(s.u,oU); get(s.v,oV); get(s.w,oW); get(s.p,oP); get(s.k,oK); get(s.e,oE); get(s.nut,oN);
        s.iterations = it;
        if(converged) *converged = conv && !stopped;
        return true;
    }

    // the kernels (for checks: every one compiles for every API)
    static std::vector<fhcompute::KernelSource> Sources()
    {
        const char * bodies[] = {RansGpuPrepBody(),RansGpuUBody(),RansGpuVBody(),RansGpuFluxBody(),RansGpuScaleBody(),RansGpuWBody(),RansGpuPBody(),RansGpuKEBody(),RansGpuNutBody(),RansGpuCheckBody(),RansGpuCheck2Body()};
        const char * names[] = {"rans prep","rans u","rans v","rans flux","rans scale","rans w","rans p","rans k-epsilon","rans nut","rans check","rans check 2"};
        std::vector<fhcompute::KernelSource> v;
        for(int q = 0; q < 11; q++)
        {
            fhcompute::KernelSource src;
            src.label = names[q];
            src.glsl = std::string(RansGpuPrelude()) + ((q == 6 || q == 9)? RansGpuDivergence() : "") + bodies[q];
            src.buffers = 4;
            src.readonly = {2};
            src.params = Params();
            v.push_back(src);
        }
        return v;
    }

    static std::vector<fhcompute::Param> Params()
    {
        using T = fhcompute::Param::Type;
        std::vector<fhcompute::Param> p;
        for(const char * n : {"nx","ny","nz"}) p.push_back({n,T::Int});
        for(const char * n : {"dx","dy"}) p.push_back({n,T::Float});
        for(const char * n : {"oU","oV","oW","oP","oK","oE","oN","oT","oO","gDZ","gHA","gSX","gSY","gZ0","gSO"}) p.push_back({n,T::Int});
        for(const char * n : {"ustar","z0in","uxin","uyin","beta","cs","cfl","nu"}) p.push_back({n,T::Float});
        p.push_back({"freeze",T::Int});
        p.push_back({"nparts",T::Int});
        return p;
    }
};

}

#endif // FWRANS_GPU_H
