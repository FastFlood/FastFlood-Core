#!/usr/bin/env python3
"""The compiler warnings of a build log, for review: FastHazard's own code only (not external/, not the build folder),
each warning once (a header included by many files warns many times), grouped by warning flag and file.

    cmake -S . -B build-warnings -G Ninja -DFH_WARNINGS=ON
    cmake --build build-warnings -- -k 0 2>&1 | tee build-warnings.log
    python tools/warnings_report.py build-warnings.log > warnings.txt

Options: --all (also external/ and generated files), --flag -Wunused-variable (only that flag), --summary (counts only).
"""
import argparse
import os
import re
import sys
from collections import Counter, defaultdict

LINE = re.compile(r"^(?P<file>[^:\s][^:]*?|[A-Za-z]:[^:]*?):(?P<line>\d+):(?:(?P<col>\d+):)?\s+warning:\s+(?P<msg>.*?)(?:\s+\[(?P<flag>-W[^\]]+)\])?\s*$")
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def rel(path):
    p = path.replace("\\", "/")
    root = ROOT.replace("\\", "/")
    # (MSYS2 paths /c/data/... and C:/data/...)
    m = re.match(r"^/([a-zA-Z])/(.*)$", p)
    if m:
        p = f"{m.group(1).upper()}:/{m.group(2)}"
    try:
        r = os.path.relpath(os.path.normpath(p), os.path.normpath(root)).replace("\\", "/")
    except ValueError:
        return p
    return p if r.startswith("../") else r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--all", action="store_true", help="also third-party (external/) and generated files")
    ap.add_argument("--flag", help="only this warning flag, e.g. -Wunused-variable")
    ap.add_argument("--summary", action="store_true", help="only the counts")
    a = ap.parse_args()
    seen = {}
    with open(a.log, encoding="utf-8", errors="replace") as f:
        for raw in f:
            m = LINE.match(raw.rstrip("\r\n").replace("\x1b[", "\x1b["))
            if not m:
                continue
            path = rel(m.group("file"))
            if not a.all and (path.startswith("external/") or "/external/" in path or path.startswith("../")
                              or "/_deps/" in path or path.startswith("build")):
                continue
            flag = m.group("flag") or "(no flag)"
            if a.flag and flag != a.flag:
                continue
            key = (path, int(m.group("line")), flag, m.group("msg"))
            seen[key] = seen.get(key, 0) + 1
    by_flag = Counter(k[2] for k in seen)
    by_file = Counter(k[0] for k in seen)
    out = sys.stdout
    out.write(f"{len(seen)} distinct warnings in {len(by_file)} files (FastHazard's own code)\n\n")
    out.write("Per flag:\n")
    for fl, n in by_flag.most_common():
        out.write(f"  {n:6d}  {fl}\n")
    out.write("\nFiles with the most warnings:\n")
    for fi, n in by_file.most_common(25):
        out.write(f"  {n:6d}  {fi}\n")
    if a.summary:
        return 0
    grouped = defaultdict(list)
    for k in seen:
        grouped[k[2]].append(k)
    for fl, _ in by_flag.most_common():
        out.write(f"\n=== {fl} ({by_flag[fl]})\n")
        for path, line, _, msg in sorted(grouped[fl]):
            out.write(f"{path}:{line}: {msg}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
