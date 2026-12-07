#!/usr/bin/env python3
"""Checks the files tracked by git, for CI (the same rules as tools/git-hooks/pre-commit, on the whole repository):
no private part of the official builds or bundled prebuilt libraries, no secrets or local files, no file larger than
FH_MAX_FILE_KB (1024) unless listed in tools/git-hooks/large-files-allowed.txt; then tools/release/check_secrets.py.
Exit code 1 when something is found."""
import fnmatch
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PRIVATE = ["private/*", "external/lib/*", "external/lib_linux_x86/*", "external/include/*", "external/include_linux/*",
           "external/dist/*", "external/opencv2/*", "wasm/opencv2/*", "wasm/lib_opencv/*"]
SECRET = ["*.pem", "*.key", "*.p12", "*.pfx", ".env", "*/.env", "tmp.json", "*/tmp.json", "*.user"]


def main():
    max_kb = int(os.environ.get("FH_MAX_FILE_KB", "1024"))
    allow_file = os.path.join(ROOT, "tools", "git-hooks", "large-files-allowed.txt")
    allow = []
    if os.path.exists(allow_file):
        allow = [l.strip() for l in open(allow_file, encoding="utf-8") if l.strip() and not l.startswith("#")]
    files = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, text=True).stdout.split("\0")
    bad = 0
    for f in files:
        if not f:
            continue
        if any(fnmatch.fnmatch(f, p) for p in PRIVATE):
            print(f"::error file={f}::belongs in FastFlood-Core-Private, not in the public repository")
            bad += 1
            continue
        if any(fnmatch.fnmatch(f, p) for p in SECRET):
            print(f"::error file={f}::looks like a secret or a local settings file")
            bad += 1
            continue
        p = os.path.join(ROOT, f)
        if os.path.isfile(p):
            kb = os.path.getsize(p) // 1024
            if kb > max_kb and not any(fnmatch.fnmatch(f, a) for a in allow):
                print(f"::error file={f}::{kb} KB, over the limit of {max_kb} KB (generated outputs are not committed; "
                      f"or list it in tools/git-hooks/large-files-allowed.txt)")
                bad += 1
    print(f"{len([x for x in files if x])} files checked, {bad} problem(s)")
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "release", "check_secrets.py")], cwd=ROOT)
    return 1 if (bad or r.returncode) else 0


if __name__ == "__main__":
    sys.exit(main())
