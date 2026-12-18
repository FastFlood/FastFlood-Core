#!/usr/bin/env bash
# The libraries for WebAssembly built in WSL (Linux in Windows), for wasm\deps\build_deps.bat: the Emscripten of the
# version given (its own emsdk in ~/.fasthazard/emsdk), the libraries in ~/.fasthazard/wasm-deps/<version> (on the
# disk of Linux: much faster than in a Windows folder; a second run builds only what is missing), then copied into
# external/wasm-deps (Emscripten 3) or external/wasm-deps-em<major> (package_deps.sh).
#   wasm/deps/build_deps_wsl.sh <emscripten version>
set -euo pipefail
EMV="${1:?the version of Emscripten, such as 7.0.5}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"

# the tools of the build (once; apt asks for the password of Linux)
missing=""
for t in git python3 cmake ninja curl xz unzip make perl sqlite3; do command -v "$t" >/dev/null || missing="$missing $t"; done
if [ -n "$missing" ]; then
    echo "installing the tools of the build:$missing"
    sudo apt-get update
    sudo apt-get install -y git python3 cmake ninja-build curl xz-utils unzip make perl sqlite3
fi

# Emscripten of that version
EMSDK_DIR="$HOME/.fasthazard/emsdk"
if [ ! -d "$EMSDK_DIR" ]; then
    mkdir -p "$(dirname "$EMSDK_DIR")"
    git clone --depth 1 https://github.com/emscripten-core/emsdk "$EMSDK_DIR"
fi
(cd "$EMSDK_DIR" && git pull -q --ff-only || true)
(cd "$EMSDK_DIR" && ./emsdk install "$EMV" && ./emsdk activate "$EMV" >/dev/null)
# shellcheck disable=SC1091
source "$EMSDK_DIR/emsdk_env.sh" >/dev/null 2>&1
echo "Emscripten: $(emcc -dumpversion)"

PREFIX="$HOME/.fasthazard/wasm-deps/$EMV"
bash "$ROOT/wasm/deps/build_deps.sh" "$PREFIX"
bash "$ROOT/wasm/deps/package_deps.sh" "$PREFIX"
