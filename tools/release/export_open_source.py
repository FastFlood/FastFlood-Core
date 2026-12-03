#!/usr/bin/env python3
# Makes the open-source release of the repository: a clean copy of the files tracked by git (no history, so no
# secrets of earlier versions), without the private part (private/: licence check, secrets, server programs,
# installers and branding, prebuilt WebAssembly), backup and scratch files, checked for secrets. The copy builds as a
# community build; with private/ in place the build is the same as before the split.
#
#   python tools/release/export_open_source.py <target folder>
#
# Then: cd <target folder> && git init && git add . && git commit -m "FastHazard <version>"

import fnmatch
import os
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# files and folders that are not published (glob patterns on the path relative to the repository)
EXCLUDE = [
    "private/*", ".github/workflows/packages.yml", "cmake/private/*", "*/tmp.json", "tmp.json", "*.user", "*.obj", "*.o", "*.orig", "*.bak", "*.before_*", "*.orig_*",
    "*.R1_*", "__pycache__/*", "*/__pycache__/*", "scratch/*", "temp.py", "test_plot.png", "changelist.txt",
    "*_old.png", "external/dist/fastflood", "build/*", "cmake-build-*/*", "*.pem", "*.key", ".env",
]


def excluded(rel):
    return any(fnmatch.fnmatch(rel, p) for p in EXCLUDE)


def main():
    if len(sys.argv) < 2:
        print(__doc__ or "usage: export_open_source.py <target folder>")
        return 2
    target = os.path.abspath(sys.argv[1])
    if os.path.exists(target) and os.listdir(target):
        print(f"{target} is not empty")
        return 2
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True).stdout.splitlines()
    n = 0
    skipped = []
    for rel in tracked:
        if excluded(rel):
            skipped.append(rel)
            continue
        src = os.path.join(ROOT, rel)
        if not os.path.isfile(src):
            continue
        dst = os.path.join(target, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(src, dst)
        n += 1
    print(f"{n} files exported to {target}, {len(skipped)} left out:")
    for s in skipped:
        print("  " + s)
    check = os.path.join(ROOT, "tools", "release", "check_secrets.py")
    return subprocess.run([sys.executable, check, target]).returncode


if __name__ == "__main__":
    sys.exit(main())
