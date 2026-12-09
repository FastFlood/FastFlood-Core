#!/usr/bin/env python3
"""The examples of the page: every script of the documentation that runs on the example data (data/docs/*.json, the
examples "On the example data" that the test DocImages made, and the hand-written ones of the scripting guide), with
the title, kind (tool or function) and picture of its page.

    python wasm/examples.py data/docs build-wasm/wasm/web/examples.json
"""
import glob
import json
import os
import sys

# the functions that need the window of the program or the network: not in the page
SKIP = ("MapShow", "MapLive", "MapExport", "DataFetch", "DataSourceDownload", "Download", "SimulationStart", "RunHazard")


def main():
    docs, out = sys.argv[1], sys.argv[2]
    examples = []
    for f in sorted(glob.glob(os.path.join(docs, "*.json"))):
        with open(f, encoding="utf-8") as h:
            d = json.load(h)
        for e in d.get("entries", []):
            for ex in e.get("examples") or []:
                code = ex.get("code", "")
                if ex.get("title") != "On the example data" or not code.strip():
                    continue
                if any(s + "(" in code for s in SKIP):
                    continue
                image = next((s.get("image") for s in e.get("sections") or [] if s.get("image")), None)
                key = e.get("key", "")
                examples.append({"key": key, "title": e.get("title") or key,
                                 "kind": e.get("kind", ""),
                                 "code": code, "image": image})
    examples.sort(key=lambda x: (x["kind"], x["title"].lower()))
    with open(out, "w", encoding="utf-8") as h:
        json.dump(examples, h, ensure_ascii=False)
    print(f"{len(examples)} examples -> {out}")


if __name__ == "__main__":
    main()
