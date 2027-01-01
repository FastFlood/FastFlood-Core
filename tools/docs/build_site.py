#!/usr/bin/env python3
"""
The documentation site of FastHazard (MkDocs Material, GitHub Pages), generated from the sources of the repository.

One source for the help in the application and for the site:
  data/docs/*.json            topics, hazard models, tools, script functions and types (also the help of the program)
  data/docs/images/           the example pictures of the tools (test_docimages.cc)
  tools.json (optional)       every tool with its category, parameters and outputs, written by the test suite
                              (ToolDocsSuite.AllToolsAreDescribed: <build>/test_output/tool_docs/tools.json)
  documentation/cli/*.md      the command line programs
  *.md, documentation/*.md    architecture, building, contributing, the style guide, security, ...
  the headers and sources     the code map (the first comment of every file)
  documentation/site/         the theme in the house style, the home page and the MkDocs configuration

    python3 tools/docs/build_site.py                                    # the pages in build/docs_site/src
    python3 tools/docs/build_site.py --tools-json build/test_output/tool_docs/tools.json --build
    python3 tools/docs/build_site.py --build --api build/docs_api/html  # with the API reference of Doxygen

--build runs mkdocs (pip install mkdocs-material) into build/docs_site/html; --strict fails on warnings (broken links).
--version builds one version of the published site (main, a release branch, a preview of the documentation), with the
version menu in the header; tools/docs/publish_versions.py puts the versions together (see docs.yml).
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SITE = ROOT / "documentation" / "site"
REPO_URL = "https://github.com/FastFlood/FastFlood-Core"
REF = "main"   # the branch the links to the source point to (--ref)
FASTFLOOD = "https://www.fastflood.org"   # the website of FastFlood (only the root: the site is being rebuilt)
ONLINE = f"[www.fastflood.org]({FASTFLOOD})"
SITE_URL = "https://fastflood.github.io/FastFlood-Core/"
MODULES = ["common", "util", "math", "geospatial", "io", "algorithms", "model", "web", "scripting", "visualization", "app"]
MODULE_TEXT = {
    "common": "Shared building blocks: objects and references, the registries of tools and data, threads, settings.",
    "util": "Utilities: strings, files, time, serialization, platform functions.",
    "math": "Mathematics: vectors, matrices, statistics, distributions, splines.",
    "geospatial": "Geospatial data: rasters (GeoMap), vectors (shapes), projections, map algebra.",
    "io": "Reading and writing data: GDAL rasters and vectors, tables, formats.",
    "algorithms": "Algorithms on grids and shapes: hydrology, terrain, interpolation, flow, classification.",
    "model": "The hazard models: FastFlood, FullFlood (dynamic), wind, heat, landslide and the others, and their data.",
    "web": "Web services: tiles, downloads, servers, online data.",
    "scripting": "The scripting language (AngelScript): the engine and the functions and types it offers.",
    "visualization": "The application: map, layers, tools, the interface and its panels.",
    "app": "The programs: the application, the command line programs and their options.",
}
# repository files that are pages of the site (the links between them become links between the pages)
REPO_PAGES = {
    "README.md": "develop/overview.md",
    "ARCHITECTURE.md": "develop/architecture.md",
    "CONTRIBUTING.md": "develop/contributing.md",
    "styleguide.md": "develop/styleguide.md",
    "documentation/community-build.md": "develop/build.md",
    "documentation/adding-a-tool.md": "develop/adding-a-tool.md",
    "documentation/rendering-and-gpu.md": "develop/rendering-and-gpu.md",
    "documentation/dynamic-models.md": "develop/dynamic-models.md",
    "documentation/tsunami.md": "develop/tsunami.md",
    "documentation/structures.md": "develop/structures.md",
    "SECURITY.md": "develop/security.md",
    "CODE_OF_CONDUCT.md": "develop/code-of-conduct.md",
    "CONTRIBUTORS.md": "develop/contributors.md",
    "THIRD_PARTY_NOTICES.md": "develop/third-party.md",
}
# the validation (its reports are written by validation/run.py), with a page for every hazard: see build_validation
VALIDATION_PAGES = {
    "validation/README.md": "validation/index.md",
    "validation/results/RESULTS.md": "validation/results.md",
    "validation/results/OPEN.md": "validation/open.md",
    "validation/FIXES.md": "validation/repairs.md",
    "validation/examples/README.md": "validation/examples.md",
    "validation/data/README.md": "validation/data.md",
}
# folders of images that are copied into the site
IMAGE_FOLDERS = {
    "documentation/image/": "assets/doc-images/",
    "validation/results/": "assets/validation/",
}
DEV_TITLES = {
    "develop/overview.md": "Overview",
    "develop/build.md": "Building from source",
    "develop/architecture.md": "Architecture",
    "develop/code-map.md": "Code map",
    "develop/adding-a-tool.md": "Adding a tool",
    "develop/rendering-and-gpu.md": "Rendering and the GPU",
    "develop/dynamic-models.md": "Dynamic models",
    "develop/tsunami.md": "Tsunami",
    "develop/structures.md": "Structures and their loads",
    "develop/api.md": "API reference",
    "develop/styleguide.md": "Style guide",
    "develop/contributing.md": "Contributing",
    "develop/security.md": "Security",
    "develop/code-of-conduct.md": "Code of conduct",
    "develop/contributors.md": "Contributors",
    "develop/third-party.md": "Third-party notices",
}


# ----------------------------------------------------------------------------------------------------------- text
def esc(text):
    """Plain text of the documentation as markdown: characters that markdown (or the math extension) would read as
    markup are escaped."""
    if not text:
        return ""
    text = str(text).replace("\\", "\\\\")
    for ch in "*_[]<>|$`#":
        text = text.replace(ch, "\\" + ch)
    return text


def slug(key):
    """The file name of a page for a key (topic:getting-started -> getting-started, a tool keeps its id)."""
    s = key.split(":", 1)[1] if ":" in key else key
    return re.sub(r"[^A-Za-z0-9_.-]+", "-", s).strip("-") or "page"


def rel(target, source):
    """A link from the page source to the page target (both paths in the docs folder)."""
    return os.path.relpath(target, os.path.dirname(source)).replace("\\", "/")


def read(path):
    return path.read_text(encoding="utf-8") if path.exists() else ""


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


# ----------------------------------------------------------------------------------------------------------- inputs
def load_entries():
    entries = []
    for f in sorted((ROOT / "data" / "docs").glob("*.json")):
        for e in json.loads(f.read_text(encoding="utf-8")).get("entries", []):
            e["_file"] = f.name
            entries.append(e)
    return entries


def page_of(e):
    k = e.get("kind")
    if k == "topic":
        return "start.md" if e["key"] == "topic:getting-started" else f"guides/{slug(e['key'])}.md"
    if k == "hazard":
        return f"hazards/{slug(e['key'])}.md"
    if k == "tool":
        return f"tools/{slug(e['key'])}.md"
    return f"scripting/{slug(e['key'])}.md"         # functions and types


# ----------------------------------------------------------------------------------------------------------- pages
class Builder:
    def __init__(self, out, tools_json=None, api_url=None):
        self.out = out
        self.src = out / "src"
        self.entries = load_entries()
        self.tools = {}
        if tools_json:
            for t in json.loads(Path(tools_json).read_text(encoding="utf-8")):
                self.tools[t["id"]] = t
        self.api_url = api_url
        self.playground = False             # the page in the browser (wasm/) is part of the site
        self.playground_app = False         # with the full program (playground/app/)
        self.playground_toolbox = ""        # the folder of the toolbox in playground/ ("toolbox/", or "" for the old layout)
        self.version = None                 # the folder of this version of the site (--version), with its menu
        self.version_title = None
        self.pages = {}                     # key -> page path
        for e in self.entries:
            self.pages[e["key"]] = page_of(e)
        for tid in self.tools:              # tools without a written page get one from tools.json
            self.pages.setdefault(tid, f"tools/{slug(tid)}.md")
        self.cli = {}
        self.nav = {}
        # the hazards of the validation, in the order of its results
        self.validated = re.findall(r"\]\((\w+)/README\.md\)", read(ROOT / "validation" / "results" / "RESULTS.md"))
        self.repo_pages = {**REPO_PAGES, **VALIDATION_PAGES,
                           **{f"validation/results/{h}/README.md": f"validation/{h}.md" for h in self.validated}}

    # --- links
    def link(self, key, from_page, label=None):
        label = label or self.title_of(key)
        if key in self.pages:
            return f"[{esc(label)}]({rel(self.pages[key], from_page)})"
        return f"`{key}`"

    def title_of(self, key):
        for e in self.entries:
            if e["key"] == key:
                return e.get("title") or key
        t = self.tools.get(key)
        return (t or {}).get("name") or key

    # --- one entry
    def render(self, e):
        page = self.pages[e["key"]]
        tool = self.tools.get(e["key"]) if e.get("kind") in ("tool", None) else None
        L = [f"# {esc(e.get('title') or e['key'])}", ""]
        chips = []
        if e.get("badge"):
            chips.append(f'<span class="fh-chip fh-chip--accent">{esc(e["badge"])}</span>')
        if tool and tool.get("category"):
            chips.append(f'<span class="fh-chip">{esc(tool["category"].replace("/", " / "))}</span>')
        if e.get("kind") in ("function", "type"):
            chips.append(f'<span class="fh-chip">Script {e["kind"]}</span>')
        if tool:
            chips.append(f'<span class="fh-chip">Tool <code>{esc(tool["id"])}</code></span>')
        if chips:
            L += [" ".join(chips), ""]
        lead = e.get("subtitle") or e.get("summary") or (tool or {}).get("description")
        if lead:
            L += [esc(lead), "{ .fh-lead }", ""]
        if e.get("subtitle") and e.get("summary"):
            L += [esc(e["summary"]), ""]
        elif tool and e.get("summary") and tool.get("description") and tool["description"] != e.get("summary"):
            L += [esc(tool["description"]), ""]
        if e.get("kind") == "hazard":
            L += [f'!!! tip "Online"', f"    Run this model for any area in your browser at {ONLINE}, or with the "
                  "application, a script or its command line program below.", ""]
        if e["key"] == "topic:getting-started":
            L += [f'!!! tip "FastFlood online"', f"    The models also run in the browser, without installing anything: "
                  f"{ONLINE}.", ""]
        for s in e.get("sections") or []:
            L += self.section(s, page)
        if tool:
            L += self.tool_tables(tool)
        ex = e.get("examples") or []
        if ex:
            L += ["## Examples" if len(ex) > 1 else "## Example", ""]
            for x in ex:
                if x.get("title") and len(ex) > 1:
                    L += [f"### {esc(x['title'])}", ""]
                elif x.get("title"):
                    L += [f"*{esc(x['title'])}*", ""]
                if x.get("text"):
                    L += [esc(x["text"]), ""]
                lang = {"cli": "bash", "python": "python", "bash": "bash"}.get(x.get("language", ""), "cpp")
                L += [f"```{lang}", x.get("code", "").rstrip(), "```", ""]
        if e.get("links"):
            L += ["## Further reading", ""]
            L += [f"- [{esc(l.get('title') or l['url'])}]({l['url']})" for l in e["links"] if l.get("url")]
            L.append("")
        if e.get("kind") == "hazard" and e["key"] in self.cli_for_hazard:
            name = self.cli_for_hazard[e["key"]]
            L += ["## Command line program", "",
                  f"The model as a program for batch runs and servers: [{name}]({rel(f'cli/{name}.md', page)}). "
                  f"Online: {ONLINE}.", ""]
        if e.get("see_also"):
            L += ["## See also", "", " · ".join(self.link(k, page) for k in e["see_also"]), ""]
        return "\n".join(L)

    def section(self, s, page):
        L = []
        if s.get("header"):
            L += [f"## {esc(s['header'])}", ""]
        if s.get("text") and s.get("preformatted"):
            L += ["```text", s["text"].rstrip(), "```", ""]
        elif s.get("text"):
            L += [esc(s["text"]), ""]
        if s.get("image"):
            img = f"assets/docs-images/{s['image']}"
            L += [f"![{esc(s.get('header') or 'Example')}]({rel(img, page)}){{ .fh-example loading=lazy }}", ""]
        for it in s.get("items") or []:
            title = f"**{esc(it['title'])}**" if it.get("title") else ""
            text = esc(it.get("text", ""))
            L += [f"- {title}{' — ' if title and text else ''}{text}"]
            if it.get("code"):
                L += ["", f"    `{it['code'].replace('`', '')}`", ""]
        if s.get("items"):
            L.append("")
        tbl = s.get("table")
        if tbl and tbl.get("columns"):
            L += ["| " + " | ".join(esc(c) for c in tbl["columns"]) + " |",
                  "|" + "---|" * len(tbl["columns"])]
            L += ["| " + " | ".join(esc(c) for c in row) + " |" for row in tbl.get("rows", [])]
            L.append("")
        return L

    def tool_tables(self, t):
        L = []
        if t.get("params"):
            L += ["## Parameters", "", "| Name | Type | Default | Description |", "|---|---|---|---|"]
            for p in t["params"]:
                typ = p.get("type", "")
                if p.get("data_type"):
                    typ += f" ({p['data_type']})"
                desc = esc(p.get("description", ""))
                extra = []
                if p.get("unit"):
                    extra.append(f"unit: {esc(p['unit'])}")
                if p.get("choices"):
                    extra.append("one of: " + ", ".join(f"`{c}`" for c in p["choices"]))
                if (p.get("min") or p.get("max")) and p.get("type") in ("number", "integer"):
                    extra.append(f"range {p.get('min'):g} to {p.get('max'):g}")
                flags = [w for w, on in (("optional", p.get("optional")), ("advanced", p.get("advanced"))) if on]
                if flags:
                    extra.append(", ".join(flags))
                if extra:
                    desc += " <br><small>" + "; ".join(extra) + "</small>"
                dv = str(p.get("default", ""))
                if p.get("type") in ("number", "integer"):
                    try:
                        dv = f"{float(dv):g}"       # (tools.json has 6 decimals: 2.000000 -> 2)
                    except ValueError:
                        pass
                default = f"`{dv}`" if dv != "" else ""
                L.append(f"| `{p['name']}` | {esc(typ)} | {default} | {desc} |")
            L.append("")
        if t.get("outputs"):
            L += ["## Outputs", "", "| Name | Type | Description |", "|---|---|---|"]
            L += [f"| `{o['name']}` | {esc(o.get('type', ''))} | {esc(o.get('description', ''))} |" for o in t["outputs"]]
            L.append("")
        return L

    # --- the sections of the site
    def build(self):
        if self.src.exists():
            shutil.rmtree(self.src)
        self.src.mkdir(parents=True)
        shutil.copytree(SITE / "assets", self.src / "assets")
        shutil.copy2(SITE / "index.md", self.src / "index.md")
        if self.playground:
            self.browser_page()
        img = ROOT / "data" / "docs" / "images"
        if img.exists():
            shutil.copytree(img, self.src / "assets" / "docs-images")
        self.build_cli()
        topics = [e for e in self.entries if e.get("kind") == "topic"]
        hazards = [e for e in self.entries if e.get("kind") == "hazard"]
        tools = [e for e in self.entries if e.get("kind") == "tool"]
        script = [e for e in self.entries if e.get("kind") in ("function", "type")]
        for e in self.entries:
            write(self.src / self.pages[e["key"]], self.render(e))
        documented = {e["key"] for e in tools}
        for tid, t in self.tools.items():        # the tools without a written page
            if tid not in documented:
                write(self.src / self.pages[tid], self.render({"key": tid, "kind": "tool", "title": t.get("name") or tid}))
        self.nav = [
            {"Home": "index.md"},
            {"Getting started": "start.md"},
            {"Guides": self.index_page("guides/index.md", "Guides", "How to work with FastHazard, by subject.",
                                       [t for t in topics if t["key"] != "topic:getting-started"])},
            {"Hazard models": self.index_page("hazards/index.md", "Hazard models",
                                              "The models: what they compute, the data they use, their equations and options. All of them "
                                              f"also run online, for any area, at {ONLINE}.",
                                              hazards, sort=False)},
            {"Tools": self.tools_index(tools)},
            {"Scripting": self.index_page("scripting/index.md", "Scripting",
                                          "The functions and types of the scripting language (AngelScript). Every tool is "
                                          "also a script function; see the guide [Scripts](../guides/scripts.md).",
                                          script)},
            {"Command line": self.cli_nav()},
            {"Validation": self.build_validation()},
            {"For developers": self.build_develop()},
        ] + ([{"In the browser": "browser.md"}] if self.playground else []) + [
            {"www.fastflood.org": FASTFLOOD},
        ]
        self.write_config()
        n_tools = len(set(self.tools) | documented)
        print(f"pages: {len(topics)} topics, {len(hazards)} hazards, {n_tools} tools "
              f"({len(self.tools)} with parameters from tools.json), {len(script)} script functions and types, "
              f"{len(self.cli)} command line programs -> {self.src}")

    def browser_page(self):
        """The page about FastHazard in the browser (wasm/, published in playground/), and its card on the home page."""
        tb = "../playground/" + self.playground_toolbox
        buttons = []
        if self.playground_app:
            buttons.append('<a class="md-button md-button--primary" href="../playground/app/">Open the full program in the browser</a>')
        buttons.append(f'<a class="md-button{"" if self.playground_app else " md-button--primary"}" href="{tb}">Open the toolbox in the browser</a>')
        app_text = ([
            "## The full program", "",
            "The FastHazard program itself, compiled to WebAssembly: its window is drawn in the page (WebGL 2), with the "
            "map, the layers, the tools, the scripts, the forms of the hazard models and the example data. It runs on your "
            "computer, on all its cores; your files stay on your computer. It is a larger download than the toolbox and "
            "needs a recent browser (Chrome, Edge, Firefox or Safari 17 or newer).", "",
            "In the browser the hazard models (FastFlood, FastWind, ...) can not start as programs of their own: their forms "
            f"are there, and they run at {ONLINE} or in the program on your computer. The downloads of the global datasets "
            "need an access key of FastFlood.", ""] if self.playground_app else [])
        write(self.src / "browser.md", "\n".join([
            "# FastHazard in the browser", "",
            " ".join(buttons), "",
        ] + app_text + [
            "## The toolbox", "",
            "A viewer with the tools and the scripting language of FastHazard, compiled to WebAssembly: they run on "
            "your computer, in the page, on all its cores. Add the example data, open or drop your own rasters and "
            "vectors (GeoTIFF, COG, GeoJSON, GeoPackage, shapefiles, also zipped) or files on the web, run tools and "
            "scripts with their progress, and export the results as GeoTIFF, cloud optimized GeoTIFF, GeoPackage, "
            "GeoJSON or a zipped shapefile. Your files stay on your computer.", "",
            "Every example of these pages that runs on the example data is in its list of examples. The hazard models "
            f"with the data of the whole world run at {ONLINE}.", "",
            "How it is built (Emscripten, threads, the calls of scripts to C++): "
            f"[wasm/README.md]({REPO_URL}/blob/{REF}/wasm/README.md).", ""]))
        idx = self.src / "index.md"
        text = idx.read_text(encoding="utf-8")
        target = "playground/app/" if self.playground_app else "playground/" + self.playground_toolbox
        what = "The full program and the toolbox, on your own data." if self.playground_app else "A viewer with the tools and scripts, on your own data."
        card = (f'  <a class="fh-card" href="{target}"><img src="assets/images/icon_chart.svg" alt=""><strong>In the browser</strong>'
                f'<span>{what}</span></a>\n')
        i = text.find('<div class="fh-cards">')
        if i >= 0:
            j = text.find("\n", i) + 1
            idx.write_text(text[:j] + card + text[j:], encoding="utf-8")

    def index_page(self, path, title, text, entries, sort=True):
        if sort:
            entries = sorted(entries, key=lambda e: (e.get("title") or e["key"]).lower())
        L = [f"# {title}", "", text, "", '<dl class="fh-index" markdown>']
        for e in entries:
            L += ["", f"<dt markdown>{self.link(e['key'], path)}</dt>",
                  f"<dd markdown>{esc(e.get('subtitle') or e.get('summary') or '')}</dd>"]
        L += ["", "</dl>", ""]
        write(self.src / path, "\n".join(L))
        return [path] + [self.pages[e["key"]] for e in entries]

    def tools_index(self, tools):
        path = "tools/index.md"
        keys = sorted(set(self.tools) | {e["key"] for e in tools}, key=str.lower)
        summary = {e["key"]: e.get("summary") for e in tools}
        by_cat = defaultdict(list)
        for k in keys:
            cat = (self.tools.get(k) or {}).get("category") or "Other"
            by_cat[cat].append(k)
        L = ["# Tools", "",
             "Every tool works on maps, vectors and tables, in the application (Tools), in scripts (as a function of "
             "the same name) and in parallel or on large rasters. Each page has the parameters, the outputs and, for "
             "most tools, an example with its picture. The hazard models themselves run online at " + ONLINE + ".", ""]
        if not self.tools:
            L += ['!!! note "Parameters"', "    This build of the documentation has no tools.json (the list of the "
                  "tools of the program); the parameters and categories are missing.", ""]
        nav = [path]
        for cat in sorted(by_cat, key=lambda c: (c == "Other", c.lower())):
            L += [f"## {esc(cat.replace('/', ' / '))}", "", '<dl class="fh-index" markdown>']
            for k in by_cat[cat]:
                d = summary.get(k) or (self.tools.get(k) or {}).get("description", "")
                L += ["", f"<dt markdown>{self.link(k, path)}</dt>", f"<dd markdown>{esc(d)}</dd>"]
            L += ["", "</dl>", ""]
        write(self.src / path, "\n".join(L))
        # the navigation: by the first part of the category
        groups = defaultdict(list)
        for cat, ks in by_cat.items():
            groups[cat.split("/")[0]].extend(ks)
        for g in sorted(groups, key=lambda c: (c == "Other", c.lower())):
            nav.append({g: [self.pages[k] for k in sorted(groups[g], key=lambda k: self.title_of(k).lower())]})
        return nav

    # --- command line programs
    def build_cli(self):
        self.cli_for_hazard = {}
        names = {}
        for f in sorted((ROOT / "documentation" / "cli").glob("*.md")):
            text = f.read_text(encoding="utf-8")
            text = "\n".join(l for l in text.splitlines() if "FastHazard Logo" not in l)   # (the header has the logo)
            # (the house icon of the model: a small picture beside the title)
            text = re.sub(r"^!\[([^\]]*?) Logo\]\(([^)]+)\)\s*$", r"![\1](\2){ .fh-icon }", text, flags=re.M)
            text = re.sub(r"^# (.*) CLI Documentation\s*$", r"# \1", text, count=1, flags=re.M)
            # (links to the documents of the repository: to their pages, else to GitHub)
            text = self.fix_links(text, f"cli/{f.name}", f"documentation/cli/{f.name}")
            write(self.src / "cli" / f.name, github_markdown(text))
            self.cli[f.stem] = f"cli/{f.name}"
            names[f.stem] = f.stem
        img = ROOT / "documentation" / "image"
        if img.exists():
            shutil.copytree(img, self.src / "assets" / "doc-images", dirs_exist_ok=True)
        for e in self.entries:          # hazard:flood -> fastflood, by the title of the hazard page
            if e.get("kind") == "hazard":
                n = (e.get("title") or "").lower().replace(" ", "")
                if n in names:
                    self.cli_for_hazard[e["key"]] = n

    def cli_nav(self):
        path = "cli/index.md"
        L = ["# Command line programs", "",
             "Each hazard model is also a program, for batch runs, servers and other software. They download their "
             "data (with an API key of FastHazard), or take your own; `-help` lists every option. The same models run "
             f"in the browser at {ONLINE}.", ""]
        for name, p in self.cli.items():
            L.append(f"- [{name}]({rel(p, path)})")
        L.append("")
        write(self.src / path, "\n".join(L))
        return [path] + list(self.cli.values())

    # --- developers
    def fix_links(self, text, page, source):
        """Links and images of a repository document: to another document that is a page, to that page; an image of
        IMAGE_FOLDERS, to its copy in the site; to other files, to the file on GitHub. The text of a link can be an
        image."""
        base = Path(source).parent
        image = r"!\[[^\]]*\]\([^)\s]+\)"

        def repl(m):
            bang, label, url = m.groups()
            label = re.sub(link, repl, label)
            if re.match(r"^(https?:|mailto:|#)", url):
                return f"{bang}[{label}]({url})"
            path, _, frag = url.partition("#")
            target = os.path.normpath(base / path).replace("\\", "/")
            if bang:
                copy = next((site + target[len(folder):] for folder, site in IMAGE_FOLDERS.items() if target.startswith(folder)), None)
                return f"![{label}]({rel(copy, page) if copy else f'{REPO_URL}/raw/{REF}/{target}'})"
            if target in self.repo_pages:
                return f"[{label}]({rel(self.repo_pages[target], page)}{'#' + frag if frag else ''})"
            if re.match(r"^documentation/cli/[^/]+\.md$", target):     # another command line program: its page
                return f"[{label}]({rel('cli/' + Path(target).name, page)}{'#' + frag if frag else ''})"
            kind = "tree" if (ROOT / target).is_dir() else "blob"
            return f"[{label}]({REPO_URL}/{kind}/{REF}/{target}{'#' + frag if frag else ''})"
        link = rf"(!?)\[((?:{image}|[^\]])*)\]\(([^)\s]+)\)"
        return re.sub(link, repl, text)

    def repo_page(self, source, page):
        """A document of the repository as a page of the site (nothing when there is no such document)."""
        text = read(ROOT / source)
        if text:
            write(self.src / page, github_markdown(self.fix_links(text, page, source)))
        return [page] if text else []

    def build_validation(self):
        """The validation: every case with its description, map or plot and numbers, on the page of its hazard."""
        results = ROOT / "validation" / "results"
        for f in results.rglob("*.png"):
            copy = self.src / "assets" / "validation" / f.relative_to(results)
            copy.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, copy)
        page = {source: self.repo_page(source, target) for source, target in self.repo_pages.items() if source.startswith("validation/")}
        hazards = sum((page[f"validation/results/{h}/README.md"] for h in self.validated), [])
        first, more = list(VALIDATION_PAGES)[:2], list(VALIDATION_PAGES)[2:]
        return sum((page[s] for s in first), []) + [{"The cases": hazards}] + sum((page[s] for s in more), [])

    def build_develop(self):
        for source, page in REPO_PAGES.items():
            self.repo_page(source, page)
        self.code_map()
        api = ["# API reference", "",
               "The classes, functions and files of the code, generated by Doxygen from the headers and sources "
               "(the comments above a declaration are its documentation).", ""]
        # (a plain link: the API reference is copied into the site after mkdocs, so mkdocs can not check it)
        api += ([f'<a class="md-button md-button--primary" href="{self.api_url}">Open the API reference</a>', ""]
                if self.api_url else
                ['!!! note', "    This build of the documentation has no API reference. It is generated with "
                 "`doxygen documentation/site/Doxyfile` (see `.github/workflows/docs.yml`).", ""])
        write(self.src / "develop" / "api.md", "\n".join(api))
        idx = ["# For developers", "",
               "FastHazard is built from source with CMake on Windows (MSYS2 UCRT64), Linux and macOS. Start with the "
               "overview and the build instructions; the architecture explains how the code is organised, the code "
               "map lists every file with what it does. A new tool: [Adding a tool](adding-a-tool.md) goes through every "
               f"step. The models in use: {ONLINE}.", "", '<div class="fh-cards">']
        cards = [("develop/build.md", "icon_server.svg", "Building from source", "CMake, the libraries, the tests."),
                 ("develop/architecture.md", "icon_layers.svg", "Architecture", "The modules and how they fit together."),
                 ("develop/code-map.md", "icon_map.svg", "Code map", "Every module and file with what it does."),
                 ("develop/api.md", "icon_api.svg", "API reference", "Classes and functions (Doxygen)."),
                 ("develop/adding-a-tool.md", "icon_wave.svg", "Adding a tool", "From the code to scripts, Python and these pages."),
                 ("develop/contributing.md", "icon_people.svg", "Contributing", "How to propose a change."),
                 ("develop/styleguide.md", "icon_chart.svg", "Style guide", "How the code is written.")]
        for p, icon, t, d in cards:
            href = rel(p, "develop/index.md").replace(".md", "/")
            idx.append(f'  <a class="fh-card" href="{href}"><img src="../assets/images/{icon}" alt="">'
                       f"<strong>{t}</strong><span>{d}</span></a>")
        idx += ["</div>", ""]
        write(self.src / "develop" / "index.md", "\n".join(idx))
        order = ["develop/overview.md", "develop/build.md", "develop/architecture.md", "develop/code-map.md",
                 "develop/api.md", "develop/adding-a-tool.md", "develop/rendering-and-gpu.md", "develop/dynamic-models.md",
                 "develop/tsunami.md", "develop/structures.md", "develop/styleguide.md", "develop/contributing.md", "develop/security.md",
                 "develop/code-of-conduct.md", "develop/contributors.md", "develop/third-party.md"]
        return ["develop/index.md"] + [{DEV_TITLES[p]: p} for p in order if (self.src / p).exists()]

    def code_map(self):
        page = "develop/code-map.md"
        L = ["# Code map", "",
             "Every file of the modules with the first comment in it, the short description of what it does. "
             "The names link to the file on GitHub; the [API reference](api.md) has the classes and functions.", ""]
        for mod in MODULES:
            d = ROOT / mod
            if not d.is_dir():
                continue
            files = sorted(p for p in d.rglob("*") if p.suffix in (".h", ".hpp", ".cpp", ".cc") and p.is_file())
            L += [f"## {mod}", "", MODULE_TEXT.get(mod, ""), ""]
            by_dir = defaultdict(list)
            for p in files:
                by_dir[p.parent.relative_to(ROOT).as_posix()].append(p)
            for folder in sorted(by_dir):
                if folder != mod:
                    L += [f"### {folder}", ""]
                L += ["| File | What it is |", "|---|---|"]
                for p in by_dir[folder]:
                    r = p.relative_to(ROOT).as_posix()
                    L.append(f"| [{p.name}]({REPO_URL}/blob/{REF}/{r}) | {esc(first_comment(p))} |")
                L.append("")
        write(self.src / page, "\n".join(L))

    # --- configuration
    def write_config(self):
        cfg = (SITE / "mkdocs.yml").read_text(encoding="utf-8")
        cfg = cfg.replace("@DOCS_DIR@", "src").replace("@OVERRIDES@", str(SITE / "overrides").replace("\\", "/"))
        if self.version:
            # (one version of the site: published in its own folder, <site_url>/<version>/, next to the others and
            # versions.json, which the version menu of the header reads; publish_versions.py puts it there)
            cfg = re.sub(r"^site_url: (\S+?)/?$", lambda m: f"site_url: {m.group(1)}/{self.version}/", cfg, count=1, flags=re.M)
            title = self.version_title.replace('"', "'")
            # (default: the versions without the bar of another version; a pattern, so only main itself)
            cfg = cfg.replace("\nextra:\n", f'\nextra:\n  version:\n    provider: mike\n    default: "^main$"\n  version_title: "{title}"\n', 1)
        cfg += "\nnav:\n" + yaml_nav(self.nav, 1)
        write(self.out / "mkdocs.yml", cfg)


def github_markdown(text):
    """Markdown written for GitHub as Python-Markdown reads it: the text inside <details> is markdown too, and a list right after a line of text (without a blank line
    between) is a list on GitHub, but part of the paragraph for Python-Markdown; the blank line is added. Code blocks
    are left as they are."""
    text = text.replace("<details>", '<details markdown="1">')
    out, fence, prev = [], False, ""
    item = re.compile(r"^\s{0,3}([-*+]|\d+[.)])\s+\S")
    for line in text.splitlines():
        if line.lstrip().startswith(("```", "~~~")):
            fence = not fence
        elif not fence and item.match(line) and prev.strip() and not item.match(prev) \
                and not prev.startswith((" ", "\t", "|", ">")):
            out.append("")
        out.append(line)
        prev = line
    return "\n".join(out) + ("\n" if text.endswith("\n") else "")


def first_comment(path, limit=400):
    """The first comment of a file after its include guard and includes: what the file is."""
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()[:80]
    except OSError:
        return ""
    out, in_block = [], False
    for line in lines:
        s = line.strip()
        if in_block:
            end = "*/" in s
            s = s.split("*/")[0].lstrip("*").strip()
            if s:
                out.append(s)
            if end:
                break
            continue
        if not s or s.startswith("#") or s.startswith("#pragma"):
            if out:
                break
            continue
        if s.startswith("/*"):
            in_block = "*/" not in s
            body = s[2:].split("*/")[0].lstrip("*").strip()
            if body:
                out.append(body)
            if not in_block:
                break
            continue
        if s.startswith("//"):
            out.append(s.lstrip("/").strip())
            continue
        break
    text = " ".join(t for t in out if t and not set(t) <= set("=-*/ "))
    text = re.sub(r"\s+", " ", text).strip()
    if re.search(r"copyright|license|all rights reserved", text, re.I) and len(text) < 160:
        return ""
    return (text[:limit].rsplit(" ", 1)[0] + " …") if len(text) > limit else text


def yaml_nav(items, depth):
    out = []
    pad = "  " * depth
    for it in items:
        if isinstance(it, str):
            out.append(f"{pad}- {it}")
        else:
            (k, v), = it.items()
            k = k.replace('"', "'")
            if isinstance(v, str):
                out.append(f'{pad}- "{k}": {v}')
            else:
                out.append(f'{pad}- "{k}":')
                out.append(yaml_nav(v, depth + 1))
    return "\n".join(out) + ("\n" if depth == 1 else "")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=str(ROOT / "build" / "docs_site"), help="output folder (src, html, mkdocs.yml)")
    ap.add_argument("--tools-json", help="tools.json of the test suite (the parameters and categories of the tools)")
    ap.add_argument("--api", help="the folder of the Doxygen HTML (copied to api/ in the site)")
    ap.add_argument("--build", action="store_true", help="run mkdocs build")
    ap.add_argument("--strict", action="store_true", help="mkdocs: warnings (broken links) are errors")
    ap.add_argument("--version", help="build one version of the site, published in <site_url>/<version>/ with the version "
                    "menu in the header (main, release-1.2, ...; see publish_versions.py)")
    ap.add_argument("--version-title", help="the name of the version in the menu (default: --version)")
    ap.add_argument("--ref", default="main", help="the branch or tag the links to the source on GitHub point to")
    ap.add_argument("--playground", help="the folder of the page for the browser (build-wasm/wasm with toolbox/ and app/, or only a "
                                         "toolbox folder; copied to playground/)")
    args = ap.parse_args()
    out = Path(args.out)
    tj = args.tools_json if args.tools_json and Path(args.tools_json).exists() else None
    if args.tools_json and not tj:
        print(f"no {args.tools_json}: the tool pages without parameters")
    b = Builder(out, tj, api_url="../../api/index.html" if args.api else None)
    # (the page of the browser: build-wasm/wasm with the toolbox in toolbox/ and the full program in app/, or a toolbox
    # folder alone as before)
    pg = None
    if args.playground:
        p = Path(args.playground)
        if (p / "toolbox" / "fasthazard.wasm").exists() or (p / "fasthazard.wasm").exists():
            pg = args.playground
        else:
            print(f"no fasthazard.wasm in {args.playground} (or its toolbox/): the site without the page in the browser")
    b.playground = pg is not None
    b.playground_app = pg is not None and (Path(pg) / "app" / "fasthazard_app.wasm").exists()
    b.playground_toolbox = "toolbox/" if pg is not None and (Path(pg) / "toolbox" / "fasthazard.wasm").exists() else ""
    global REF
    REF = args.ref
    b.version, b.version_title = args.version, args.version_title or args.version
    b.build()
    if args.build:
        cmd = [sys.executable, "-m", "mkdocs", "build", "-f", str(out / "mkdocs.yml"), "-d", str(out / "html")]
        if args.strict:
            cmd.append("--strict")
        r = subprocess.run(cmd)
        if r.returncode:
            return r.returncode
        if args.api:
            shutil.copytree(args.api, out / "html" / "api", dirs_exist_ok=True)
        if pg:
            shutil.copytree(pg, out / "html" / "playground", dirs_exist_ok=True)
        print(f"site: {out / 'html' / 'index.html'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
