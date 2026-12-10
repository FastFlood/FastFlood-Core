#!/usr/bin/env python3
"""Where the code tests the platform itself (_WIN32, __APPLE__, __linux__, __EMSCRIPTEN__, _MSC_VER) outside the
platform layer (util/platform, see its README.md): what is left to move there.

    python3 tools/dev/platform_report.py [--max N]   (exit code 1 when more than N files: a check for CI)
"""
import argparse
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DIRS = ["visualization", "model", "geospatial", "algorithms", "app", "util", "common", "scripting", "io", "web", "math"]
TEST = re.compile(r"#\s*(?:if|ifdef|ifndef|elif)\b[^\n]*\b(_WIN32|__APPLE__|__linux__|__EMSCRIPTEN__|_MSC_VER)\b")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--max", type=int)
    args = ap.parse_args()
    rows = []
    for d in DIRS:
        for base, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if not f.endswith((".h", ".hpp", ".cpp", ".cc")):
                    continue
                path = os.path.join(base, f)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                if rel.startswith("util/platform/"):
                    continue
                hits = TEST.findall(open(path, encoding="utf-8", errors="replace").read())
                if hits:
                    rows.append((len(hits), rel, sorted(set(hits))))
    rows.sort(reverse=True)
    for n, rel, what in rows:
        print(f"{n:4d}  {rel}  ({', '.join(what)})")
    print(f"{len(rows)} files test the platform outside util/platform")
    return 1 if args.max is not None and len(rows) > args.max else 0


if __name__ == "__main__":
    sys.exit(main())
