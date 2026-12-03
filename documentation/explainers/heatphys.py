"""Python ports of the FastHeat formulas (model/fastheat/fastheat.h) used to draw
figures with numbers that match the kernel."""

import numpy as np

SIGMA = 5.670374e-8


def es_hpa(t):
    return 6.112 * np.exp(17.67 * t / (t + 243.5))


def ea_hpa(t, rh):
    return max(0.1, np.clip(rh, 1, 100) / 100 * es_hpa(t))


def wetbulb_stull(t, rh):
    rh = np.clip(rh, 1, 100)
    return (t * np.arctan(0.151977 * np.sqrt(rh + 8.313659)) + np.arctan(t + rh) - np.arctan(rh - 1.676331)
            + 0.00391838 * rh ** 1.5 * np.arctan(0.023101 * rh) - 4.686035)


GROUND = {  # luClass: (albedo, deltaTgBase, emissivity)
    "water": (0.06, 0.0, 0.98), "grass": (0.22, 6.0, 0.97), "shrub": (0.20, 8.0, 0.96),
    "trees": (0.16, 3.0, 0.97), "concrete": (0.28, 18.0, 0.93), "asphalt": (0.15, 26.0, 0.95),
}


def tmrt_components(Ta, RH, svf, psi, dni, dhi, elev_deg, ground="asphalt", canopy_h=0.0, albedo=None):
    """Returns dict of absorbed flux components (W/m2) and Tmrt (C), as in calculateTmrtSOLWEIG."""
    ak, al = 0.70, 0.97
    TaK = Ta + 273.15
    ea = ea_hpa(Ta, RH)
    elev = max(0.0, elev_deg)
    er = np.deg2rad(elev)
    fang = np.deg2rad(elev * (0.998 - elev ** 2 / 22600.0))
    fp = np.clip(0.308 * np.cos(fang), 0.08, 0.308)
    psi = float(np.clip(psi, 0, 1))
    Kdir = psi * dni * fp
    Ksky = 0.5 * svf * dhi
    Igh = psi * dni * np.sin(er) + svf * dhi
    aG, dTg, eG = GROUND[ground]
    if ground != "water" and canopy_h >= 1.5:
        if canopy_h >= 4.0:
            fv = np.clip(canopy_h / 12.0, 0.4, 1.0)
            dTg = (1 - fv) * dTg + fv * 3.0
            aG = (1 - fv) * aG + fv * 0.16
            eG = (1 - fv) * eG + fv * 0.97
        else:
            fs = np.clip((canopy_h - 1.5) / 2.5, 0, 1)
            dTg = (1 - fs) * min(dTg, 12.0) + fs * 8.0
    if albedo is not None:
        aG = np.clip(albedo, 0.02, 0.95)
        dTg = max(0.0, 26.0 * (1 - aG) / 0.85)
    Kground = 0.5 * aG * Igh
    Kwalls = 0.5 * (1 - svf) * 0.20 * (dhi + 0.5 * psi * dni * np.sin(er))
    xi = 46.5 * (ea / TaK)
    eps_sky = np.clip(1 - (1 + xi) * np.exp(-np.sqrt(1.2 + 3 * xi)), 0.65, 0.98)
    Lsky = svf * eps_sky * SIGMA * TaK ** 4
    TgK = TaK + dTg * psi * np.clip(dni / 850.0, 0, 1.3)
    Lground = 0.5 * eG * SIGMA * TgK ** 4
    TwK = TaK + 6.0 * psi
    Lwalls = 0.5 * (1 - svf) * 0.90 * SIGMA * TwK ** 4
    comp = {
        "Direct sun": ak * Kdir,
        "Diffuse sky light": ak * Ksky,
        "Reflected from ground": ak * Kground,
        "Reflected from walls": ak * Kwalls,
        "Heat from sky": al * 0.5 * Lsky,
        "Heat from ground": al * Lground,
        "Heat from walls": al * Lwalls,
    }
    S = sum(comp.values())
    tmrt = (max(1.0, S / (al * SIGMA))) ** 0.25 - 273.15
    return comp, tmrt, (TgK - 273.15)


