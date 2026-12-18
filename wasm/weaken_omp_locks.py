#!/usr/bin/env python3
"""Makes the locks of "#pragma omp critical" weak symbols in WebAssembly objects and static libraries.

Clang gives every object that has a critical section (or a reduction that falls back to one) the lock variables
.gomp_critical_user_<name>.var: common symbols elsewhere, one per program, but WebAssembly has no common symbols and
wasm-ld refuses them as duplicates. Marked weak, the linker takes one of them, and every critical section of the
program uses that same lock, as OpenMP requires. The flag is changed in place (one byte), in .o files and in the
members of .a archives; files without such symbols are not touched, so it can run before every link.
Only global symbols are changed: newer LLVM versions give these locks other bindings (local, or common, which
wasm-ld merges itself), and those binding bits must stay as they are.

    python3 wasm/weaken_omp_locks.py file.o lib.a ...
"""
import sys

PREFIX = b".gomp_critical_user_"
WASM_SYM_BINDING_MASK = 0x3
WASM_SYM_BINDING_GLOBAL = 0x0
WASM_SYM_BINDING_WEAK = 0x1
WASM_SYM_BINDING_COMMON = 0x3  # newer LLVM: a defined common symbol has a size and an alignment, no segment
WASM_SYM_UNDEFINED = 0x10
WASM_SYM_EXPLICIT_NAME = 0x40
SYMTAB = 8  # WASM_SYMBOL_TABLE subsection of the linking section


def leb(b, i):
    """An unsigned LEB128 at b[i]: (value, next index)."""
    v = shift = 0
    while True:
        x = b[i]
        i += 1
        v |= (x & 0x7F) << shift
        shift += 7
        if not x & 0x80:
            return v, i


def patch_module(b, start, end):
    """Patches the wasm object in b[start:end]; the number of symbols changed."""
    if b[start:start + 4] != b"\0asm":
        return 0
    i = start + 8
    changed = 0
    while i < end:
        sid = b[i]
        size, j = leb(b, i + 1)
        nxt = j + size
        if sid == 0:  # a custom section: its name, then its content
            n, k = leb(b, j)
            name = bytes(b[k:k + n])
            k += n
            if name == b"linking":
                _version, k = leb(b, k)
                while k < nxt:
                    sub = b[k]
                    ssize, k2 = leb(b, k + 1)
                    if sub == SYMTAB:
                        count, p = leb(b, k2)
                        for _ in range(count):
                            kind = b[p]
                            flags_at = p + 1
                            flags, p = leb(b, flags_at)
                            if kind in (0, 2, 4, 5):  # function, global, event/tag, table: index, then a name
                                _idx, p = leb(b, p)
                                if not (flags & WASM_SYM_UNDEFINED) or (flags & WASM_SYM_EXPLICIT_NAME):
                                    n2, p = leb(b, p)
                                    p += n2
                            elif kind == 1:  # data: a name, then segment, offset and size when defined
                                n2, p = leb(b, p)
                                sym = bytes(b[p:p + n2])
                                p += n2
                                if not flags & WASM_SYM_UNDEFINED:
                                    binding = flags & WASM_SYM_BINDING_MASK
                                    for _ in range(2 if binding == WASM_SYM_BINDING_COMMON else 3):
                                        _v, p = leb(b, p)
                                    # only global ones: local ones belong to their object, common ones wasm-ld merges
                                    if sym.startswith(PREFIX) and binding == WASM_SYM_BINDING_GLOBAL:
                                        if flags < 0x80 and b[flags_at] == flags:
                                            b[flags_at] = flags | WASM_SYM_BINDING_WEAK
                                            changed += 1
                            elif kind == 3:  # section
                                _idx, p = leb(b, p)
                    k = k2 + ssize
        i = nxt
    return changed


def patch_file(path):
    with open(path, "rb") as f:
        b = bytearray(f.read())
    changed = 0
    if b[:8] == b"!<arch>\n":
        i = 8
        while i + 60 <= len(b):
            size = int(b[i + 48:i + 58].decode().strip() or 0)
            data = i + 60
            changed += patch_module(b, data, data + size)
            i = data + size + (size & 1)
    else:
        changed = patch_module(b, 0, len(b))
    if changed:
        with open(path, "r+b") as f:
            f.write(b)
    return changed


def main():
    total = 0
    for p in sys.argv[1:]:
        try:
            total += patch_file(p)
        except (OSError, ValueError, IndexError) as e:
            print(f"weaken_omp_locks: {p}: {e}", file=sys.stderr)
            return 1
    if total:
        print(f"weaken_omp_locks: {total} locks of omp critical made weak")
    return 0


if __name__ == "__main__":
    sys.exit(main())
