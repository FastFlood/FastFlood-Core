#!/usr/bin/env python3
"""Are the libraries we build ourselves still current and safe? The prebuilt libraries of the WebAssembly build
(external/wasm-deps, made by wasm/deps/build_deps.sh) do not update themselves: this compares their versions (read from
build_deps.sh) and the version of Emscripten (wasm.yml) with the newest releases, and asks the National Vulnerability
Database (NVD) for the known vulnerabilities (CVE) of the versions in use.

    python3 tools/deps/check_deps.py [--json out.json] [--markdown out.md] [--fail-on security]

Run monthly by .github/workflows/deps-check.yml, which keeps one issue up to date with the result. Without network
access to a source the row says so; nothing fails then (only --fail-on decides the exit code).
  --fail-on security   exit 1 when a version in use has a known vulnerability
  --fail-on any        also when there is a newer release
Set NVD_API_KEY for the higher request rate of the NVD (optional) and GITHUB_TOKEN for that of GitHub.
"""

import argparse
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BUILD_DEPS = os.path.join(ROOT, "wasm", "deps", "build_deps.sh")
WASM_WORKFLOW = os.path.join(ROOT, ".github", "workflows", "wasm.yml")

# name in build_deps.sh -> where its releases are, the CPE of the NVD, and how a tag becomes a version
LIBS = {
    "ZLIB": {"name": "zlib", "github": "madler/zlib", "cpe": "zlib:zlib", "tag": r"^v?(\d+\.\d+(\.\d+)*)$"},
    "OPENSSL": {"name": "OpenSSL", "github": "openssl/openssl", "cpe": "openssl:openssl", "tag": r"^openssl-(\d+\.\d+\.\d+)$",
                "same_series": True},   # (the newest of the same 3.x series: an update, not a migration)
    "CURL": {"name": "curl", "github": "curl/curl", "cpe": "haxx:curl", "tag": r"^curl-(\d+)_(\d+)_(\d+)$"},
    "SQLITE": {"name": "SQLite", "github": None, "cpe": "sqlite:sqlite", "tag": None},
    "PROJ": {"name": "PROJ", "github": "OSGeo/PROJ", "cpe": "osgeo:proj", "tag": r"^(\d+\.\d+\.\d+)$"},
    "GEOS": {"name": "GEOS", "github": "libgeos/geos", "cpe": "osgeo:geos", "tag": r"^(\d+\.\d+\.\d+)$"},
    "GDAL": {"name": "GDAL", "github": "OSGeo/gdal", "cpe": "osgeo:gdal", "tag": r"^v(\d+\.\d+\.\d+)$"},
    "LLVM": {"name": "OpenMP of LLVM", "github": "llvm/llvm-project", "cpe": None, "tag": r"^llvmorg-(\d+\.\d+\.\d+)$"},
}


def get(url, headers=None, tries=3):
    h = {"User-Agent": "FastHazard-deps-check", **(headers or {})}
    for i in range(tries):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=h), timeout=30) as r:
                return r.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as e:
            if e.code in (403, 429, 503) and i + 1 < tries:
                time.sleep(6 * (i + 1))
                continue
            raise
        except urllib.error.URLError:
            if i + 1 < tries:
                time.sleep(3)
                continue
            raise
    return ""


def vtuple(v):
    return tuple(int(x) for x in re.findall(r"\d+", v))


def versions_in_use():
    text = open(BUILD_DEPS, encoding="utf-8").read()
    out = {}
    for key in LIBS:
        m = re.search(rf"^{key}_VERSION=\$\{{{key}_VERSION:-([^}}]+)\}}|^{key}_VERSION=(\S+)", text, re.M)
        if m:
            out[key] = (m.group(1) or m.group(2)).strip()
    if "SQLITE" in out and re.fullmatch(r"\d{7}", out["SQLITE"]):
        n = out["SQLITE"]          # 3490200 -> 3.49.2
        out["SQLITE"] = f"{int(n[0])}.{int(n[1:3])}.{int(n[3:5])}"
    return out


def emscripten_in_use():
    try:
        m = re.search(r'EMSDK_VERSION:\s*"?([\d.]+)', open(WASM_WORKFLOW, encoding="utf-8").read())
        return m.group(1) if m else None
    except OSError:
        return None


def github_tags(repo):
    headers = {"Accept": "application/vnd.github+json"}
    if os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    tags = []
    for page in (1, 2, 3):
        data = json.loads(get(f"https://api.github.com/repos/{repo}/releases?per_page=100&page={page}", headers))
        tags += [r["tag_name"] for r in data if not r.get("prerelease") and not r.get("draft")]
        if len(data) < 100:
            break
    return tags


