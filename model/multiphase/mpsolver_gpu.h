#ifndef MPSOLVER_GPU_H
#define MPSOLVER_GPU_H

/**
 * The multiphase solver (mpsolver.h) on the GPU: the same step as MPSolver::Step, kernel for kernel, in compute shaders
 * through fhcompute (OpenGL 4.3 or WebGPU), in single precision. The state stays on the GPU during a run; Download
 * copies it back (for frames and the results). Everything of the CPU step is here (the faces held by friction, the
 * reconstruction, HLLC, the positivity scaling, the bed sources, Heun's two stages, inflows, entrainment, the pore
 * pressure, the implicit friction, the maxima and the outflow), except the dispersive waves and the wave makers of the
 * coastal model: a run with them stays on the CPU (Supports says so).
 *
 * Every cell is computed (no active tiles): a dry cell with dry neighbours does not change, as on the CPU. The bed is
 * kept relative to its lowest cell, so single precision holds the depths of a high catchment.
 *
 *   mp::MPGpu g;
 *   if(g.Init(solver, device, err)) { g.RunTo(600.0, progress, err); g.Download(solver); }
 */

#include "mpsolver.h"
#include "../../common/gpu/fhcompute.h"
#include <cstring>

namespace mp
{

inline const char * MPGpuPrelude()
{
    return R"(#version 430
layout(local_size_x = 256) in;
layout(std430, binding = 0) buffer B0 { float A[]; };
layout(std430, binding = 1) buffer B1 { float O[]; };
layout(std430, binding = 2) buffer B2 { float M[]; };
layout(std430, binding = 3) buffer B3 { float REC[]; };
layout(std430, binding = 4) buffer B4 { float FX[]; };
layout(std430, binding = 5) buffer B5 { float FY[]; };
layout(std430, binding = 6) buffer B6 { float R[]; };
uniform int nr; uniform int nc; uniform int n;
uniform float dx; uniform float dy; uniform float dt; uniform float wout; uniform float tnow;
uniform float hdry; uniform float amax; uniform float rho_s; uniform float rho_f;
uniform float mu_s; uniform float mu_2; uniform float I0; uniform float grain; uniform float cohesion; uniform int use_muI;
uniform float manning; uniform float xi; uniform float Dpore; uniform float dil; uniform float acrit;
uniform float ent; uniform float ent_min; uniform float bed_alpha; uniform float bed_r;
uniform int second; uniform int open_b; uniform int ninf;
uniform int oZ; uniform int oACT; uniform int oERO; uniform int oERD; uniform int oBD; uniform int oHMAX; uniform int oVMAX; uniform int oTARR;
uniform int oTH; uniform int oRX; uniform int oRY; uniform int oINF; uniform int oPART; uniform int nparts;
const float G = 9.81;
uint Gid() { return gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * gl_NumWorkGroups.x * gl_WorkGroupSize.x; }
int Id(int r, int c) { return r * nc + c; }
bool Act(int i) { return M[oACT + i] > 0.5; }
float Z(int i) { return M[oZ + i]; }
float Hydro(float a) { return rho_f / (a * rho_s + (1.0 - a) * rho_f); }
bool Nb(int r, int c, int dr, int dc, out int rn, out int cn) { rn = r + dr; cn = c + dc; return rn >= 0 && cn >= 0 && rn < nr && cn < nc && Act(Id(rn, cn)); }
float Minmod(float a, float b) { if(a * b <= 0.0) return 0.0; return abs(a) < abs(b) ? a : b; }
float MCl(float a, float b) { if(a * b <= 0.0) return 0.0; float c = 0.5 * (a + b); float m = min(abs(c), 2.0 * min(abs(a), abs(b))); return a > 0.0 ? m : -m; }
int FXI(int fr, int fc) { return (fr * (nc + 1) + fc) * 7; }
int FYI(int fr, int fc) { return (fr * nc + fc) * 7; }
int RECI(int i, int k) { return (i * 4 + k) * 6; }
struct Face { float h; float u; float v; float a; float r; float z; };
)";
}

// the face values of the cells (FaceValues): REC[(i*4+k)*6 + (h,u,v,a,r,z)], k: lo x, hi x, lo y, hi y
inline const char * MPGpuRecBody()
{
    return R"(
struct FacePair { Face lo; Face hi; };
FacePair FaceValues(int r, int c, int dir) {
 FacePair P;
 int i = Id(r, c);
 float hc = A[i];
 bool wet = hc > hdry;
 float uc = wet ? A[n + i] / hc : 0.0, vc = wet ? A[2 * n + i] / hc : 0.0;
 float ac = wet ? A[3 * n + i] / hc : 0.0, rc = wet ? A[4 * n + i] / hc : 0.0;
 float zc = Z(i), ec = zc + hc;
 int dr = dir == 1 ? 1 : 0, dc = dir == 0 ? 1 : 0;
 int rm, cm, rp, cp;
 bool okm = Nb(r, c, -dr, -dc, rm, cm), okp = Nb(r, c, dr, dc, rp, cp);
 int im = okm ? Id(rm, cm) : i, ip = okp ? Id(rp, cp) : i;
 float blo = zc, bhi = zc;
 if(okm && !(A[im] <= hdry && Z(im) >= ec)) blo = 0.5 * (zc + Z(im));
 if(okp && !(A[ip] <= hdry && Z(ip) >= ec)) bhi = 0.5 * (zc + Z(ip));
 P.lo = Face(0.0, uc, vc, ac, rc, blo);
 P.hi = Face(0.0, uc, vc, ac, rc, bhi);
 if(!wet) return P;
 float de = 0.0, du = 0.0, dv = 0.0, da = 0.0, drr = 0.0;
 if(second != 0 && okm && okp && A[im] > hdry && A[ip] > hdry) {
  float em = Z(im) + A[im], ep = Z(ip) + A[ip];
  de = MCl(ec - em, ep - ec);
  du = MCl(uc - A[n + im] / A[im], A[n + ip] / A[ip] - uc);
  dv = MCl(vc - A[2 * n + im] / A[im], A[2 * n + ip] / A[ip] - vc);
  da = Minmod(ac - A[3 * n + im] / A[im], A[3 * n + ip] / A[ip] - ac);
  drr = Minmod(rc - A[4 * n + im] / A[im], A[4 * n + ip] / A[ip] - rc);
 }
 float hl = ec - 0.5 * de - blo, hh = ec + 0.5 * de - bhi;
 if(hl < 0.0) { hl = 0.0; hh = 2.0 * hc; }
 else if(hh < 0.0) { hh = 0.0; hl = 2.0 * hc; }
 P.lo.h = hl; P.hi.h = hh;
 P.lo.u = uc - 0.5 * du; P.hi.u = uc + 0.5 * du;
 P.lo.v = vc - 0.5 * dv; P.hi.v = vc + 0.5 * dv;
 P.lo.a = clamp(ac - 0.5 * da, 0.0, amax); P.hi.a = clamp(ac + 0.5 * da, 0.0, amax);
 P.lo.r = clamp(rc - 0.5 * drr, 0.0, 1.0); P.hi.r = clamp(rc + 0.5 * drr, 0.0, 1.0);
 return P;
}
void Store(int k, Face f) { REC[k] = f.h; REC[k + 1] = f.u; REC[k + 2] = f.v; REC[k + 3] = f.a; REC[k + 4] = f.r; REC[k + 5] = f.z; }
void main() {
 int i = int(Gid());
 if(i >= n) return;
 if(!Act(i)) return;
 int r = i / nc, c = i % nc;
 FacePair P = FaceValues(r, c, 0);
 Store(RECI(i, 0), P.lo); Store(RECI(i, 1), P.hi);
 P = FaceValues(r, c, 1);
 Store(RECI(i, 2), P.lo); Store(RECI(i, 3), P.hi);
}
)";
}

