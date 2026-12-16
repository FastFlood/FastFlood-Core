#!/usr/bin/env python3
"""FastHazard in the browser, on this computer: builds it (with Emscripten: what changed since the last build), serves
it cross-origin isolated (the headers threads need) and opens it in the browser.

    python3 wasm/run.py [toolbox | app | all] [--port 8000] [--build build-wasm] [--no-open] [--no-build | --build-only]

    toolbox   the algorithms on a map (wasm/toolbox)
    app       the FastHazard program itself in the page (app/fh)
    all       a page to choose (the default)

run.sh (Linux), run.command (macOS, a double click) and run.bat (Windows) call this, with Emscripten activated when it
is installed in the usual places (tools/wasm/activate_emsdk); android/run builds the page of the app with --build-only.
Any static server works too (the pages make themselves cross-origin isolated with coi-serviceworker.js); this one also
sends the headers itself.
"""
import argparse
import gzip
import http.server
import io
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

    # the large files compressed once (as a web server does): the module of tens of MB is a few times smaller on the
    # wire; brotli when the brotli package is there and the browser takes it, else gzip
    COMPRESS = (".wasm", ".js", ".data", ".db", ".json", ".geojson", ".csv", ".tif")
    _packed = {}
    _lock = threading.Lock()

    def _packed_file(self, path, encoding):
        st = os.stat(path)
        key = (path, st.st_mtime_ns, encoding)
        with Handler._lock:
            if key in Handler._packed:
                return Handler._packed[key]
        raw = open(path, "rb").read()
        if encoding == "br":
            import brotli  # noqa: PLC0415
            data = brotli.compress(raw, quality=5)
        else:
            buf = io.BytesIO()
            with gzip.GzipFile(fileobj=buf, mode="wb", compresslevel=6, mtime=0) as g:
                g.write(raw)
            data = buf.getvalue()
        with Handler._lock:
            Handler._packed = {k: v for k, v in Handler._packed.items() if k[0] != path}
            Handler._packed[key] = data
        return data

    def send_head(self):
        path = self.translate_path(self.path)
        accept = self.headers.get("Accept-Encoding", "")
        if (os.path.isfile(path) and path.endswith(self.COMPRESS) and os.path.getsize(path) > 32 * 1024
                and "range" not in {k.lower() for k in self.headers.keys()}):
            encoding = None
            if "br" in accept:
                try:
                    import brotli  # noqa: F401,PLC0415
                    encoding = "br"
                except ImportError:
                    pass
            if encoding is None and "gzip" in accept:
                encoding = "gzip"
            if encoding:
                data = self._packed_file(path, encoding)
                self.send_response(200)
                self.send_header("Content-Type", self.guess_type(path))
                self.send_header("Content-Encoding", encoding)
                self.send_header("Content-Length", str(len(data)))
                self.send_header("Vary", "Accept-Encoding")
                self.end_headers()
                return io.BytesIO(data)
        return super().send_head()

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def log_message(self, *args):
        pass


def build(build_dir, targets):
    """Configures (once) and builds, with emcmake (the libraries are prebuilt in external/wasm-deps): what changed."""
    emcmake = shutil.which("emcmake")
    if not emcmake:
        sys.exit("Emscripten is not active, and FastHazard for the browser has to be built (in %s).\n"
                 "Install it (https://emscripten.org/docs/getting_started/downloads.html) in %s, or set EMSDK to\n"
                 "where it is, and run this again; the first build takes a while." % (build_dir, os.path.join(os.path.expanduser("~"), "emsdk")))
    for tool in ("cmake", "ninja"):
        if not shutil.which(tool):
            sys.exit("%s is not on the PATH: install it (python -m pip install cmake ninja), and run this again." % tool)
    if not os.path.exists(os.path.join(build_dir, "CMakeCache.txt")):
        subprocess.check_call([emcmake, "cmake", "-S", ROOT, "-B", build_dir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"])
    subprocess.check_call(["cmake", "--build", build_dir, "--target"] + [TARGETS[t][0] for t in targets])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("page", nargs="?", default="all", choices=["toolbox", "app", "all"])
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--build", default=os.path.join(ROOT, "build-wasm"), help="the build folder (default build-wasm)")
    ap.add_argument("--no-open", action="store_true", help="do not open the browser")
    how = ap.add_mutually_exclusive_group()
    how.add_argument("--no-build", action="store_true", help="serve what is built, as it is")
    how.add_argument("--build-only", action="store_true", help="build, and do not serve (android/run does this)")
    a = ap.parse_args()

    out = os.path.join(os.path.abspath(a.build), "wasm")
    wanted = list(TARGETS) if a.page == "all" else [a.page]
    built = all(os.path.exists(os.path.join(out, TARGETS[t][1])) for t in wanted)
    if a.no_build and not built:
        sys.exit("Not built yet in %s: run this without --no-build" % out)
    if not a.no_build:
        if shutil.which("emcmake") or not built or a.build_only:
            build(os.path.abspath(a.build), wanted)
        else:
            print("Emscripten is not active: the build in %s is served as it is" % out)
    if a.build_only:
        return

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