def latest(key, current):
    lib = LIBS[key]
    if key == "SQLITE":
        page = get("https://www.sqlite.org/download.html")
        m = re.search(r"sqlite-amalgamation-(\d{7})\.zip", page)
        if not m:
            return None
        n = m.group(1)
        return f"{int(n[0])}.{int(n[1:3])}.{int(n[3:5])}"
    versions = []
    for t in github_tags(lib["github"]):
        m = re.match(lib["tag"], t)
        if m:
            versions.append(".".join(g for g in m.groups() if g and not g.startswith(".")))
    if lib.get("same_series"):
        series = vtuple(current)[:2]
        versions = [v for v in versions if vtuple(v)[:2] == series] or versions
    return max(versions, key=vtuple) if versions else None


def emscripten_latest():
    text = get("https://raw.githubusercontent.com/emscripten-core/emsdk/main/emscripten-releases-tags.json")
    return json.loads(text).get("aliases", {}).get("latest")


def vulnerabilities(cpe, version):
    """The CVEs of the NVD for a version (cpe vendor:product)."""
    name = f"cpe:2.3:a:{cpe}:{version}:*:*:*:*:*:*:*"
    headers = {"apiKey": os.environ["NVD_API_KEY"]} if os.environ.get("NVD_API_KEY") else {}
    data = json.loads(get("https://services.nvd.nist.gov/rest/json/cves/2.0?" + urllib.parse.urlencode({"cpeName": name}), headers))
    out = []
    for item in data.get("vulnerabilities", []):
        c = item.get("cve", {})
        score, severity = None, ""
        for k in ("cvssMetricV40", "cvssMetricV31", "cvssMetricV30", "cvssMetricV2"):
            if c.get("metrics", {}).get(k):
                d = c["metrics"][k][0]
                score = d.get("cvssData", {}).get("baseScore")
                severity = d.get("cvssData", {}).get("baseSeverity") or d.get("baseSeverity", "")
                break
        out.append({"id": c.get("id"), "score": score, "severity": severity})
    if not os.environ.get("NVD_API_KEY"):
        time.sleep(6)               # (the NVD allows 5 requests in 30 seconds without a key)
    return sorted(out, key=lambda v: -(v["score"] or 0))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--json")
    ap.add_argument("--markdown")
    ap.add_argument("--fail-on", choices=["none", "security", "any"], default="none")
    ap.add_argument("--no-cve", action="store_true", help="do not ask the NVD")
    args = ap.parse_args()

    rows = []
    for key, current in versions_in_use().items():
        lib = LIBS[key]
        row = {"library": lib["name"], "variable": f"{key}_VERSION", "current": current, "latest": None, "cves": [], "notes": []}
        try:
            row["latest"] = latest(key, current)
        except Exception as e:  # noqa: BLE001
            row["notes"].append(f"newest release not known ({type(e).__name__})")
        if lib["cpe"] and not args.no_cve:
            try:
                row["cves"] = vulnerabilities(lib["cpe"], current)
            except Exception as e:  # noqa: BLE001
                row["notes"].append(f"vulnerabilities not known ({type(e).__name__})")
        rows.append(row)
    em = emscripten_in_use()
    if em:
        row = {"library": "Emscripten", "variable": "EMSDK_VERSION (wasm.yml)", "current": em, "latest": None, "cves": [], "notes": []}
        try:
            row["latest"] = emscripten_latest()
        except Exception as e:  # noqa: BLE001
            row["notes"].append(f"newest release not known ({type(e).__name__})")
        rows.append(row)

    for r in rows:
        r["update"] = bool(r["latest"] and vtuple(r["latest"]) > vtuple(r["current"]))

    security = [r for r in rows if r["cves"]]
    updates = [r for r in rows if r["update"]]
    lines = ["## Libraries of the WebAssembly build", "",
             f"{len(updates)} with a newer release, {len(security)} with known vulnerabilities in the version in use.", "",
             "| Library | In use | Newest | Known vulnerabilities (NVD) | |", "|---|---|---|---|---|"]
    for r in rows:
        cves = ", ".join(f"[{v['id']}](https://nvd.nist.gov/vuln/detail/{v['id']})" + (f" ({v['score']})" if v["score"] else "")
                         for v in r["cves"][:6]) + (f" and {len(r['cves']) - 6} more" if len(r["cves"]) > 6 else "")
        lines.append(f"| {r['library']} | {r['current']} | {r['latest'] or '?'}{' **newer**' if r['update'] else ''} | "
                     f"{cves or 'none'} | {'; '.join(r['notes'])} |")
    lines += ["", "To update: change the version in `wasm/deps/build_deps.sh` (or try it first: Actions > wasm-deps > Run "
              "workflow, with the versions), which builds them, tests the build for the browser with them and proposes the "
              "new `external/wasm-deps` in a pull request. A CVE of the NVD can be about a part that is not built here: "
              "read it before acting."]
    text = "\n".join(lines) + "\n"
    print(text)
    if args.markdown:
        open(args.markdown, "w", encoding="utf-8").write(text)
    if args.json:
        json.dump(rows, open(args.json, "w", encoding="utf-8"), indent=1)
    if args.fail_on == "security" and security:
        return 1
    if args.fail_on == "any" and (security or updates):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
