#!/usr/bin/env bash
# FastHazard in the browser on this computer (macOS: double click in Finder, or run it in a terminal): builds what
# changed (Emscripten, from where it is installed: tools/wasm/activate_emsdk.sh), serves it and opens it.
#   wasm/run.command [toolbox | app] [--no-build | --build-only] [--port 8000]   (see run.py)
cd "$(dirname "$0")" || exit 1
source ../tools/wasm/activate_emsdk.sh
exec python3 run.py "$@"
