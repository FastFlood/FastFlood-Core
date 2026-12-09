# Adding a tool

A tool is written once, in C++, and then shows up everywhere: in the toolbox of the program, as a function in the
scripting language, in Python as `fh.tools.<Id>`, in the in-app help and on the
[documentation site](https://fastflood.github.io/FastFlood-Core/). This guide goes through every step, from the code
to the picture in the documentation. For the hazard models themselves, and for what FastHazard is about, see
[www.fastflood.org](https://www.fastflood.org).

The example below adds a tool `TopographicPosition`: the elevation of a cell minus the mean of its neighbourhood
(positive on ridges, negative in valleys).

## The pieces at a glance

| Where | What | By hand? |
|---|---|---|
| `algorithms/` | the computation, without anything of the program | yes |
| `visualization/fh*.cpp` | the tool: id, name, category, description, parameters, outputs and the run | yes |
| `visualization/uiscripttools*.cpp` | the call of the registration function (only for a new function) | once |
| scripting language | a function `TopographicPosition(...)` | automatic |
| Python | `fh.tools.TopographicPosition(...)` | automatic |
| toolbox and search | the form with the parameters, the category tree | automatic |
| `test/` | a unit test of the computation; the tests of all tools check the description | yes |
| `data/docs/*.json` | the help page: what it does, how it works, when to use it | yes |
| `data/docs/images/examples` | the picture of the example | generated |
| documentation site | a page per tool with its parameters, outputs and picture | generated |

## 1. The computation

Put the algorithm in `algorithms/` (for example `algorithms/rasteralgorithms/`), as a function on plain data: a grid,
vectors of numbers, a geometry. It must not know the toolbox, the data catalog or the interface, so it can be tested
and used on its own.

```cpp
// algorithms/rasteralgorithms/topographicposition.h

// the elevation minus the mean of the cells within the radius (cells); missing values are left out of the mean
inline fhalg::Grid TopographicPosition(const fhalg::Grid & dem, int radius)
{
    ...
}
```

Follow the [style guide](../styleguide.md): comments that say what and why, names that read as words, no warnings
on any of the compilers of the CI (GCC, Clang, MSVC, Apple Clang).

## 2. The tool

Tools are registered in the files `visualization/fh*.cpp`, grouped by subject (`fhgismore.cpp` for terrain and GIS,
`fhtimeseriestools.cpp` for time series, `fhstatstools.cpp` for statistics, ...). Add the tool to the registration
function of the group it belongs to, with `fhgis::Add` (`visualization/fhgisutil.h`):

```cpp
Add("TopographicPosition","Topographic position index",terrain,
    "The elevation of a cell minus the mean elevation of its neighbourhood: positive on ridges and hill tops, negative "
    "in valleys and hollows, near zero on plains and even slopes. A larger radius finds larger forms.",
    {"tpi","topographic position","ridge","valley","landform","terrain"},
    {ParamData("dem","The elevation model","Map"),
     ParamInteger("radius","Radius of the neighbourhood (cells)",5,1,500)},
    {ToolOutput("tpi","Map","Topographic position index (m)")},
    [](ToolContext & ctx)
    {
        GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
        if(dem == nullptr) return false;
        int radius = (int)(ctx.args.GetNumber("radius",5));
        ctx.Output(MapOf(fhalg::TopographicPosition(GridOf(dem),radius),dem),"tpi","Topographic position index","TopographicPosition");
        return true;
    });
```

What each part is for:

- **id** (`TopographicPosition`): unique, letters, digits and `_` only. It is also the name of the script function and
  of the Python function, so choose it with care and do not change it later (scripts of users depend on it).
- **name**: shown in the toolbox. **category**: its place in the tree, levels separated by `/` (`Terrain/Derivatives`,
  `Statistics/Time series`). Use an existing category where one fits.
- **description**: at least a full sentence (the tests require more than 20 characters). Say what comes out, what it
  means, and where the method comes from. It is shown in the toolbox, in `ToolHelp("TopographicPosition")` in
  scripts, in Python `help()`, and on the documentation site.
- **keywords**: words people search for (other names of the method, the names in other programs such as `r.tpi`).
- **parameters**: the inputs (data) first, then the settings. Every parameter needs a description; names are
  lowercase identifiers (`slope_threshold`), unique within the tool. The helpers in
  `common/registry/toolregistry.h`:

  | Helper | Kind |
  |---|---|
  | `ParamData(name, description, "Map" / "Shapes", optional)` | a map or shapes of the data catalog |
  | `ParamNumber(name, description, default, min, max, unit)` | a number |
  | `ParamInteger(name, description, default, min, max)` | a whole number |
  | `ParamBool(name, description, default)` | a switch |
  | `ParamText(name, description, default)` | text (lists of names: separated by commas) |
  | `ParamChoice(name, description, {choices}, default)` | one of a list |
  | `ParamFile(name, description, filter, save)` | a file to read (or to write, with `save`) |
  | `ParamRegion(name, description)` | an area |

- **outputs**: the maps or shapes the tool makes (`ToolOutput(name, "Map", description)`). A tool with declared
  outputs returns the first of them as a script function; a tool without them returns its result text
  (`ctx.result_text`).
- **run**: reads the parameters from `ctx.args`, gives clear errors (`ctx.error = "..."; return false;`), reports
  progress for long runs (`ctx.Progress(fraction, "status")`, and checks `ctx.Cancelled()`), writes lines to the log
  (`ctx.Log(...)`), and adds every result with `ctx.Output(...)` (it goes to the data catalog).
  A chart for the Charts panel: `fhstats::ShowChart(title, csv, options)` (`visualization/fhstatstools.h`), the same
  chart the documentation draws for the tool.

A new group of tools gets its own registration function (`void FHRegisterTopographyTools();` in a header), called
from `FHRegisterUITools` (`visualization/uiscripttools.cpp` and `uiscripttools2.cpp` / `uiscripttools3.cpp`). That
one function is what the program, the scripting language, the Python module and the tests all call, so nothing else
needs to know about the new group. Also add the call to the tests of all tools (`test/test_tooldocs.cc`, and
`RegisterAll` in `test/test_docimages.cc`).

## 3. In the scripting language

Nothing to do: every registered tool becomes a script function (`scripting/extensions/scriptregistry.h`,
`ScriptRegisterTool`). The parameters become arguments in their order, with the defaults of the trailing ones:

```cpp
Map dem = LoadMap("valley_dem.tif");
Map@ tpi = TopographicPosition(dem, 10);

// or by name, with the parameters as text (also for tools of the interface and the hazard models)
array<string>@ names = RunTool("TopographicPosition", "dem=dem; radius=10");
Print(ToolHelp("TopographicPosition"));
```

A tool is left out of the scripting language (it stays in the toolbox) when a parameter has a reserved word of
AngelScript as its name (`in`, `out`, `from`, `class`, ...) or a data type the language does not know: the log of the
program says so when it starts. Set `script_function = false` on a `ToolInfo` for tools that only make sense in the
interface.

Functions that are not tools (small functions of numbers, arrays and maps, such as `StatLinearFit`) are registered
directly with AngelScript, as in `FHRegisterStatsExtraScripting` (`visualization/fhstatsextra.h`); they need a page in
`data/docs/functions.json` of their own. Register them with the macros of `scripting/fhscriptcall.h`, not with
`asFUNCTION(f), asCALL_CDECL`: the same line then also works where AngelScript has no native calls (WebAssembly, the
build `FH_MAX_COMPATIBILITY`), and the CI checks it (`tools/wasm/convert_script_registrations.py --check`).

```cpp
engine->RegisterGlobalFunction("double StatMedian(const array<double> &in values)", FH_SCRIPT_FUNCTION(StatMedian));
engine->RegisterObjectMethod("Table", "int Rows() const", FH_SCRIPT_METHOD(FHTable,Rows));
```

## 4. In Python

Nothing to do either: the module (`python/src/fhpy_module.cpp`) calls `FHRegisterUITools`, and
`python/fasthazard/tools.py` makes a function of every tool, with the description and the parameters as its help.

```python
import fasthazard as fh

dem = fh.read("valley_dem.tif")
tpi = fh.tools.TopographicPosition(dem=dem, radius=10)    # one output: the Map
fh.plot(tpi, cmap="RdBu", relief=dem, title="TPI").save("tpi.png")
help(fh.tools.TopographicPosition)
```

Build and test the module with `-DFH_PYTHON=ON` ([python/README.md](../python/README.md)). A tool with a new kind of
input or output (other than maps, shapes, numbers, text and files) needs a conversion in `fhpy_module.cpp`.

## 5. Tests

- A unit test of the computation in `test/` (googletest; see the other `test_*.cc` files), on a small grid whose answer
  you know: a cone, a plane, a valley. The CI runs them on Linux, Windows and macOS, and the weekly run under the
  address and undefined behaviour sanitizers.
- `ToolDocsSuite.AllToolsAreDescribed` checks every tool: a name, a category, a description, unique parameter names
  that are identifiers, and a description of every parameter. It also writes `tools.json`, the parameters and outputs
  of every tool for the documentation site.

```bash
cmake --build build --target test_suite
build/test/test_suite --gtest_filter=ToolDocsSuite.*:YourSuite.*
```

## 6. The help page

The help of the program and the documentation site are made from the same files: `data/docs/*.json`. Add a page for
the tool to the file of its subject (`gismore.json` for terrain and GIS, `functions.json` otherwise), with the id of
the tool as its key:

```json
{
 "key": "TopographicPosition",
 "kind": "tool",
 "title": "Topographic position index",
 "sections": [
  {"header": "How it works", "text": "The mean of the cells within the radius is subtracted from the elevation ..."},
  {"header": "When to use it", "text": "Landforms (ridges, valleys, slopes), soil and habitat models ..."}
 ],
 "examples": [
  {"title": "In a script", "code": "Map dem = LoadMap(\"valley_dem.tif\");\nMap@ tpi = TopographicPosition(dem, 10);"}
 ],
 "see_also": ["ConvergenceIndex", "ValleyBottomFlatness"]
}
```

Sections can also hold a list (`items`, each with a title, a text and code) or a table (`table` with `columns` and
`rows`). The parameters and outputs are not written in the page: the site takes them from the tool itself.

## 7. The picture of the example

Every tool with a map or shapes as a result gets a picture: its inputs left of an arrow, its results right of it, on
the example data in `data/examples/data` (a synthetic valley with a river, a town and roads, and the lidar of a steep
island). The test `DocImages.ExamplesRunAndArePictured` (`test/test_docimages.cc`) writes an example script for every
tool, runs it and draws the picture.

- Most tools need nothing: the inputs are found from the names of the parameters (`dem`, `landuse`, `roads`,
  `buildings`, ...; see `Inputs()`).
- Other inputs or values go in `Overrides()`: `{"TopographicPosition",O({},{{"radius","10"}})}`. A tool that can not
  be shown on the example data gets `Skip("the reason")`.
- Tools whose result is a chart, a table or printed text, and tools that take names of the data catalog, are written
  by hand in `HandmadeExamples()` (test `DocImages.ChartsTablesAndMaps`): the charts are drawn the way the Charts panel
  shows them.

Run the tests for your tool, put the pictures in the documentation and embed it in the program:

```bash
FH_DOC_IMAGES=TopographicPosition build/test/test_suite --gtest_filter=DocImages.*
node tools/docs/import_doc_images.mjs build/test_output
node tools/docs/embed_docs.mjs
```

`import_doc_images.mjs` adds a section "Example" with the picture and the script to the page (it makes the page in
`functions.json` when there is none yet); `embed_docs.mjs` writes `common/registry/docsdb_data.h`, the help inside the
program. Look at the picture in `data/docs/images/examples/TopographicPosition.png` before you commit it.

## 8. The documentation site

The site is built by the CI from the same files and published on every push to `main`. To see it before that:

```bash
pip install -r documentation/site/requirements.txt
python tools/docs/build_site.py --tools-json build/test_output/tool_docs/tools.json --build
# or, while editing: python tools/docs/build_site.py --tools-json ... && mkdocs serve -f build/docs_site/mkdocs.yml
```

The page of the tool is under *Tools*, in its category, with the chips of its category and id, the description,
the sections, the picture, the parameters and outputs (from `tools.json`) and the examples.

## Checklist

- [ ] the computation in `algorithms/`, with a unit test
- [ ] the tool registered: id, name, category, description, keywords, parameters with descriptions, outputs
- [ ] a new registration function is called from `FHRegisterUITools` and in `test_tooldocs.cc` / `test_docimages.cc`
- [ ] `ToolDocsSuite.*` passes; the script function works (`ToolHelp("Id")`), and `fh.tools.Id` in Python
- [ ] a help page in `data/docs/*.json`
- [ ] the picture: `DocImages.*`, `import_doc_images.mjs`, `embed_docs.mjs`
- [ ] the site builds with `--strict`
