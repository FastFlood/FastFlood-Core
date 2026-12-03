"""Every tool of FastHazard as a Python function, by its id (as in the program and its scripts).

    import fasthazard as fh
    fh.tools.list("terrain")             # ids of the tools (of a category, or matching a text)
    help(fh.tools.Slope)                 # the parameters, with their defaults and units
    slope = fh.tools.Slope(dem=dem)      # one output: the Map (or Shapes, Data); several: a Results (by name)
    fh.run("Slope", dem=dem)             # the same by its id as text

Arguments: Maps, Shapes and Data; numbers, texts and True/False; an area as (west, south, east, north); a list
becomes the text of the program (values separated by ;). The log of the last run is in fh.tools.last_log.
"""

import inspect
import keyword

from . import _core


class Results(dict):
    """The outputs of a tool by name (also as attributes), with the result text and the log of the run."""

    def __init__(self, items, text="", log=None):
        super().__init__(items)
        self.text = text
        self.log = list(log or [])

    def __getattr__(self, name):
        try:
            return self[name]
        except KeyError:
            raise AttributeError(name) from None

    def __repr__(self):
        return "Results(%s)" % ", ".join("%s=%r" % kv for kv in self.items())


def _result(outputs, text, log):
    if len(outputs) == 1:
        return outputs[0][1]
    if not outputs:
        return text or None
    names = {}
    for n, o in outputs:
        k, i = n, 2
        while k in names:
            k = "%s_%d" % (n, i)
            i += 1
        names[k] = o
    return Results(names, text, log)


class _Tools:
    """The tools of FastHazard (attributes by id)."""

    def __init__(self):
        self._info = None
        self.last_log = []

    def _all(self):
        if self._info is None:
            self._info = {t["id"]: t for t in _core.tools()}
        return self._info

    def list(self, text=None):
        """The ids of the tools, of a category or matching a text (in the name, description or keywords)."""
        out = []
        for i, t in self._all().items():
            if text:
                hay = " ".join([t["id"], t["name"], t["category"], t["description"]] + list(t["keywords"])).lower()
                if not all(w in hay for w in text.lower().split()):
                    continue
            out.append(i)
        return sorted(out)

    def categories(self):
        """The categories of the tools."""
        return sorted({t["category"] for t in self._all().values()})

    def info(self, tool):
        """A tool as a dict: id, name, category, description, params, outputs."""
        try:
            return self._all()[tool]
        except KeyError:
            raise ValueError("no tool %s (fasthazard.tools.list())" % tool) from None

    def help(self, tool):
        """The description and parameters of a tool as text."""
        return _doc(self.info(tool))

    def run(self, tool, **kwargs):
        """Runs a tool by its id."""
        self.info(tool)
        outputs, text, log = _core.run_tool(tool, kwargs)
        self.last_log = list(log)
        return _result(outputs, text, log)

    def __getattr__(self, name):
        if name.startswith("_"):
            raise AttributeError(name)
        info = self._all().get(name)
        if info is None:
            raise AttributeError("no tool %s (fasthazard.tools.list())" % name)
        return _function(self, info)

    def __dir__(self):
        return list(super().__dir__()) + list(self._all().keys())


def _doc(t):
    lines = [t["name"], "", t["description"], "", "Parameters:"]
    for p in t["params"]:
        kind = p["data_type"] if p["type"] == "data" else p["type"]
        extra = []
        if p["default"]:
            extra.append("default %s" % p["default"])
        if p["unit"]:
            extra.append(p["unit"])
        if p["choices"]:
            extra.append("one of: " + ", ".join(p["choices"]))
        if not p["optional"]:
            extra.append("required")
        lines.append("  %s (%s%s): %s" % (p["name"], kind, ", " + "; ".join(extra) if extra else "", p["description"]))
    if t["outputs"]:
        lines += ["", "Outputs:"]
        for o in t["outputs"]:
            lines.append("  %s (%s): %s" % (o["name"], o["data_type"], o["description"]))
    lines += ["", "Category: " + t["category"]]
    return "\n".join(lines)


def _function(owner, info):
    tid = info["id"]

    def tool(**kwargs):
        return owner.run(tid, **kwargs)

    params = []
    for p in info["params"]:
        name = p["name"]
        if not name.isidentifier() or keyword.iskeyword(name):
            continue
        params.append(inspect.Parameter(name, inspect.Parameter.KEYWORD_ONLY,
                                        default=None if p["optional"] else inspect.Parameter.empty))
    tool.__name__ = tid
    tool.__qualname__ = "tools." + tid
    tool.__doc__ = _doc(info)
    tool.__signature__ = inspect.Signature(params)
    return tool


tools = _Tools()


def run(tool, **kwargs):
    """Runs a tool by its id: fh.run("Slope", dem=dem)."""
    return tools.run(tool, **kwargs)
