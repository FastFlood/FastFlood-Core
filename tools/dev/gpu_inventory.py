#!/usr/bin/env python3
"""What of the code talks to the graphics card, and how: the surface a move to another graphics API (WebGPU, see
documentation/rendering-and-gpu.md) has to cover, measured, so that it can be followed over time.

    python3 tools/dev/gpu_inventory.py [--markdown out.md]

Per file: OpenGL calls, the GLSL versions of its shaders, compute shaders, double precision in shaders, nanovg and
nanogui use. Reads the sources only.
"""

import argparse
import os
import re
from collections import Counter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DIRS = ["visualization", "model", "geospatial", "algorithms", "app", "util", "common", "wasm", "python/src"]
EXT = (".cpp", ".h", ".hpp", ".cc", ".glsl", ".vert", ".frag", ".comp")

GL = re.compile(r"\bgl[A-Z][A-Za-z0-9]+(?=\()")
VERSION = re.compile(r"#version\s+(\d+(?:\s+(?:core|es))?)")
COMPUTE = re.compile(r"glDispatchCompute|GL_COMPUTE_SHADER|local_size_x")
DOUBLE = re.compile(r"\b(double|dvec[234]|dmat[234])\b")
NVG = re.compile(r"\bnvg[A-Z][A-Za-z]+(?=\()")
NANOGUI = re.compile(r"\bnanogui::")
SHADER_HINT = re.compile(r"#version\s+\d+|local_size_x")
# the text of shaders in C++: raw strings R"x(...)x" and ordinary string literals
RAW = re.compile(r'R"([^(\s]*)\((.*?)\)\1"', re.S)
LIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def shader_text(text):
    raw = [m.group(2) for m in RAW.finditer(text)]
    rest = RAW.sub("", text)
    return "\n".join(raw + LIT.findall(rest))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--markdown")
    args = ap.parse_args()
    rows = []
    totals = Counter()
    functions = Counter()
    for d in DIRS:
        for base, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if not f.endswith(EXT):
                    continue
                path = os.path.join(base, f)
                text = open(path, encoding="utf-8", errors="replace").read()
                gl = GL.findall(text)
                versions = sorted(set(v.split()[0] + ("es" if "es" in v else "") for v in VERSION.findall(text)))
                compute = len(COMPUTE.findall(text))
                dbl = len(DOUBLE.findall(shader_text(text))) if SHADER_HINT.search(text) else 0
                nvg = len(NVG.findall(text))
                ng = len(NANOGUI.findall(text))
                if gl or versions or nvg or ng:
                    rel = os.path.relpath(path, ROOT)
                    rows.append((rel, len(gl), ",".join(versions), compute, dbl, nvg, ng))
                    functions.update(gl)
                    totals.update({"gl": len(gl), "compute": compute, "nvg": nvg, "nanogui": ng, "files": 1})
                    if dbl:
                        totals["double_files"] += 1
    rows.sort(key=lambda r: -(r[1] + r[5] + r[6]))
    lines = ["## Graphics surface", "",
             f"{totals['files']} files; {totals['gl']} OpenGL calls ({len(functions)} different functions); "
             f"{totals['nvg']} nanovg calls; {totals['nanogui']} uses of nanogui; compute: {totals['compute']} sites; "
             f"double precision in the shaders of {totals['double_files']} files.", "",
             "| File | OpenGL calls | GLSL | Compute | Double in shaders | nanovg | nanogui |", "|---|---:|---|---:|---:|---:|---:|"]
    lines += [f"| {r[0]} | {r[1]} | {r[2]} | {r[3]} | {r[4]} | {r[5]} | {r[6]} |" for r in rows]
    lines += ["", "Most used OpenGL functions: " + ", ".join(f"{k} ({v})" for k, v in functions.most_common(15))]
    text = "\n".join(lines) + "\n"
    print(text)
    if args.markdown:
        open(args.markdown, "w", encoding="utf-8").write(text)


if __name__ == "__main__":
    main()
