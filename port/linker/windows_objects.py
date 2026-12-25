"""Reading Windows objects, programs and the linker's map."""

import bisect
import re
import struct
from pathlib import Path

from .call_chains import ImageCode
from .common import run
from .names import demangle_all
from .stand_ins import code_only


WINDOWS_BASE = 0x400000            # the image base the linker gives a 32-bit program (the map's addresses)
WINDOWS_GLOBAL_FLOOR = 65536       # a missing global whose size no Linux object gives
COFF_I386 = 0x14c                  # a COFF object's machine field for 32-bit x86

# how the names of the objects begin that hold no game code: the port's, the start-up's, link.py's own
WINDOWS_PORT_OBJECTS = ("port__", "start_", "stand-ins", "work-call")
WINDOWS_MAPPED_SUFFIXES = (".dll", ".exe", ".drv", ".sys", ".ocx", ".cpl", ".acm", ".ax")   # a Windows module's file


def coff_lines(nm, objects, flags=(), step=200):
    """(object, nm's line) for the names of COFF objects, step objects a process: starting one takes longer than reading."""
    by_path = dict((str(o), o) for o in objects)
    paths = list(by_path)
    for i in range(0, len(paths), step):
        for line in run([nm, "-A"] + list(flags) + paths[i:i + step]).stdout.splitlines():
            path, colon, rest = line.partition(": ")
            while colon and path not in by_path:         # a folder's name with a colon in it
                more, colon, rest = rest.partition(": ")
                path += ": " + more
            if colon:
                yield by_path[path], rest


def coff_symbols_of(nm, objects):
    """{object: (the external names it defines, those it refers to)} for COFF objects."""
    got = dict((o, (set(), set())) for o in objects)
    for obj, line in coff_lines(nm, objects):
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1].isupper() and parts[1] != "U":
            got[obj][0].add(parts[2])
        elif len(parts) == 2 and parts[0] == "U":
            got[obj][1].add(parts[1])
    return got


def coff_undefined(nm, objects):
    """[(object, name)] for each name a COFF object of objects refers to and does not define."""
    got = []
    for obj, line in coff_lines(nm, objects, ["-u"]):
        parts = line.split()
        if len(parts) == 2 and parts[0] == "U":
            got.append((obj, parts[1]))
    return got


def windows_elf_name(name):
    """A COFF object's name as the ELF objects spell it: a C name loses its underscore; decorated and C++ names are the same
    in both. An import (__imp_) is named by what it imports."""
    if name.startswith("__imp_"):
        name = name[len("__imp_"):]
    if name.startswith("_") and "@" not in name:
        return name[1:]
    return name


def windows_coff_name(name):
    """windows_elf_name the other way."""
    return name if name.startswith("?") else "_" + name


def pe_reader(path, code_only=False):
    """A function (address from the image's base, n) -> the n bytes there, as a Windows program's file holds them (b"" where
    it holds none); None when the file is no such program. code_only: of its code alone, where every return address lies."""
    try:
        data = Path(path).read_bytes()
        pe = struct.unpack_from("<I", data, 0x3c)[0]
        if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
            return None
        count, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
        first = pe + 24 + optional
        sections = [struct.unpack_from("<IIII", data, first + 40 * i + 8) for i in range(count)
                    if not code_only or struct.unpack_from("<I", data, first + 40 * i + 36)[0] & PE_CODE_FLAGS]
    except (OSError, struct.error):
        return None

    def read(rva, n):
        for vsize, va, raw_size, raw in sections:
            if va <= rva and rva + n <= va + raw_size:
                return data[raw + rva - va:raw + rva - va + n]
        return b""
    return read


# a section's flags that mark it as code: "contains code", "may be executed"
PE_CODE_FLAGS = 0x00000020 | 0x20000000


def follows_call(before):
    """Whether an address follows a call instruction, by the 7 bytes before it, and so is a return address: a call by
    displacement, or through a register or memory in each of its forms. Data on a stack seldom does."""
    if len(before) != 7:
        return False
    if before[2] == 0xE8:
        return True
    for length in range(2, 8):
        at = 7 - length
        if before[at] != 0xFF:
            continue
        modrm = before[at + 1]
        mod, reg, rm = modrm >> 6, (modrm >> 3) & 7, modrm & 7
        if reg != 2:
            continue
        size = 2
        if mod != 3 and rm == 4:
            size += 1                                   # a SIB byte
            if mod == 0 and (before[at + 2] & 7) == 5:
                size += 4                               # [index*scale + disp32]
        if mod == 0 and rm == 5:
            size += 4                                   # [disp32]
        elif mod == 1:
            size += 1
        elif mod == 2:
            size += 4
        if size == length:
            return True
    return False


def windows_map(map_file):
    """lld-link's map: [(address, name)] sorted, and {name: the object or library that defines it}."""
    rows, owner = [], {}
    try:
        text = map_file.read_text(errors="replace")
    except OSError:
        return rows, owner
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]) and \
                re.match(r"^[0-9a-f]{8,16}$", parts[2]):
            rows.append((int(parts[2], 16), parts[1]))
            owner.setdefault(parts[1], parts[-1])
    rows.sort()
    return rows, owner


def windows_where(rows, keys, dem, address):
    """An address of the Windows image by the map's name at or before it."""
    i = bisect.bisect_right(keys, address) - 1
    if i < 0 or address - rows[i][0] >= 0x100000:
        return "0x%08x (outside the image's names)" % address
    name = rows[i][1]
    return "%s+0x%x" % (dem.get(name, name), address - rows[i][0])


def coff_section(path, name):
    """The bytes of a COFF object's section, or None."""
    try:
        data = Path(path).read_bytes()
        if struct.unpack_from("<H", data, 0)[0] != COFF_I386:
            return None
        count, = struct.unpack_from("<H", data, 2)
        optional, = struct.unpack_from("<H", data, 16)
        for i in range(count):
            at = 20 + optional + 40 * i
            sname = data[at:at + 8].rstrip(b"\0").decode("ascii", "replace")
            size, offset = struct.unpack_from("<II", data, at + 16)
            if sname == name:
                return data[offset:offset + size] if offset + size <= len(data) else None
    except (OSError, struct.error):
        pass
    return None


class WindowsCode(ImageCode):
    """A Windows program's functions by address, for the sampler as ImageCode is for a Linux run: by its map's rows, moved by
    delta to where Wine put the program. image, its file, gives the code that tells a return address from another word;
    owner, {name: the object that has it}."""

    def __init__(self, rows, delta=0, image=None, owner=None):
        self.rows, self.keys, self.delta, self.names = rows, [a for a, n in rows], delta, {}
        self.owner = owner or {}
        self.code = pe_reader(image, True) if image is not None and Path(image).exists() else None

    def read(self, addr, n):
        if self.code is None:
            return None
        got = self.code(addr - self.delta - WINDOWS_BASE, n)
        return got if len(got) == n else None

    def function(self, address):
        at = address - self.delta
        i = bisect.bisect_right(self.keys, at) - 1
        if i < 0 or at - self.rows[i][0] >= 0x100000:
            return None
        start, name = self.rows[i]
        if name not in self.names:
            self.names[name] = demangle_all([name]).get(name, name)
        return start + self.delta, self.names[name], self.owner.get(name)