// the faces held by friction (RestFaces / AtRestFace), from the state at the start of the step
inline const char * MPGpuRestBody()
{
    return R"(
bool AtRest(int a, int b, float dist) {
 const float vrest = 1e-9;
 if(A[a] > hdry && (abs(A[n + a]) > vrest * A[a] || abs(A[2 * n + a]) > vrest * A[a])) return false;
 if(A[b] > hdry && (abs(A[n + b]) > vrest * A[b] || abs(A[2 * n + b]) > vrest * A[b])) return false;
 float ha = A[a] > hdry ? A[a] : 0.0, hb = A[b] > hdry ? A[b] : 0.0;
 if(ha <= 0.0 && hb <= 0.0) return true;
 float ea = Z(a) + ha, eb = Z(b) + hb;
 int up = ea >= eb ? a : b;
 float hu_ = A[up];
 if(hu_ <= hdry) return true;
 float alpha = clamp(A[3 * n + up] / hu_, 0.0, amax);
 float rr = clamp(A[4 * n + up] / hu_, 0.0, 1.0);
 float rho = alpha * rho_s + (1.0 - alpha) * rho_f;
 float drive = G * abs(ea - eb) / dist;
 float resist = mu_s * (1.0 - rr) * G + cohesion / (rho * hu_);
 return drive <= resist;
}
void main() {
 int id = int(Gid());
 int NX = nr * (nc + 1), NY = (nr + 1) * nc;
 if(id < NX) {
  int fr = id / (nc + 1), fc = id % (nc + 1);
  bool v = fc > 0 && fc < nc && Act(Id(fr, fc - 1)) && Act(Id(fr, fc)) && AtRest(Id(fr, fc - 1), Id(fr, fc), dx);
  M[oRX + id] = v ? 1.0 : 0.0;
 } else if(id < NX + NY) {
  int q = id - NX;
  int fr = q / nc, fc = q % nc;
  bool v = fr > 0 && fr < nr && Act(Id(fr - 1, fc)) && Act(Id(fr, fc)) && AtRest(Id(fr - 1, fc), Id(fr, fc), dy);
  M[oRY + q] = v ? 1.0 : 0.0;
 }
}
)";
}

