"""
Every case as an example to run by hand: examples/<hazard>/<case>/ gets the script and the commands that the case gave to FastHazard,
and the input maps that it made. They are written down while the case runs, so they are the simulations of the case itself.
"""

import hashlib
import os
import shutil
import time
from pathlib import Path

import rasterio

from .paths import EXAMPLES, ROOT, WORK

KEY = "FASTHAZARD_KEY"
_store = WORK / f"example_{os.getpid()}"                                                 # the inputs of the case that runs now, each content once
_tools, _commands, _inputs = [], [], {}


def end():
    shutil.rmtree(_store, ignore_errors=True)


def start():
    """A case begins."""
    for x in (_tools, _commands, _inputs):
        x.clear()
    shutil.rmtree(_store, ignore_errors=True)
    _store.mkdir(parents=True)


def _keep(path):
    """An input as the example names it: a file of the repository where it is, one that the case made as a copy in inputs/."""
    path = Path(path).resolve()
    if ROOT / "data" in path.parents or EXAMPLES in path.parents:
        return Path(os.path.relpath(path, ROOT / "examples" / "hazard" / "case")).as_posix()
    copy = _store / "new"
    if path.suffix == ".tif":                                                            # small, and the same map gives the same file
        with rasterio.open(path) as f, rasterio.open(copy, "w", **{**f.profile, "compress": "deflate", "predictor": 3 if "float" in f.dtypes[0] else 2, "tiled": False}) as g:
            g.write(f.read())
    else:
        shutil.copyfile(path, copy)
    content = hashlib.sha256(copy.read_bytes()).hexdigest()
    if content not in _inputs:
        number = sum(name == path.name or name.startswith(f"{path.stem}_") for name in _inputs.values())
        _inputs[content] = f"{path.stem}_{number + 1}{path.suffix}" if number else path.name
        copy.replace(_store / _inputs[content])
    return f"inputs/{_inputs[content]}"


def _keep_folder(files):
    """Inputs that a program finds by their names in a folder."""
    name = f"set_{sum(f.is_dir() for f in _store.iterdir()) + 1}"
    (_store / name).mkdir()
    for f in files:
        shutil.copyfile(f, _store / name / f.name)
    return f"inputs/{name}"


def tool(name, maps, arguments):
    """The case ran a tool: the maps by the name of their argument, and the text of the other arguments."""
    _tools.append((name, {k: _keep(p) for k, p in maps.items()}, arguments))


def command(program, options, folder, began=None):
    """The case ran a program in a folder. A file that was there before is an input, one that came during the run an output."""
    began, line = began or time.time(), [program]
    for option in map(str, options):
        path = Path(folder) / option
        if option and option in (KEY, os.environ.get(KEY)):
            line.append(KEY)
        elif option and not option.startswith("-") and path.is_dir():
            files = [f for f in path.iterdir() if f.is_file() and f.stat().st_mtime < began and f.suffix != ".log"]
            line.append(_keep_folder(files))
        elif path.suffix in (".tif", ".csv", ".geojson", ".json", ".txt", ".vtk", ".nc"):
            line.append(_keep(path) if path.exists() and path.stat().st_mtime < began else ("out", path.name))
        else:
            line.append(option)
    _commands.append(line)


def _script(head):
    """One script with every tool that the case ran."""
    lines = [f"// {h}" for h in head] + ["// In this folder: fhscript run.as", "", "void Save(array<string>@ maps, const string &in start)", "{",
                                         '    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }', "}", "", "void main()", "{"]
    known = {}
    for number, (name, maps, arguments) in enumerate(_tools, 1):
        given = []
        for key, path in maps.items():
            if path not in known:
                known[path] = f"{key}_in" if f"{key}_in" not in known.values() else f"{key}_in_{len(known) + 1}"
                lines.append(f'    DataLoad("{path}", "{known[path]}");')
            given.append(f"{key}={known[path]}")
        start = f"{number:02d}_" if len(_tools) > 1 else ""
        text = "; ".join(given + [f"{k}=out/{start}{Path(v).name}" if k == "folder" and v else f"{k}={v}" for k, v in arguments.items()])
        lines.append(f'    Save(RunTool("{name}", "{text}"), "{start}");')
    return "\n".join(lines + ["}", ""])


def _shell(head, windows):
    """The commands for the prompt of Windows or for a shell."""
    note = "rem" if windows else "#"
    lines = ["@echo off"] if windows else ["#!/bin/sh"]
    lines += [f"{note} {h}" for h in head] + ["if not exist out mkdir out" if windows else "mkdir -p out", ""]
    if _tools:
        lines += ["fhscript run.as"]
    for number, line in enumerate(_commands, 1):
        start = f"{number:02d}_" if len(_commands) > 1 else ""
        words = [f"out/{start}{w[1]}" if isinstance(w, tuple) else (f"%{KEY}%" if windows else f'"${KEY}"') if w == KEY else w for w in line]
        lines.append(" ".join(f'"{w}"' if (" " in w or ";" in w or "," in w or not w) and not w.startswith('"') else w for w in words))
    return ("\r\n" if windows else "\n").join(lines + [""])


def write(c):
    """The example of a case that has run. A case that ran nothing, or stopped, keeps the one it has."""
    folder = ROOT / "examples" / c.hazard / c.id
    if not _tools and not _commands:
        return
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    head = [c.title, c.question, f"The simulations of the validation case {c.key}: results/{c.hazard}/README.md"]
    if _tools:
        (folder / "run.as").write_text(_script(head), encoding="utf-8")
    (folder / "run.sh").write_text(_shell(head, False), encoding="utf-8", newline="")
    (folder / "run.bat").write_text(_shell(head, True), encoding="utf-8", newline="")
    if any(_store.iterdir()):
        shutil.copytree(_store, folder / "inputs", ignore=shutil.ignore_patterns("new"))
