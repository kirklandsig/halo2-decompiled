"""Reading Windows objects, programs and the linker's map.

Use coff_section for a section of a Windows object (COFF) and pe_reader for bytes
in a Windows executable (PE). WindowsCode uses the map to name addresses."""

import bisect
import collections
import re
import struct
from pathlib import Path

from whole import COFF_CODE

from .call_chains import ImageCode
from .common import run
from .names import demangle_all


WINDOWS_BASE = 0x400000            # the image base the linker gives a 32-bit program (the map's addresses)
WINDOWS_GLOBAL_MIN_SIZE = 16       # least space reserved for a missing global
WINDOWS_GLOBAL_DEFAULT_SIZE = 65536  # a missing global whose size no Linux object gives
COFF_I386 = 0x14c                  # a COFF object's machine field for 32-bit x86

PE_HEADER_OFFSET = 0x3c          # file offset of the pointer to the PE signature
PE_SIGNATURE = b"PE\0\0"
PE_CODE_FLAGS = COFF_CODE | 0x20000000    # contains code or may be executed
MAX_SYMBOL_DISTANCE = 0x100000   # exclusive upper bound on an address's distance from a map symbol

# The same COFF header starts an object file and follows the PE signature in an executable.
COFF_HEADER_SIZE = 20
COFF_SECTION_SIZE = 40
COFF_SECTION_FLAGS_OFFSET = 36
WindowsSection = collections.namedtuple("WindowsSection", "name address file_size file_offset flags_at")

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
    """Return the COFF spelling of a plain C name or a Microsoft C++ name from the Linux link.
    Names beginning with '?' stay unchanged. Every other name gains an underscore.
    Do not use this to reverse windows_elf_name for decorated C names."""
    return name if name.startswith("?") else "_" + name


def coff_sections(data, header):
    """Yield a WindowsSection for each section, in file order. header is the COFF header's offset in data.
    flags_at is the offset in data of the section's flags. Only a code search needs to read them."""
    _, count, optional_size = struct.unpack_from("<HH12xH", data, header)
    first = header + COFF_HEADER_SIZE + optional_size
    for i in range(count):
        at = first + i * COFF_SECTION_SIZE
        name, address, size, offset = struct.unpack_from("<8s4xIII", data, at)
        yield WindowsSection(name, address, size, offset, at + COFF_SECTION_FLAGS_OFFSET)


def pe_reader(path, code_only=False):
    """Return a reader for bytes at an address relative to the image base, or None for an unreadable program.
    The reader returns b"" outside the file-backed sections. With code_only it searches only code sections."""
    try:
        data = Path(path).read_bytes()
        pe, = struct.unpack_from("<I", data, PE_HEADER_OFFSET)
        if data[:2] != b"MZ" or not data.startswith(PE_SIGNATURE, pe):
            return None
        sections = []
        for section in coff_sections(data, pe + len(PE_SIGNATURE)):
            if code_only:
                flags, = struct.unpack_from("<I", data, section.flags_at)
                if not flags & PE_CODE_FLAGS:
                    continue
            sections.append(section)
    except (OSError, struct.error):
        return None

    def read(rva, n):
        for section in sections:
            within = rva - section.address
            if 0 <= within and within + n <= section.file_size:
                start = section.file_offset + within
                return data[start:start + n]
        return b""
    return read


def windows_map_symbols(map_file):
    """Yield (address, name, owner, is data) for each symbol row of lld-link's map, in the map's order.
    owner is the object or library that defines the name. is data is False for a symbol in a code section.
    Yield nothing if the map cannot be read."""
    try:
        text = Path(map_file).read_text(errors="replace")
    except OSError:
        return
    code = set()
    for line in text.splitlines():
        parts = line.split()
        if len(parts) < 4:
            continue
        location = re.fullmatch(r"([0-9a-f]{4}):[0-9a-f]{8}", parts[0])
        if not location:
            continue
        section = location.group(1)
        # Section rows have a length ending in H instead of a symbol name.
        heading = len(parts) == 4 and parts[1].endswith("H")
        if heading and parts[3] == "CODE":
            code.add(section)
        if re.fullmatch(r"[0-9a-f]{8,16}", parts[2]):
            yield int(parts[2], 16), parts[1], parts[-1], not heading and section not in code


def index_windows_symbols(symbols):
    """Sort map symbols by address and keep the first object or library that defines each name."""
    rows, owner = [], {}
    for address, name, obj, _ in symbols:
        rows.append((address, name))
        owner.setdefault(name, obj)
    rows.sort()
    return rows, owner


def windows_map(map_file):
    """lld-link's map: [(address, name)] sorted, and {name: the object or library that defines it}."""
    return index_windows_symbols(windows_map_symbols(map_file))


def coff_section(path, name):
    """The bytes of a COFF object's section, or None."""
    try:
        data = Path(path).read_bytes()
        if struct.unpack_from("<H", data, 0)[0] != COFF_I386:
            return None
        for section in coff_sections(data, 0):
            if section.name.rstrip(b"\0").decode("ascii", "replace") == name:
                end = section.file_offset + section.file_size
                return data[section.file_offset:end] if end <= len(data) else None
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
        """(start, name, the object that defines it or None) of the last map symbol at or below address.
        None if address is below the program or too far above the symbol.
        ImageCode.function gives the source file in the third place."""
        at = address - self.delta
        i = bisect.bisect_right(self.keys, at) - 1
        # The map lists undefined names at zero.
        if at < WINDOWS_BASE or i < 0 or at - self.rows[i][0] >= MAX_SYMBOL_DISTANCE:
            return None
        start, name = self.rows[i]
        if name not in self.names:
            self.names[name] = demangle_all([name]).get(name, name)
        return start + self.delta, self.names[name], self.owner.get(name)

    def place(self, address):
        """An address in words, or None without a nearby preceding map symbol."""
        function = self.function(address)
        return function and "%s+0x%x" % (function[1], address - function[0])