// the fluxes of the faces (FaceFluxOf with HLLC): FX/FY[face*7 + (f0..f4, pa, pb)]
inline const char * MPGpuFluxBody()
{
    return R"(
struct Flux5 { float f0; float f1; float f2; float f3; float f4; };
Flux5 HLLC(float hL, float uL, float vL, float aL, float rL, float hR, float uR, float vR, float aR, float rR) {
 Flux5 F = Flux5(0.0, 0.0, 0.0, 0.0, 0.0);
 if(hL <= hdry && hR <= hdry) return F;
 float cL = sqrt(G * max(hL, 0.0)), cR = sqrt(G * max(hR, 0.0));
 float sL, sR;
 if(hL <= hdry) { sL = uR - 2.0 * cR; sR = uR + cR; }
 else if(hR <= hdry) { sL = uL - cL; sR = uL + 2.0 * cL; }
 else {
  float hs = 0.5 * (hL + hR);
  float sq = sqrt(hL) + sqrt(hR);
  float ur = (sqrt(hL) * uL + sqrt(hR) * uR) / sq;
  float cr = sqrt(G * hs);
  sL = min(uL - cL, ur - cr); sR = max(uR + cR, ur + cr);
 }
 float qL = hL * uL, qR = hR * uR;
 float fL0 = qL, fL1 = qL * uL + 0.5 * G * hL * hL;
 float fR0 = qR, fR1 = qR * uR + 0.5 * G * hR * hR;
 float fh, fq;
 if(sL >= 0.0) { fh = fL0; fq = fL1; }
 else if(sR <= 0.0) { fh = fR0; fq = fR1; }
 else { fh = (sR * fL0 - sL * fR0 + sL * sR * (hR - hL)) / (sR - sL); fq = (sR * fL1 - sL * fR1 + sL * sR * (qR - qL)) / (sR - sL); }
 float den = hR * (uR - sR) - hL * (uL - sL);
 float sm = abs(den) > 1e-12 ? (sL * hR * (uR - sR) - sR * hL * (uL - sL)) / den : 0.5 * (uL + uR);
 float vt = vR, at = aR, rt = rR;
 if(sm >= 0.0) { vt = vL; at = aL; rt = rL; }
 F.f0 = fh; F.f1 = fq; F.f2 = fh * vt; F.f3 = fh * at; F.f4 = fh * rt;
 return F;
}
Face Load(int k) { return Face(REC[k], REC[k + 1], REC[k + 2], REC[k + 3], REC[k + 4], REC[k + 5]); }
float Nrm(Face f, int dir) { return dir == 0 ? f.u : f.v; }
float Trn(Face f, int dir) { return dir == 0 ? f.v : f.u; }
Face WithNrm(Face f, int dir, float un) { if(dir == 0) f.u = un; else f.v = un; return f; }
void Write(int dir, int o, Flux5 F, float pa, float pb) {
 if(dir == 0) { FX[o] = F.f0; FX[o + 1] = F.f1; FX[o + 2] = F.f2; FX[o + 3] = F.f3; FX[o + 4] = F.f4; FX[o + 5] = pa; FX[o + 6] = pb; }
 else { FY[o] = F.f0; FY[o + 1] = F.f1; FY[o + 2] = F.f2; FY[o + 3] = F.f3; FY[o + 4] = F.f4; FY[o + 5] = pa; FY[o + 6] = pb; }
}
void Flux(int dir, int fr, int fc, int o) {
 Flux5 Z0 = Flux5(0.0, 0.0, 0.0, 0.0, 0.0);
 int ra = dir == 0 ? fr : fr - 1, ca = dir == 0 ? fc - 1 : fc;
 int rb = fr, cb = fc;
 bool ina = ra >= 0 && ca >= 0 && ra < nr && ca < nc && Act(Id(ra, ca));
 bool inb = rb >= 0 && cb >= 0 && rb < nr && cb < nc && Act(Id(rb, cb));
 bool dryA = !ina || A[Id(max(ra, 0), max(ca, 0))] <= hdry;
 bool dryB = !inb || A[Id(min(rb, nr - 1), min(cb, nc - 1))] <= hdry;
 if((!ina && !inb) || (dryA && dryB)) { Write(dir, o, Z0, 0.0, 0.0); return; }
 Face fa = Face(0.0, 0.0, 0.0, 0.0, 0.0, 0.0), fb = fa;
 if(ina) fa = Load(RECI(Id(ra, ca), dir == 0 ? 1 : 3));
 if(inb) fb = Load(RECI(Id(rb, cb), dir == 0 ? 0 : 2));
 if(!ina || !inb) {
  bool edge = dir == 0 ? (fc == 0 || fc == nc) : (fr == 0 || fr == nr);
  bool open_edge = open_b != 0 && edge;
  if(!ina) {
   fa = fb;
   if(!open_edge) fa = WithNrm(fa, dir, -Nrm(fa, dir));
   else { float un = min(0.0, Nrm(fa, dir)); fa = WithNrm(fa, dir, un); fb = WithNrm(fb, dir, un); }
  }
  if(!inb) {
   fb = fa;
   if(!open_edge) fb = WithNrm(fb, dir, -Nrm(fb, dir));
   else { float un = max(0.0, Nrm(fb, dir)); fb = WithNrm(fb, dir, un); fa = WithNrm(fa, dir, un); }
  }
 }
 bool rest = ina && inb && (dir == 0 ? M[oRX + fr * (nc + 1) + fc] > 0.5 : M[oRY + fr * nc + fc] > 0.5);
 if(rest) { Write(dir, o, Z0, 0.5 * G * fa.h * fa.h, 0.5 * G * fb.h * fb.h); return; }
 float zf = max(fa.z, fb.z);
 float hA = max(0.0, fa.h + fa.z - zf), hB = max(0.0, fb.h + fb.z - zf);
 Flux5 F = HLLC(hA, Nrm(fa, dir), Trn(fa, dir), fa.a, fa.r, hB, Nrm(fb, dir), Trn(fb, dir), fb.a, fb.r);
 Write(dir, o, F, 0.5 * G * (fa.h * fa.h - hA * hA), 0.5 * G * (fb.h * fb.h - hB * hB));
}
void main() {
 int id = int(Gid());
 int NX = nr * (nc + 1), NY = (nr + 1) * nc;
 if(id < NX) { int fr = id / (nc + 1), fc = id % (nc + 1); Flux(0, fr, fc, id * 7); }
 else if(id < NX + NY) { int q = id - NX; int fr = q / nc, fc = q % nc; Flux(1, fr, fc, q * 7); }
}
)";
}

// positivity: theta of every cell, then the fluxes scaled by the theta of their donor
inline const char * MPGpuThetaBody()
{
    return R"(
void main() {
 int k = int(Gid());
 if(k >= n) return;
 float t = 1.0;
 if(Act(k)) {
  int r = k / nc, c = k % nc;
  float o = max(0.0, FX[FXI(r, c + 1)]) * dt / dx + max(0.0, -FX[FXI(r, c)]) * dt / dx + max(0.0, FY[FYI(r + 1, c)]) * dt / dy + max(0.0, -FY[FYI(r, c)]) * dt / dy;
  if(o > A[k]) t = A[k] / o;
 }
 M[oTH + k] = t;
}
)";
}

