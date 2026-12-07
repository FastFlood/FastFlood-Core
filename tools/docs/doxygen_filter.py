#!/usr/bin/env python3
"""
Doxygen input filter (documentation/site/Doxyfile, INPUT_FILTER): the code of FastHazard documents itself with plain
comments, which Doxygen would ignore. This filter only changes what Doxygen reads, not the files:
  - the first comment of a file (after the include guard and the includes) is the description of the file;
  - a block of // lines (at the start of a line, outside function bodies) becomes a /// block: the documentation of the
    declaration below it (not the dividers, // ---- a section ----);
  - a trailing // after a declaration on the same line becomes ///< (the description of a member).
The number of lines stays the same, so the line numbers of the source browser are those of the file.

    python3 tools/docs/doxygen_filter.py <file>      (prints the filtered file)
"""
import re
import sys

LEAD = re.compile(r"^(\s*)//(?![/!])\s?(.*)$")
TRAIL = re.compile(r"^(\s*[^/\s].*?[;,])\s*//(?![/!<])\s?(.*)$")      # int x; // text   ->   int x; ///< text
STRINGS = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')


SEPARATOR = re.compile(r"[-=*~_]{5,}|[─━]{3,}")        # // ---- a section ---- : a divider, not documentation


def file_comment(lines):
    """(first, last) line of the first comment of the file, if it comes before any code, else None."""
    i = 0
    while i < len(lines):
        s = lines[i].strip()
        if not s or s.startswith("#"):
            i += 1
            continue
        if s.startswith("//") and not s.startswith(("///", "//!")):
            j = i
            while j + 1 < len(lines) and LEAD.match(lines[j + 1]):
                j += 1
            return ("line", i, j)
        if s.startswith("/*") and not s.startswith(("/**", "/*!")):
            j = i
            while j < len(lines) and "*/" not in lines[j]:
                j += 1
            return ("block", i, min(j, len(lines) - 1))
        return None
    return None


def main():
    with open(sys.argv[1], encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    fc = file_comment(lines)
    out, depth = [], 0
    for n, line in enumerate(lines):
        in_fc = fc is not None and fc[1] <= n <= fc[2]
        if in_fc and fc[0] == "block":
            if n == fc[1]:
                line = line.replace("/*", "/**", 1)
            if n == fc[2]:
                line = line.replace("*/", " \\file */", 1)      # (\file without a name: this file)
            out.append(line)
        elif in_fc:
            m = LEAD.match(line)
            text = m.group(2) + (" \\file" if n == fc[2] else "")
            out.append(f"{m.group(1)}///{' ' + text if text else ''}")
        else:
            m = LEAD.match(line)
            t = TRAIL.match(line) if not m and depth <= 2 and '"' not in line else None
            if m and depth <= 2 and not SEPARATOR.search(m.group(2)):
                out.append(f"{m.group(1)}///{' ' + m.group(2) if m.group(2) else ''}")
            elif t:
                out.append(f"{t.group(1)} ///< {t.group(2)}")
            else:
                out.append(line)
        code = STRINGS.sub("", line).split("//")[0]          # (the braces of the code, not of strings or comments)
        depth = max(0, depth + code.count("{") - code.count("}"))
    sys.stdout.write("\n".join(out))


if __name__ == "__main__":
    main()
