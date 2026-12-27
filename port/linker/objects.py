"""Read symbols and sections from object files and linked programs.

Start with read_symbols for one object and Symbols for the definitions and references across a link.
alignment_check compares the alignment each object requests with the addresses in the program.
Use text_symbols and symbol_at to look up code addresses, or data_symbols and data_at for variables."""

import collections
import bisect
import os
import re
import struct
import subprocess
from pathlib import Path

from .common import environment, find_tool, run
from .compiles import kept_or_built


STRONG_TYPES = set("TDBRGSCui")      # nm: defined, global, not weak
WEAK_TYPES = set("WV")               # nm: defined weak (inline, templates)
UNDEF_TYPES = set("Uwv")             # nm: undefined (w, v: weak undefined)
OWN_TYPES = {"W": "t", "V": "d"}     # nm: a weak definition once it is a file's own; a strong one takes the small letter

GROUP_RE = re.compile(r"^COMDAT group section \[\s*\d+\] `[^']*' \[([^\]]+)\]", re.M)

# nm's letter for a local symbol by its section's name, where it knows it
NM_SECTION_LETTERS = ((".bss", "b"), (".data", "d"), (".debug", "N"), (".rodata", "r"), (".text", "t"))


def section_letter(name, kind, flags):
    """nm's letter for a local symbol of a section: by the section's name where it is one nm knows, else by what the section
    holds."""
    for known, letter in NM_SECTION_LETTERS:
        if name.startswith(known) and name[len(known):len(known) + 1] in ("", *".$0123456789"):
            return letter
    if not flags & 2:                                                # not allocated
        return None
    if flags & 4:
        return "t"
    if kind == 8:
        return "b"
    return "d" if flags & 1 else "r"


def elf_symbols(data):
    """The symbols of a 32-bit ELF object's bytes, as read_symbols gives them, or None where it leaves the object to the
    tools."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        return None
    try:
        shoff, shentsize, shnum, shstrndx = struct.unpack_from("<I", data, 32) + struct.unpack_from("<HHH", data, 46)
        if not shoff or shentsize != 40 or not shnum:
            return None
        heads = [struct.unpack_from("<10I", data, shoff + 40 * i) for i in range(shnum)]
        tables = [h for h in heads if h[1] == 2]                    # SHT_SYMTAB
        if len(tables) != 1 or any(h[1] == 18 for h in heads):      # SHT_SYMTAB_SHNDX
            return None
        content = lambda head: data[head[4]:head[4] + head[5]]
        text = lambda names, at: names[at:names.index(b"\0", at)].decode("utf-8")
        sections, names = content(heads[shstrndx]), content(heads[tables[0][6]])
        letters = [section_letter(text(sections, h[0]), h[1], h[2]) for h in heads]
        entries = list(struct.iter_unpack("<IIIBBH", content(tables[0])))
        # In a COMDAT group, h[7] indexes the symbol that identifies the group.
        groups = [h[7] for h in heads if h[1] == 17 and struct.unpack_from("<I", data, h[4])[0] & 1]
        comdat = set(text(names, entries[i][0]) for i in groups)
        symbols = []
        for at, _, size, info, _, section in entries[1:]:
            if info & 15 in (3, 4):                                 # a section's or a file's: nm leaves them out
                continue
            name, letter = text(names, at), symbol_letter(info >> 4, info & 15, section, letters)
            if letter is None or not name or " " in name:
                return None
            if letter in STRONG_TYPES and name in comdat:
                letter = "W"
            symbols.append((name, letter, size or None if section else None))       # nm writes no size of 0
        return symbols
    except (struct.error, ValueError, IndexError, UnicodeDecodeError):
        return None


def symbol_letter(bind, kind, section, letters):
    """nm's letter of a symbol, or None for one that is left to the tools. bind 10: one in the whole program (GNU); kind 6: a
    thread's own."""
    if bind > 2 and bind != 10 or kind > 2 and kind != 6:
        return None
    if section == 0:
        return "U" if bind != 2 else "v" if kind == 1 else "w"
    if section == 0xfff2:                                           # common
        return "C"
    if bind == 2:
        return "V" if kind == 1 else "W"
    if bind == 10:
        return "u"
    letter = "a" if section == 0xfff1 else letters[section] if section < len(letters) else None
    return letter.upper() if letter and bind == 1 else letter


def read_symbols(obj):
    """Return (name, nm letter, size or None) for each symbol in an object.
    Treat COMDAT group signatures as weak because the linker keeps one copy of each group.
    Read ELF directly to avoid starting nm and readelf for every object. Use them as a fallback."""
    got = own_symbols(obj)
    return got if got is not None else tool_symbols(obj)


def own_symbols(obj):
    """read_symbols by elf_symbols alone: None where it is the tools' to read."""
    try:
        return elf_symbols(Path(obj).read_bytes())
    except OSError:
        return None


_OBJECT_SYMBOLS = {}         # (path, modification time in nanoseconds, file size) -> symbols for this link