inline const char * MPGpuScaleBody()
{
    return R"(
void main() {
 int id = int(Gid());
 int NX = nr * (nc + 1), NY = (nr + 1) * nc;
 if(id >= NX + NY) return;
 int dir = id < NX ? 0 : 1;
 int q = dir == 0 ? id : id - NX;
 int fr = dir == 0 ? q / (nc + 1) : q / nc, fc = dir == 0 ? q % (nc + 1) : q % nc;
 int o = q * 7;
 float f0 = dir == 0 ? FX[o] : FY[o];
 int ra = dir == 0 ? fr : fr - 1, ca = dir == 0 ? fc - 1 : fc;
 int rd = f0 >= 0.0 ? ra : fr, cd = f0 >= 0.0 ? ca : fc;
 if(rd < 0 || cd < 0 || rd >= nr || cd >= nc) return;
 float t = M[oTH + Id(rd, cd)];
 if(t < 1.0) {
  if(dir == 0) for(int k = 0; k < 5; k++) FX[o + k] *= t;
  else for(int k = 0; k < 5; k++) FY[o + k] *= t;
 }
}
)";
}

// what left through the open edges (one invocation: the edges are few; a sum in two floats, R[2] + R[3]). The
// reductions have no shared memory and no barriers, so they translate for WebGPU everywhere.
inline const char * MPGpuOutBody()
{
    return R"(
void main() {
 if(Gid() != 0u) return;
 float s = 0.0;
 for(int r = 0; r < nr; r++) {
  if(Act(Id(r, 0))) s -= FX[FXI(r, 0)] * dy;
  if(Act(Id(r, nc - 1))) s += FX[FXI(r, nc)] * dy;
 }
 for(int c = 0; c < nc; c++) {
  if(Act(Id(0, c))) s -= FY[FYI(0, c)] * dx;
  if(Act(Id(nr - 1, c))) s += FY[FYI(nr, c)] * dx;
 }
 float add = s * dt * wout;
 float hi = R[2], lo = R[3];
 float y = add - lo; float tt = hi + y; lo = (tt - hi) - y; hi = tt;
 R[2] = hi; R[3] = lo;
}
)";
}

// every cell from its four faces and the bed slope inside it (Advance, step 3): A in, O out
inline const char * MPGpuUpdateBody()
{
    return R"(
void main() {
 int k = int(Gid());
 if(k >= n) return;
 if(!Act(k)) { for(int q = 0; q < 5; q++) O[q * n + k] = A[q * n + k]; return; }
 int r = k / nc, c = k % nc;
 int W = FXI(r, c), E = FXI(r, c + 1), S = FYI(r, c), N = FYI(r + 1, c);
 float kx = dt / dx, ky = dt / dy;
 float dH = -kx * (FX[E] - FX[W]) - ky * (FY[N] - FY[S]);
 float dHU = -kx * ((FX[E + 1] + FX[E + 5]) - (FX[W + 1] + FX[W + 6])) - ky * (FY[N + 2] - FY[S + 2]);
 float dHV = -kx * (FX[E + 2] - FX[W + 2]) - ky * ((FY[N + 1] + FY[N + 5]) - (FY[S + 1] + FY[S + 6]));
 float dHS = -kx * (FX[E + 3] - FX[W + 3]) - ky * (FY[N + 3] - FY[S + 3]);
 float dHR = -kx * (FX[E + 4] - FX[W + 4]) - ky * (FY[N + 4] - FY[S + 4]);
 float H = A[k];
 if(H > hdry) {
  int lx = RECI(k, 0), hx = RECI(k, 1), ly = RECI(k, 2), hy = RECI(k, 3);
  dHU += -0.5 * G * (REC[lx] + REC[hx]) * (REC[hx + 5] - REC[lx + 5]) * kx;
  dHV += -0.5 * G * (REC[ly] + REC[hy]) * (REC[hy + 5] - REC[ly + 5]) * ky;
 }
 float hn = H + dH;
 if(hn <= hdry) {
  float ho = max(0.0, hn);
  O[k] = ho; O[n + k] = 0.0; O[2 * n + k] = 0.0;
  O[3 * n + k] = clamp(A[3 * n + k] + dHS, 0.0, ho * amax);
  O[4 * n + k] = clamp(A[4 * n + k] + dHR, 0.0, ho);
  return;
 }
 O[k] = hn;
 O[n + k] = A[n + k] + dHU;
 O[2 * n + k] = A[2 * n + k] + dHV;
 O[3 * n + k] = clamp(A[3 * n + k] + dHS, 0.0, hn * amax);
 O[4 * n + k] = clamp(A[4 * n + k] + dHR, 0.0, hn);
}
)";
}

// Heun: A = (A + O) / 2
inline const char * MPGpuAvgBody()
{
    return R"(
void main() {
 int k = int(Gid());
 if(k >= n || !Act(k)) return;
 for(int q = 0; q < 5; q++) A[q * n + k] = 0.5 * (A[q * n + k] + O[q * n + k]);
}
)";
}

// inflows: M[oINF + 4 q + (cell, dh, alpha, hydrostatic r)], on A
inline const char * MPGpuInflowBody()
{
    return R"(
void main() {
 int q = int(Gid());
 if(q >= ninf) return;
 int i = int(M[oINF + 4 * q] + 0.5);
 float dh = M[oINF + 4 * q + 1], a = M[oINF + 4 * q + 2], rh = M[oINF + 4 * q + 3];
 A[i] += dh; A[3 * n + i] += dh * a; A[4 * n + i] += dh * rh;
}
)";
}

