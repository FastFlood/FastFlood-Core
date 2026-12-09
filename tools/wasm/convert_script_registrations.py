#!/usr/bin/env python3
"""Rewrites the native registrations of AngelScript to the macros of scripting/fhscriptcall.h.

    asFUNCTIONPR(Slope,(const Map &),Map *), asCALL_CDECL   ->   FH_SCRIPT_FUNCTIONPR(Slope,(const Map &),Map *)
    asMETHOD(Map,nrRows), asCALL_THISCALL                   ->   FH_SCRIPT_METHOD(Map,nrRows)

The macros give the same native registration on the desktop and a generic wrapper (asCALL_GENERIC) where AngelScript
has no native calls (WebAssembly, AS_MAX_PORTABILITY). Registrations in the generic convention stay as they are.

    python tools/wasm/convert_script_registrations.py [--check] [files or folders ...]

Without paths: the folders of FastHazard (not external/). --check changes nothing and lists what would change; the
exit code is 1 when something is left native (a lambda, a function pointer in a variable, a convention the macros do
not cover), so the CI can keep new code portable.
"""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
FOLDERS = ["app", "common", "util", "math", "geospatial", "io", "algorithms", "web", "model", "scripting",
           "visualization", "python"]
EXTS = (".h", ".hpp", ".cpp", ".cxx", ".cc")
SKIP = {os.path.join("scripting", "fhscriptcall.h")}

MACROS = {
    ("asFUNCTION", "asCALL_CDECL"): "FH_SCRIPT_FUNCTION",
    ("asFUNCTIONPR", "asCALL_CDECL"): "FH_SCRIPT_FUNCTIONPR",
    ("asMETHOD", "asCALL_THISCALL"): "FH_SCRIPT_METHOD",
    ("asMETHODPR", "asCALL_THISCALL"): "FH_SCRIPT_METHODPR",
    ("asFUNCTION", "asCALL_CDECL_OBJLAST"): "FH_SCRIPT_OBJLAST",
    ("asFUNCTIONPR", "asCALL_CDECL_OBJLAST"): "FH_SCRIPT_OBJLASTPR",
    ("asFUNCTION", "asCALL_CDECL_OBJFIRST"): "FH_SCRIPT_OBJFIRST",
    ("asFUNCTIONPR", "asCALL_CDECL_OBJFIRST"): "FH_SCRIPT_OBJFIRSTPR",
    ("asMETHOD", "asCALL_THISCALL_ASGLOBAL"): "FH_SCRIPT_METHOD_ASGLOBAL",
    ("asMETHODPR", "asCALL_THISCALL_ASGLOBAL"): "FH_SCRIPT_METHODPR_ASGLOBAL",
}
NATIVE = re.compile(r"\basCALL_(CDECL|THISCALL|STDCALL)\w*")
# (callbacks of the engine and contexts are called by AngelScript itself, in plain C++, also without native calls; the
# convention argument of RegisterGlobalSTDFunction is not used)
EXEMPT = re.compile(r"Set\w*Callback\s*\(|RegisterGlobalSTDFunction\s*\(|fhscriptcall: native only")
START = re.compile(r"\b(asFUNCTIONPR|asFUNCTION|asMETHODPR|asMETHOD)\s*\(")
INCLUDE = '#include "fhscriptcall.h"'


def close_paren(s, i):
    """The index after the parenthesis that closes the one at s[i] (strings and characters skipped)."""
    depth = 0
    n = len(s)
    while i < n:
        c = s[i]
        if c in "\"'":
            q = c
            i += 1
            while i < n and s[i] != q:
                i += 2 if s[i] == "\\" else 1
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return -1


