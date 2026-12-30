"""Running FastHazard: its command-line programs, and its tools through fhscript."""

import os
import shutil
import subprocess
import time
from functools import lru_cache
from pathlib import Path

import numpy as np

from . import example, raster
from .paths import WORK


@lru_cache
def program(name):
    """A program of FastHazard: in FASTHAZARD_PROGRAMS, else on the PATH."""
    folder = os.environ.get("FASTHAZARD_PROGRAMS")
    found = shutil.which(name, path=folder) if folder else shutil.which(name)
    if not found:
        raise FileNotFoundError(f"{name} not found: put the FastHazard programs on the PATH or set FASTHAZARD_PROGRAMS")
    return str(Path(found).resolve())


def run(name, *options, folder=None):
    """Run a program with its options (numbers and paths as they are). Returns what it printed."""
    folder = Path(folder or WORK)
    folder.mkdir(parents=True, exist_ok=True)
    began = time.time()
    out = subprocess.run([program(name), *map(str, options)], cwd=folder, capture_output=True, text=True, errors="replace")
    text = out.stdout + out.stderr
    (folder / f"{name}.log").write_text(text, encoding="utf-8")
    if out.returncode != 0 or "fatal error" in text.lower():
        raise RuntimeError(f"{name} failed: " + " | ".join(text.strip().splitlines()[-4:]))
    if name != "fhscript":
        example.command(name, options, folder, began)
    return text


def tool(name, cell=1.0, into=None, **arguments):
    """
    Run one of the tools of FastHazard with fhscript. Arrays go in as maps (north to south, cells of `cell` metres), the path of
    a raster file as well; numbers and texts as they are. Returns the maps that the tool makes, by name.
    """
    folder = Path(into or WORK / "tools" / name)
    folder.mkdir(parents=True, exist_ok=True)
    load, given, maps, other = [], [], {}, {}
    for key, value in arguments.items():
        if isinstance(value, np.ndarray):
            value = raster.write(folder / f"{key}.tif", value, cell)
        if isinstance(value, Path):
            load.append(f'    DataLoad("{value.resolve().as_posix()}", "{key}_in");')
            maps[key], value = value, f"{key}_in"
        else:
            other[key] = value = str(value).lower() if isinstance(value, bool) else value
        given.append(f"{key}={value}")
    for old in folder.glob("out_*.tif"):
        old.unlink()
    script = "\n".join(["void main()", "{", *load, f'    array<string>@ made = RunTool("{name}", "{"; ".join(given)}");',
                        '    for(uint i = 0; i < made.length(); i++) DataSave(made[i], "out_" + made[i] + ".tif");', "}", ""])
    (folder / "run.as").write_text(script, encoding="utf-8")
    log = run("fhscript", "run.as", folder=folder)
    made = {f.stem[4:]: raster.read(f) for f in folder.glob("out_*.tif")}
    if not made:
        raise RuntimeError(f"{name} made no map: " + " | ".join(log.strip().splitlines()[-4:]))
    example.tool(name, maps, other)
    return made