def symbols_of(objs, jobs):
    """read_symbols of each object, in order. An object read before in this link and not written since is not read again;
    those left to the tools go jobs at once."""
    def key(obj):
        try:
            st = os.stat(obj)
        except OSError:
            return None
        return str(obj), st.st_mtime_ns, st.st_size

    def keep(job):
        obj, k = job
        got = _OBJECT_SYMBOLS.get(k)
        return got if got is not None else own_symbols(obj)
    objs = [(o, key(o)) for o in objs]
    rows = []
    for (obj, k), syms in zip(objs, kept_or_built(objs, keep, lambda job: tool_symbols(job[0]), jobs)):
        if k is not None:
            _OBJECT_SYMBOLS[k] = syms
        rows.append(list(syms))
    return rows


def tool_symbols(obj):
    """read_symbols by nm and readelf."""
    p = subprocess.run(["nm", "-P", "-S", "--no-sort", str(obj)], capture_output=True,
                       text=True, env=environment())
    g = subprocess.run(["readelf", "-gW", str(obj)], capture_output=True, text=True, env=environment())
    comdat = set(GROUP_RE.findall(g.stdout))
    syms = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        size = None
        if len(parts) >= 4:
            try:
                size = int(parts[3], 16)
            except ValueError:
                size = None
        t = parts[1]
        if t in STRONG_TYPES and parts[0] in comdat:
            t = "W"
        syms.append((parts[0], t, size))
    return syms


def is_elf(path):
    try:
        with open(path, "rb") as f:
            return f.read(4) == b"\x7fELF"
    except OSError:
        return False


# Aligned SSE loads need a 16-byte-aligned address. Compare the alignment each object requests
# with the address the linker assigns. alignment.tsv includes requests of 16 bytes or more and misses,
# except misses for globals joined to their records.
SHN_UNDEF, SHN_ABS, SHN_COMMON, SHN_XINDEX, SHN_LORESERVE = 0, 0xfff1, 0xfff2, 0xffff, 0xff00


def object_alignments(path):
    """{name: (alignment, section)} of the global and weak variables an object defines: the largest power of two that
    divides its place in the section, at most the section's own; what a common symbol asks for."""
    try:
        data = open(path, "rb").read()
    except OSError:
        return {}
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        return {}
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2e)
    if not shoff:
        return {}
    if shnum == 0:
        shnum = struct.unpack_from("<I", data, shoff + 20)[0]
    if shstrndx == SHN_XINDEX:
        shstrndx = struct.unpack_from("<I", data, shoff + 24)[0]
    secs = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
    names_off = secs[shstrndx][4]

    def cstr(off):
        return data[off:data.index(b"\0", off)].decode("latin-1")

    got = {}
    xindex = {}
    for sec in secs:
        if sec[1] == 18:                                 # SHT_SYMTAB_SHNDX
            xindex[sec[6]] = sec
    for k, sec in enumerate(secs):
        if sec[1] != 2:                                  # SHT_SYMTAB
            continue
        strtab = secs[sec[6]][4]
        shx = xindex.get(k)
        for i in range(sec[5] // 16):
            st_name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", data, sec[4] + i * 16)
            if info & 0xf != 1 or info >> 4 not in (1, 2):   # STT_OBJECT, global or weak
                continue
            if shndx == SHN_XINDEX and shx is not None:
                shndx = struct.unpack_from("<I", data, shx[4] + i * 4)[0]
            name = cstr(strtab + st_name)
            if shndx == SHN_COMMON:
                got[name] = (max(1, value), "common")
                continue
            if shndx in (SHN_UNDEF, SHN_ABS) or SHN_LORESERVE <= shndx < SHN_XINDEX or shndx >= len(secs):
                continue
            salign = max(1, secs[shndx][8])
            align = salign if value == 0 else min(salign, value & -value)
            got[name] = (align, cstr(names_off + secs[shndx][0]))
    return got


def alignment_check(image, objs, unlink):
    """Checks whether globals in the linked image keep the alignment their objects request.
    Uses the smallest request for multiple definitions. Missing addresses count as aligned but are not checked.
    Returns (rows for large alignment requests and all misaligned globals, globals checked, objects read)."""
    addrs = {}
    p = run([find_tool("nm") or "nm", "--defined-only", str(image)])
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "BbDdRrGgSsVv":
            try:
                addrs[unlink.get(parts[2], parts[2])] = int(parts[0], 16)
            except ValueError:
                pass
    want = {}
    for path, src in objs:
        for name, (align, sec) in object_alignments(path).items():
            if name not in want or align < want[name][0]:
                want[name] = (align, src, sec)
    rows = []
    for name, (align, src, sec) in sorted(want.items()):
        a = addrs.get(name)
        kept = a is None or a % align == 0
        if align >= 16 or not kept:
            rows.append((name, src, sec, align, a, kept))
    return rows, sum(1 for n in want if n in addrs), len(objs)


def data_symbols(image):
    """[(address, size, name)] of the image's data symbols, by address."""
    p = run([find_tool("nm") or "nm", "-n", "-S", "--defined-only", str(image)])
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in "BbDdRrGgSsVv":
            try:
                out.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
            except ValueError:
                pass
    out.sort()
    return out


def data_at(dsyms, addr):
    """Return (name, offset) for a data symbol containing addr, or (None, 0).
    Search up to eight symbols starting at or before addr to allow for overlapping definitions."""
    i = bisect.bisect_right(sorted_keys(dsyms), addr) - 1
    for j in range(i, max(-1, i - 8), -1):
        a, size, name = dsyms[j]
        if a <= addr < a + max(size, 1):
            return name, addr - a
    return None, 0


# The note that an object's code needs no executable stack: GNU ld gives a program one where a single object lacks it.
STACK_NOTE = '\t.section\t.note.GNU-stack,"",@progbits\n'


def called_names(objs, names):
    """The names among `names` with a PC-relative relocation in some object, taken as evidence of a direct call."""
    names = set(names)
    hit = set()
    for o in sorted(objs):
        p = run(["readelf", "-rW", str(o)])
        for line in p.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 5 and parts[2] in ("R_386_PC32", "R_386_PLT32") and parts[4] in names:
                hit.add(parts[4])
    return hit


def exec_ranges(image):
    """[(first, end)] of the image's executable load segments."""
    p = run(["readelf", "-lW", str(image)])
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 7 and parts[0] == "LOAD" and "E" in "".join(parts[6:-1]):
            try:
                out.append((int(parts[2], 16), int(parts[2], 16) + int(parts[5], 16)))
            except ValueError:
                pass
    return out


def text_symbols(image):
    """Return (address, name) pairs for code symbols in address order.
    Restrict them to executable segments when the segment ranges are available."""
    p = run(["nm", "-n", "--defined-only", str(image)])
    ranges = exec_ranges(image)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1] in "TtWw":
            try:
                a = int(parts[0], 16)
            except ValueError:
                continue
            if not ranges or any(lo <= a < hi for lo, hi in ranges):
                out.append((a, parts[2]))
    return out


