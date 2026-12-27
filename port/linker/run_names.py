"""Names for a run's addresses: the program's functions and variables, and the PC's libraries."""

import os
import subprocess

from .common import environment, find_tool
from .names import demangle_all
from .objects import data_at, data_symbols, exec_ranges, symbol_at, text_symbols


# A symbol at or below an address is a plausible match only within these byte offsets (exclusive).
EXPORT_OFFSET_LIMIT = 0x10000
PROGRAM_OFFSET_LIMIT = 0x100000

_DYNAMIC_SYMBOLS = {}


def dynamic_symbols(path):
    """[(offset, name)] of a library's exported functions, by offset; read once."""
    if path not in _DYNAMIC_SYMBOLS:
        p = subprocess.run([find_tool("nm") or "nm", "-D", "-n", "--defined-only", path], capture_output=True,
                           text=True, errors="replace", env=environment())
        rows = []
        for line in p.stdout.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "TtWwIi":
                try:
                    rows.append((int(parts[0], 16), parts[2].split("@")[0]))
                except ValueError:
                    pass
        _DYNAMIC_SYMBOLS[path] = rows
    return _DYNAMIC_SYMBOLS[path]


def host_place(maps, addr, image=None):
    """Describe the mapping that contains addr, or return None if none does.
    image identifies the program's own mapping. For executable library mappings, include a nearby exported
    function at or below addr when one is available."""
    for lo, hi, perms, off, path in maps:
        if lo <= addr < hi:
            break
    else:
        return None
    if path == "[vdso]":
        return "the kernel's system call entry (the vdso)"
    if path in ("[stack]",) or path.startswith("[stack:"):
        return "the main thread's stack"
    if path == "[heap]":
        return "the heap"
    if path.startswith("/") and (image is None or os.path.realpath(path) != os.path.realpath(str(image))):
        base = min((start for start, end, access, file_offset, mapped_path in maps
                    if mapped_path == path and file_offset == 0), default=lo - off)
        rel = addr - base
        what = "the host library %s+0x%x" % (os.path.basename(path), rel)
        if "x" in perms:
            name, offset = symbol_at(dynamic_symbols(path), rel)
            if name is not None and offset < EXPORT_OFFSET_LIMIT:
                what += " (after its exported %s+0x%x)" % (name, offset)
        return what
    if path.startswith("/"):
        return "the image's own mapping"
    if "x" in perms:
        return "code the run made at run time (an anonymous executable mapping, as a JIT compiler's)"
    return "anonymous memory (%s, a thread's stack or a large allocation)" % perms


class RunNames:
    """Names a run's addresses: code by function, offset and source file (symbol_sources), data by its global, and what
    lies outside the program by the run's memory map. unlink: {the linker's name: the real one}."""

    def __init__(self, image, unlink=None, symbol_sources=None, maps=None):
        self.image = image
        self.unlink = unlink or {}
        self.symbol_sources = symbol_sources or {}
        self.maps = maps if maps is not None else []
        self.syms = [(a, self.unlink.get(n, n)) for a, n in text_symbols(image)]
        self.sdem = demangle_all(sorted(set(n for _, n in self.syms)))
        self.ranges = exec_ranges(image)
        self.dsyms = None

    def code_at(self, addr):
        """Return the nearest preceding program symbol and byte offset, or None if too far away."""
        name, offset = symbol_at(self.syms, addr)
        return (name, offset) if name is not None and offset < PROGRAM_OFFSET_LIMIT else None

    def in_code(self, addr):
        """Estimate whether addr is in the program's code by its distance from the preceding text symbol."""
        return self.code_at(addr) is not None

    def caller_symbol(self, word):
        """Return the symbol for a possible caller if the byte before the return address is executable."""
        symbol = self.code_at(word - 1)
        if symbol is not None and any(low < word <= high for low, high in self.ranges):
            return symbol[0]
        return None

    def where(self, addr):
        """A code address in words."""
        symbol = self.code_at(addr)
        if symbol is None:
            host = host_place(self.maps, addr, self.image)
            return "0x%08x (outside the image's code%s)" % (addr, ": in " + host if host else "")
        name, off = symbol
        return "%s+0x%x (%s)" % (self.sdem.get(name, name), off, self.symbol_sources.get(name, "the host's code")
                                 if not name.startswith("port_link_") else "stand-ins.s")

    def data_where(self, addr):
        """A data address in words."""
        if self.dsyms is None:
            self.dsyms = [(a, size, self.unlink.get(n, n)) for a, size, n in data_symbols(self.image)]
        name, off = data_at(self.dsyms, addr)
        if name is not None:
            return "0x%08x, %s+0x%x (%s)" % (addr, demangle_all([name]).get(name, name), off,
                                            self.symbol_sources.get(name, "the port's or the host's data"))
        host = host_place(self.maps, addr, self.image)
        return "0x%08x (not a global of the image: %s)" % (
            addr, host or "no mapping in the run's last memory map holds it")

    def host_frames(self, words, most=4):
        """Return up to most distinct library frames before the first return address in the program's code.
        Look up the byte before each possible return address to find the caller. Some stack words may be stale."""
        got = []
        for a in words:
            # A stand-in also marks the end of the library frames.
            if self.caller_symbol(a) is not None:
                break
            host = host_place(self.maps, a - 1, self.image)
            if host and host.startswith("the host library") and "(after its exported" in host:
                w = "0x%08x (%s)" % (a - 1, host)
                if w not in got:
                    got.append(w)
        return got[:most]
