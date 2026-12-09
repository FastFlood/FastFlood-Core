#!/usr/bin/env bash
# FastHazard in the browser on this computer (macOS: double click in Finder, or run it in a terminal): builds it when
# needed, serves it and opens it.   wasm/run.command [toolbox | app]   (see run.py)
cd "$(dirname "$0")" && exec python3 run.py "$@"
