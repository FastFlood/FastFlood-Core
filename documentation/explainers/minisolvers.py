"""
Tiny, didactic re-implementations of the core ideas in the C++ kernels, used only
to draw physically consistent illustrations (not to reproduce model output).

* mini_wind_plan      - FastWind: shadow sweep with lateral wake diffusion, followed
                        by a mass-consistent (divergence-free) potential correction.
* eikonal_arrival     - FastWildfire: anisotropic arrival time T with |grad T| = 1/R,
                        solved with Dijkstra on a 16-neighbour stencil.
"""

from __future__ import annotations

import heapq

import numpy as np
import scipy.sparse as sp
import scipy.sparse.linalg as spla


def mini_wind_plan(solid: np.ndarray, U: float = 1.0, wake_rate: float = 0.25,
                   floor: float = 0.0, u_ref_ms: float = 10.0, open_sides: bool = True,
                   vert_mix: float = 0.012):
    """Wind blowing in +x over a 2D plan grid.

    solid: bool array [ny, nx], True = building.
    Returns (u, v, shade) where shade is the advected shelter factor (1 = free stream).
    """
    ny, nx = solid.shape
    shade = np.ones((ny, nx))
    fac = np.exp(-wake_rate * (1.0 + 0.1 * u_ref_ms))  # as in fastwind.h (dynamic_diffusion)
    for i in range(nx):
        if i == 0:
            shade[:, 0] = np.where(solid[:, 0], 0.0, 1.0)
            continue
        up = shade[:, i - 1]
        up_l = np.r_[up[0], up[:-1]]
        up_r = np.r_[up[1:], up[-1]]
        new = fac * up + (1 - fac) * 0.5 * (up_l + up_r)
        # faster air mixing down from the layer above (FastWind couples its vertical layers)
        new = new + (1 - new) * vert_mix * (1.0 + 0.1 * u_ref_ms)
        new = np.where(solid[:, i], 0.0, new)
        shade[:, i] = new

    u0 = U * (floor + (1 - floor) * shade)
    u0[solid] = 0.0
    v0 = np.zeros_like(u0)

    # Mass-consistent correction: solve lap(phi) = div(V0) on fluid cells,
    # Neumann on walls/buildings, Dirichlet phi=0 at the outflow column.
    idx = -np.ones((ny, nx), dtype=int)
    fluid = ~solid
    idx[fluid] = np.arange(fluid.sum())
    rows, cols, vals = [], [], []
    b = np.zeros(fluid.sum())
    for j in range(ny):
        for i in range(nx):
            k = idx[j, i]
            if k < 0:
                continue
            diag = 0.0
            # divergence of V0 using face velocities (average of neighbours)
            div = 0.0
            for dj, di, comp in ((0, 1, "u+"), (0, -1, "u-"), (1, 0, "v+"), (-1, 0, "v-")):
                jj, ii = j + dj, i + di
                if ii >= nx:
                    # outflow: Dirichlet phi = 0 ghost
                    diag -= 1.0
                    div += u0[j, i]
                    continue
                if ii < 0:
                    # inflow: Neumann, face flux = u0
                    div -= u0[j, i]
                    continue
                if jj < 0 or jj >= ny:
                    if open_sides:
                        diag -= 1.0  # open lateral boundary: phi = 0 ghost
                    continue
                if solid[jj, ii]:
                    continue  # building wall: no flux, Neumann
                kk = idx[jj, ii]
                rows.append(k); cols.append(kk); vals.append(1.0)
                diag -= 1.0
                if comp == "u+":
                    div += 0.5 * (u0[j, i] + u0[jj, ii])
                elif comp == "u-":
                    div -= 0.5 * (u0[j, i] + u0[jj, ii])
                elif comp == "v+":
                    div += 0.5 * (v0[j, i] + v0[jj, ii])
                else:
                    div -= 0.5 * (v0[j, i] + v0[jj, ii])
            rows.append(k); cols.append(k); vals.append(diag)
            b[k] = div
    A = sp.csr_matrix((vals, (rows, cols)), shape=(fluid.sum(), fluid.sum()))
    phi_f = spla.spsolve(A, b)
    phi = np.zeros((ny, nx))
    phi[fluid] = phi_f

    # Face-gradient based velocity recovery (one-sided next to solids)
    def grad(axis):
        g = np.zeros((ny, nx))
        for j in range(ny):
            for i in range(nx):
                if solid[j, i]:
                    continue
                if axis == 1:
                    a = (i + 1, j); c = (i - 1, j)
                else:
                    a = (i, j + 1); c = (i, j - 1)
                def val(p, centre):
                    ii, jj = p
                    if ii >= nx:
                        return -phi[j, i]  # ghost for Dirichlet 0
                    if jj < 0 or jj >= ny:
                        return -phi[j, i] if open_sides else phi[j, i]
                    if ii < 0 or solid[jj, ii]:
                        return phi[j, i]
                    return phi[jj, ii]
                g[j, i] = 0.5 * (val(a, (i, j)) - val(c, (i, j)))
        return g

    u = u0 - grad(1)
    v = v0 - grad(0)
    u[solid] = 0.0
    v[solid] = 0.0
    return u, v, shade


def eikonal_arrival(rate: np.ndarray, sources: np.ndarray, dx: float = 1.0, wind_dir_deg: float = 90.0,
                    LB: float = 2.5, elev: np.ndarray | None = None, cs: float = 3.533):
    """Arrival time on a grid. rate: base spread potential (cells/time, 0 = barrier).
    Direction-dependent rate uses the Anderson fire ellipse (head direction = wind_dir_deg,
    measured counter-clockwise from +x) and the McArthur slope factor exp(cs*tan(beta)).
    """
    ny, nx = rate.shape
    e = np.sqrt(1.0 - 1.0 / LB ** 2)
    hd = np.deg2rad(wind_dir_deg)
    T = np.full((ny, nx), np.inf)
    pq = []
    for j, i in zip(*np.nonzero(sources)):
        T[j, i] = 0.0
        heapq.heappush(pq, (0.0, j, i))
    steps = [(0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1),
             (1, 2), (2, 1), (-1, 2), (-2, 1), (1, -2), (2, -1), (-1, -2), (-2, -1)]
    while pq:
        t, j, i = heapq.heappop(pq)
        if t > T[j, i]:
            continue
        for dj, di in steps:
            jj, ii = j + dj, i + di
            if not (0 <= jj < ny and 0 <= ii < nx):
                continue
            r_here = 0.5 * (rate[j, i] + rate[jj, ii])
            if rate[jj, ii] <= 0 or r_here <= 0:
                continue
            ang = np.arctan2(dj, di)
            phi = ang - hd
            lam = (1 - e) / (1 - e * np.cos(phi))
            lam = max(lam, 0.08)
            dist = dx * np.hypot(di, dj)
            slope_f = 1.0
            if elev is not None:
                tanb = np.clip((elev[jj, ii] - elev[j, i]) / dist, -0.65, 0.60)
                slope_f = np.exp(cs * tanb)
            v = r_here * lam * slope_f
            nt = t + dist / v
            if nt < T[jj, ii]:
                T[jj, ii] = nt
                heapq.heappush(pq, (nt, jj, ii))
    return T
