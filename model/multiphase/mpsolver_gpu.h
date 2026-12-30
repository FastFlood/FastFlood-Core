#ifndef MPSOLVER_GPU_H
#define MPSOLVER_GPU_H

/**
 * The multiphase solver (mpsolver.h) on the GPU: the same step as MPSolver::Step, kernel for kernel, in compute shaders
 * through fhcompute (OpenGL 4.3 or WebGPU), in single precision. The state stays on the GPU during a run; Download
 * copies it back (for frames and the results). Water and solids are as on the CPU, with their two velocities. A run with the
 * dispersive waves or the wave makers of the coastal model stays on the CPU, and so does one with a map of Manning's n
 * (Supports says so).
 *
 * The state is NF fields of n cells: h, hu, hv, hs, hr, and for the solids hdu, hdv and hmu. A face has FS values: the
 * five fluxes, the pressures pa and pb, and for the solids the flux of hmu and the five values of FaceSlip.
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
uniform float manning; uniform float xi; uniform float dil; uniform float Dpore; uniform float acrit; uniform float broken; uniform float enhanced;
uniform float ent; uniform float eros; uniform float eros_depth; uniform float ent_min; uniform float bed_alpha; uniform float bed_r;
uniform int second; uniform int open_b; uniform int ninf;
uniform int oZ; uniform int oACT; uniform int oERO; uniform int oERD; uniform int oBD; uniform int oHMAX; uniform int oVMAX; uniform int oTARR; uniform int oAPK;
uniform int oTH; uniform int oRX; uniform int oRY; uniform int oINF; uniform int oPART; uniform int nparts;
uniform int NF; uniform int FS; uniform int two; uniform int fric; uniform int earthp; uniform int rough; uniform int vmass; uniform int oC2; uniform int oSH; uniform int oDR;
uniform float acont; uniform float dragf; uniform float mu_lo; uniform float mu_hi; uniform int open_sea; uniform float still;
const float G = 9.81;
uint Gid() { return gl_GlobalInvocationID.x + gl_GlobalInvocationID.y * gl_NumWorkGroups.x * gl_WorkGroupSize.x; }
int Id(int r, int c) { return r * nc + c; }
bool Act(int i) { return M[oACT + i] > 0.5; }
float Z(int i) { return M[oZ + i]; }
float Dens(float a) { return a <= 0.0 ? 1.0 : 1.0 + (rho_s / rho_f - 1.0) * a; }
float DensOf(float hs, float h) { return hs > 0.0 && h > 0.0 ? Dens(clamp(hs / h, 0.0, 1.0)) : 1.0; }
// the mixture at a solid fraction (MPMixtureTable): the hydrostatic pressure, the contact, the viscosity, the yield stress, the
// leak of the pore pressure and the fall
float Mix(int q, float a) {
 float x = clamp(a, 0.0, 1.0) * 256.0;
 int k = min(255, int(x)), o = oDR + q * 257 + k;
 return M[o] + (x - float(k)) * (M[o + 1] - M[o]);
}
float MuAt(int i) { return fric == 0 || A[3 * n + i] <= 1e-12 ? mu_s : clamp(A[7 * n + i] / A[3 * n + i], mu_lo, mu_hi); }
float PressureRatio(float a, float r, float mu, float contact) { return a <= 0.0 ? 1.0 : broken * (earthp != 0 ? 1.0 - (1.0 - r) * contact * mu / sqrt(1.0 + mu * mu) : 1.0); }
float ContactAt(float a, float shear) { float c = Mix(1, a), f = Mix(5, a); return c + (1.0 - c) * f / (f + 0.4 * shear + 1e-4); }
float SlopeFactor(float a, float cosn) { return 1.0 - min(1.0, a / acont) * (1.0 - cosn); }
bool Nb(int r, int c, int dr, int dc, out int rn, out int cn) { rn = r + dr; cn = c + dc; return rn >= 0 && cn >= 0 && rn < nr && cn < nc && Act(Id(rn, cn)); }
float Minmod(float a, float b) { if(a * b <= 0.0) return 0.0; return abs(a) < abs(b) ? a : b; }
float MCl(float a, float b) { if(a * b <= 0.0) return 0.0; float c = 0.5 * (a + b); float m = min(abs(c), 2.0 * min(abs(a), abs(b))); return a > 0.0 ? m : -m; }
int FXI(int fr, int fc) { return (fr * (nc + 1) + fc) * FS; }
int FYI(int fr, int fc) { return (fr * nc + fc) * FS; }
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
 if(Z(ip) > ec && blo < zc) de = min(de, 2.0 * (zc - blo));
 if(Z(im) > ec && bhi < zc) de = max(de, 2.0 * (bhi - zc));
 float hl = ec - 0.5 * de - blo, hh = ec + 0.5 * de - bhi;
 if(hl < 0.0 && hh < 0.0) { hl = hc; hh = hc; P.lo.z = zc; P.hi.z = zc; }
 else if(hl < 0.0) { hl = 0.0; hh = 2.0 * hc; P.lo.z = min(blo, ec + max(0.0, zc - bhi)); }
 else if(hh < 0.0) { hh = 0.0; hl = 2.0 * hc; P.hi.z = min(bhi, ec + max(0.0, zc - blo)); }
 if(hl > 2.0 * hc) { if(blo < zc) P.lo.z += max(0.0, hl - 2.0 * hc - 0.5 * max(0.0, ec - Z(im) - A[im])); hl = 2.0 * hc; }
 if(hh > 2.0 * hc) { if(bhi < zc) P.hi.z += max(0.0, hh - 2.0 * hc - 0.5 * max(0.0, ec - Z(ip) - A[ip])); hh = 2.0 * hc; }
 P.lo.h = hl; P.hi.h = hh;
 P.lo.u = uc - 0.5 * du; P.hi.u = uc + 0.5 * du;
 P.lo.v = vc - 0.5 * dv; P.hi.v = vc + 0.5 * dv;
 P.lo.a = clamp(ac - 0.5 * da, 0.0, 1.0); P.hi.a = clamp(ac + 0.5 * da, 0.0, 1.0);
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
 float alpha = clamp(A[3 * n + up] / hu_, 0.0, 1.0);
 float rr = clamp(A[4 * n + up] / hu_, 0.0, 1.0);
 if(alpha <= 0.0) return false;
 float drive = G * abs(ea - eb) / dist;
 float resist = MuAt(up) * (1.0 - rr) * ContactAt(alpha, 0.0) * G + (cohesion + Mix(3, alpha)) / (Dens(alpha) * rho_f * hu_);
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

// the slope of the bed below a cell and of a depth on it (SlopeAt), with HN(k) the depth of a cell
inline const char * MPGpuSlope()
{
    return R"(
struct Slope { float zx; float zy; float hx; float hy; };
int SideOf(int r, int c, int dr, int dc, int i) {
 int a, b;
 if(!Nb(r, c, dr, dc, a, b)) return i;
 int k = Id(a, b);
 return HN(k) <= hdry && Z(k) >= Z(i) + HN(i) ? i : k;
}
Slope SlopeAt(int r, int c) {
 int i = Id(r, c);
 int e = SideOf(r, c, 0, 1, i), w = SideOf(r, c, 0, -1, i), t = SideOf(r, c, 1, 0, i), b = SideOf(r, c, -1, 0, i);
 float wx = dx * float(max(1, (e != i ? 1 : 0) + (w != i ? 1 : 0))), wy = dy * float(max(1, (t != i ? 1 : 0) + (b != i ? 1 : 0)));
 return Slope((Z(e) - Z(w)) / wx, (Z(t) - Z(b)) / wy, (HN(e) - HN(w)) / wx, (HN(t) - HN(b)) / wy);
}
)";
}

// cos^2 of the slope of the bed (Slopes), and the depths before the sources to O
inline const char * MPGpuSlopesBody()
{
    return R"(
void main() {
 int i = int(Gid());
 if(i >= n) return;
 float c2 = 1.0;
 if(Act(i)) { Slope g = SlopeAt(i / nc, i % nc); c2 = 1.0 / (1.0 + g.zx * g.zx + g.zy * g.zy); }
 M[oC2 + i] = c2;
}
)";
}

inline const char * MPGpuDepthBody()
{
    return R"(
void main() {
 int i = int(Gid());
 if(i < n) O[i] = A[i];
}
)";
}

// the fluxes of the faces (FaceFluxOf with HLLC): FX/FY[face * FS + (f0..f4, pa, pb, m, dn, dt, solids, wn, wt)]
inline const char * MPGpuFluxBody()
{
    return R"(
struct Flux5 { float f0; float f1; float f2; float f3; float f4; float dn; float dt; };
struct Side { float h; float un; float ut; float a; float r; float rho; float b; float dn; float dt; };
float Hll(float fl, float fr, float jump, float sL, float sR) { return sL >= 0.0 ? fl : (sR <= 0.0 ? fr : (sR * fl - sL * fr + sL * sR * jump) / (sR - sL)); }
Flux5 HLLC(Side L, Side Q) {
 Flux5 F = Flux5(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
 float hL = L.h, hR = Q.h, uL = L.un, uR = Q.un;
 if(hL <= hdry && hR <= hdry) return F;
 float cL = sqrt(G * L.b * max(hL, 0.0)), cR = sqrt(G * Q.b * max(hR, 0.0));
 float sL, sR;
 if(hL <= hdry) { sL = uR - 2.0 * cR; sR = uR + cR; }
 else if(hR <= hdry) { sL = uL - cL; sR = uL + 2.0 * cL; }
 else {
  float sq = sqrt(hL) + sqrt(hR);
  float ur = (sqrt(hL) * uL + sqrt(hR) * uR) / sq;
  float cr = sqrt(G * 0.5 * (L.b * hL + Q.b * hR));
  sL = min(uL - cL, ur - cr); sR = max(uR + cR, ur + cr);
 }
 float dL = hL <= hdry ? Q.rho : L.rho, dR = hR <= hdry ? L.rho : Q.rho;
 float qL = hL * uL, qR = hR * uR, mL = dL * qL, mR = dR * qR;
 float fL = mL * uL + 0.5 * G * L.b * dL * hL * hL, fR = mR * uR + 0.5 * G * Q.b * dR * hR * hR;
 float fh = Hll(qL, qR, hR - hL, sL, sR);
 float fm = Hll(fL, fR, mR - mL, sL, sR);
 float den = hR * (uR - sR) - hL * (uL - sL);
 float sm = abs(den) > 1e-12 ? (sL * hR * (uR - sR) - sR * hL * (uL - sL)) / den : 0.5 * (uL + uR);
 Side up = Q;
 float mass = fh * dR;
 if(sm >= 0.0) { up = L; mass = fh * dL; }
 if(dL != dR) fm += sm * (mass - Hll(mL, mR, dR * hR - dL * hL, sL, sR));
 F.f0 = fh; F.f1 = fm; F.f2 = mass * up.ut; F.f3 = fh * up.a; F.f4 = fh * up.r; F.dn = fh * up.dn; F.dt = fh * up.dt;
 return F;
}
float SlipFlux(Side L, Side Q, float toL, float toR, float rate) {
 float w = 0.5 * (L.dn + Q.dn);
 Side a = Q, b = L;
 float hto = toL;
 if(w > 0.0) { a = L; b = Q; hto = toR; }
 if(w == 0.0 || a.a <= 0.0 || L.h <= hdry || Q.h <= hdry) return 0.0;
 float room = 0.25 * max(0.0, amax - b.a) * hto / (1.0 + amax * (rho_s / rho_f - 1.0)) / rate;
 return clamp(min(a.h, b.h) * a.a * (1.0 - a.a) / a.rho * w, -room, room);
}
Face Load(int k) { return Face(REC[k], REC[k + 1], REC[k + 2], REC[k + 3], REC[k + 4], REC[k + 5]); }
float Nrm(Face f, int dir) { return dir == 0 ? f.u : f.v; }
float Trn(Face f, int dir) { return dir == 0 ? f.v : f.u; }
Face WithNrm(Face f, int dir, float un) { if(dir == 0) f.u = un; else f.v = un; return f; }
void Put(int dir, int o, float v) { if(dir == 0) FX[o] = v; else FY[o] = v; }
void Write(int dir, int o, Flux5 F, float pa, float pb, float slip, float wn, float wt) {
 Put(dir, o, F.f0); Put(dir, o + 1, F.f1); Put(dir, o + 2, F.f2); Put(dir, o + 3, F.f3); Put(dir, o + 4, F.f4); Put(dir, o + 5, pa); Put(dir, o + 6, pb);
 if(FS > 7) { Put(dir, o + 7, 0.0); Put(dir, o + 8, F.dn); Put(dir, o + 9, F.dt); Put(dir, o + 10, slip); Put(dir, o + 11, wn); Put(dir, o + 12, wt); }
}
struct Solids { float rho; float K; float push; };
Solids SolidsOf(Face f, int i) {
 if(f.a <= 0.0) return Solids(1.0, 1.0, 1.0);
 return Solids(Dens(f.a), PressureRatio(f.a, f.r, MuAt(i), Mix(1, f.a)), SlopeFactor(clamp(A[3 * n + i] / A[i], 0.0, 1.0), M[oC2 + i] * M[oC2 + i]));
}
Side SideOf(Face f, float h, Solids q, float push, int dir, int i) {
 Side x = Side(h, Nrm(f, dir), Trn(f, dir), f.a, f.r, q.rho, push * q.K, 0.0, 0.0);
 if(two != 0 && A[i] > hdry) {
  float du = A[5 * n + i] / A[i], dv = A[6 * n + i] / A[i];
  x.dn = dir == 0 ? du : dv; x.dt = dir == 0 ? dv : du;
 }
 return x;
}
void Flux(int dir, int fr, int fc, int o) {
 Flux5 Z0 = Flux5(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
 int ra = dir == 0 ? fr : fr - 1, ca = dir == 0 ? fc - 1 : fc;
 int rb = fr, cb = fc;
 bool ina = ra >= 0 && ca >= 0 && ra < nr && ca < nc && Act(Id(ra, ca));
 bool inb = rb >= 0 && cb >= 0 && rb < nr && cb < nc && Act(Id(rb, cb));
 bool dryA = !ina || A[Id(max(ra, 0), max(ca, 0))] <= hdry;
 bool dryB = !inb || A[Id(min(rb, nr - 1), min(cb, nc - 1))] <= hdry;
 if((!ina && !inb) || (dryA && dryB)) { Write(dir, o, Z0, 0.0, 0.0, 0.0, 0.0, 0.0); return; }
 Face fa = Face(0.0, 0.0, 0.0, 0.0, 0.0, 0.0), fb = fa;
 if(ina) fa = Load(RECI(Id(ra, ca), dir == 0 ? 1 : 3));
 if(inb) fb = Load(RECI(Id(rb, cb), dir == 0 ? 0 : 2));
 bool open_edge = false;
 if(!ina || !inb) {
  bool edge = dir == 0 ? (fc == 0 || fc == nc) : (fr == 0 || fr == nr);
  open_edge = open_b != 0 && edge;
  float zin = ina ? fa.z : fb.z, hin = ina ? fa.h : fb.h;
  bool low_sea = open_sea != 0 && zin < still && zin + hin < still;                // it flows in from a higher sea
  if(!ina) {
   fa = fb;
   if(!open_edge) fa = WithNrm(fa, dir, -Nrm(fa, dir));
   else { float un = low_sea ? max(0.0, Nrm(fa, dir)) : min(0.0, Nrm(fa, dir)); fa = WithNrm(fa, dir, un); fb = WithNrm(fb, dir, un); }
  }
  if(!inb) {
   fb = fa;
   if(!open_edge) fb = WithNrm(fb, dir, -Nrm(fb, dir));
   else { float un = low_sea ? min(0.0, Nrm(fb, dir)) : max(0.0, Nrm(fb, dir)); fb = WithNrm(fb, dir, un); fa = WithNrm(fa, dir, un); }
  }
 }
 bool rest = ina && inb && (dir == 0 ? M[oRX + fr * (nc + 1) + fc] > 0.5 : M[oRY + fr * nc + fc] > 0.5);
 int ia = ina ? Id(ra, ca) : Id(rb, cb), ib = inb ? Id(rb, cb) : ia;
 Solids qa = SolidsOf(fa, ia), qb = SolidsOf(fb, ib);
 if(rest) { Write(dir, o, Z0, 0.5 * G * qa.push * qa.K * qa.rho * fa.h * fa.h, 0.5 * G * qb.push * qb.K * qb.rho * fb.h * fb.h, 0.0, 0.0, 0.0); return; }
 float zf = max(fa.z, fb.z);
 float hA = max(0.0, fa.h + fa.z - zf), hB = max(0.0, fb.h + fb.z - zf);
 float push = fa.h <= hdry ? qb.push : (fb.h <= hdry ? qa.push : 0.5 * (qa.push + qb.push));
 Side a = SideOf(fa, hA, qa, push, dir, ia), b = SideOf(fb, hB, qb, push, dir, ib);
 if(!(ina && inb) && !open_edge) { if(ina) b.dn = -b.dn; else a.dn = -a.dn; }       // a wall
 Flux5 F = HLLC(a, b);
 float slip = two != 0 ? SlipFlux(a, b, fa.h, fb.h, dt / (dir == 0 ? dx : dy)) : 0.0;
 Write(dir, o, F, 0.5 * G * qa.K * qa.rho * (qa.push * fa.h * fa.h - push * hA * hA), 0.5 * G * qb.K * qb.rho * (qb.push * fb.h * fb.h - push * hB * hB),
       slip, 0.5 * (a.dn + b.dn), 0.5 * (a.dt + b.dt));
}
void main() {
 int id = int(Gid());
 int NX = nr * (nc + 1), NY = (nr + 1) * nc;
 if(id < NX) { int fr = id / (nc + 1), fc = id % (nc + 1); Flux(0, fr, fc, id * FS); }
 else if(id < NX + NY) { int q = id - NX; int fr = q / nc, fc = q % nc; Flux(1, fr, fc, q * FS); }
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
 int o = q * FS;
 float f0 = dir == 0 ? FX[o] : FY[o];
 int ra = dir == 0 ? fr : fr - 1, ca = dir == 0 ? fc - 1 : fc;
 int rd = f0 >= 0.0 ? ra : fr, cd = f0 >= 0.0 ? ca : fc;
 if(rd < 0 || cd < 0 || rd >= nr || cd >= nc) return;
 float t = M[oTH + Id(rd, cd)];
 if(t < 1.0) {
  if(dir == 0) for(int k = 0; k < 5; k++) FX[o + k] *= t;
  else for(int k = 0; k < 5; k++) FY[o + k] *= t;
  if(two != 0) { if(dir == 0) { FX[o + 8] *= t; FX[o + 9] *= t; } else { FY[o + 8] *= t; FY[o + 9] *= t; } }
 }
}
)";
}

// water and solids apart (SplitPhases): the share of every cell, then the fluxes with the shares of both sides
inline const char * MPGpuParts()
{
    return R"(
struct Parts { float all; float base; float solids; float water; float slip; };
float Fl(int dir, int o) { return dir == 0 ? FX[o] : FY[o]; }
Parts PartsOf(int dir, int fr, int fc) {
 int o = dir == 0 ? FXI(fr, fc) : FYI(fr, fc);
 float f0 = Fl(dir, o), f3 = Fl(dir, o + 3);
 bool fa = f0 >= 0.0;
 int rd = fa && dir == 1 ? fr - 1 : fr, cd = fa && dir == 0 ? fc - 1 : fc;
 float base = f3;
 if(rd >= 0 && cd >= 0 && rd < nr && cd < nc) { int k = Id(rd, cd); base = A[k] > 0.0 ? f0 * min(1.0, A[3 * n + k] / A[k]) : 0.0; }
 float more = f3 - base, slip = two != 0 ? Fl(dir, o + 10) : 0.0;
 return Parts(f0, base, more + slip, -more - rho_s / rho_f * slip, slip);
}
)";
}

inline const char * MPGpuShareBody()
{
    return R"(
vec4 Leaves(vec4 v, Parts P, float rate) {
 return v + vec4(-max(0.0, rate * P.base), -max(0.0, rate * (P.all - P.base)), max(0.0, rate * P.solids), max(0.0, rate * P.water));
}
void main() {
 int k = int(Gid());
 if(k >= n) return;
 float q = 1.0;
 if(Act(k) && A[k] > 0.0) {
  int r = k / nc, c = k % nc;
  vec4 v = vec4(A[3 * n + k], A[k] - A[3 * n + k], 0.0, 0.0);          // the solids, the water, and what more would leave of each
  v = Leaves(v, PartsOf(0, r, c), -dt / dx); v = Leaves(v, PartsOf(0, r, c + 1), dt / dx);
  v = Leaves(v, PartsOf(1, r, c), -dt / dy); v = Leaves(v, PartsOf(1, r + 1, c), dt / dy);
  float hs = max(0.0, v.x), hf = max(0.0, v.y);
  if(v.z > hs) q = hs / v.z;
  if(v.w > hf) q = min(q, hf / v.w);
 }
 M[oSH + k] = q;
}
)";
}

inline const char * MPGpuSplitBody()
{
    return R"(
float ShareOf(int r, int c) { return r < 0 || c < 0 || r >= nr || c >= nc ? 1.0 : M[oSH + Id(clamp(r, 0, nr - 1), clamp(c, 0, nc - 1))]; }
void Add(int dir, int o, float v) { if(dir == 0) FX[o] += v; else FY[o] += v; }
void main() {
 int id = int(Gid());
 int NX = nr * (nc + 1), NY = (nr + 1) * nc;
 if(id >= NX + NY) return;
 int dir = id < NX ? 0 : 1;
 int q = dir == 0 ? id : id - NX;
 int fr = dir == 0 ? q / (nc + 1) : q / nc, fc = dir == 0 ? q % (nc + 1) : q % nc;
 int o = q * FS;
 Parts P = PartsOf(dir, fr, fc);
 if(P.solids == 0.0 && P.water == 0.0) return;
 float s = rho_s / rho_f;
 float w = min(ShareOf(dir == 0 ? fr : fr - 1, dir == 0 ? fc - 1 : fc), ShareOf(fr, fc));
 float f3 = P.base + w * P.solids;
 if(dir == 0) FX[o + 3] = f3; else FY[o + 3] = f3;
 if(P.slip == 0.0) return;
 float volume = w * P.slip * (1.0 - s);
 float more = P.all != 0.0 ? volume / P.all : 0.0;
 Add(dir, o, volume); Add(dir, o + 4, Fl(dir, o + 4) * more);
 Add(dir, o + 1, w * P.slip * s * Fl(dir, o + 11)); Add(dir, o + 2, w * P.slip * s * Fl(dir, o + 12));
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
// the fastest that the flow of a cell can reach in a step (HoldSpeed)
float Reach(int i) { return A[i] > hdry ? sqrt(A[n + i] * A[n + i] + A[2 * n + i] * A[2 * n + i]) / A[i] + 2.0 * sqrt(G * A[i]) : 0.0; }
// the friction that the solids of a face bring, from the cell they come from (a, b: the cells on its lower and higher side, -1: outside)
float Bring(float solids, int a, int b, int own) { int k = solids > 0.0 ? a : b; return solids * MuAt(k < 0 ? own : k); }
void main() {
 int k = int(Gid());
 if(k >= n) return;
 if(!Act(k)) { for(int q = 0; q < NF; q++) O[q * n + k] = A[q * n + k]; return; }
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
  float pull = A[3 * n + k] > 0.0 ? SlopeFactor(A[3 * n + k] / H, M[oC2 + k]) : 1.0;
  dHU += -0.5 * G * pull * (Dens(REC[lx + 3]) * REC[lx] + Dens(REC[hx + 3]) * REC[hx]) * (REC[hx + 5] - REC[lx + 5]) * kx;
  dHV += -0.5 * G * pull * (Dens(REC[ly + 3]) * REC[ly] + Dens(REC[hy + 3]) * REC[hy]) * (REC[hy + 5] - REC[ly + 5]) * ky;
 }
 float hn = max(0.0, H + dH);
 bool dry = hn <= hdry;                                   // a cell that runs dry keeps its remainder of mass, without momentum
 float hs = clamp(A[3 * n + k] + dHS, 0.0, hn);
 float d0 = DensOf(A[3 * n + k], H), d1 = DensOf(hs, hn);
 O[k] = hn;
 O[n + k] = dry ? 0.0 : (d0 * A[n + k] + dHU) / d1;
 O[2 * n + k] = dry ? 0.0 : (d0 * A[2 * n + k] + dHV) / d1;
 float speed = dry ? 0.0 : sqrt(O[n + k] * O[n + k] + O[2 * n + k] * O[2 * n + k]) / hn, fastest = Reach(k), steepest = 0.0;
 if(speed > fastest) {
  for(int side = 0; side < 4; side++) {
   int rs = side < 2 ? 0 : 2 * side - 5, cs = side < 2 ? 2 * side - 1 : 0, rn, cn;
   if(!Nb(r, c, rs, cs, rn, cn)) continue;
   int i = Id(rn, cn);
   fastest = max(fastest, Reach(i));
   steepest = max(steepest, abs(M[oZ + i] - M[oZ + k]) / (rs == 0 ? dx : dy));
  }
  float most = fastest + dt * G * steepest;
  if(speed > most) { O[n + k] *= most / speed; O[2 * n + k] *= most / speed; }
 }
 O[3 * n + k] = hs;
 O[4 * n + k] = clamp(A[4 * n + k] + dHR, 0.0, hn);
 if(NF > 5) {
  O[5 * n + k] = dry || two == 0 ? 0.0 : A[5 * n + k] - kx * (FX[E + 8] - FX[W + 8]) - ky * (FY[N + 9] - FY[S + 9]);
  O[6 * n + k] = dry || two == 0 ? 0.0 : A[6 * n + k] - kx * (FX[E + 9] - FX[W + 9]) - ky * (FY[N + 8] - FY[S + 8]);
  if(fric != 0) {
   float e = Bring(FX[E + 3], k, c + 1 < nc ? k + 1 : -1, k), w = Bring(FX[W + 3], c > 0 ? k - 1 : -1, k, k);
   float t = Bring(FY[N + 3], k, r + 1 < nr ? k + nc : -1, k), b = Bring(FY[S + 3], r > 0 ? k - nc : -1, k, k);
   O[7 * n + k] = clamp(A[7 * n + k] - kx * (e - w) - ky * (t - b), mu_lo * hs, mu_hi * hs);
  } else O[7 * n + k] = 0.0;
 }
}
)";
}

// Heun: A = (A + O) / 2, for the momentum by mass
inline const char * MPGpuAvgBody()
{
    return R"(
void main() {
 int k = int(Gid());
 if(k >= n || !Act(k)) return;
 float d0 = DensOf(A[3 * n + k], A[k]), d2 = DensOf(O[3 * n + k], O[k]);
 for(int q = 0; q < NF; q++) if(q != 1 && q != 2) A[q * n + k] = 0.5 * (A[q * n + k] + O[q * n + k]);
 float w = 0.5 / DensOf(A[3 * n + k], A[k]);
 A[n + k] = w * (d0 * A[n + k] + d2 * O[n + k]);
 A[2 * n + k] = w * (d0 * A[2 * n + k] + d2 * O[2 * n + k]);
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
 float d0 = DensOf(A[3 * n + i], A[i]);
 A[i] += dh; A[3 * n + i] += dh * a; A[4 * n + i] += dh * rh;
 if(fric != 0) A[7 * n + i] += dh * a * mu_s;
 float kept = d0 / DensOf(A[3 * n + i], A[i]);
 A[n + i] *= kept; A[2 * n + i] *= kept;
}
)";
}

// the viscous stresses along the flow (Viscous), in three passes. First the viscosity times the depth over the density of the water, and
// the velocity of the water, to O
inline const char * MPGpuViscousBody()
{
    return R"(
void main() {
 int i = int(Gid());
 if(i >= n) return;
 float T = 0.0, u = 0.0, v = 0.0;
 if(Act(i) && A[i] > hdry && A[3 * n + i] > 0.0) {
  float h = A[i], a = clamp(A[3 * n + i] / h, 0.0, 0.999), d = Dens(a), Xs = a * rho_s / rho_f / d;
  u = A[n + i] / h; v = A[2 * n + i] / h;
  float shear = 2.5 * sqrt(u * u + v * v) / h, most = 0.125 * min(dx * dx, dy * dy) / dt;
  T = h * min((Mix(2, a) + Mix(3, a) / (shear + 0.1)) / rho_f, most * d);
  if(two != 0) { u -= Xs * A[5 * n + i] / h; v -= Xs * A[6 * n + i] / h; }
 }
 O[i] = T; O[n + i] = u; O[2 * n + i] = v;
}
)";
}

// then the force on every cell from the stress on its faces, to the end of O
inline const char * MPGpuViscous2Body()
{
    return R"(
float Value(int q, int k) { return q == 2 ? (A[k] > hdry ? A[3 * n + k] / A[k] : 0.0) : O[(q + 1) * n + k]; }
float Beside(int q, int r, int c, int dr, int dc, float side) {
 int r1, c1, r2, c2, k = Id(r, c);
 int a = Nb(r, c, -dr, -dc, r1, c1) ? Id(r1, c1) : k, b = Nb(r, c, dr, dc, r2, c2) ? Id(r2, c2) : k;
 if(O[a] <= 0.0) a = k;
 if(O[b] <= 0.0) b = k;
 return (Value(q, b) - Value(q, a)) / (side * float(max(1, (a != k ? 1 : 0) + (b != k ? 1 : 0))));
}
vec2 Stress(int r, int c, int dir) {
 int rn, cn;
 if(!Nb(r, c, dir, 1 - dir, rn, cn)) return vec2(0.0, 0.0);
 int i = Id(r, c), j = Id(rn, cn);
 float T = min(O[i], O[j]);
 if(T <= 0.0) return vec2(0.0, 0.0);
 float cell = dir == 0 ? dx : dy, side = dir == 0 ? dy : dx;
 float du = (O[n + j] - O[n + i]) / cell, dv = (O[2 * n + j] - O[2 * n + i]) / cell;
 int q = dir == 0 ? 0 : 1;
 float along = 0.5 * (Beside(q, r, c, 1 - dir, dir, side) + Beside(q, rn, cn, 1 - dir, dir, side));
 vec2 f = dir == 0 ? T * vec2(2.0 * du, dv + along) : T * vec2(du + along, 2.0 * dv);
 if(two == 0 || enhanced <= 0.0) return f;
 float ai = Value(2, i), aj = Value(2, j), across = (aj - ai) / cell;
 float beside = 0.5 * (Beside(2, r, c, 1 - dir, dir, side) + Beside(2, rn, cn, 1 - dir, dir, side));
 float k = T * enhanced / max(0.05, 1.0 - 0.5 * (ai + aj));
 vec2 w = 0.5 * (vec2(A[5 * n + i], A[6 * n + i]) / A[i] + vec2(A[5 * n + j], A[6 * n + j]) / A[j]);
 return f + k * (dir == 0 ? vec2(2.0 * across * w.x, across * w.y + beside * w.x) : vec2(across * w.x + beside * w.y, 2.0 * across * w.y));
}
void main() {
 int i = int(Gid());
 if(i >= n) return;
 vec2 f = vec2(0.0, 0.0);
 if(O[i] > 0.0) {
  int r = i / nc, c = i % nc;
  vec2 e = Stress(r, c, 0), t = Stress(r, c, 1), w = vec2(0.0, 0.0), b = vec2(0.0, 0.0);
  if(c > 0) w = Stress(r, c - 1, 0);
  if(r > 0) b = Stress(r - 1, c, 1);
  f = dt * ((e - w) / dx + (t - b) / dy) / DensOf(A[3 * n + i], A[i]);
 }
 O[3 * n + i] = f.x; O[4 * n + i] = f.y;
}
)";
}

inline const char * MPGpuViscous3Body()
{
    return R"(
void main() {
 int i = int(Gid());
 if(i >= n || O[i] <= 0.0) return;
 A[n + i] += O[3 * n + i]; A[2 * n + i] += O[4 * n + i];
 if(two == 0) return;
 float Xf = (1.0 - clamp(A[3 * n + i] / A[i], 0.0, 0.999)) / DensOf(A[3 * n + i], A[i]);
 A[5 * n + i] -= O[3 * n + i] / Xf; A[6 * n + i] -= O[4 * n + i] / Xf;
}
)";
}

// erosion, the pore pressure and the implicit friction (Sources), in place on A; the bed drop to M[oBD]
inline const char * MPGpuSourcesBody()
{
    return R"(
// the friction of a cell: Manning and the viscosity (kf, 1/s), the strength (Pa) and the stress on the grains that touch (Pa)
struct Rub { float kf; float strength; float grains; float mass; };
Rub RubOf(float hc, float speed, float alpha, float c2) {
 Rub q;
 q.mass = Dens(alpha) * rho_f * hc;
 q.kf = (1.0 - alpha) * G * manning * manning * speed / pow(hc, 4.0 / 3.0);
 q.strength = 0.0; q.grains = 0.0;
 if(alpha > 0.0) {
  q.kf += 3.0 * Mix(2, alpha) / (q.mass * hc);
  q.strength = cohesion + Mix(3, alpha);
  q.grains = ContactAt(alpha, sqrt(G) * manning * speed / pow(hc, 1.0 / 6.0)) * q.mass * G * SlopeFactor(alpha, c2);
 }
 return q;
}
float Coulomb(float at, float hc, float alpha, float mus, float sigma, float strength) {
 if(alpha <= 0.0) return 0.0;
 float mu = mus;
 if(use_muI != 0 && sigma > 0.0) {
  float I = 2.5 * at / hc * grain / sqrt(sigma / rho_s);
  mu += (mu_2 - mu_s) / (I0 / max(I, 1e-12) + 1.0);
 }
 return mu * sigma + strength;
}
void main() {
 int i = int(Gid());
 if(i >= n) return;
 M[oBD + i] = 0.0;
 if(!Act(i)) return;
 if(A[i] <= hdry) { A[n + i] = 0.0; A[2 * n + i] = 0.0; if(two != 0) { A[5 * n + i] = 0.0; A[6 * n + i] = 0.0; } return; }
 int r = i / nc, c = i % nc;
 float hc = A[i];
 float u = A[n + i] / hc, v = A[2 * n + i] / hc;
 float speed = sqrt(u * u + v * v);
 float alpha = clamp(A[3 * n + i] / hc, 0.0, 1.0);
 float rr = clamp(A[4 * n + i] / hc, 0.0, 1.0);
 float c2 = alpha > 0.0 ? M[oC2 + i] : 1.0;
 Rub q = RubOf(hc, speed, alpha, c2);
 if((ent > 0.0 || eros > 0.0) && M[oERO + i] > 0.0 && alpha > 0.0 && speed > ent_min) {
  float rate = ent * hc * speed, rbed = clamp(bed_r * Mix(0, bed_alpha), 0.0, 1.0);
  if(eros > 0.0) {
   float holds = mu_s * (1.0 - rbed) * q.mass * G * SlopeFactor(1.0, c2) + cohesion + Mix(3, bed_alpha);
   float pulls = Coulomb(speed, hc, alpha, MuAt(i), (1.0 - rr) * q.grains, q.strength) + q.kf * speed * q.mass;
   if(M[oERD + i] < eros_depth * (pulls - holds)) rate += eros * (pulls - holds) / (Dens(bed_alpha) * rho_f * speed);
  }
  float dz = min(M[oERO + i], rate * dt);
  M[oERO + i] -= dz;
  M[oBD + i] = dz;
  M[oERD + i] += dz;
  A[i] += dz;
  A[3 * n + i] += dz * bed_alpha;
  A[4 * n + i] += dz * rbed;
  if(fric != 0) A[7 * n + i] += dz * bed_alpha * mu_s;
  float kept = Dens(alpha) / DensOf(A[3 * n + i], A[i]), less = hc / A[i];
  hc = A[i];
  A[n + i] *= kept; A[2 * n + i] *= kept;
  if(two != 0) { A[5 * n + i] *= less; A[6 * n + i] *= less; }
  u = A[n + i] / hc; v = A[2 * n + i] / hc;
  speed = sqrt(u * u + v * v);
  alpha = clamp(A[3 * n + i] / hc, 0.0, 1.0);
  rr = clamp(A[4 * n + i] / hc, 0.0, 1.0);
  q = RubOf(hc, speed, alpha, c2);
 }
 float r_h = alpha > 0.0 ? Mix(0, alpha) : 1.0;
 if(dil > 0.0 && alpha > 0.0) { float shear = 2.5 * speed / hc; rr += dt * dil * (acrit - alpha) * shear; }
 rr = r_h + (rr - r_h) * exp(-dt * (Dpore >= 0.0 ? Dpore : Mix(4, alpha) * alpha * (max(0.0, (1.0 - rr) * q.grains) + 1000.0) / 0.03) / (hc * hc));
 rr = clamp(rr, 0.0, 1.0);
 A[4 * n + i] = rr * hc;
 float mus = MuAt(i), sigma = (1.0 - rr) * q.grains, rub = 0.0;
 if(alpha > 0.0) {
  if(rough != 0) { float c = 0.4 / log(11.0 * max(1.0, hc / max(1e-6, grain))); rub += c * c / hc; }
  if(xi > 0.0) rub += G / (xi * hc);
 }
 if(two == 0 || alpha < 1e-4 || alpha > 0.999 || hc < max(grain, 1e-3)) {
  float solid = alpha * rho_s / rho_f / Dens(alpha);
  float s1 = speed / (1.0 + dt * (q.kf + solid * rub * speed)), s2 = s1 - Coulomb(s1, hc, alpha, mus, sigma, q.strength) / q.mass * dt;
  float f = s2 <= 0.0 ? 0.0 : s2 / speed;
  A[n + i] *= f; A[2 * n + i] *= f;
  if(two != 0) { A[5 * n + i] = 0.0; A[6 * n + i] = 0.0; }
  return;
 }
 // two velocities: the difference in push, the friction and the drag together (see MPSolver::Sources)
 float s = rho_s / rho_f, d = Dens(alpha), Xs = alpha * s / d, Xf = 1.0 - Xs;
 Slope g = SlopeAt(r, c);
 float c4 = SlopeFactor(alpha, c2 * c2), K = PressureRatio(alpha, rr, mus, Mix(1, alpha));
 float extra = vmass != 0 ? 0.5 * (1.0 + 2.0 * alpha) / (1.0 - alpha) * (1.0 / s + alpha / (1.0 - alpha)) : 0.0;
 float apart = dt * G * c4 * ((K - rr) * d / (s * alpha) - rr * d * (1.0 - 1.0 / s));
 vec2 um = vec2(u, v), w = vec2(A[5 * n + i], A[6 * n + i]) / hc - apart / (1.0 + extra) * vec2(g.hx, g.hy);
 vec2 us = um + Xf * w, uf = um - Xs * w;
 us /= 1.0 + dt * rub * length(us);
 float fall = Mix(5, alpha), linear = dt * dragf * G * (s - 1.0) / fall / (1.0 + extra), Mn = dt * q.kf / Xf;
 float B = linear * ((1.0 - alpha) / s + alpha / (1.0 + Mn)), wl = length(us - uf / (1.0 + Mn));
 float ex = wl > (1.0 + B) * fall ? linear * 2.0 * wl / fall / (1.0 + sqrt(1.0 + 4.0 * B * wl / fall)) : linear;
 float S = ex * (1.0 - alpha) / s, F = ex * alpha;
 float dt_ = 1.0 + S + F + Mn + S * Mn;
 vec2 a = ((1.0 + F + Mn) / dt_) * us + (S / dt_) * uf, b = ((1.0 + S) / dt_) * uf + (F / dt_) * us;
 float ul = length(a), hold = dt * Coulomb(ul, hc, alpha, mus, sigma, q.strength) / q.mass / Xs;
 float hs = hold * ((1.0 + F + Mn) / dt_), hf = hold * (F / dt_);
 if(hs < ul) { us = a * (1.0 - hs / ul); uf = b - a * (hf / ul); }
 else { us = vec2(0.0, 0.0); uf = alpha >= acont ? vec2(0.0, 0.0) : uf / (1.0 + F + Mn); }
 vec2 m = hc * (Xs * us + Xf * uf), e = hc * (us - uf);
 A[n + i] = m.x; A[2 * n + i] = m.y; A[5 * n + i] = e.x; A[6 * n + i] = e.y;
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
 if(hc > M[oHMAX + k]) { M[oHMAX + k] = hc; M[oAPK + k] = A[3 * n + k] / hc; }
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
  float u = abs(A[n + k]) / A[k], v = abs(A[2 * n + k]) / A[k];
  if(two != 0) { u += abs(A[5 * n + k]) / A[k]; v += abs(A[6 * n + k]) / A[k]; }
  rate = max(rate, (u + cw) / dx + (v + cw) / dy);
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
        if(!s.rough.empty()) { why = "a map of Manning's n runs on the CPU"; return false; }
        for(int k = 0; k < MP_PROPERTIES; k++) if(k != MP_MU && !s.carried[k].empty()) { why = "maps of the cohesion, the grains, their density and broken rock run on the CPU"; return false; }
        return true;
    }

    // the state of the solver onto the GPU (the solver must stay alive while the GPU runs: its inflows and parameters).
    // solids_later: there are none yet, but a later Upload can bring them
    bool Init(MPSolver & s, fhcompute::Device & d, std::string & err, bool solids_later = false)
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
        oAPK = oTARR + n_; oTH = oAPK + n_; oRX = oTH + n_; oRY = oRX + NX; oINF = oRY + NY;
        ninf_max_ = std::max<size_t>(1,s.inflows.size());
        oPART = oINF + 4 * ninf_max_;
        nparts_ = (n_ + 255) / 256;     // (the blocks of 256 cells of the reductions)
        solids_ = solids_later || s.p.entrainment > 0.0 || s.p.erosion > 0.0;
        for(double x : s.hs) solids_ = solids_ || x > 0.0;
        for(const MPInflow & in : s.inflows) solids_ = solids_ || in.alpha > 0.0;
        two_ = solids_ && s.p.two_phase && s.p.rho_f > 100.0;
        fields_ = two_ || !s.carried[MP_MU].empty()? 8 : 5;
        face_ = fields_ > 5? 13 : 7;
        oC2 = oPART + nparts_; oSH = oC2 + (solids_? n_ : 1); oDR = oSH + (solids_? n_ : 1);
        size_t nM = oDR + TABLE;
        if(n_ > (((size_t)(1) << 31) / 24))  // (written so it cannot overflow a 32-bit size_t, as in WebAssembly)
            { err = "The grid is too large for the GPU"; return false; }
        const fhcompute::Info & info = d.GetInfo();
        device_name = info.device;
        if(info.max_buffer_bytes > 0 && (double)(24 * sizeof(float)) * (double)(n_) > (double)(info.max_buffer_bytes)) { err = "The grid is larger than a GPU buffer"; return false; }
        std::vector<float> st, m;
        Pack(s,st,m);
        d.Begin();
        bU_ = d.CreateBuffer(st.size() * 4,st.data());
        bU1_ = d.CreateBuffer(st.size() * 4,st.data());
        bU2_ = d.CreateBuffer(st.size() * 4,st.data());
        bM_ = d.CreateBuffer(nM * 4,m.data());
        bREC_ = d.CreateBuffer(24 * n_ * 4,nullptr);
        bFX_ = d.CreateBuffer(face_ * NX * 4,nullptr);
        bFY_ = d.CreateBuffer(face_ * NY * 4,nullptr);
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
        Start(s);
        return true;
    }

    // the state of the solver again, after it changed on the CPU since the last Download: the grid and the parameters stay
    void Upload(const MPSolver & s)
    {
        if(!dev_) return;
        fhcompute::Device & d = *dev_;
        std::vector<float> st, m;
        Pack(s,st,m);
        const float r0[8] = {0,0,0,0,0,0,0,0};
        d.Begin();
        d.Write(bU_,0,st.size() * 4,st.data());
        d.Write(bM_,0,oTH * 4,m.data());
        d.Write(bR_,0,sizeof(r0),r0);
        d.End();
        Start(s);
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
        std::vector<float> st(fields_ * n_), m(oTH);
        d.Read(bU_,0,st.size() * 4,st.data());
        d.Read(bM_,0,m.size() * 4,m.data());
        float r[8];
        d.Read(bR_,0,sizeof(r),r);
        d.End();
        if(two_ && s.hdu.empty()) { s.hdu.assign(n_,0.0); s.hdv.assign(n_,0.0); }
        for(size_t i = 0; i < n_; i++)
        {
            s.h[i] = st[i]; s.hu[i] = st[n_ + i]; s.hv[i] = st[2 * n_ + i]; s.hs[i] = st[3 * n_ + i]; s.hr[i] = st[4 * n_ + i];
            if(two_) { s.hdu[i] = st[5 * n_ + i]; s.hdv[i] = st[6 * n_ + i]; }
            if(!s.carried[MP_MU].empty()) s.carried[MP_MU][i] = st[7 * n_ + i];
            s.z[i] = (double)(m[oZ + i]) + zref_;
            s.erodible[i] = m[oERO + i]; s.eroded[i] = m[oERD + i];
            s.h_max[i] = m[oHMAX + i]; s.v_max[i] = m[oVMAX + i]; s.t_arrival[i] = m[oTARR + i]; s.a_peak[i] = m[oAPK + i];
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
                                 MPGpuAvgBody(),MPGpuInflowBody(),MPGpuSourcesBody(),MPGpuBedBody(),MPGpuRecordBody(),MPGpuRateBody(),MPGpuRate2Body(),MPGpuBed2Body(),
                                 MPGpuSlopesBody(),MPGpuDepthBody(),MPGpuShareBody(),MPGpuSplitBody(),MPGpuViscousBody(),MPGpuViscous2Body(),MPGpuViscous3Body()};
        const std::string own = "\n#define HN(k) A[k]\n", before = "\n#define HN(k) O[k]\n";          // the depth now, and before the sources
        const char * names[] = {"mp faces","mp rest","mp flux","mp theta","mp scale","mp outflow","mp update","mp average","mp inflow","mp sources","mp bed","mp record","mp rate","mp rate 2","mp bed 2","mp slopes","mp depth","mp share","mp split","mp viscous","mp viscous 2","mp viscous 3"};
        std::vector<fhcompute::KernelSource> v;
        for(int q = 0; q < K_COUNT; q++)
        {
            fhcompute::KernelSource src;
            src.label = names[q];
            src.glsl = MPGpuPrelude();
            if(q == K_SOURCES) src.glsl += before + MPGpuSlope();
            if(q == K_SLOPES) src.glsl += own + MPGpuSlope();
            if(q == K_SHARE || q == K_SPLIT) src.glsl += MPGpuParts();
            src.glsl += bodies[q];
            src.buffers = 7;
            src.params = Params();
            v.push_back(src);
        }
        return v;
    }

private:
    enum { K_SOURCES = 9, K_SLOPES = 15, K_DEPTH = 16, K_SHARE = 17, K_SPLIT = 18, K_VISCOUS = 19, K_COUNT = 22 };
    static constexpr size_t TABLE = (size_t)(MPMixture::COUNT) * (MPMixtureTable::N + 1);
    bool solids_ = false, two_ = false;
    size_t fields_ = 5, face_ = 7;      // NF and FS
    MPSolver * sol_ = nullptr;
    fhcompute::Device * dev_ = nullptr;
    int nr_ = 0, nc_ = 0;
    size_t n_ = 0, ninf_max_ = 1;
    double zref_ = 0, time_ = 0, vol_out0_ = 0, vol_in0_ = 0, sol_in0_ = 0, inflow_in_ = 0, inflow_solids_ = 0;
    size_t oZ = 0, oACT = 0, oERO = 0, oERD = 0, oBD = 0, oHMAX = 0, oVMAX = 0, oTARR = 0, oAPK = 0, oTH = 0, oRX = 0, oRY = 0, oINF = 0, oPART = 0, nparts_ = 1, oC2 = 0, oSH = 0, oDR = 0;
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
    void Pack(const MPSolver & s, std::vector<float> & st, std::vector<float> & m) const
    {
        st.assign(fields_ * n_,0.0f); m.assign(oDR + TABLE,0.0f);
        const MPMixtureTable table(s.p.grains,s.p.rho_f,s.p.given);
        for(int k = 0; k <= MPMixtureTable::N; k++) for(int q = 0; q < MPMixture::COUNT; q++) m[oDR + (size_t)(q) * (MPMixtureTable::N + 1) + k] = (float)(table.Rows()[(size_t)(k)].Values()[q]);
        #pragma omp parallel for
        for(int64_t q = 0; q < (int64_t)(n_); q++)
        {
            const size_t i = (size_t)(q);
            st[i] = (float)(s.h[i]); st[n_ + i] = (float)(s.hu[i]); st[2 * n_ + i] = (float)(s.hv[i]);
            st[3 * n_ + i] = (float)(s.hs[i]); st[4 * n_ + i] = (float)(s.hr[i]);
            if(two_ && !s.hdu.empty()) { st[5 * n_ + i] = (float)(s.hdu[i]); st[6 * n_ + i] = (float)(s.hdv[i]); }
            if(!s.carried[MP_MU].empty()) st[7 * n_ + i] = (float)(s.carried[MP_MU][i]);
            m[oZ + i] = (float)(s.z[i] - zref_);
            m[oACT + i] = s.active[i]? 1.0f : 0.0f;
            m[oERO + i] = (float)(s.erodible[i]);
            m[oERD + i] = (float)(s.eroded[i]);
            m[oHMAX + i] = (float)(s.h_max[i]);
            m[oVMAX + i] = (float)(s.v_max[i]);
            m[oTARR + i] = (float)(s.t_arrival[i]);
            m[oAPK + i] = (float)(s.a_peak[i]);
            m[oTH + i] = 1.0f;
        }
    }
    void Start(const MPSolver & s)
    {
        time_ = s.time; steps = 0;
        vol_out0_ = s.volume_out; vol_in0_ = s.volume_in; sol_in0_ = s.solids_in;
        inflow_in_ = 0.0; inflow_solids_ = 0.0;
    }
    static std::vector<fhcompute::Param> Params()
    {
        using T = fhcompute::Param::Type;
        std::vector<fhcompute::Param> p;
        for(const char * x : {"nr","nc","n"}) p.push_back({x,T::Int});
        for(const char * x : {"dx","dy","dt","wout","tnow","hdry","amax","rho_s","rho_f","mu_s","mu_2","I0","grain","cohesion"}) p.push_back({x,T::Float});
        p.push_back({"use_muI",T::Int});
        for(const char * x : {"manning","xi","dil","Dpore","acrit","broken","enhanced","ent","eros","eros_depth","ent_min","bed_alpha","bed_r"}) p.push_back({x,T::Float});
        for(const char * x : {"second","open_b","ninf","oZ","oACT","oERO","oERD","oBD","oHMAX","oVMAX","oTARR","oAPK","oTH","oRX","oRY","oINF","oPART","nparts","NF","FS","two","fric","earthp","rough","vmass","oC2","oSH","oDR","open_sea"}) p.push_back({x,T::Int});
        for(const char * x : {"acont","dragf","mu_lo","mu_hi","still"}) p.push_back({x,T::Float});
        return p;
    }
    void SetConstants(fhcompute::Kernel k)
    {
        fhcompute::Device & d = *dev_;
        const MPParams & p = sol_->p;
        d.SetInt(k,"nr",nr_); d.SetInt(k,"nc",nc_); d.SetInt(k,"n",(int)(n_));
        d.SetFloat(k,"dx",(float)(sol_->dx)); d.SetFloat(k,"dy",(float)(sol_->dy));
        d.SetFloat(k,"hdry",(float)(p.h_dry)); d.SetFloat(k,"amax",(float)(p.alpha_max)); d.SetFloat(k,"rho_s",(float)(p.grains.density)); d.SetFloat(k,"rho_f",(float)(p.rho_f));
        d.SetFloat(k,"mu_s",(float)(p.mu_s)); d.SetFloat(k,"mu_2",(float)(p.mu_2)); d.SetFloat(k,"I0",(float)(p.I0)); d.SetFloat(k,"grain",(float)(p.grains.size));
        d.SetFloat(k,"cohesion",(float)(p.cohesion)); d.SetInt(k,"use_muI",p.use_mu_I? 1 : 0);
        d.SetFloat(k,"manning",(float)(p.manning)); d.SetFloat(k,"xi",(float)(p.voellmy_xi)); d.SetFloat(k,"broken",(float)(p.broken)); d.SetFloat(k,"enhanced",(float)(p.viscous_enhanced));
        d.SetFloat(k,"dil",(float)(p.dilatancy)); d.SetFloat(k,"Dpore",(float)(p.given.diffusivity)); d.SetFloat(k,"acrit",(float)(p.alpha_crit));
        d.SetFloat(k,"ent",(float)(p.entrainment)); d.SetFloat(k,"eros",(float)(p.erosion)); d.SetFloat(k,"eros_depth",(float)(p.erosion_depth)); d.SetFloat(k,"ent_min",(float)(p.entrain_min_speed)); d.SetFloat(k,"bed_alpha",(float)(p.bed_alpha)); d.SetFloat(k,"bed_r",(float)(p.bed_r));
        d.SetInt(k,"second",p.second_order? 1 : 0); d.SetInt(k,"open_b",p.open_boundaries? 1 : 0); d.SetInt(k,"ninf",0);
        d.SetInt(k,"oZ",(int)(oZ)); d.SetInt(k,"oACT",(int)(oACT)); d.SetInt(k,"oERO",(int)(oERO)); d.SetInt(k,"oERD",(int)(oERD)); d.SetInt(k,"oBD",(int)(oBD));
        d.SetInt(k,"oHMAX",(int)(oHMAX)); d.SetInt(k,"oVMAX",(int)(oVMAX)); d.SetInt(k,"oTARR",(int)(oTARR)); d.SetInt(k,"oAPK",(int)(oAPK)); d.SetInt(k,"oTH",(int)(oTH));
        d.SetInt(k,"oRX",(int)(oRX)); d.SetInt(k,"oRY",(int)(oRY)); d.SetInt(k,"oINF",(int)(oINF));
        d.SetInt(k,"oPART",(int)(oPART)); d.SetInt(k,"nparts",(int)(nparts_));
        d.SetInt(k,"NF",(int)(fields_)); d.SetInt(k,"FS",(int)(face_)); d.SetInt(k,"two",two_? 1 : 0); d.SetInt(k,"fric",sol_->carried[MP_MU].empty()? 0 : 1); d.SetInt(k,"earthp",p.earth_pressure? 1 : 0); d.SetInt(k,"rough",p.grain_drag? 1 : 0); d.SetInt(k,"vmass",p.virtual_mass? 1 : 0);
        d.SetInt(k,"oC2",(int)(oC2)); d.SetInt(k,"oSH",(int)(oSH)); d.SetInt(k,"oDR",(int)(oDR)); d.SetInt(k,"open_sea",p.open_sea? 1 : 0);
        d.SetFloat(k,"acont",(float)(p.alpha_contact)); d.SetFloat(k,"dragf",(float)(p.drag)); d.SetFloat(k,"mu_lo",(float)(sol_->lowest[MP_MU])); d.SetFloat(k,"mu_hi",(float)(sol_->highest[MP_MU]));
        d.SetFloat(k,"still",(float)(sol_->still_level - zref_));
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
        for(int q : {2,3,5,6,(int)(K_SHARE)}) { d.SetFloat(K_[(size_t)(q)],"dt",(float)(dt)); }
        d.SetFloat(K_[5],"wout",(float)(wout));
        Run(K_[0],n_);
        Run(K_[2],NF);
        Run(K_[3],n_);
        Run(K_[4],NF);
        if(solids_) { Run(K_[K_SHARE],n_); Run(K_[K_SPLIT],NF); }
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
        if(solids_) Run(K_[K_SLOPES],n_);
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
        if(solids_ && s.p.viscous)
            for(int q : {0,1,2}) { d.SetFloat(K_[(size_t)(K_VISCOUS + q)],"dt",(float)(dt)); Run(K_[(size_t)(K_VISCOUS + q)],n_); }
        d.SetFloat(K_[K_SOURCES],"dt",(float)(dt));
        if(two_) Run(K_[K_DEPTH],n_);
        Run(K_[K_SOURCES],n_);
        if(s.p.entrainment > 0.0 || s.p.erosion > 0.0) { Run(K_[10],nparts_); d.Dispatch(K_[14],1,1); d.Barrier(); }
        d.SetFloat(K_[11],"tnow",(float)(time_ + dt));
        Run(K_[11],n_);
    }
};

}

#endif // MPSOLVER_GPU_H