// entrainment, the pore pressure and the implicit friction (Sources), in place on A; the bed drop to M[oBD]
inline const char * MPGpuSourcesBody()
{
    return R"(
float Zat(int r, int c, int i) { r = clamp(r, 0, nr - 1); c = clamp(c, 0, nc - 1); int k = Id(r, c); return Act(k) ? Z(k) : Z(i); }
void main() {
 int i = int(Gid());
 if(i >= n) return;
 M[oBD + i] = 0.0;
 if(!Act(i)) return;
 if(A[i] <= hdry) { A[n + i] = 0.0; A[2 * n + i] = 0.0; return; }
 int r = i / nc, c = i % nc;
 float hc = A[i];
 float u = A[n + i] / hc, v = A[2 * n + i] / hc;
 float speed = sqrt(u * u + v * v);
 float alpha = clamp(A[3 * n + i] / hc, 0.0, amax);
 float rr = clamp(A[4 * n + i] / hc, 0.0, 1.0);
 float gx = (Zat(r, c + 1, i) - Zat(r, c - 1, i)) / (2.0 * dx), gy = (Zat(r + 1, c, i) - Zat(r - 1, c, i)) / (2.0 * dy);
 float cosb = 1.0 / sqrt(1.0 + gx * gx + gy * gy);
 if(ent > 0.0 && M[oERO + i] > 0.0 && alpha > 0.0 && speed > ent_min) {
  float dz = min(M[oERO + i], ent * hc * speed * dt);
  M[oERO + i] -= dz;
  M[oBD + i] = dz;
  M[oERD + i] += dz;
  A[i] += dz;
  A[3 * n + i] += dz * bed_alpha;
  A[4 * n + i] += dz * clamp(bed_r * Hydro(bed_alpha), 0.0, 1.0);
  hc = A[i];
  u = A[n + i] / hc; v = A[2 * n + i] / hc;
  speed = sqrt(u * u + v * v);
  alpha = clamp(A[3 * n + i] / hc, 0.0, amax);
  rr = clamp(A[4 * n + i] / hc, 0.0, 1.0);
 }
 float r_h = alpha > 0.0 ? Hydro(alpha) : 1.0;
 if(dil > 0.0 && alpha > 0.0) { float shear = 2.5 * speed / hc; rr += dt * dil * (acrit - alpha) * shear; }
 float Tp = hc * hc / max(1e-12, Dpore);
 rr = r_h + (rr - r_h) * exp(-dt / Tp);
 rr = clamp(rr, 0.0, 1.0);
 A[4 * n + i] = rr * hc;
 if(speed <= 0.0) { A[n + i] = 0.0; A[2 * n + i] = 0.0; return; }
 float wf = 1.0 - alpha;
 float kf = wf * G * manning * manning * speed / pow(hc, 4.0 / 3.0);
 if(xi > 0.0) kf += G * speed / (xi * hc);
 float s1 = speed / (1.0 + dt * kf);
 float rho = alpha * rho_s + (1.0 - alpha) * rho_f;
 float sigma_eff = max(0.0, (1.0 - rr) * rho * G * hc * cosb);
 float mu = mu_s;
 if(use_muI != 0 && sigma_eff > 0.0 && alpha > 0.0) {
  float I = 2.5 * s1 / hc * grain / sqrt(sigma_eff / rho_s);
  mu = mu_s + (mu_2 - mu_s) / (I0 / max(I, 1e-12) + 1.0);
 }
 float decel = (alpha > 0.0 ? mu * sigma_eff : 0.0) / (rho * hc) + (alpha > 0.0 ? cohesion / (rho * hc) : 0.0);
 float s2 = s1 - decel * dt;
 float f = s2 <= 0.0 ? 0.0 : s2 / speed;
 A[n + i] *= f; A[2 * n + i] *= f;
}
)";
}

// the bed lowered by the entrainment of the step, and its volume: every invocation a block of 256 cells (the sum into
// M[oPART + block]), then one invocation the blocks (R[4] + R[5] the volume, R[6] + R[7] the solids)
inline const char * MPGpuBedBody()
{
    return R"(
void main() {
 int b = int(Gid());
 if(b >= nparts) return;
 float s = 0.0;
 for(int i = b * 256; i < min(n, b * 256 + 256); i++) { float d = M[oBD + i]; if(d > 0.0) { M[oZ + i] -= d; s += d; } }
 M[oPART + b] = s;
}
)";
}

inline const char * MPGpuBed2Body()
{
    return R"(
void main() {
 if(Gid() != 0u) return;
 float s = 0.0, c = 0.0;
 for(int q = 0; q < nparts; q++) { float y = M[oPART + q] - c; float t = s + y; c = (t - s) - y; s = t; }
 float add = s * dx * dy;
 float hi = R[4], lo = R[5];
 float y = add - lo; float tt = hi + y; lo = (tt - hi) - y; hi = tt;
 R[4] = hi; R[5] = lo;
 float adds = add * bed_alpha;
 hi = R[6]; lo = R[7];
 y = adds - lo; tt = hi + y; lo = (tt - hi) - y; hi = tt;
 R[6] = hi; R[7] = lo;
}
)";
}

// the maxima and the arrival (Record)
inline const char * MPGpuRecordBody()
{
    return R"(
void main() {
 int k = int(Gid());
 if(k >= n || !Act(k)) return;
 float hc = A[k];
 if(hc > M[oHMAX + k]) M[oHMAX + k] = hc;
 if(hc > 0.01) {
  float s = sqrt(A[n + k] * A[n + k] + A[2 * n + k] * A[2 * n + k]) / hc;
  if(s > M[oVMAX + k]) M[oVMAX + k] = s;
  if(M[oTARR + k] < 0.0) M[oTARR + k] = tnow;
 }
}
)";
}

// the largest wave speed rate of the cells (StableDt): every invocation a block of 256 cells (M[oPART + block]), then
// one invocation the blocks (R[1])
inline const char * MPGpuRateBody()
{
    return R"(
void main() {
 int b = int(Gid());
 if(b >= nparts) return;
 float rate = 0.0;
 for(int k = b * 256; k < min(n, b * 256 + 256); k++) {
  if(!Act(k) || A[k] <= hdry) continue;
  float cw = sqrt(G * A[k]);
  float u = A[n + k] / A[k], v = A[2 * n + k] / A[k];
  rate = max(rate, (abs(u) + cw) / dx + (abs(v) + cw) / dy);
 }
 M[oPART + b] = rate;
}
)";
}

inline const char * MPGpuRate2Body()
{
    return R"(
void main() {
 if(Gid() != 0u) return;
 float m = 0.0;
 for(int q = 0; q < nparts; q++) m = max(m, M[oPART + q]);
 R[1] = m;
}
)";
}

class MPGpu
{
public:
    std::string device_name;
    long long steps = 0;