_SORTED_KEYS = {}


def sorted_keys(rows):
    """The first items of a sorted list of rows, cached until its length changes. Keep those items unchanged between
    lookups of the words in a thread's stack."""
    hit = _SORTED_KEYS.get(id(rows))
    if hit is None or hit[0] is not rows or hit[1] != len(rows):
        hit = (rows, len(rows), [r[0] for r in rows])
        _SORTED_KEYS[id(rows)] = hit
    return hit[2]


def symbol_at(syms, addr):
    """Return (name, offset) for the last symbol at or below addr in an address-sorted list.
    Return (None, 0) before the first symbol. The caller decides how large an offset is plausible."""
    i = bisect.bisect_right(sorted_keys(syms), addr) - 1
    return (syms[i][1], addr - syms[i][0]) if i >= 0 else (None, 0)


def symbol_address(image, name):
    """The first address nm gives for name in an image, local or global, or None."""
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == name:
            return int(parts[0], 16)
    return None


def image_reader(image):
    """A function that reads size bytes at an address of the image from its load segments' file bytes (None where the file
    does not hold them all)."""
    data = Path(image).read_bytes()
    segs = []
    phoff, = struct.unpack_from("<I", data, 0x1c)
    phsize, phnum = struct.unpack_from("<HH", data, 0x2a)
    for i in range(phnum):
        ptype, off, vaddr, _, filesz = struct.unpack_from("<5I", data, phoff + i * phsize)
        if ptype == 1 and filesz:
            segs.append((vaddr, off, filesz))

    def read(addr, size):
        for vaddr, off, filesz in segs:
            if vaddr <= addr and addr + size <= vaddr + filesz:
                return data[off + addr - vaddr:off + addr - vaddr + size]
        return None
    return read


def image_word_reader(image):
    """The same for the 4-byte word at an address."""
    read = image_reader(image)

    def word(addr):
        held = read(addr, 4)
        return None if held is None else struct.unpack("<I", held)[0]
    return word


class Symbols:
    """Who defines and who asks for each name, over all the objects of a link."""

    def __init__(self, tables, same=None):
        """Index definitions and references by name and list the names that have no definition.
        tables maps each object to its symbols. For references only, same maps a name to the
        name the linker uses in its place."""
        self.strong = collections.defaultdict(list)     # name -> [(object, size)]
        self.weak = collections.defaultdict(list)
        self.code = set()                               # defined strongly as code: a function
        self.asked_by = collections.defaultdict(set)    # name -> objects
        self.asked_weakly = set()
        self.defined_in = collections.defaultdict(set)  # name -> objects with a strong or weak global definition
        for obj, symbols in tables.items():
            for name, kind, size in symbols:
                if kind in UNDEF_TYPES:
                    name = (same or {}).get(name, name)
                    self.asked_by[name].add(obj)
                    if kind != "U":
                        self.asked_weakly.add(name)
                elif kind in STRONG_TYPES or kind in WEAK_TYPES:
                    (self.strong if kind in STRONG_TYPES else self.weak)[name].append((obj, size))
                    self.defined_in[name].add(obj)
                    if kind == "T":
                        self.code.add(name)
        self.undefined = sorted(name for name in self.asked_by if name not in self.defined_in)
