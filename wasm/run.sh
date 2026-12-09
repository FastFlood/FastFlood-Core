#!/usr/bin/env bash
# FastHazard in the browser on this computer (Linux): builds it when needed, serves it and opens it.
#   wasm/run.sh [toolbox | app]      (see run.py)
cd "$(dirname "$0")" && exec python3 run.py "$@"
