#!/usr/bin/env python3
"""
Backtraces of the tests that crashed in the last ctest run (CI diagnostics, Linux).

Reads build/Testing/Temporary/LastTestsFailed.log, takes the command, the working directory and the environment of each
failed test from `ctest --show-only=json-v1`, and runs it once more under gdb, which prints the backtrace of every
thread when the test crashes (also on a crash at exit, after the test itself passed). Always exits 0: the test step
has already failed, this only adds information to the log.

    python3 tools/ci/backtrace.py build [label regex]
"""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


def main():
    build = Path(sys.argv[1] if len(sys.argv) > 1 else "build").resolve()
    label = sys.argv[2] if len(sys.argv) > 2 else ""
    failed_log = build / "Testing" / "Temporary" / "LastTestsFailed.log"
    if not failed_log.exists():
        print("no failed tests")
        return 0
    gdb = shutil.which("gdb")
    if gdb is None:
        print("gdb not found: no backtraces")
        return 0
    failed = []
    for line in failed_log.read_text(encoding="utf-8", errors="replace").splitlines():
        if ":" in line:
            failed.append(line.split(":", 1)[1].strip())
    cmd = ["ctest", "--test-dir", str(build), "--show-only=json-v1"] + (["-L", label] if label else [])
    tests = {t["name"]: t for t in json.loads(subprocess.run(cmd, capture_output=True, text=True).stdout).get("tests", [])}
    for name in failed[:5]:
        t = tests.get(name)
        if not t or not t.get("command"):
            print(f"::warning::no command for the failed test {name}")
            continue
        env, cwd = dict(os.environ), str(build)
        for p in t.get("properties", []):
            if p.get("name") == "ENVIRONMENT":
                for kv in p.get("value", []):
                    k, _, v = kv.partition("=")
                    env[k] = v
            elif p.get("name") == "WORKING_DIRECTORY":
                cwd = p.get("value") or cwd
        print(f"::group::backtrace of {name}")
        gcmd = [gdb, "-q", "-batch", "-nx", "-ex", "set pagination off", "-ex", "run",
                "-ex", "thread apply all bt 40", "--args"] + t["command"]
        try:
            r = subprocess.run(gcmd, cwd=cwd, env=env, capture_output=True, text=True, timeout=600)
            print(r.stdout[-60000:])
            print(r.stderr[-5000:])
        except subprocess.TimeoutExpired:
            print("gdb: timeout")
        print("::endgroup::")
    return 0


if __name__ == "__main__":
    sys.exit(main())
