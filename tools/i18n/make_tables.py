#!/usr/bin/env python3
"""Writes visualization/ui/fhi18n_tables.cpp from tools/i18n/translations.tsv (English, then a column per language in
the order of fhi18n::Languages()). Edit the table, run this script; non-ASCII is written as octal escapes so the source
stays ASCII for every compiler."""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent.parent
rows = [l.rstrip("\n").split("\t") for l in (root / "tools/i18n/translations.tsv").read_text(encoding="utf-8").splitlines() if l.strip()]
head, body = rows[0], rows[1:]
def lit(s):
    out = []
    for b in s.encode("utf-8"):
        c = chr(b)
        if b < 128 and c not in '"\\' and 32 <= b < 127: out.append(c)
        else: out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'
seen, lines = set(), []
for r in body:
    if len(r) != len(head): raise SystemExit("row with %d columns: %r" % (len(r), r))
    if r[0] in seen: continue
    seen.add(r[0])
    lines.append("    {{" + ",".join(lit(x) for x in r) + "}},")
src = ("// Written by tools/i18n/make_tables.py from tools/i18n/translations.tsv: do not edit (edit the table and run the script)\n"
       "#include <cstddef>\n\nnamespace fhi18n\n{\nstruct Row { const char * t[9]; };\nstatic const Row kRows[] = {\n" + "\n".join(lines) +
       "\n};\nconst Row * TableRows(size_t & count)\n{\n    count = sizeof(kRows) / sizeof(kRows[0]);\n    return kRows;\n}\n}\n")
(root / "visualization/ui/fhi18n_tables.cpp").write_text(src, encoding="utf-8", newline="\n")
print(len(lines), "rows")
