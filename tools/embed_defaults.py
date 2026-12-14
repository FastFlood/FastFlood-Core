#!/usr/bin/env python3
"""Writes the copies of the default files that are built into the program (the program writes them to the settings
folder when they are not there): data/models/catalog.json -> common/registry/defaultfiles_models.h.
Run after changing data/models/catalog.json (the test DefaultFiles.ModelCatalogIsTheDataFile checks they agree)."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parent.parent
def embed(src, dst, func):
    text = (root / src).read_text(encoding="utf-8")
    if ")FHJ\"" in text:
        sys.exit("the text holds the end of the raw string")
    parts = [text[i:i + 8000] for i in range(0, len(text), 8000)] or [""]
    body = "\n".join('        R"FHJ(' + p + ')FHJ"' for p in parts)
    out = ("// Written by tools/embed_defaults.py from " + src + ": do not edit (edit that file and run the script)\n"
           "#pragma once\n\ninline const char * " + func + "()\n{\n    return\n" + body + ";\n}\n")
    (root / dst).write_text(out, encoding="utf-8", newline="\n")
embed("data/models/catalog.json", "common/registry/defaultfiles_models.h", "FHDefaultModelCatalog")