    // can the GPU run this solver's setup (the dispersive waves and the wave makers stay on the CPU)
    static bool Supports(const MPSolver & s, std::string & why)
    {
        if(s.p.dispersive) { why = "the dispersive waves run on the CPU"; return false; }
        if(!s.wavemakers.empty()) { why = "the wave makers run on the CPU"; return false; }
        if(!s.hmu.empty()) { why = "sources with a friction of their own run on the CPU"; return false; }
        return true;
    }

    // the state of the solver onto the GPU (the solver must stay alive while the GPU runs: its inflows and parameters)
    bool Init(MPSolver & s, fhcompute::Device & d, std::string & err)
    {
        Release();
        if(!Supports(s,err)) return false;
        sol_ = &s; dev_ = &d;
        nr_ = s.nr; nc_ = s.nc; n_ = (size_t)(nr_) * nc_;
        size_t NX = (size_t)(nr_) * (nc_ + 1), NY = (size_t)(nr_ + 1) * nc_;
        //the bed relative to its lowest active cell (single precision keeps the depths)
        zref_ = 1e300;
        for(size_t i = 0; i < n_; i++) if(s.active[i]) zref_ = std::min(zref_,s.z[i]);
        if(zref_ > 1e299) zref_ = 0.0;
        oZ = 0; oACT = oZ + n_; oERO = oACT + n_; oERD = oERO + n_; oBD = oERD + n_; oHMAX = oBD + n_; oVMAX = oHMAX + n_; oTARR = oVMAX + n_;
        oTH = oTARR + n_; oRX = oTH + n_; oRY = oRX + NX; oINF = oRY + NY;
        ninf_max_ = std::max<size_t>(1,s.inflows.size());
        oPART = oINF + 4 * ninf_max_;
        nparts_ = (n_ + 255) / 256;     // (the blocks of 256 cells of the reductions)
        size_t nM = oPART + nparts_;
        if(n_ > (((size_t)(1) << 31) / 24))  // (written so it cannot overflow a 32-bit size_t, as in WebAssembly)
            { err = "The grid is too large for the GPU"; return false; }
        const fhcompute::Info & info = d.GetInfo();
        device_name = info.device;
        if(info.max_buffer_bytes > 0 && (double)(24 * sizeof(float)) * (double)(n_) > (double)(info.max_buffer_bytes)) { err = "The grid is larger than a GPU buffer"; return false; }
        std::vector<float> st(5 * n_), m(nM,0.0f);
        Pack(s,st);
        for(size_t i = 0; i < n_; i++)
        {
            m[oZ + i] = (float)(s.z[i] - zref_);
            m[oACT + i] = s.active[i]? 1.0f : 0.0f;
            m[oERO + i] = (float)(s.erodible[i]);
            m[oERD + i] = (float)(s.eroded[i]);
            m[oHMAX + i] = (float)(s.h_max[i]);
            m[oVMAX + i] = (float)(s.v_max[i]);
            m[oTARR + i] = (float)(s.t_arrival[i]);
            m[oTH + i] = 1.0f;
        }
        d.Begin();
        bU_ = d.CreateBuffer(st.size() * 4,st.data());
        bU1_ = d.CreateBuffer(st.size() * 4,st.data());
        bU2_ = d.CreateBuffer(st.size() * 4,st.data());
        bM_ = d.CreateBuffer(nM * 4,m.data());
        bREC_ = d.CreateBuffer(24 * n_ * 4,nullptr);
        bFX_ = d.CreateBuffer(7 * NX * 4,nullptr);
        bFY_ = d.CreateBuffer(7 * NY * 4,nullptr);
        float r0[8] = {0,0,0,0,0,0,0,0};
        bR_ = d.CreateBuffer(sizeof(r0),r0);
        if(!bU_ || !bU1_ || !bU2_ || !bM_ || !bREC_ || !bFX_ || !bFY_ || !bR_) { err = "The GPU could not make the buffers of the grid"; d.End(); Release(); return false; }
        for(const fhcompute::KernelSource & src : Sources())
        {
            fhcompute::Kernel k = d.CreateKernel(src,err);
            if(!k) { d.End(); Release(); return false; }
            K_.push_back(k);
        }
        for(fhcompute::Kernel k : K_) SetConstants(k);
        d.End();
        time_ = s.time; steps = 0;
        vol_out0_ = s.volume_out; vol_in0_ = s.volume_in; sol_in0_ = s.solids_in;
        inflow_in_ = 0.0; inflow_solids_ = 0.0;
        return true;
    }

    ~MPGpu() { Release(); }

    // runs to t_end (each step: the stable step, at most to t_end); progress(time) may return false to stop
    bool RunTo(double t_end, const std::function<bool(double)> & progress, std::string & err)
    {
        if(!dev_) { err = "The GPU is not set up"; return false; }
        fhcompute::Device & d = *dev_;
        MPSolver & s = *sol_;
        d.Begin();
        bool ok = true;
        while(time_ < t_end - 1e-9)
        {
            //the stable step
            Bind(bU_,bU1_);
            Run(K_[12],nparts_);
            d.Dispatch(K_[13],1,1);
            d.Barrier();
            float rate = 0.0f;
            d.Read(bR_,4,4,&rate);
            double dt = rate > 0.0f? std::min(s.p.dt_max,s.p.cfl / rate) : s.p.dt_max;
            dt = std::min(dt,t_end - time_);
            if(!std::isfinite(dt) || dt <= 0.0) { err = "The GPU step diverged"; ok = false; break; }
            Step(dt);
            time_ += dt;
            steps++;
            std::string e;
            if(d.TakeError(e)) { err = e; ok = false; break; }
            if(progress && steps % 20 == 0 && !progress(time_)) break;
        }
        d.End();
        return ok;
    }

