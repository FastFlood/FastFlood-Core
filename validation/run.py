"""
Validate the FastHazard models.

    python run.py                      all cases
    python run.py hail                 the cases of one hazard
    python run.py hail/01 tsunami/05   single cases (the first letters are enough)
    python run.py --list               what there is

Results go to results/: RESULTS.md, a page per hazard, figures and numbers.
"""

import argparse
import importlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from ffval import ROOT, all_cases, example  # noqa: E402
from ffval.report import keep, write_reports  # noqa: E402

for file in sorted((ROOT / "cases").glob("*.py")):
    importlib.import_module(f"cases.{file.stem}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cases", nargs="*", help="hazards or cases")
    p.add_argument("--list", action="store_true", help="show the cases and stop")
    a = p.parse_args()
    chosen = [c for c in all_cases() if not a.cases or any(c.key.startswith(k) for k in a.cases)]
    if not chosen:
        p.error("no such case; see --list")
    if a.list:
        for c in chosen:
            print(f"{c.key:42} {c.title}  (about {c.minutes:g} min)")
        return 0
    failed = 0
    for c in chosen:
        print(f"{c.key}: {c.title}", flush=True)
        example.start()
        out = c.execute()
        keep(c, out)
        if out["status"] != "error":
            example.write(c)
        failed += out["status"] == "error"
        for k in out["result"].checks:
            mark = "  " if not k.limit else "ok" if k.ok else "NO"
            print(f"    {mark} {k.name}: {k.model:.4g} {k.unit}" + (f" (reference {k.reference:.4g})" if k.reference is not None else "") + (f", {k.limit}" if k.limit else ""))
        print(f"    {out['status']} in {out['seconds']} s", flush=True)
    example.end()
    write_reports()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
