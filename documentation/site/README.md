# The documentation site

The documentation of FastHazard on GitHub Pages (https://fastflood.github.io/FastFlood-Core/), in the house style.
Nothing in it is written twice: `tools/docs/build_site.py` generates the pages from the sources of the repository.

| On the site | From |
|---|---|
| Getting started, Guides | the topics of `data/docs/functions.json` and `data/docs/gismore.json` (also the help of the application) |
| Hazard models | `data/docs/hazards.json` |
| Tools | the tools of `data/docs/*.json` with their pictures (`data/docs/images`), and the categories, parameters and outputs from `tools.json`, which the test suite writes (ToolDocsSuite) |
| Scripting | the functions and types of `data/docs/functions.json` |
| Command line | `documentation/cli/*.md` with `documentation/image/` |
| For developers | `README.md`, `ARCHITECTURE.md`, `documentation/community-build.md`, `styleguide.md`, `CONTRIBUTING.md`, ...; the code map from the first comment of every file; the API reference from Doxygen (`Doxyfile`) |

This folder has the parts that are not generated: `mkdocs.yml` (completed with the navigation by the script),
the home page `index.md`, the theme (`overrides/`, `assets/stylesheets/fasthazard.css`), the graphics of the house
style (`assets/images/`), the style of the API reference (`doxygen/`) and `Doxyfile`. `social-preview.png` is the
picture of the repository on social media (Settings > General > Social preview).

## Build it yourself

```bash
pip install -r documentation/site/requirements.txt         # MkDocs and the Material theme
doxygen documentation/site/Doxyfile                        # optional: the API reference, build/docs_api/html
python3 tools/docs/build_site.py --build \
    --tools-json build/test_output/tool_docs/tools.json \
    --api build/docs_api/html                              # both optional
python3 -m http.server -d build/docs_site/html 8000        # and open http://localhost:8000
```

`--strict` (as in CI) fails on broken links. A change to a page is a change to its source: the JSON files of
`data/docs` (then also `node tools/docs/embed_docs.mjs` for the help in the program), the markdown files, or the
comments in the code.

## Publishing

`.github/workflows/docs.yml` builds the site for every pull request (a broken link fails the check) and publishes it
for every push to main, `release/**` and `docs/**`, after the build that writes `tools.json`. Once: Settings > Pages >
Source: GitHub Actions, and the repository variable `DOCS_PUBLISH` = `true`.

### Versions

Every published branch is a version of the site, chosen in the menu next to the name in the header. The site opens on
main; a page keeps its place when another version is chosen (when the page is there too).

| Branch | Address | Stays |
|---|---|---|
| `main` | `<site>/main/` | always: the current documentation |
| `release/1.2` | `<site>/release-1.2/` | until removed by hand: a fixed release |
| `docs/intro` | `<site>/docs-intro/` | until the branch is deleted (`docs-cleanup.yml`): a preview of new documentation |

- **A release**: push a branch `release/<version>` (from main when it is released). Its documentation stays as it was.
- **A preview**: push a branch `docs/<name>` with the changes; the site of that branch is in the menu a few minutes after
  the build. Merge it into main and delete the branch: the preview leaves the menu.
- **Remove a version**: Actions > docs-publish > Run workflow, with its folder (`release-1.2`). main can not be removed.
- Any other branch can be published by hand (Actions > docs > Run workflow on that branch), without the parameter
  tables of the tools and the playground (they come from the build of `ci.yml`).

Other versions than main have an orange bar above the header with the way back to main. Old links from before the
versions (`<site>/tools/x/`) go to the same page in main (`404.html`).

`tools/docs/publish_versions.py` puts the versions together (in the branch `gh-pages`: one commit, replaced at every
publication) with `versions.json` for the menu. GitHub Pages allows 1 GB for the whole site; each version is about
100-200 MB (with the playground and the API reference), so keep a few releases: the publication fails above 1 GB and
says so.

Build a version yourself (the menu needs the versions next to it, so serve the folder of all versions):

    python3 tools/docs/build_site.py --version release-1.2 --version-title release/1.2 --ref release/1.2 --build
    python3 tools/docs/publish_versions.py --site build/docs_versions --add build/docs_site/html --version release-1.2 --title release/1.2
