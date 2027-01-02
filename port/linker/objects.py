"""Read symbols and sections from object files and linked programs.

Start with read_symbols for one object and Symbols for the definitions and references across a link.
alignment_check compares the smallest alignment requested for each global with its address in the program.
Use text_symbols and symbol_at to look up code addresses, or data_symbols and data_at for variables.
Use image_reader to read a program's bytes at an address, and load_segments for its program headers."""

import collections
import bisect
import os
import re
import struct
import subprocess
from pathlib import Path

from saved_state import ELF_PROGRAM_STRIDE_OFFSET, ELF_PROGRAM_TABLE_OFFSET
from whole import (
    ELF_HEADER_SIZE, ELF_REL, ELF_RELA, ELF_SECTION_HEADER, ELF_SECTION_STRIDE_OFFSET, ELF_SECTION_TABLE_OFFSET,
    ELF_SYMBOL as ELF_SYMBOL_ENTRY, ELF_TITLE_TABLE_OFFSET, ElfSection
)

from .common import environment, find_tool, run
from .compiles import kept_or_built


STRONG_TYPES = set("TDBRGSCui")      # nm: defined, global, not weak
WEAK_TYPES = set("WV")               # nm: defined weak (inline, templates)
UNDEF_TYPES = set("Uwv")             # nm: undefined (w, v: weak undefined)
NM_TEXT_TYPES = "TtWw"               # nm: text and weak symbols in a code lookup
NM_EXPORT_TYPES = NM_TEXT_TYPES + "Ii"  # Also accept indirect symbols when looking up library exports.
NM_DATA_TYPES = "BbDdRrGgSsV"       # nm: data symbols, including local and weak definitions
NM_WRITABLE_DATA_TYPES = "BbDdGgSs"  # nm: of those, the ones that a program can write to, but for the weak ones
OWN_TYPES = {"W": "t", "V": "d"}     # Report localized weak definitions as t or d and strong ones in lowercase.

GROUP_RE = re.compile(r"^COMDAT group section \[\s*\d+\] `[^']*' \[([^\]]+)\]", re.M)

# The link reads 32-bit little-endian ELF. Keep the file format separate from each check's
# rules for missing tables, extended section indexes and unsupported objects.
SHT_SYMTAB, SHT_RELA, SHT_NOBITS, SHT_REL, SHT_GROUP, SHT_SYMTAB_SHNDX = 2, 4, 8, 9, 17, 18
SHF_WRITE, SHF_ALLOC, SHF_EXECINSTR = 1, 2, 4
SHN_UNDEF, SHN_ABS, SHN_COMMON, SHN_XINDEX, SHN_LORESERVE = 0, 0xfff1, 0xfff2, 0xffff, 0xff00
# A symbol's info byte holds its type (STT) in the low four bits and binding (STB) in the high four.
STT_OBJECT, STT_FUNC, STT_SECTION, STT_FILE, STT_TLS = 1, 2, 3, 4, 6
STB_LOCAL, STB_GLOBAL, STB_WEAK, STB_GNU_UNIQUE = 0, 1, 2, 10
GRP_COMDAT = 1
R_386_32, R_386_PC32, R_386_PLT32, R_386_GOTOFF, R_386_GOTPC = 1, 2, 4, 9, 10


def elf_section_table(data):
    """Read the section table's file offset, entry size and count as stored in the ELF header."""
    offset, = struct.unpack_from("<I", data, ELF_SECTION_TABLE_OFFSET)
    step, count = struct.unpack_from("<HH", data, ELF_SECTION_STRIDE_OFFSET)
    return offset, step, count


def elf_section_names_index(data):
    """Read the section name table index, which can be SHN_XINDEX for an extended index."""
    return struct.unpack_from("<H", data, ELF_TITLE_TABLE_OFFSET)[0]


def elf_sections(data, offset, step, count):
    """Read the section headers in index order, including the reserved entry at index zero."""
    return [ElfSection(*ELF_SECTION_HEADER.unpack_from(data, offset + i * step)) for i in range(count)]


def elf_symbol_entries(data, table):
    """Read raw symbol entries, including the null symbol, from one symbol table."""
    return ELF_SYMBOL_ENTRY.iter_unpack(data[table.start:table.start + table.length])


def comdat_letter(name, letter, signatures):
    """Count a strong COMDAT signature as weak because the linker keeps only one copy of the group."""
    return "W" if letter in STRONG_TYPES and name in signatures else letter


