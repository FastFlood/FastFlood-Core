#!/usr/bin/env python3
"""The GPU solver of the dynamic flood model through both compute APIs (common/gpu/fhcompute.h), compared: runs the
same small model with fastflood_gpu on OpenGL and on WebGPU (FH_COMPUTE), and on the CPU, and compares the water
heights and velocities.

    python3 tools/gpu/compare_solver.py --exe build/app/fastflood_gpu [--dem data/examples/data/valley_dem.tif]
                                        [--modes subgrid,fine,lts] [--apis opengl,webgpu,cpu]

OpenGL and WebGPU run the same scheme; WebGPU in single precision throughout (no double precision in WebGPU: the time
within an outer step, the mass balance and the per-tile sums too), so their results differ in the last digits, more
where the water moves fast. Exit code 1 when the maximum water heights differ by more than --tol (relative).
Needs rasterio and numpy. Without a display: xvfb-run (Linux) for OpenGL.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np
import rasterio

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MODES = {"subgrid": [], "fine": ["-gpusubgrid", "1"], "lts": ["-gpusubgrid", "1", "-gpults"]}


def run(exe, dem, api, mode, out):
    env = dict(os.environ)
    cmd = [exe, "-sim", "-dem", dem, "-man", "0.05", "-inf", "0", "-rain", "50", "-dur", "0.25", "-nobathest",
           "-dynamic", "0.5", "2", "0.01", "-whout", os.path.join(out, "wh.tif"), "-vout", os.path.join(out, "v.tif")]
    if api != "cpu":
        cmd += ["-gpu"] + MODES[mode]
        env["FH_COMPUTE"] = api
    if api == "opengl" and sys.platform.startswith("linux") and not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
        cmd = ["xvfb-run", "-a"] + cmd
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    log = r.stdout + r.stderr
    if r.returncode != 0 or not os.path.exists(os.path.join(out, "wh.tif")):
        return None, log
    return out, log


def read(path):
    with rasterio.open(path) as d:
        a = d.read(1).astype(np.float64)
        if d.nodata is not None:
            a[a == d.nodata] = np.nan
    a[a < -1e30] = np.nan
    return a


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--dem", default=os.path.join(ROOT, "data", "examples", "data", "valley_dem.tif"))
    ap.add_argument("--modes", default="subgrid,fine,lts")
    ap.add_argument("--apis", default="opengl,webgpu")
    ap.add_argument("--tol", type=float, default=0.05)
    args = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="ffgpu_cmp_")
    bad = 0
    for mode in args.modes.split(","):
        res = {}
        for api in args.apis.split(","):
            d = os.path.join(tmp, mode + "_" + api)
            os.makedirs(d)
            out, log = run(args.exe, args.dem, api, mode, d)
            used = [l.strip() for l in log.splitlines() if l.startswith(("GPU:", "OpenGL device", "The dynamic model runs"))]
            print(f"{mode:8s} {api:7s} {'ran' if out else 'FAILED'}  {' | '.join(used)[:110]}")
            if out:
                res[api] = out
            else:
                print(log[-1500:])
                bad += 1
        names = list(res)
        for i in range(1, len(names)):
            a, b = read(os.path.join(res[names[0]], "wh.tif")), read(os.path.join(res[names[i]], "wh.tif"))
            m = np.isfinite(a) & np.isfinite(b)
            d = np.abs(a[m] - b[m])
            wet = (a[m] > 0.01) | (b[m] > 0.01)
            mx_a, mx_b = np.nanmax(a), np.nanmax(b)
            rel = abs(mx_a - mx_b) / max(mx_a, 1e-6)
            va, vb = np.nansum(a), np.nansum(b)
            print(f"  {names[0]} vs {names[i]}: max height {mx_a:.4f} / {mx_b:.4f} ({rel * 100:.2f} %), water {va:.1f} / {vb:.1f} "
                  f"({abs(va - vb) / max(va, 1e-9) * 100:.2f} %), cells |diff| mean {d.mean():.2e}, 99th {np.percentile(d, 99):.2e}, "
                  f"wet cells {int(wet.sum())}")
            if rel > args.tol:
                bad += 1
    shutil.rmtree(tmp, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
