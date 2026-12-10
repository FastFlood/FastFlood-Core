#!/usr/bin/env python3
"""Checks the wheels of fasthazard before they go anywhere public (python/ci/wheels.yml, job check; or by hand):

    python python/ci/check_wheels.py dist/*.whl [--summary summary.md] [--sums SHA256SUMS]

  - the version of every wheel is that of common/version.h, and all wheels have the same one
  - the metadata a package index needs: name, version, licence, Python versions, a description (README.md)
  - the platform tags an index takes (manylinux_*, macosx_*, win_*; not linux_*)
  - the files that have to be there: the module, the Python files, the licence and the notices of the libraries, the
    data of PROJ
  - nothing that must never be published: keys and tokens, private keys, the secrets folders, local settings
Writes the sizes and SHA-256 of the wheels (--sums), and a summary in Markdown (--summary; in GitHub Actions the step
summary). Exit code 1 when a check fails. No upload: that is a separate step, by hand, when the package is public.
"""

import argparse
import hashlib
import os
import re
import sys
import zipfile
from email.parser import Parser

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# files of the package, by pattern (relative to the root of the wheel)
REQUIRED = [
    (r"^fasthazard/__init__\.py$", "the package"),
    (r"^fasthazard/credentials\.py$", "the credentials"),
    (r"^fasthazard/_core\.[^/]*\.(so|pyd)$|^fasthazard/_core\.(so|pyd)$", "the compiled module"),
    (r"^fasthazard/LICENSE$", "the licence"),
    (r"^fasthazard/THIRD_PARTY_NOTICES\.md$", "the notices of the libraries"),
    (r"^fasthazard/data/proj/proj\.db$", "the data of PROJ"),
]

# what must never be in a published wheel (text in any file, binaries included)
FORBIDDEN = [
    (rb"-----BEGIN (RSA |EC |OPENSSH |DSA )?PRIVATE KEY-----", "a private key"),
    (rb"AKIA[0-9A-Z]{16}", "an AWS access key"),
    (rb"ghp_[A-Za-z0-9]{36}", "a GitHub token"),
    (rb"sk-ant-[A-Za-z0-9_-]{20,}", "an Anthropic key"),
    (rb"sk-[A-Za-z0-9]{40,}", "an OpenAI key"),
    (rb"AIza[0-9A-Za-z_-]{35}", "a Google key"),
    (rb"private/secrets/", "the secrets folder of the private repository"),
]
FORBIDDEN_NAMES = [
    (r"(^|/)local_settings\.json$", "local settings"),
    (r"(^|/)\.env$", "an environment file"),
    (r"(^|/)settings\.ini$", "settings of a program"),
    (r"(^|/)private/secrets/", "the secrets folder"),
    (r"\.(pem|p12|pfx|key)$", "a key or certificate file"),
]


def version_of_sources():
    text = open(os.path.join(ROOT, "common", "version.h"), encoding="utf-8").read()
    parts = [re.search(rf"FASTHAZARD_VERSION_{k}\s+(\d+)", text).group(1) for k in ("MAJOR", "MINOR", "PATCH")]
    return ".".join(parts)


def check(path, expected):
    problems, notes = [], []
    name = os.path.basename(path)
    m = re.match(r"^([A-Za-z0-9_]+)-([^-]+)-([^-]+)-([^-]+)-([^-]+)\.whl$", name)
    if not m:
        return [f"{name}: not the name of a wheel"], notes
    dist, version, py, abi, plat = m.groups()
    if dist != "fasthazard":
        problems.append(f"{name}: the package is {dist}, not fasthazard")
    if version != expected:
        problems.append(f"{name}: version {version}, the sources say {expected} (common/version.h, python/pyproject.toml)")
    for p in plat.split("."):
        if p.startswith("linux_"):
            problems.append(f"{name}: platform {p} (an index takes manylinux_*: auditwheel, or wheel tags)")
        elif not re.match(r"^(manylinux|musllinux|macosx|win)", p):
            problems.append(f"{name}: unknown platform {p}")
    with zipfile.ZipFile(path) as z:
        files = z.namelist()
        for pattern, what in REQUIRED:
            if not any(re.search(pattern, f) for f in files):
                problems.append(f"{name}: {what} is missing ({pattern})")
        for f in files:
            for pattern, what in FORBIDDEN_NAMES:
                if re.search(pattern, f):
                    problems.append(f"{name}: {f} looks like {what}")
        for info in z.infolist():
            if info.is_dir() or info.file_size > 400 * 1024 * 1024:
                continue
            data = z.read(info)
            for pattern, what in FORBIDDEN:
                if re.search(pattern, data):
                    # (the file and what it looks like, never the match itself)
                    problems.append(f"{name}: {info.filename} contains what looks like {what}")
        meta = [f for f in files if f.endswith(".dist-info/METADATA")]
        if not meta:
            problems.append(f"{name}: no METADATA")
        else:
            md = Parser().parsestr(z.read(meta[0]).decode("utf-8", "replace"))
            for field in ("Name", "Version", "Requires-Python", "Summary"):
                if not md.get(field):
                    problems.append(f"{name}: METADATA has no {field}")
            if not (md.get("License") or md.get("License-Expression") or md.get_all("Classifier")):
                problems.append(f"{name}: METADATA has no licence")
            if md.get("Version") and md.get("Version") != expected:
                problems.append(f"{name}: METADATA version {md.get('Version')}, expected {expected}")
            if not md.get_payload() or len(md.get_payload()) < 200:
                problems.append(f"{name}: no description (README.md)")
        size = os.path.getsize(path)
        notes.append((name, size, len(files)))
    return problems, notes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("wheels", nargs="+")
    ap.add_argument("--summary", help="a Markdown summary to write (default: $GITHUB_STEP_SUMMARY, if set)")
    ap.add_argument("--sums", help="a file with the SHA-256 of every wheel")
    args = ap.parse_args()

    expected = version_of_sources()
    problems, rows, sums = [], [], []
    for w in args.wheels:
        p, n = check(w, expected)
        problems += p
        rows += n
        h = hashlib.sha256(open(w, "rb").read()).hexdigest()
        sums.append(f"{h}  {os.path.basename(w)}")
    versions = {re.match(r"^[^-]+-([^-]+)-", os.path.basename(w)).group(1) for w in args.wheels if os.path.basename(w).count("-") >= 4}
    if len(versions) > 1:
        problems.append("the wheels have different versions: " + ", ".join(sorted(versions)))

    lines = [f"### Python wheels of fasthazard {expected}", "", "| Wheel | Size | Files |", "|---|---:|---:|"]
    lines += [f"| {n} | {s / 1024 / 1024:.1f} MB | {c} |" for n, s, c in rows]
    lines += ["", "**Checks passed.**" if not problems else "**Problems:**"] + [f"- {p}" for p in problems]
    text = "\n".join(lines) + "\n"
    print(text)
    target = args.summary or os.environ.get("GITHUB_STEP_SUMMARY")
    if target:
        with open(target, "a", encoding="utf-8") as f:
            f.write(text)
    if args.sums:
        with open(args.sums, "w", encoding="utf-8") as f:
            f.write("\n".join(sums) + "\n")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
