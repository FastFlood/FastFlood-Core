#!/usr/bin/env python3
"""FastHazard in the browser, on this computer: builds it when it is not built yet (with Emscripten, emcmake on the
PATH), serves it cross-origin isolated (the headers threads need) and opens it in the browser.

    python3 wasm/run.py [toolbox | app | all] [--port 8000] [--build build-wasm] [--no-open]

    toolbox   the algorithms on a map (wasm/toolbox)
    app       the FastHazard program itself in the page (app/fh)
    all       a page to choose (the default)

run.sh (Linux), run.command (macOS, a double click) and run.bat (Windows) call this. Any static server works too (the
pages make themselves cross-origin isolated with coi-serviceworker.js); this one also sends the headers itself.
"""
import argparse
import http.server
import os
import shutil
import subprocess
import sys
import threading
import webbrowser

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGETS = {"toolbox": ("fasthazard_web", "toolbox/fasthazard.wasm"), "app": ("fasthazard_app", "app/fasthazard_app.wasm")}


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm",
                      ".js": "text/javascript", ".mjs": "text/javascript", ".data": "application/octet-stream"}

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def log_message(self, *args):
        pass


def build(build_dir, targets):
    """Configures and builds what is missing, with emcmake (the libraries are prebuilt in external/wasm-deps)."""
    emcmake = shutil.which("emcmake")
    if not emcmake:
        sys.exit("FastHazard for the browser is not built in %s, and Emscripten is not on the PATH.\n"
                 "Install it (https://emscripten.org/docs/getting_started/downloads.html), activate it (emsdk_env),\n"
                 "and run this again; the first build takes a while." % build_dir)
    if not os.path.exists(os.path.join(build_dir, "CMakeCache.txt")):
        gen = ["-G", "Ninja"] if shutil.which("ninja") else []
        subprocess.check_call([emcmake, "cmake", "-S", ROOT, "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release"] + gen)
    for t in targets:
        subprocess.check_call(["cmake", "--build", build_dir, "--target", TARGETS[t][0], "--parallel"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("page", nargs="?", default="all", choices=["toolbox", "app", "all"])
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--build", default=os.path.join(ROOT, "build-wasm"), help="the build folder (default build-wasm)")
    ap.add_argument("--no-open", action="store_true", help="do not open the browser")
    a = ap.parse_args()

    out = os.path.join(os.path.abspath(a.build), "wasm")
    wanted = list(TARGETS) if a.page == "all" else [a.page]
    missing = [t for t in wanted if not os.path.exists(os.path.join(out, TARGETS[t][1]))]
    if missing:
        build(os.path.abspath(a.build), missing)

    os.chdir(out)
    url = "http://localhost:%d/%s" % (a.port, "" if a.page == "all" else a.page + "/")
    server = http.server.ThreadingHTTPServer(("", a.port), Handler)
    print("FastHazard in the browser: %s   (Ctrl+C to stop; files from %s)" % (url, out))
    if not a.no_open:
        threading.Timer(0.5, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