def pet(Ta, RH, svf, psi, ghi, elev_deg, wind10, bowen, dhi=-1.0):
    sinE = np.sin(np.deg2rad(max(0.0, elev_deg)))
    u12 = max(0.25, wind10 * 0.5)
    lnU = np.log(u12)
    Tw = wetbulb_stull(Ta, RH)
    Qd = 0.0
    if elev_deg > 0 and ghi > 0:
        if dhi >= 0:
            Qd = dhi
        else:
            tau = ghi / max(10.0, 1367 * sinE)
            f = 0.2 if tau >= 0.7 else (1.0 if tau < 0.3 else 1.6 - 2 * tau)
            Qd = ghi * f
    TaK = Ta + 273.15
    shade = (-12.14 + 1.25 * Ta - 1.47 * lnU + 0.060 * Tw + 0.015 * svf * Qd
             + 0.0060 * (1 - svf) * SIGMA * TaK ** 4)
    if elev_deg <= 0 or ghi <= 0:
        return shade
    sun = (-13.26 + 1.25 * Ta + 0.011 * ghi - 3.37 * lnU + 0.078 * Tw + 0.0055 * ghi * lnU
           + 5.56 * sinE - 0.0103 * ghi * lnU * sinE + 0.546 * bowen + 1.94 * svf)
    psi = float(np.clip(psi, 0, 1))
    return (1 - psi) * shade + psi * sun


def uhi_max(svf_avg, fveg_avg, t_station=30.0, elev=0.0, qgl=340.0, dT=15.0, wind=3.0):
    p = 101325.0 * np.exp(-elev / 8434.0)
    rho = p / (287.058 * (t_station + 273.15))
    s = qgl / (1007.0 * rho)
    u = np.maximum(0.5, wind)
    eff = (s * max(2.0, dT) ** 3 / u) ** 0.25
    return np.clip(2 - svf_avg - fveg_avg, 0, 2) * eff


F_SUN = [1.000, 0.888, 0.728, 0.609, 0.490, 0.256, 0.079, 0.007, -0.020, -0.006, 0.010, 0.033, 0.056,
         0.082, 0.128, 0.184, 0.270, 0.366, 0.506, 0.651, 0.803, 0.901, 0.958, 0.983, 1.000]


def f_sun(h):
    return np.clip(np.interp(np.mod(h, 24), np.arange(25), F_SUN), 0, 1)


def solar(lat_deg, doy, hour):
    """Very small clear-sky model: elevation (deg), DNI, DHI, GHI (W/m2)."""
    decl = 23.44 * np.sin(np.deg2rad(360 / 365 * (doy - 81)))
    ha = 15 * (hour - 12)
    la, de, h = np.deg2rad(lat_deg), np.deg2rad(decl), np.deg2rad(ha)
    sinE = np.sin(la) * np.sin(de) + np.cos(la) * np.cos(de) * np.cos(h)
    elev = np.rad2deg(np.arcsin(np.clip(sinE, -1, 1)))
    am = 1 / np.maximum(sinE, 0.05)
    dni = np.where(elev > 0, 1000 * 0.72 ** (am ** 0.678), 0.0)
    dhi = np.where(elev > 0, 0.12 * 1000 * np.maximum(sinE, 0) ** 0.5 * 0.9, 0.0)
    ghi = dni * np.maximum(sinE, 0) + dhi
    return elev, dni, dhi, ghi


def air_temp(hour, tmax=34.0, dtr=10.0):
    """Diurnal sinusoid peaking at 15:00 (as in FastHeat)."""
    return tmax - dtr / 2 + dtr / 2 * np.cos(2 * np.pi * (hour - 15) / 24)
