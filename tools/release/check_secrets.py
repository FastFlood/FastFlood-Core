#!/usr/bin/env python3
# Checks the files of the repository (git ls-files, or a folder) for secrets before they are published:
# API keys after -key, the secrets of the official builds (read from the environment or private/secrets, never written
# here), licence caches, private keys and tokens of common services. Exit code 1 when something is found.
#
#   python tools/release/check_secrets.py              the files tracked by git
#   python tools/release/check_secrets.py <folder>     all files in a folder (for example an export)

import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

PATTERNS = [
    (r"-key\s+[A-Za-z0-9]{32}\b", "an API key after -key"),
    (r"-----BEGIN (RSA |EC |OPENSSH |DSA )?PRIVATE KEY-----", "a private key"),
    (r"\bsk-(ant-)?[A-Za-z0-9_-]{20,}", "an API key of an AI service"),
    (r"\bAKIA[0-9A-Z]{16}\b", "an AWS access key"),
    (r"AccountKey=[A-Za-z0-9+/=]{20,}", "an Azure storage key"),
    (r"\bghp_[A-Za-z0-9]{30,}", "a GitHub token"),
    (r"\bxox[bpas]-[A-Za-z0-9-]{10,}", "a Slack token"),
    (r"AIza[0-9A-Za-z_-]{35}", "a Google API key"),
    (r"\"tokent\"\s*:\s*\"[0-9a-f]{64}\"", "a cached licence reply (tmp.json)"),
]
NAMES = [(r"(^|/)tmp\.json$", "a licence cache"), (r"\.user$", "local IDE settings"), (r"(^|/)cmake/private/", "private build settings"),
         (r"(^|/)private/secrets/", "the secrets of the official builds"),
         (r"^private/", "the private part of the official builds (it belongs in FastFlood-Core-Private)"),
         (r"\.(pem|key|p12|pfx)$", "a key file"), (r"(^|/)\.env$", "an environment file")]


def private_values():
    """The secrets of the official builds, to make sure they are nowhere in the files (never printed)."""
    vals = []
    for name in ("FH_AUTH_MAGIC_KEY", "FH_AUTH_TOKEN_SALT"):
        if os.environ.get(name):
            vals.append(os.environ[name])
    # (the private repository FastFlood-Core-Private: as given, inside this tree, or next to it)
    dirs = [os.environ.get("FH_PRIVATE_DIR", ""), os.path.join(ROOT, "private"), os.path.join(ROOT, "..", "private"),
            os.path.join(ROOT, "..", "FastFlood-Core-Private", "private")]
    cands = [os.path.join(d, "secrets", "authsecrets.cmake") for d in dirs if d] + [os.path.join(ROOT, "cmake", "private", "authsecrets.cmake")]
    for p in cands:
        if not os.path.exists(p):
            continue
        for m in re.finditer(r'set\((FH_AUTH_[A-Z_]+)\s+"([^"]+)"\)', open(p, encoding="utf-8", errors="replace").read()):
            vals.append(m.group(2))
    return [v for v in vals if len(v) >= 12]


def files(folder=None):
    if folder:
        for d, _, fs in os.walk(folder):
            if "/.git" in d.replace("\\", "/"):
                continue
            for f in fs:
                yield os.path.relpath(os.path.join(d, f), folder).replace("\\", "/"), os.path.join(d, f)
    else:
        out = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True).stdout
        for f in out.splitlines():
            yield f, os.path.join(ROOT, f)


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else None
    secrets = private_values()
    problems = 0
    # an export (a folder) must not have the private part of the repository at all
    names = NAMES + ([(r"^private/", "the private part of the repository (official builds only)")] if folder else [])
    for rel, path in files(folder):
        for pat, what in names:
            if re.search(pat, rel):
                print(f"{rel}: {what}")
                problems += 1
        try:
            if os.path.getsize(path) > 20_000_000:
                continue
            data = open(path, "rb").read()
        except OSError:
            continue
        if b"\0" in data[:4096]:
            text = None
        else:
            text = data.decode("utf-8", errors="replace")
        for s in secrets:
            if s.encode() in data:
                print(f"{rel}: contains a secret of the official builds")
                problems += 1
        if text is None:
            continue
        for pat, what in PATTERNS:
            for m in re.finditer(pat, text):
                line = text.count("\n", 0, m.start()) + 1
                print(f"{rel}:{line}: {what}")
                problems += 1
    print(f"{problems} problem(s) found" if problems else "No secrets found")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
