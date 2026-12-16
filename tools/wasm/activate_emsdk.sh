# Emscripten for this shell, when it is not active yet (to source: wasm/run.sh, run.command and android/run.sh do):
# emsdk_env.sh of the emsdk in EMSDK, in ~/emsdk, or next to FastFlood-Core (../emsdk).
if ! command -v emcmake >/dev/null 2>&1; then
  for fh_emsdk in "${EMSDK:-}" "$HOME/emsdk" "$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/../../.." && pwd)/emsdk"; do
    if [ -n "$fh_emsdk" ] && [ -f "$fh_emsdk/emsdk_env.sh" ]; then
      # shellcheck disable=SC1091
      source "$fh_emsdk/emsdk_env.sh" >/dev/null 2>&1
      break
    fi
  done
  unset fh_emsdk
fi