    // the state of the GPU back into the solver
    void Download(MPSolver & s)
    {
        if(!dev_) return;
        fhcompute::Device & d = *dev_;
        d.Begin();
        std::vector<float> st(5 * n_), m(oTH);
        d.Read(bU_,0,st.size() * 4,st.data());
        d.Read(bM_,0,m.size() * 4,m.data());
        float r[8];
        d.Read(bR_,0,sizeof(r),r);
        d.End();
        for(size_t i = 0; i < n_; i++)
        {
            s.h[i] = st[i]; s.hu[i] = st[n_ + i]; s.hv[i] = st[2 * n_ + i]; s.hs[i] = st[3 * n_ + i]; s.hr[i] = st[4 * n_ + i];
            s.z[i] = (double)(m[oZ + i]) + zref_;
            s.erodible[i] = m[oERO + i]; s.eroded[i] = m[oERD + i];
            s.h_max[i] = m[oHMAX + i]; s.v_max[i] = m[oVMAX + i]; s.t_arrival[i] = m[oTARR + i];
        }
        auto two = [&](int k) { return (double)(r[k]) - (double)(r[k + 1]); };
        s.volume_out = vol_out0_ + two(2);
        s.volume_in = vol_in0_ + two(4) + inflow_in_;
        s.solids_in = sol_in0_ + two(6) + inflow_solids_;
        s.time = time_;
        s.steps += steps;
        steps = 0;
        s.Touch();
    }

    double Time() const { return time_; }

    // the kernels (for checks: every one compiles for every API)
    static std::vector<fhcompute::KernelSource> Sources()
    {
        const char * bodies[] = {MPGpuRecBody(),MPGpuRestBody(),MPGpuFluxBody(),MPGpuThetaBody(),MPGpuScaleBody(),MPGpuOutBody(),MPGpuUpdateBody(),
                                 MPGpuAvgBody(),MPGpuInflowBody(),MPGpuSourcesBody(),MPGpuBedBody(),MPGpuRecordBody(),MPGpuRateBody(),MPGpuRate2Body(),MPGpuBed2Body()};
        const char * names[] = {"mp faces","mp rest","mp flux","mp theta","mp scale","mp outflow","mp update","mp average","mp inflow","mp sources","mp bed","mp record","mp rate","mp rate 2","mp bed 2"};
        std::vector<fhcompute::KernelSource> v;
        for(int q = 0; q < 15; q++)
        {
            fhcompute::KernelSource src;
            src.label = names[q];
            src.glsl = std::string(MPGpuPrelude()) + bodies[q];
            src.buffers = 7;
            src.params = Params();
            v.push_back(src);
        }
        return v;
    }

private:
    MPSolver * sol_ = nullptr;
    fhcompute::Device * dev_ = nullptr;
    int nr_ = 0, nc_ = 0;
    size_t n_ = 0, ninf_max_ = 1;
    double zref_ = 0, time_ = 0, vol_out0_ = 0, vol_in0_ = 0, sol_in0_ = 0, inflow_in_ = 0, inflow_solids_ = 0;
    size_t oZ = 0, oACT = 0, oERO = 0, oERD = 0, oBD = 0, oHMAX = 0, oVMAX = 0, oTARR = 0, oTH = 0, oRX = 0, oRY = 0, oINF = 0, oPART = 0, nparts_ = 1;
    fhcompute::Buffer bU_ = 0, bU1_ = 0, bU2_ = 0, bM_ = 0, bREC_ = 0, bFX_ = 0, bFY_ = 0, bR_ = 0;
    std::vector<fhcompute::Kernel> K_;