def comment_spans(s):
    """The ranges of the comments of a source (nothing is converted in them)."""
    spans = []
    for m in re.finditer(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', s, re.S):
        if not m.group(0).startswith('"'):
            spans.append((m.start(), m.end()))
    return spans


def convert(text):
    """The converted text, the number of conversions and the native registrations left (line, text)."""
    comments = comment_spans(text)
    in_comment = lambda p: any(a <= p < b for a, b in comments)
    out = []
    pos = 0
    count = 0
    left = []
    for m in START.finditer(text):
        if m.start() < pos or in_comment(m.start()):
            continue
        end = close_paren(text, m.end() - 1)
        if end < 0:
            continue
        after = re.match(r"\s*,\s*(asCALL_\w+)", text[end:])
        if not after:
            # (a pointer kept for later: its convention is not known here, so it can not be made portable)
            ln_s = text.rfind("\n", 0, m.start()) + 1
            ln_e = text.find("\n", end)
            line_text = text[ln_s:ln_e if ln_e >= 0 else len(text)]
            if not EXEMPT.search(line_text) and "asCALL_GENERIC" not in line_text and "#define" not in line_text:
                left.append((text.count("\n", 0, m.start()) + 1, "a native pointer without its convention (use FH_SCRIPT_PTR_*): " + line_text.strip()[:110]))
            continue
        conv = after.group(1)
        macro = MACROS.get((m.group(1), conv))
        inner = text[m.end():end - 1]
        line = text.count("\n", 0, m.start()) + 1
        if macro is None:
            ln_s = text.rfind("\n", 0, m.start()) + 1
            ln_e = text.find("\n", end)
            if conv != "asCALL_GENERIC" and not EXEMPT.search(text[ln_s:ln_e if ln_e >= 0 else len(text)]):
                left.append((line, text[m.start():end + after.end()].strip()))
            continue
        if "[" in inner and "]" in inner and "{" in inner:
            left.append((line, "a lambda: " + text[m.start():end + after.end()].strip()[:120]))
            continue
        out.append(text[pos:m.start()])
        out.append(f"{macro}({inner})")
        pos = end + after.end()
        count += 1
    out.append(text[pos:])
    new = "".join(out)
    # native conventions still in the code (a convention in a variable, a pointer made elsewhere)
    comments = comment_spans(new)
    for m in NATIVE.finditer(new):
        if any(a <= m.start() < b for a, b in comments):
            continue
        line = new.count("\n", 0, m.start()) + 1
        if EXEMPT.search(new.splitlines()[line - 1]):
            continue
        if not any(l == line for l, _ in left):
            left.append((line, new.splitlines()[line - 1].strip()[:140]))
    # a function pointer in a variable (auto f = +[](...) {...}) is not a constant: no generic wrapper can be made of it
    for m in re.finditer(r"\bFH_SCRIPT_(?:PTR_)?(?:FUNCTION|OBJLAST|OBJFIRST)\(\s*(\w+)\s*\)", new):
        if re.search(r"\bauto\s+%s\s*=" % re.escape(m.group(1)), new):
            line = new.count("\n", 0, m.start()) + 1
            left.append((line, "a function pointer in a variable (make it a function): " + m.group(0)))
    return new, count, left


HELPER = re.compile(r"auto\s+(\w+)\s*=\s*\[[^\]]*\]\s*\(([^)]*asSFuncPtr[^)]*)\)\s*(?:->\s*\w+\s*)?\{")
CONV = {"asCALL_CDECL": "CDECL", "asCALL_CDECL_OBJLAST": "OBJLAST", "asCALL_CDECL_OBJFIRST": "OBJFIRST",
        "asCALL_THISCALL": "THISCALL"}
PTR = {("asFUNCTION", "CDECL"): "FH_SCRIPT_PTR_FUNCTION", ("asFUNCTIONPR", "CDECL"): "FH_SCRIPT_PTR_FUNCTIONPR",
       ("asFUNCTION", "OBJLAST"): "FH_SCRIPT_PTR_OBJLAST", ("asFUNCTIONPR", "OBJLAST"): "FH_SCRIPT_PTR_OBJLASTPR",
       ("asFUNCTION", "OBJFIRST"): "FH_SCRIPT_PTR_OBJFIRST", ("asFUNCTIONPR", "OBJFIRST"): "FH_SCRIPT_PTR_OBJFIRSTPR",
       ("asMETHOD", "THISCALL"): "FH_SCRIPT_PTR_METHOD", ("asMETHODPR", "THISCALL"): "FH_SCRIPT_PTR_METHODPR"}


def convert_helpers(text):
    """Helpers (lambdas) that register many functions of one convention: the convention in the lambda becomes
    FH_SCRIPT_CONV_*, the pointers of its calls FH_SCRIPT_PTR_* (until the next helper of the same name)."""
    count = 0
    while True:
        changed = False
        for m in HELPER.finditer(text):
            name = m.group(1)
            body_end = close_brace(text, m.end() - 1)
            body = text[m.end():body_end]
            c = re.search(r"\b(asCALL_\w+)\b", body)
            if not c or c.group(1) not in CONV:
                continue
            kind = CONV[c.group(1)]
            body = body[:c.start()] + "FH_SCRIPT_CONV_" + kind + body[c.end():]
            nxt = HELPER.search(text, body_end)
            while nxt and nxt.group(1) != name:
                nxt = HELPER.search(text, nxt.end())
            region_end = nxt.start() if nxt else len(text)
            region = text[body_end:region_end]
            out, pos = [], 0
            for call in re.finditer(r"\b%s\s*\(" % re.escape(name), region):
                if call.start() < pos:
                    continue
                cend = close_paren(region, call.end() - 1)
                args = region[call.end():cend - 1]
                new_args, n = re.subn(r"\b(asFUNCTIONPR|asFUNCTION|asMETHODPR|asMETHOD)\s*\(",
                                      lambda a: PTR.get((a.group(1), kind), a.group(1)) + "(", args)
                out.append(region[pos:call.end()])
                out.append(new_args)
                pos = cend - 1
                count += n
            out.append(region[pos:])
            text = text[:m.end()] + body + "".join(out) + text[region_end:]
            changed = True
            break
        if not changed:
            return text, count


# types of helpers that are passed to registration functions, with the convention they register in (uiscriptapi.h:
# the reg of the interface, a std::function, registers global functions)
PARAM_HELPERS = {"FHScriptReg": "CDECL", "REG": "CDECL"}


def convert_param_helpers(text):
    """Functions that take a helper as a parameter (const FHScriptReg & reg): the pointers of its calls in the body
    become FH_SCRIPT_PTR_* of the convention of the helper."""
    count = 0
    for typ, kind in PARAM_HELPERS.items():
        pos = 0
        while True:
            m = re.compile(r"\b%s\s*&\s*(\w+)\s*\)\s*\{" % typ).search(text, pos)
            if not m:
                break
            name = m.group(1)
            body_end = close_brace(text, m.end() - 1)
            body = text[m.end():body_end]
            out, bpos = [], 0
            for call in re.finditer(r"\b%s\s*\(" % re.escape(name), body):
                if call.start() < bpos:
                    continue
                cend = close_paren(body, call.end() - 1)
                args = body[call.end():cend - 1]
                new_args, n = re.subn(r"\b(asFUNCTIONPR|asFUNCTION)\s*\(",
                                      lambda a: PTR[(a.group(1), kind)] + "(", args)
                out.append(body[bpos:call.end()])
                out.append(new_args)
                bpos = cend - 1
                count += n
            out.append(body[bpos:])
            text = text[:m.end()] + "".join(out) + text[body_end:]
            pos = m.end()
    return text, count


def close_brace(s, i):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == "{":
            depth += 1
        elif s[j] == "}":
            depth -= 1
            if depth == 0:
                return j
    return len(s)


def add_include(text):
    if INCLUDE in text:
        return text
    lines = text.split("\n")
    last = -1
    for i, l in enumerate(lines):
        if l.startswith("#include"):
            last = i
    if last < 0:
        # (after the include guard, else at the top)
        for i, l in enumerate(lines):
            if l.startswith("#define"):
                last = i
                break
    lines.insert(last + 1, INCLUDE)
    return "\n".join(lines)


def files(paths):
    for p in paths:
        if os.path.isfile(p):
            yield p
            continue
        for d, _, fs in os.walk(p):
            for f in sorted(fs):
                if f.endswith(EXTS):
                    yield os.path.join(d, f)


def main():
    check = "--check" in sys.argv
    paths = [a for a in sys.argv[1:] if not a.startswith("--")] or [os.path.join(ROOT, f) for f in FOLDERS]
    total = 0
    left_all = []
    for f in files(paths):
        rel = os.path.relpath(f, ROOT)
        if rel in SKIP:
            continue
        with open(f, encoding="utf-8", newline="") as h:
            raw = h.read()
        crlf = "\r\n" in raw
        if "AS_MAX_PORTABILITY" in raw:
            continue  # (an add-on of AngelScript with generic registrations of its own)
        text = raw.replace("\r\n", "\n")
        text, nh = convert_helpers(text)
        text, np_ = convert_param_helpers(text)
        nh += np_
        new, n, left = convert(text)
        n += nh
        left_all += [(rel, l, t) for l, t in left]
        if n == 0:
            continue
        total += n
        new = add_include(new)
        print(f"{rel}: {n}")
        if not check:
            with open(f, "w", encoding="utf-8", newline="") as h:
                h.write(new.replace("\n", "\r\n") if crlf else new)
    print(f"{'would convert' if check else 'converted'} {total} registrations")
    for rel, l, t in left_all:
        print(f"  left native: {rel}:{l}: {t}")
    return 1 if left_all or (check and total) else 0


if __name__ == "__main__":
    sys.exit(main())