# nm's letter for a local symbol by its section's name, where it knows it
NM_SECTION_LETTERS = ((".bss", "b"), (".data", "d"), (".debug", "N"), (".rodata", "r"), (".text", "t"))


def section_letter(name, kind, flags):
    """nm's letter for a local symbol of a section: by the section's name where it is one nm knows, else by what the section
    holds. Return None if nm does not know the name and the section is no part of the loaded program."""
    for known, letter in NM_SECTION_LETTERS:
        if name.startswith(known) and name[len(known):len(known) + 1] in ("", *".$0123456789"):
            return letter
    if not flags & SHF_ALLOC:
        return None
    if flags & SHF_EXECINSTR:
        return "t"
    if kind == SHT_NOBITS:
        return "b"
    return "d" if flags & SHF_WRITE else "r"


def elf_symbols(data):
    """Read the symbols from a 32-bit ELF object's bytes, in the form read_symbols gives them.
    Return None if nm and readelf have to read the object (tool_symbols)."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        return None
    try:
        shoff, shentsize, shnum = elf_section_table(data)
        shstrndx = elf_section_names_index(data)
        if not shoff or shentsize != ELF_SECTION_HEADER.size or not shnum:
            return None
        heads = elf_sections(data, shoff, shentsize, shnum)
        tables = [h for h in heads if h.kind == SHT_SYMTAB]
        if len(tables) != 1 or any(h.kind == SHT_SYMTAB_SHNDX for h in heads):
            return None
        content = lambda head: data[head.start:head.start + head.length]
        text = lambda names, at: names[at:names.index(b"\0", at)].decode("utf-8")
        sections, names = content(heads[shstrndx]), content(heads[tables[0].link])
        letters = [section_letter(text(sections, h.title), h.kind, h.flags) for h in heads]
        entries = list(elf_symbol_entries(data, tables[0]))
        # A group header's info field indexes the symbol that identifies the group.
        groups = [h.of for h in heads if h.kind == SHT_GROUP and struct.unpack_from("<I", data, h.start)[0] & GRP_COMDAT]
        comdat = set(text(names, entries[i][0]) for i in groups)
        symbols = []
        for at, _, size, info, _, section in entries[1:]:
            if info & 15 in (STT_SECTION, STT_FILE):  # nm omits these
                continue
            name, letter = text(names, at), symbol_letter(info >> 4, info & 15, section, letters)
            if letter is None or not name or " " in name:
                return None
            letter = comdat_letter(name, letter, comdat)
            symbols.append((name, letter, size or None if section else None))       # nm writes no size of 0
        return symbols
    except (struct.error, ValueError, IndexError, UnicodeDecodeError):
        return None


def symbol_letter(bind, kind, section, letters):
    """Return nm's letter for a symbol, or None to leave an unfamiliar binding or type to the tools.
    GNU unique symbols have one instance in the program. TLS symbols have one per thread."""
    if (bind > STB_WEAK and bind != STB_GNU_UNIQUE) or (kind > STT_FUNC and kind != STT_TLS):
        return None
    if section == SHN_UNDEF:
        if bind != STB_WEAK:
            return "U"
        return "v" if kind == STT_OBJECT else "w"
    if section == SHN_COMMON:
        return "C"
    if bind == STB_WEAK:
        return "V" if kind == STT_OBJECT else "W"
    if bind == STB_GNU_UNIQUE:
        return "u"
    if section == SHN_ABS:
        letter = "a"
    else:
        letter = letters[section] if section < len(letters) else None
    return letter.upper() if letter and bind == STB_GLOBAL else letter


def source_by_object(results):
    return {result["object"]: result["file"] for result in results}


def read_symbols(obj):
    """Return (name, nm letter, size or None) for each symbol in an object.
    Treat strong COMDAT group signatures as weak because the linker keeps one copy of each group.
    Read ELF directly to avoid starting nm and readelf for every object. Use them as a fallback."""
    got = own_symbols(obj)
    return got if got is not None else tool_symbols(obj)


def own_symbols(obj):
    """Read the object's symbols directly from its ELF bytes.
    Return None if the file cannot be read or elf_symbols cannot handle it. The caller can then try nm and readelf."""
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


def nm_fields(result, maxsplit=-1):
    """Yield the fields of each nm line. By default, split at every run of whitespace.
    Pass maxsplit=2 to keep a code name with spaces together in the third field.
    Callers choose the command because object files, linked programs and shared libraries need different nm options."""
    for line in result.stdout.splitlines():
        yield line.split(None, maxsplit)


def writable_data_symbols(image):
    """Yield writable, non-weak data names and their hexadecimal addresses for the run and script counters."""
    result = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for parts in nm_fields(result):
        if len(parts) == 3 and parts[1] in NM_WRITABLE_DATA_TYPES:
            yield parts[2], parts[0]


def nm_definitions(image, *options, maxsplit=-1):
    """Read the definitions in a linked image, with sizes when nm gets -S.
    Pass maxsplit=2 to keep spaces in code names."""
    result = run([find_tool("nm") or "nm", *options, "--defined-only", str(image)])
    return nm_fields(result, maxsplit)


def tool_symbols(obj):
    """read_symbols by nm and readelf."""
    p = subprocess.run(["nm", "-P", "-S", "--no-sort", str(obj)], capture_output=True,
                       text=True, env=environment())
    g = subprocess.run(["readelf", "-gW", str(obj)], capture_output=True, text=True, env=environment())
    comdat = set(GROUP_RE.findall(g.stdout))
    syms = []
    for parts in nm_fields(p):
        if len(parts) < 2:
            continue
        size = None
        if len(parts) >= 4:
            try:
                size = int(parts[3], 16)
            except ValueError:
                size = None
        syms.append((parts[0], comdat_letter(parts[0], parts[1], comdat), size))
    return syms


def is_elf(path):
    try:
        with open(path, "rb") as f:
            return f.read(4) == b"\x7fELF"
    except OSError:
        return False


def read_elf_object(path):
    """Read a little-endian 32-bit ELF object, or return None for a missing file or another format."""
    try:
        with open(path, "rb") as file:
            data = file.read()
    except OSError:
        return None
    if len(data) < ELF_HEADER_SIZE or data[:6] != b"\x7fELF\x01\x01":
        return None
    return data


# Aligned SSE loads need a 16-byte-aligned address. Compare the alignment each object requests
# with the address the linker assigns. alignment.tsv includes requests of 16 bytes or more and misses,
# except misses for globals joined to their records.


def object_alignments(path):
    """{name: (alignment, section)} of the global and weak variables an object defines: the largest power of two that
    divides its place in the section, at most the section's own; what a common symbol asks for."""
    data = read_elf_object(path)
    if data is None:
        return {}
    shoff, shentsize, shnum = elf_section_table(data)
    shstrndx = elf_section_names_index(data)
    if not shoff:
        return {}
    if not shnum or shstrndx == SHN_XINDEX:
        reserved = ElfSection(*ELF_SECTION_HEADER.unpack_from(data, shoff))
        if not shnum:
            shnum = reserved.length
        if shstrndx == SHN_XINDEX:
            shstrndx = reserved.link
    secs = elf_sections(data, shoff, shentsize, shnum)
    names_off = secs[shstrndx].start

    def cstr(off):
        return data[off:data.index(b"\0", off)].decode("latin-1")

    got = {}
    xindex = {sec.link: sec for sec in secs if sec.kind == SHT_SYMTAB_SHNDX}
    for k, sec in enumerate(secs):
        if sec.kind != SHT_SYMTAB:
            continue
        strtab = secs[sec.link].start
        shx = xindex.get(k)
        # Alignment checks use the symbol index and ignore a partial trailing entry.
        for i in range(sec.length // ELF_SYMBOL_ENTRY.size):
            st_name, value, _, info, _, shndx = ELF_SYMBOL_ENTRY.unpack_from(data, sec.start + i * ELF_SYMBOL_ENTRY.size)
            if info & 0xf != STT_OBJECT or info >> 4 not in (STB_GLOBAL, STB_WEAK):
                continue
            if shndx == SHN_XINDEX and shx is not None:
                shndx = struct.unpack_from("<I", data, shx.start + i * 4)[0]
            name = cstr(strtab + st_name)
            if shndx == SHN_COMMON:
                got[name] = (max(1, value), "common")
                continue
            if shndx in (SHN_UNDEF, SHN_ABS) or SHN_LORESERVE <= shndx < SHN_XINDEX or shndx >= len(secs):
                continue
            salign = max(1, secs[shndx].alignment)
            align = salign if value == 0 else min(salign, value & -value)
            got[name] = (align, cstr(names_off + secs[shndx].title))
    return got


def alignment_check(image, objs, unlink):
    """Checks whether globals in the linked image keep the alignment their objects request.
    Uses the smallest request for multiple definitions. Missing addresses count as aligned but are not checked.
    Returns (rows for large alignment requests and all misaligned globals, globals checked, objects supplied).
    The object count includes files that could not be read."""
    addrs = {}
    for parts in nm_definitions(image):
        if len(parts) == 3 and parts[1] in NM_DATA_TYPES:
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
    out = []
    for parts in nm_definitions(image, "-n", "-S"):
        if len(parts) == 4 and parts[2] in NM_DATA_TYPES:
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
    Restrict them to executable segments when the segment ranges are available.
    Leave out GCC's own labels inside a function (.L81), which would stand in the function's place in a report."""
    definitions = nm_definitions(image, "-n", maxsplit=2)
    ranges = exec_ranges(image)
    out = []
    for parts in definitions:
        if len(parts) == 3 and parts[1] in NM_TEXT_TYPES and not parts[2].startswith(".L"):
            try:
                a = int(parts[0], 16)
            except ValueError:
                continue
            if not ranges or any(lo <= a < hi for lo, hi in ranges):
                out.append((a, parts[2]))
    return out


_SORTED_KEYS = {}


def sorted_keys(rows):
    """Return the first item of each row in a sorted list. The result is cached until the list's length changes,
    so the caller must not change those items in place. The cache serves the lookups of the words in a thread's stack."""
    hit = _SORTED_KEYS.get(id(rows))
    if hit is None or hit[0] is not rows or hit[1] != len(rows):
        hit = (rows, len(rows), [r[0] for r in rows])
        _SORTED_KEYS[id(rows)] = hit
    return hit[2]


SYMBOL_DISTANCE_LIMIT = 0x100000  # An offset this large is no longer evidence of a caller.


def symbol_at(syms, addr):
    """Return (name, offset) for the last symbol at or below addr in an address-sorted list.
    Return (None, 0) before the first symbol. The caller decides how large an offset is plausible."""
    i = bisect.bisect_right(sorted_keys(syms), addr) - 1
    return (syms[i][1], addr - syms[i][0]) if i >= 0 else (None, 0)


PT_LOAD, PF_X = 1, 1  # Loadable segment type and executable permission in an ELF program header.
ELF_LOAD_HEADER = struct.Struct("<5I")   # Through the size in the file.
ELF_CODE_HEADER = struct.Struct("<7I")   # Also read the size in memory and the permissions.


def load_segments(data, layout):
    """Yield the requested prefix of each loadable program header in file order."""
    phoff, = struct.unpack_from("<I", data, ELF_PROGRAM_TABLE_OFFSET)
    phsize, phnum = struct.unpack_from("<HH", data, ELF_PROGRAM_STRIDE_OFFSET)
    for i in range(phnum):
        header = layout.unpack_from(data, phoff + i * phsize)
        if header[0] == PT_LOAD:
            yield header


def segment_reader(segments):
    """Return a function that reads bytes at a given address and size.
    Each segment gives (address, length, data, offset in data). The reader returns
    None unless one segment contains the entire request."""
    def read(addr, size):
        for address, length, data, offset in segments:
            if address <= addr and addr + size <= address + length:
                start = offset + addr - address
                return data[start:start + size]
        return None
    return read


def image_reader(image):
    """Return a byte reader for the file-backed parts of all load segments."""
    data = Path(image).read_bytes()
    return segment_reader([(addr, size, data, off)
                           for _, off, addr, _, size in load_segments(data, ELF_LOAD_HEADER) if size])


def image_word_reader(read):
    """Return a function that reads a little-endian 4-byte word at an address.
    It returns None if the image byte reader cannot supply the four bytes."""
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
        self.weak_data = set()                         # nm marks weak objects with V
        self.code = set()                               # defined strongly as code: a function
        self.asked_by = collections.defaultdict(set)    # name -> objects
        asked_strongly = set()
        self.defined_in = collections.defaultdict(set)  # name -> objects with a strong or weak global definition
        for obj, symbols in tables.items():
            for name, kind, size in symbols:
                if kind in UNDEF_TYPES:
                    name = (same or {}).get(name, name)
                    self.asked_by[name].add(obj)
                    if kind == "U":
                        asked_strongly.add(name)
                elif kind in STRONG_TYPES or kind in WEAK_TYPES:
                    (self.strong if kind in STRONG_TYPES else self.weak)[name].append((obj, size))
                    self.defined_in[name].add(obj)
                    if kind == "V":
                        self.weak_data.add(name)
                    if kind == "T":
                        self.code.add(name)
        self.asked_weakly = self.asked_by.keys() - asked_strongly
        self.undefined = sorted(name for name in self.asked_by if name not in self.defined_in)
