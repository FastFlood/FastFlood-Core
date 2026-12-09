#!/usr/bin/env python3
"""
The versions of the documentation site in one folder (the branch gh-pages, published on GitHub Pages by
docs-publish.yml):

  <site>/main/            the current documentation (the branch main)
  <site>/release-1.2/     a release (the branch release/1.2): stays until it is removed by hand
  <site>/docs-intro/      a preview of new documentation (the branch docs/intro): removed with its branch
  <site>/versions.json    the versions, read by the version menu in the header (MkDocs Material, provider mike)
  <site>/index.html       to main/
  <site>/404.html         an old link (from before the versions, /tools/x/) to the same page in main/

Each version is built by build_site.py --version <folder> --version-title <branch>.

    python3 tools/docs/publish_versions.py --site gh-pages --add build/docs_site/html --version release-1.2 --title release/1.2
    python3 tools/docs/publish_versions.py --site gh-pages --remove docs-intro
"""
import argparse
import json
import re
import shutil
import sys
from pathlib import Path
from urllib.parse import urlparse

# GitHub Pages: a published site of at most 1 GB
LIMIT = 1024 ** 3
SLUG = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*$")


def order(v):
    """main first, then the releases (the newest first), then the previews (by name)."""
    name = v["version"]
    if name == "main":
        return (0, [])
    if name.startswith("release-"):
        # (natural order, newest first: release-1.10 after release-1.9)
        parts = [(0, -int(p), "") if p.isdigit() else (1, 0, p) for p in re.split(r"(\d+)", name[8:]) if p]
        return (1, parts)
    return (2, [(1, 0, name)])


def size(path):
    return sum(f.stat().st_size for f in path.rglob("*") if f.is_file())


def text(n):
    return f"{n / 1024 ** 2:.0f} MB"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--site", required=True, help="the folder of all versions (the content of the branch gh-pages)")
    ap.add_argument("--add", help="the built site of one version (build_site.py --version ... --build: build/docs_site/html)")
    ap.add_argument("--version", help="its folder: main, release-1.2, docs-intro")
    ap.add_argument("--title", help="its name in the version menu (the branch: release/1.2)")
    ap.add_argument("--remove", help="the folder of a version to remove")
    ap.add_argument("--site-url", default="https://fastflood.github.io/FastFlood-Core/", help="the address of the site")
    args = ap.parse_args()

    site = Path(args.site)
    site.mkdir(parents=True, exist_ok=True)
    vfile = site / "versions.json"
    versions = json.loads(vfile.read_text(encoding="utf-8")) if vfile.exists() else []
    # (only the versions that are there: a folder removed by hand leaves the menu too)
    versions = [v for v in versions if (site / v["version"]).is_dir()]

    if args.add:
        if not args.version or not SLUG.match(args.version) or args.version in ("assets", "search"):
            sys.exit(f"--version: a folder name (letters, digits, . _ -), not '{args.version}'")
        if not (Path(args.add) / "index.html").exists():
            sys.exit(f"{args.add}: no index.html (build the site first)")
        dest = site / args.version
        if dest.exists():
            shutil.rmtree(dest)
        shutil.copytree(args.add, dest)
        versions = [v for v in versions if v["version"] != args.version]
        versions.append({"version": args.version, "title": args.title or args.version, "aliases": []})
        print(f"added {args.version} ({args.title or args.version}): {text(size(dest))}")

    if args.remove:
        if not SLUG.match(args.remove) or args.remove == "main":
            sys.exit(f"--remove: not '{args.remove}' (main can not be removed)")
        dest = site / args.remove
        if dest.is_dir():
            shutil.rmtree(dest)
            print(f"removed {args.remove}")
        else:
            print(f"no version {args.remove}: nothing removed")
        versions = [v for v in versions if v["version"] != args.remove]

    versions.sort(key=order)
    vfile.write_text(json.dumps(versions, indent=1) + "\n", encoding="utf-8")

    # (the root of the site: to main, and old links to the same page in main)
    base = urlparse(args.site_url).path.rstrip("/") + "/"
    (site / "index.html").write_text(
        '<!doctype html><html lang="en"><meta charset="utf-8"><title>FastHazard documentation</title>'
        '<meta http-equiv="refresh" content="0; url=main/"><link rel="canonical" href="main/">'
        '<p><a href="main/">The FastHazard documentation</a></p></html>\n', encoding="utf-8")
    (site / "404.html").write_text(f"""<!doctype html>
<html lang="en"><meta charset="utf-8"><title>Page not found - FastHazard documentation</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<body style="font: 16px/1.5 system-ui, sans-serif; max-width: 40em; margin: 4em auto; padding: 0 1em; color: #0E2A4E">
<h1>Page not found</h1>
<p id="text">This page is not in the documentation.</p>
<p><a id="home" href="{base}main/">Go to the documentation</a></p>
<script>
// (a link from before the versions, /tools/x/: the same page in main/; a page missing from a version: its start)
(async () => {{
    const base = {json.dumps(base)};
    if (!location.pathname.startsWith(base)) return;
    const rest = location.pathname.slice(base.length);
    const first = rest.split('/')[0];
    let names = ['main'];
    try {{ names = (await (await fetch(base + 'versions.json')).json()).map((v) => v.version); }} catch (e) {{}}
    if (!names.includes(first)) {{ location.replace(base + 'main/' + rest + location.search + location.hash); return; }}
    document.getElementById('text').textContent = 'This page is not in the documentation of ' + first + '.';
    document.getElementById('home').href = base + first + '/';
}})();
</script>
</body></html>
""", encoding="utf-8")
    (site / ".nojekyll").write_text("", encoding="utf-8")

    total = size(site)
    print("versions: " + ", ".join(f"{v['title']} ({text(size(site / v['version']))})" for v in versions))
    print(f"total: {text(total)} of {text(LIMIT)}")
    if total > LIMIT:
        sys.exit("The site is larger than GitHub Pages allows (1 GB): remove old versions "
                 "(Actions > docs-publish > Run workflow, with the folder of the version).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