    void Release()
    {
        if(!dev_) return;
        dev_->Begin();
        for(fhcompute::Kernel k : K_) dev_->DestroyKernel(k);
        for(fhcompute::Buffer b : {bU_,bU1_,bU2_,bM_,bREC_,bFX_,bFY_,bR_}) if(b) dev_->DestroyBuffer(b);
        dev_->End();
        K_.clear();
        bU_ = bU1_ = bU2_ = bM_ = bREC_ = bFX_ = bFY_ = bR_ = 0;
        dev_ = nullptr;
    }
    void Pack(const MPSolver & s, std::vector<float> & st) const
    {
        for(size_t i = 0; i < n_; i++)
        {
            st[i] = (float)(s.h[i]); st[n_ + i] = (float)(s.hu[i]); st[2 * n_ + i] = (float)(s.hv[i]);
            st[3 * n_ + i] = (float)(s.hs[i]); st[4 * n_ + i] = (float)(s.hr[i]);
        }
    }
    static std::vector<fhcompute::Param> Params()
    {
        using T = fhcompute::Param::Type;
        std::vector<fhcompute::Param> p;
        for(const char * x : {"nr","nc","n"}) p.push_back({x,T::Int});
        for(const char * x : {"dx","dy","dt","wout","tnow","hdry","amax","rho_s","rho_f","mu_s","mu_2","I0","grain","cohesion"}) p.push_back({x,T::Float});
        p.push_back({"use_muI",T::Int});
        for(const char * x : {"manning","xi","Dpore","dil","acrit","ent","ent_min","bed_alpha","bed_r"}) p.push_back({x,T::Float});
        for(const char * x : {"second","open_b","ninf","oZ","oACT","oERO","oERD","oBD","oHMAX","oVMAX","oTARR","oTH","oRX","oRY","oINF","oPART","nparts"}) p.push_back({x,T::Int});
        return p;
    }
    void SetConstants(fhcompute::Kernel k)
    {
        fhcompute::Device & d = *dev_;
        const MPParams & p = sol_->p;
        d.SetInt(k,"nr",nr_); d.SetInt(k,"nc",nc_); d.SetInt(k,"n",(int)(n_));
        d.SetFloat(k,"dx",(float)(sol_->dx)); d.SetFloat(k,"dy",(float)(sol_->dy));
        d.SetFloat(k,"hdry",(float)(p.h_dry)); d.SetFloat(k,"amax",(float)(p.alpha_max)); d.SetFloat(k,"rho_s",(float)(p.rho_s)); d.SetFloat(k,"rho_f",(float)(p.rho_f));
        d.SetFloat(k,"mu_s",(float)(p.mu_s)); d.SetFloat(k,"mu_2",(float)(p.mu_2)); d.SetFloat(k,"I0",(float)(p.I0)); d.SetFloat(k,"grain",(float)(p.grain_size));
        d.SetFloat(k,"cohesion",(float)(p.cohesion)); d.SetInt(k,"use_muI",p.use_mu_I? 1 : 0);
        d.SetFloat(k,"manning",(float)(p.manning)); d.SetFloat(k,"xi",(float)(p.voellmy_xi)); d.SetFloat(k,"Dpore",(float)(p.pore_diffusivity));
        d.SetFloat(k,"dil",(float)(p.dilatancy)); d.SetFloat(k,"acrit",(float)(p.alpha_crit));
        d.SetFloat(k,"ent",(float)(p.entrainment)); d.SetFloat(k,"ent_min",(float)(p.entrain_min_speed)); d.SetFloat(k,"bed_alpha",(float)(p.bed_alpha)); d.SetFloat(k,"bed_r",(float)(p.bed_r));
        d.SetInt(k,"second",p.second_order? 1 : 0); d.SetInt(k,"open_b",p.open_boundaries? 1 : 0); d.SetInt(k,"ninf",0);
        d.SetInt(k,"oZ",(int)(oZ)); d.SetInt(k,"oACT",(int)(oACT)); d.SetInt(k,"oERO",(int)(oERO)); d.SetInt(k,"oERD",(int)(oERD)); d.SetInt(k,"oBD",(int)(oBD));
        d.SetInt(k,"oHMAX",(int)(oHMAX)); d.SetInt(k,"oVMAX",(int)(oVMAX)); d.SetInt(k,"oTARR",(int)(oTARR)); d.SetInt(k,"oTH",(int)(oTH));
        d.SetInt(k,"oRX",(int)(oRX)); d.SetInt(k,"oRY",(int)(oRY)); d.SetInt(k,"oINF",(int)(oINF));
        d.SetInt(k,"oPART",(int)(oPART)); d.SetInt(k,"nparts",(int)(nparts_));
    }
    void Bind(fhcompute::Buffer a, fhcompute::Buffer o)
    {
        fhcompute::Device & d = *dev_;
        d.Bind(0,a); d.Bind(1,o); d.Bind(2,bM_); d.Bind(3,bREC_); d.Bind(4,bFX_); d.Bind(5,bFY_); d.Bind(6,bR_);
    }
    void Run(fhcompute::Kernel k, size_t count)
    {
        size_t g = (count + 255) / 256;
        uint32_t gx = (uint32_t)(std::min<size_t>(g,65535)), gy = (uint32_t)((g + gx - 1) / gx);
        dev_->Dispatch(k,gx,gy);
        dev_->Barrier();
    }
    // one stage: O = A + dt L(A)
    void Stage(fhcompute::Buffer a, fhcompute::Buffer o, double dt, double wout)
    {
        fhcompute::Device & d = *dev_;
        size_t NF = (size_t)(nr_) * (nc_ + 1) + (size_t)(nr_ + 1) * nc_;
        Bind(a,o);
        for(int q : {3,5,6}) { d.SetFloat(K_[(size_t)(q)],"dt",(float)(dt)); }
        d.SetFloat(K_[5],"wout",(float)(wout));
        Run(K_[0],n_);
        Run(K_[2],NF);
        Run(K_[3],n_);
        Run(K_[4],NF);
        if(sol_->p.open_boundaries) { d.Dispatch(K_[5],1,1); d.Barrier(); }
        Run(K_[6],n_);
    }
    void Step(double dt)
    {
        fhcompute::Device & d = *dev_;
        MPSolver & s = *sol_;
        size_t NF = (size_t)(nr_) * (nc_ + 1) + (size_t)(nr_ + 1) * nc_;
        //the faces held by friction, from the state at the start
        Bind(bU_,bU1_);
        Run(K_[1],NF);
        if(!s.p.second_order)
        {
            Stage(bU_,bU1_,dt,1.0);
            std::swap(bU_,bU1_);
        }else
        {
            Stage(bU_,bU1_,dt,0.5);
            Stage(bU1_,bU2_,dt,0.5);
            Bind(bU_,bU2_);
            Run(K_[7],n_);
        }
        //inflows (the rates of the series now, as on the CPU at the start of the sources)
        if(!s.inflows.empty())
        {
            std::vector<float> inf(4 * ninf_max_,0.0f);
            int k = 0;
            for(const MPInflow & in : s.inflows)
            {
                if(in.r < 0 || in.c < 0 || in.r >= nr_ || in.c >= nc_) continue;
                double dv = in.QAt(time_) * dt;
                if(dv <= 0.0) continue;
                double dh = dv / (s.dx * s.dy);
                inf[4 * k] = (float)(s.Id(in.r,in.c)); inf[4 * k + 1] = (float)(dh);
                inf[4 * k + 2] = (float)(std::clamp(in.alpha,0.0,s.p.alpha_max)); inf[4 * k + 3] = (float)(s.Hydrostatic(in.alpha));
                inflow_in_ += dv; inflow_solids_ += dv * in.alpha;
                k++;
            }
            if(k > 0)
            {
                d.Write(bM_,oINF * 4,(size_t)(4 * k) * 4,inf.data());
                d.SetInt(K_[8],"ninf",k);
                Bind(bU_,bU1_);
                Run(K_[8],(size_t)(k));
            }
        }
        Bind(bU_,bU1_);
        d.SetFloat(K_[9],"dt",(float)(dt));
        Run(K_[9],n_);
        if(s.p.entrainment > 0.0) { Run(K_[10],nparts_); d.Dispatch(K_[14],1,1); d.Barrier(); }
        d.SetFloat(K_[11],"tnow",(float)(time_ + dt));
        Run(K_[11],n_);
    }
};

}

#endif // MPSOLVER_GPU_H
