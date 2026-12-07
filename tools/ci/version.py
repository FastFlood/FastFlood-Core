#!/usr/bin/env python3
"""The version of FastHazard, from common/version.h (the one place it is set; cmake/Version.cmake reads it too).

    python tools/ci/version.py                       1.0.20
    python tools/ci/version.py --tag                 v1.0.20
    python tools/ci/version.py --newer-than v1.0.19  exit code 0 when the version is newer than that tag, else 1
    python tools/ci/version.py --github-output       version=1.0.20 and tag=v1.0.20 into $GITHUB_OUTPUT

A release is made by raising FASTHAZARD_VERSION_MAJOR/MINOR/PATCH in common/version.h in a pull request: when it is
merged into main, the workflow release.yml builds, tests and publishes the release with the tag v<version>.
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


def version():
    txt = open(os.path.join(ROOT, "common", "version.h"), encoding="utf-8").read()
    parts = []
    for k in ("MAJOR", "MINOR", "PATCH"):
        m = re.search(rf"#define\s+FASTHAZARD_VERSION_{k}\s+(\d+)", txt)
        if not m:
            sys.exit(f"FASTHAZARD_VERSION_{k} is missing in common/version.h")
        parts.append(int(m.group(1)))
    return tuple(parts)


def parse_tag(tag):
    m = re.match(r"^v?(\d+)\.(\d+)\.(\d+)$", tag.strip())
    return tuple(int(x) for x in m.groups()) if m else None


def main():
    v = version()
    s = ".".join(map(str, v))
    args = sys.argv[1:]
    if "--newer-than" in args:
        other = parse_tag(args[args.index("--newer-than") + 1])
        if other is None:
            return 0
        print(f"{s} {'>' if v > other else '<='} {'.'.join(map(str, other))}")
        return 0 if v > other else 1
    if "--github-output" in args:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            f.write(f"version={s}\ntag=v{s}\n")
    print(f"v{s}" if "--tag" in args else s)
    return 0


if __name__ == "__main__":
    sys.exit(main())
