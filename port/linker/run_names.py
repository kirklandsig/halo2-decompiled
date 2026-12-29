"""Names for a run's addresses: the program's functions and variables, and the PC's libraries."""

import os
import subprocess
from dataclasses import dataclass
from typing import Optional

from .common import environment, find_tool
from .names import demangle_all
from .objects import (
    NM_EXPORT_TYPES, SYMBOL_DISTANCE_LIMIT, data_at, data_symbols, exec_ranges, nm_fields, symbol_at, text_symbols
)


# A library export is a plausible match only below this byte offset.
EXPORT_OFFSET_LIMIT = 0x10000

_DYNAMIC_SYMBOLS = {}


def dynamic_symbols(path):
    """[(offset, name)] of a library's exported functions, by offset; read once."""
    if path not in _DYNAMIC_SYMBOLS:
        p = subprocess.run([find_tool("nm") or "nm", "-D", "-n", "--defined-only", path], capture_output=True,
                           text=True, errors="replace", env=environment())
        rows = []
        for parts in nm_fields(p):
            if len(parts) == 3 and parts[1] in NM_EXPORT_TYPES:
                try:
                    rows.append((int(parts[0], 16), parts[2].split("@")[0]))
                except ValueError:
                    pass
        _DYNAMIC_SYMBOLS[path] = rows
    return _DYNAMIC_SYMBOLS[path]


@dataclass
class HostPlace:
    """A mapped address and the nearby library export, if any."""
    description: str
    export: Optional[str] = None
    offset: int = 0

    def describe(self):
        """Include the export and byte offset when the library has a close match."""
        if self.export is None:
            return self.description
        return self.description + " (after its exported %s+0x%x)" % (self.export, self.offset)


def find_host_place(maps, addr, image):
    """Find the mapping that contains addr, or return None if none does.
    image identifies the program's own mapping. For executable library mappings, include a nearby exported
    function at or below addr when one is available."""
    for lo, hi, perms, off, path in maps:
        if lo <= addr < hi:
            break
    else:
        return None
    if path == "[vdso]":
        return HostPlace("the kernel's system call entry (the vdso)")
    if path == "[stack]" or path.startswith("[stack:"):
        return HostPlace("the main thread's stack")
    if path == "[heap]":
        return HostPlace("the heap")
    if path.startswith("/") and (image is None or os.path.realpath(path) != os.path.realpath(str(image))):
        base = min((start for start, end, access, file_offset, mapped_path in maps
                    if mapped_path == path and file_offset == 0), default=lo - off)
        rel = addr - base
        what = "the host library %s+0x%x" % (os.path.basename(path), rel)
        if "x" in perms:
            name, offset = symbol_at(dynamic_symbols(path), rel)
            if name is not None and offset < EXPORT_OFFSET_LIMIT:
                return HostPlace(what, name, offset)
        return HostPlace(what)
    if path.startswith("/"):
        return HostPlace("the image's own mapping")
    if "x" in perms:
        return HostPlace("code the run made at run time (an anonymous executable mapping, as a JIT compiler's)")
    return HostPlace("anonymous memory (%s, a thread's stack or a large allocation)" % perms)


def host_place(maps, addr, image=None):
    """Describe the mapping that contains addr, or return None if none does."""
    place = find_host_place(maps, addr, image)
    return place.describe() if place else None


class RunNames:
    """Names a run's addresses: code by function, offset and source file (symbol_sources), data by its global, and what
    lies outside the program by the run's memory map. unlink: {the linker's name: the real one}."""

    def __init__(self, image, unlink=None, symbol_sources=None, maps=None):
        self.image = image
        self.unlink = unlink or {}
        self.symbol_sources = symbol_sources or {}
        self.maps = maps if maps is not None else []
        self.syms = [(a, self.unlink.get(n, n)) for a, n in text_symbols(image)]
        self.readable_names = demangle_all(sorted(set(n for _, n in self.syms)))
        self.ranges = exec_ranges(image)
        self.dsyms = None

    def code_at(self, addr):
        """Return the nearest preceding program symbol and byte offset, or None if too far away."""
        name, offset = symbol_at(self.syms, addr)
        return (name, offset) if name is not None and offset < SYMBOL_DISTANCE_LIMIT else None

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
        fallback = "stand-ins.s" if name.startswith("port_link_") else "the host's code"
        source = self.symbol_sources.get(name, fallback)
        return "%s+0x%x (%s)" % (self.readable_names.get(name, name), off, source)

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
            place = find_host_place(self.maps, a - 1, self.image)
            if place and place.export is not None:
                frame = "0x%08x (%s)" % (a - 1, place.describe())
                if frame not in got:
                    got.append(frame)
        return got[:most]
