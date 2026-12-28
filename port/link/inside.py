#!/usr/bin/env python3
"""Help port/link.py make globals that name fields of a record share its storage.

Suppose one file defines a record at the original game's address 0x4e6950
and another defines g_4e6978. In the game, a write 0x28 bytes into the
record changes g_4e6978. Linking the two definitions separately gives
them separate storage.

plan finds overlaps from the original addresses and the sizes in the Linux
objects (ELF). Planner.judge decides which names belong to the same record.
It takes reviewed decisions from port/link/inside_known.tsv when present.

join edits copies of 32-bit ELF or Windows (COFF) objects. It turns the
separate definition into a reference and defines the name at the
corresponding offset in the record. compare_starts checks the initial values.

Addresses come from config/globals.csv or from names such as g_4e6978.
A field can also reveal its record's address. For example, given
#define g_48574c (g_frame_storage.fog_mode), field_text and
field_places obtain the field offset from the compiler. bases_of subtracts
that offset from 0x48574c to find the start of g_frame_storage.
"""

import collections
import csv
import os
import re
import struct

import whole

# g_<address>, and g_<word>_<address> where the address can be the object's
# (named_address); as the objects spell it: plain (a C name, or a C++ one in
# a Linux-named object, whose own C++ names are _ZL<length>name) or
# ?name@@3<type> (a C++ name in a Microsoft-named one)
IDENT_RE = re.compile(r"^(?:\?(g_\w+)@@3|(?:_ZL\d+)?(g_\w+)$)")
# a name with an address defined as something else: a field of a record, mostly
FIELD_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(g_\w+)[ \t]+(?=\S)", re.M)
FIELD_PLACE_RE = re.compile(r"^_?port_place_(\d+)$")
FIELD_LINES = "port_places"                  # the file name the generated lines give the compiler's messages
ADDRESS_RE = re.compile(r"^g_((?:[a-z]+_)*)([0-9a-f]{6})$")

DATA_LETTERS = set("BDRCVWGSubdrgs")         # nm's letters for a variable (port/linker/objects.py's read_symbols)
OWN_LETTERS = set("bdrgs")                   # a file's own (static)
UNDEFINED_LETTERS = set("Uwv")

JOINED, APART, CONSTANT, CANNOT = "joined", "apart", "constant", "cannot be joined"

KNOWN_FILE = "port/link/inside_known.tsv"
LISTED = None                                # listed_globals' table, once it is read

Row = collections.namedtuple("Row", "name ident size record record_name at record_size verdict why homes record_home "
                                    "carry align state")


# ------------------------------------------------------------- the objects

# ELF is the Linux object format. Section fields in order are name, type,
# flags, address, file offset, size, link, info, alignment and entry size.
ELF_EXTENDED_INDICES = 18       # section containing section numbers too large for the symbol entries
ELF_WRITABLE, ELF_GROUP = 1, 0x200
ELF_GLOBAL_OBJECT = (whole.ELF_GLOBAL << 4) | whole.STT_OBJECT
ELF_ALIGNMENT = 16


def read_elf_sections(data):
    """Return the section table offset, section name table index and headers of a 32-bit little-endian ELF object."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("not a 32-bit ELF object")
    offset, = struct.unpack_from("<I", data, whole.ELF_SECTION_TABLE_OFFSET)
    width, count, strings = struct.unpack_from("<HHH", data, whole.ELF_SECTION_STRIDE_OFFSET)
    if width != whole.ELF_SECTION_HEADER.size or not count:
        raise ValueError("no section table this can read")
    return offset, strings, whole.elf_sections(data)


def append_aligned(data, more, alignment):
    """Pad the object with zeros, append more bytes and return their starting offset."""
    data += bytes(-len(data) % alignment)
    at = len(data)
    data += more
    return at


class Elf:
    """A 32-bit little-endian ELF object that can be changed: a definition
    made a reference (undefine), a name added at a place (define), a
    section's bytes written (write) or its alignment raised (align)."""

    def __init__(self, data):
        self.shoff, self.shstrndx, heads = read_elf_sections(data)
        self.data = bytearray(data)
        tables = [i for i, h in enumerate(heads) if h.kind == whole.ELF_SYMBOLS]
        if len(tables) != 1 or any(h.kind == ELF_EXTENDED_INDICES for h in heads):
            raise ValueError("no symbol table this can read")
        self.heads = heads
        self.table = tables[0]
        h = heads[self.table]
        self.strings = h.link
        self.symbols, self.named = [], {}
        for i, symbol in enumerate(whole.read_elf_symbols(data, h)):
            self.symbols.append(symbol)
            if symbol.title and symbol.type not in (whole.ELF_SECTION, whole.ELF_FILE):
                name = self.text(self.strings, symbol.title)
                # a global name before a file's own of the same spelling
                if name not in self.named or symbol.binding:
                    self.named[name] = i
        self.added = []                     # the symbols to write at the table's end
        self.new_text = {}                  # {a string table's section: its new bytes}

    def text(self, table, off):
        section = self.heads[table]
        return whole.elf_string(self.data, section, off).decode("utf-8", "replace")

    def place(self, name):
        """(section, offset in it) of a definition; None when the object has
        none of that name in a section."""
        i = self.named.get(name)
        if i is None:
            return None
        symbol = self.symbols[i]
        if 0 < symbol.section < len(self.heads):
            return symbol.section, symbol.value
        return None

    def one_strong(self, name):
        """Is this a strong definition outside a group the linker keeps only one copy of?"""
        place = self.place(name)
        if place is None:
            return False
        binding = self.symbols[self.named[name]].binding
        return binding == whole.ELF_GLOBAL and not self.heads[place[0]].flags & ELF_GROUP

    def constant(self, name):
        """Whether the definition is in a section nothing may write, once the
        addresses in it are set (.data.rel.ro)."""
        at = self.place(name)
        if at is None:
            return False
        section = self.heads[at[0]]
        return not section.flags & ELF_WRITABLE or self.text(self.shstrndx, section.title).startswith(".data.rel.ro")

    def alignment(self, name):
        sec, value = self.place(name)
        most = max(1, self.heads[sec].alignment)
        return most if not value else min(most, value & -value)

    def bytes_at(self, sec, at, size):
        h = self.heads[sec]
        if h.kind == whole.ELF_NO_BYTES:
            return bytes(size)
        return bytes(self.data[h.start + at:h.start + min(at + size, h.length)]).ljust(size, b"\0")

    def references(self, sec, at, size):
        """{offset from at: (what it refers to, the addend)} for a section's
        bytes."""
        got = {}
        for h in self.heads:
            if h.kind not in (whole.ELF_WITH_ADDED, whole.ELF_REFERENCES) or h.of != sec:
                continue
            record = whole.ELF_RELA if h.kind == whole.ELF_WITH_ADDED else whole.ELF_REL
            for k in range(h.length // record.size):
                # Both records start with offset and info. Only read the addend for bytes in range.
                position = h.start + record.size * k
                off, info = whole.ELF_REL.unpack_from(self.data, position)
                if not at <= off < at + size:
                    continue
                if record is whole.ELF_RELA:
                    add = record.unpack_from(self.data, position)[2]
                else:
                    add, = struct.unpack("<i", self.bytes_at(sec, off, 4))
                symbol = self.symbols[info >> 8]
                if symbol.binding:
                    got[off - at] = (self.text(self.strings, symbol.title), add)
                else:
                    # A local reference names its section and includes the symbol's offset.
                    name = "?"
                    if symbol.section < len(self.heads):
                        name = "the file's own %s" % self.text(self.shstrndx, self.heads[symbol.section].title)
                    got[off - at] = (name, symbol.value + add)
        return got

    def holder(self, section, at):
        """(the global that holds byte at of a section, how far into it), or
        None (a file's own variable)."""
        for name, i in self.named.items():
            symbol = self.symbols[i]
            if not symbol.binding or not 0 < symbol.section < len(self.heads):
                continue
            if symbol.value <= at < symbol.value + symbol.size and self.text(
                    self.shstrndx, self.heads[symbol.section].title) == section:
                return name, at - symbol.value
        return None

    def held(self, name, size):
        """A definition's start value: (its bytes, references)."""
        sec, value = self.place(name)
        return self.bytes_at(sec, value, size), self.references(sec, value, size)

    def _string(self, table, text):
        if table not in self.new_text:
            h = self.heads[table]
            self.new_text[table] = bytearray(self.data[h.start:h.start + h.length])
        at = len(self.new_text[table])
        self.new_text[table] += text.encode() + b"\0"
        return at

    def undefine(self, name):
        i = self.named[name]
        self.symbols[i] = self.symbols[i]._replace(value=0, size=0, info=whole.ELF_GLOBAL << 4, section=0)

    def define(self, name, record, off, size):
        sec, value = self.place(record)
        i = self.named.get(name)
        if i is not None and self.symbols[i].binding:
            # the file refers to the name itself: that entry gets the place
            self.symbols[i] = self.symbols[i]._replace(value=value + off, size=size, info=ELF_GLOBAL_OBJECT,
                                                       other=0, section=sec)
        else:
            title = self._string(self.strings, name)
            self.added.append(whole.ElfSymbol(title, value + off, size, ELF_GLOBAL_OBJECT, 0, sec))

    def write(self, record, off, raw):
        sec, value = self.place(record)
        h = self.heads[sec]
        if h.kind == whole.ELF_NO_BYTES:  # a section with no bytes yet (.bss)
            start = append_aligned(self.data, bytes(h.length), ELF_ALIGNMENT)
            title = self._string(self.shstrndx, ".data")
            self.heads[sec] = h = h._replace(start=start, kind=whole.ELF_PROGBITS, title=title)
        at = h.start + value + off
        self.data[at:at + len(raw)] = raw

    def align(self, record, alignment):
        sec, value = self.place(record)
        if value % alignment:
            return False
        h = self.heads[sec]
        self.heads[sec] = h._replace(alignment=max(h.alignment, alignment))
        return True

    def bytes(self):
        for table, text in self.new_text.items():
            start = append_aligned(self.data, text, 4)
            self.heads[table] = self.heads[table]._replace(start=start, length=len(text))
        self.new_text = {}
        raw = b"".join(whole.ELF_SYMBOL.pack(*e) for e in self.symbols + self.added)
        start = append_aligned(self.data, raw, ELF_ALIGNMENT)
        self.heads[self.table] = self.heads[self.table]._replace(start=start, length=len(raw))
        for i, h in enumerate(self.heads):
            whole.ELF_SECTION_HEADER.pack_into(self.data, self.shoff + whole.ELF_SECTION_HEADER.size * i, *h)
        return bytes(self.data)


# COFF is the Windows object format. Each symbol can be followed by
# auxiliary entries of the same size, which have no name of their own.
COFF_NAME_SIZE = 8  # the value and section follow the symbol's name
COFF_STORAGE_CLASS, COFF_AUX_COUNT = 16, 17
COFF_DATA, COFF_UNINITIALIZED_DATA = 0x40, 0x80
COFF_ALIGNMENT = 4
COFF_ALIGNMENT_SHIFT = 20
COFF_ALIGNMENT_MASK = 0xf << COFF_ALIGNMENT_SHIFT


class Coff:
    """A 32-bit COFF object with the same changes (Elf). Its names carry no
    size, so what is joined is decided from the ELF objects."""

    def __init__(self, data):
        machine, count, _, table, symbols, optional, _ = whole.COFF_HEADER.unpack_from(data)
        if machine != whole.COFF_I386 or not table:
            raise ValueError("not a 32-bit COFF object")
        self.data = bytearray(data)
        self.first = whole.COFF_HEADER.size + optional
        self.heads = [whole.CoffSection(*whole.COFF_SECTION_HEADER.unpack_from(data, self.first + whole.COFF_SECTION_HEADER.size * i))
                      for i in range(count)]
        end = table + whole.COFF_SYMBOL.size * symbols
        self.strings = bytearray(data[end:end + struct.unpack_from("<I", data, end)[0]])
        self.entries = [bytearray(data[at:at + whole.COFF_SYMBOL.size]) for at in range(table, end, whole.COFF_SYMBOL.size)]
        # The editor needs only external and weak names. Using whole.Coff here
        # would decode local names too and read past the declared string table.
        self.named, self.weak = {}, set()
        i = 0
        while i < symbols:
            e = self.entries[i]
            if e[COFF_STORAGE_CLASS] == whole.COFF_EXTERNAL:
                self.named[self.text(e)] = i
            elif e[COFF_STORAGE_CLASS] == whole.COFF_WEAK:  # gives way to any other definition
                self.weak.add(self.text(e))
            i += 1 + e[COFF_AUX_COUNT]

    def text(self, e):
        if e[:4] == b"\0\0\0\0":
            at, = struct.unpack_from("<I", e, 4)
            return self.strings[at:self.strings.index(b"\0", at)].decode("utf-8", "replace")
        return bytes(e[:COFF_NAME_SIZE]).rstrip(b"\0").decode("utf-8", "replace")

    def place(self, name):
        i = self.named.get(name)
        if i is None:
            return None
        value, sec = struct.unpack_from("<Ih", self.entries[i], COFF_NAME_SIZE)
        return (sec, value) if sec > 0 else None

    def one_strong(self, name):
        """Is this a strong definition outside a group the linker keeps only one copy of?"""
        at = self.place(name)
        return at is not None and not self.heads[at[0] - 1].flags & whole.COFF_GROUP

    def is_function(self, name):
        at = self.place(name)
        return at is not None and bool(self.heads[at[0] - 1].flags & whole.COFF_CODE)

    def undefine(self, name):
        self._leave_section(name)
        struct.pack_into("<Ih", self.entries[self.named[name]], COFF_NAME_SIZE, 0, 0)

    def make_own(self, name):
        """A definition no other object sees any longer (a C file's static)."""
        self._leave_section(name)
        self.entries[self.named[name]][COFF_STORAGE_CLASS] = whole.COFF_STATIC

    def _leave_section(self, name):
        """A definition a link keeps one copy of leads its section: without
        that name the section is an ordinary one."""
        index = self.place(name)[0] - 1
        h = self.heads[index]
        self.heads[index] = h._replace(flags=h.flags & ~whole.COFF_GROUP)

    def define(self, name, record, off, size):
        sec, value = self.place(record)
        i = self.named.get(name)
        if i is not None:
            struct.pack_into("<Ih", self.entries[i], COFF_NAME_SIZE, value + off, sec)
            return
        raw = name.encode()
        if len(raw) > COFF_NAME_SIZE:
            offset = len(self.strings)
            self.strings += raw + b"\0"
            raw = struct.pack("<II", 0, offset)
        self.entries.append(bytearray(whole.COFF_SYMBOL.pack(raw, value + off, sec, 0, whole.COFF_EXTERNAL, 0)))

    def write(self, record, off, raw):
        sec, value = self.place(record)
        h = self.heads[sec - 1]
        if h.flags & COFF_UNINITIALIZED_DATA:
            flags = h.flags & ~COFF_UNINITIALIZED_DATA | COFF_DATA
            start = append_aligned(self.data, bytes(h.length), COFF_ALIGNMENT)
            self.heads[sec - 1] = h = h._replace(title=b".data", flags=flags, start=start)
        at = h.start + value + off
        self.data[at:at + len(raw)] = raw

    def align(self, record, alignment):
        sec, value = self.place(record)
        if value % alignment:
            return False
        h = self.heads[sec - 1]
        # The field holds one plus the base-2 logarithm of the alignment.
        encoded = alignment.bit_length() << COFF_ALIGNMENT_SHIFT
        if (h.flags & COFF_ALIGNMENT_MASK) < encoded:
            self.heads[sec - 1] = h._replace(flags=(h.flags & ~COFF_ALIGNMENT_MASK) | encoded)
        return True

    def bytes(self):
        struct.pack_into("<I", self.strings, 0, len(self.strings))
        raw = b"".join(self.entries) + self.strings
        at = append_aligned(self.data, raw, COFF_ALIGNMENT)
        struct.pack_into("<II", self.data, 8, at, len(self.entries))
        for i, h in enumerate(self.heads):
            whole.COFF_SECTION_HEADER.pack_into(self.data, self.first + whole.COFF_SECTION_HEADER.size * i, *h)
        return bytes(self.data)


# ------------------------------------------- code that needs an alignment

# Instructions whose memory operand may need 16-byte alignment.
ALIGNED_RE = re.compile(
    r"v?movap[sd]|v?movdqa|v?movnt(?:p[sd]|dqa?)|(?:add|sub|mul|div|min|max|sqrt|rcp|rsqrt|and|andn|or|xor|shuf|unpck[lh]|"
    r"cmp\w*|hadd|hsub|addsub|blendv?|dp|round)p[sd]|cvt(?:t?p[sd]2dq|dq2ps|pd2ps)|movs[lh]dup|"
    r"p(?!ush|op|ause|refetch|insr|extr|mov)\w+")
OPERAND_RE = re.compile(r"\((%\w+)?(?:,(%\w+)(?:,\d)?)?\)")


def aligned_use(listing, name):
    """What in a disassembly (AT&T form, with its relocations) may need the
    alignment of the global called name, in words: an instruction of
    ALIGNED_RE that names it, or one through a register that may hold its
    address (never the stack's). "" when there is none."""
    code, through = "", ""
    for line in listing.splitlines():
        parts = line.split("\t")
        if "R_386_" in line:
            if code and line.split()[-1].split("+")[0] == name:
                return "its file's code needs its alignment (16: %s)" % code
            code = ""                                           # another object's place, or this one's plain use
            continue
        if code and "(" in code:
            through = through or code
        code = ""
        said = parts[1].split(None, 1) if len(parts) > 1 else []
        if len(said) != 2 or not ALIGNED_RE.fullmatch(said[0]) or "%xmm" not in said[1]:
            continue
        at = OPERAND_RE.search(said[1])
        if at and at.group(1) in ("%esp", "%ebp") or not at and not re.search(r"(?:^|,)-?0x[0-9a-f]+(?:,|$)", said[1]):
            continue
        code = " ".join(parts[1].split())
    if code and "(" in code:
        through = through or code
    return "its file's code may need its alignment (16: %s, through a register)" % through if through else ""


# ------------------------------------------- names defined as a field

def field_names(text):
    """The names with an address that a file's text defines as something
    else, in its order."""
    return list(collections.OrderedDict.fromkeys(n for n in FIELD_RE.findall(text) if address_said(n)))


def field_text(include, names, refused=()):
    """Generate C++ that stores each defined macro's address in port_place_<n>.
    Its relocation identifies the record and the offset of the field.

    refused contains the index of a macro once for each compiler rejection.
    Try &name first, then name itself in case it is already a pointer.
    Skip the macro after two rejections.
    """
    lines = ['#include "%s"' % include]
    rejections = collections.Counter(refused)
    for n, name in enumerate(names):
        times = rejections[n]
        if times < 2:
            lines += ["#ifdef %s" % name, '#line %d "%s"' % (n + 1, FIELD_LINES),
                      'extern "C" char const *const port_place_%d = (char const *)%s(%s);' % (
                          n, "" if times else "&", name), "#endif"]
    return "\n".join(lines) + "\n"


def field_errors(text):
    """The numbers of the names the compiler refused, from its messages (GCC
    puts the error at the definition and names this place in a note)."""
    return set(int(n) - 1 for n in re.findall(
        r"^%s:(\d+):(?:\d+:)? (?:(?:fatal )?error|note: in expansion of macro)" % FIELD_LINES, text, re.M))


def field_places(obj, names):
    """[(name, the object it lies in, how far into it)] from the compiled
    field_text (an Elf). A name whose place the compiler could not work out
    before the program starts has no relocation, and is left out; so is one
    in a variable of the file's own."""
    out = []
    for symbol in obj.named:
        m = FIELD_PLACE_RE.match(symbol)
        if not m or not obj.place(symbol):
            continue
        ref = obj.references(*(obj.place(symbol) + (4,))).get(0)
        if ref and ref[0].startswith("the file's own"):
            ref = obj.holder(ref[0][len("the file's own "):], ref[1])       # GCC names its section
        if ref:
            out.append((names[int(m.group(1))], ref[0], ref[1]))
    return sorted(out)


def bases_of(places):
    """Infer record addresses from (file, field name, record, offset) entries.
    Each distinct field name votes for its address minus its offset.
    If the record has no usable address of its own, accept a unique winner.
    Return ({record: inferred address}, faults). Report conflicting field
    addresses unless the field name's number could mean something else.
    """
    starts = collections.defaultdict(lambda: collections.defaultdict(list))
    for file, name, record, off in places:
        starts[record][address_said(name)[1] - off].append((name, off, file))
    bases, faults = {}, []
    for record in sorted(starts):
        got, plain = starts[record], plain_of(record)
        word, own = address_said(plain) or ("", None)
        if own is not None and word and own not in got:
            own = None                                  # a number of another kind behind a word
        votes = dict((b, len(set(n for n, _, _ in v))) for b, v in got.items())
        best = own if own is not None else max(sorted(votes), key=votes.get)
        if own is None and list(votes.values()).count(votes[best]) == 1:
            bases[record] = best
        for base in sorted(got):
            if base != best:
                # (a name with a word before its number may mean no address by it)
                faults += ["%s is defined as %s+0x%x (%s), which is %06x where %s begins at %06x" % (
                    n, plain, off, file, best + off, plain, best) for n, off, file in sorted(set(got[base]))
                    if not address_said(n)[0]]
    return bases, faults


# ---------------------------------------------------------------- the list

def plain_of(name):
    """A global's plain name as the source has it, from an object's name."""
    m = re.match(r"^(?:\?(\w+)@@3|_ZL?\d+(\w+)$)", name)
    return (m.group(1) or m.group(2)) if m else name


def ident_of(name):
    """Return the source name of a g_ global, or None if IDENT_RE does not
    recognize the object's spelling. The name need not contain an address."""
    m = IDENT_RE.match(name)
    return (m.group(1) or m.group(2)) if m else None


def listed_globals():
    """{name: retail address} of config/globals.csv, empty in a tree without
    one (a test's)."""
    global LISTED
    if LISTED is None:
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "config", "globals.csv")
        table = {}
        if os.path.exists(path):
            with open(path, newline="") as f:
                table = dict((r["name"], int(r["address"], 16)) for r in csv.DictReader(f))
        LISTED = table
    return LISTED


def address_said(ident):
    """(the word before the number in a global's name or "", its retail
    address) by config/globals.csv or by the name itself, or None."""
    listed = listed_globals()
    if ident in listed:
        return "", listed[ident]
    m = ADDRESS_RE.match(ident)
    return (m.group(1), int(m.group(2), 16)) if m else None


def named_address(ident, alignment=None):
    """Return the original address given by ident, or None.
    In a name of the form g_<word>_<six hex digits>, the number may mean
    something else. Check it against the object's alignment, up to four bytes.
    """
    word, a = address_said(ident) or ("", None)
    if word and a % min(alignment or 1, 4):
        return None
    return a


def read_known(text):
    """inside_known.tsv: {(record, name or '*'): (verdict, the record's size,
    the name's offset or None, why)}."""
    lines = [l for l in text.splitlines() if l.strip() and not l.startswith("#")]
    known = {}
    for line in lines[1:]:
        c = line.split("\t")
        known[(c[1], c[3])] = (c[0], int(c[2]), int(c[4], 16) if c[4] != "-" else None, c[5] if len(c) > 5 else "")
    return known


def words(size):
    """The pieces a start value is compared by: (offset, bytes)."""
    return [(i, min(4, size - i)) for i in range(0, size, 4)]


def compare_starts(inner, record, off, size):
    """Compare size bytes of inner's initial value with the record at offset off.
    Both values are (bytes, references). Compare up to four bytes at a time.
    Keep the record's value where inner has only zeros and no references.
    Copy nonzero data into empty words of the record.
    Return (writes, notes, faults), with each write given as (offset in record, bytes).
    """
    carry, notes, faults = [], [], []
    for i, n in words(size):
        a, b = inner[0][i:i + n], record[0][off + i:off + i + n]
        ra = dict((k - i, v) for k, v in inner[1].items() if i <= k < i + n)
        rb = dict((k - off - i, v) for k, v in record[1].items() if off + i <= k < off + i + n)
        if not any(a) and not ra:
            continue                                    # the name has none here: the record's stands
        if ra or rb:
            if ra and rb:
                if ra != rb:
                    notes.append("+0x%x is the address of %s in the name's file and of %s in the record's, which "
                                 "is kept" % (i, ", ".join(v[0] for v in ra.values()),
                                              ", ".join(v[0] for v in rb.values())))
            elif ra:
                faults.append("its start value at +0x%x is an address (%s) that the record's own start value lacks" % (
                    i, ", ".join(v[0] for v in ra.values())))
            else:
                faults.append("its start value at +0x%x is a number, the record's there an address (%s)" % (
                    i, ", ".join(v[0] for v in rb.values())))
        elif not any(b):
            carry.append((off + i, a))
        elif a != b:
            faults.append("its start value at +0x%x (%s) is not the record's there (%s)" % (i, a.hex(), b.hex()))
    return carry, notes, faults


def last_held(held):
    """The byte after the last one a start value sets."""
    raw, refs = held
    return max([len(raw.rstrip(b"\0"))] + [at + 4 for at in refs])


class Global:
    """One global of the objects: every definition of one name, or one
    file's own variable."""

    def __init__(self, name, ident, own):
        self.name, self.ident, self.own = name, ident, own
        self.address, self.size, self.homes = None, 0, []


def globals_by_address(tables, load, bases=None):
    """Return globals in address order, including those only referenced.
    Use the address in the name or the record address inferred from its fields by bases_of."""
    bases = bases or {}
    got = {}
    for key, syms in tables.items():
        for name, letter, size in syms:
            if letter not in DATA_LETTERS and letter not in UNDEFINED_LETTERS or \
                    "g_" not in name[:8] and name not in bases:
                continue
            ident = ident_of(name) if name not in bases else plain_of(name)
            if not ident or name not in bases and not address_said(ident):
                continue
            own = key if letter in OWN_LETTERS else None
            t = got.get((name, own))
            if t is None:
                t = got[(name, own)] = Global(name, ident, own)
            if letter in DATA_LETTERS:
                t.homes.append(key)
                t.size = max(t.size, size or 0)
    out = []
    for t in got.values():
        if t.name in bases:
            t.address = bases[t.name]
            out.append(t)
            continue
        align = None
        if address_said(t.ident)[0] and t.homes:
            obj = load(t.homes[0])
            align = obj.alignment(t.name) if obj and obj.place(t.name) else None
        t.address = named_address(t.ident, align)
        if t.address is not None:
            out.append(t)
    return sorted(out, key=lambda t: (t.address, -t.size, t.name))


def pairs_inside(variables):
    """Return pairs of variables and records whose interiors contain their starts.
    Pass variables in the order returned by globals_by_address.
    The first result lists (variable, record) pairs, outermost record first.
    A variable that starts at the record's own address does not qualify.
    The second result maps each record to the variables in those pairs
    that extend past its end.
    """
    pairs, astride = [], collections.defaultdict(list)
    for i, r in enumerate(variables):
        for t in variables[i + 1:]:
            if t.address >= r.address + r.size:
                break
            if t.address == r.address or not r.homes:
                continue
            pairs.append((t, r))
            if t.address + t.size > r.address + r.size:
                astride[r].append(t)
    return pairs, astride


def holders(t, taken):
    """The records a name is joined to, from the innermost out. taken: {a
    name: the record that takes it}."""
    while t in taken:
        t = taken[t]
        yield t


class Planner:
    """Decide whether each overlapping pair can share storage.
    t is the inner variable, r the enclosing record and off the byte offset of t in r.
    judge chooses a verdict. join checks whether the objects allow it and collects the changes.
    """

    def __init__(self, load, is_array, known, aligned, reached, astride):
        self.load, self.is_array, self.known, self.aligned = load, is_array, known, aligned
        self.reached, self.astride = reached, astride

    def held(self, t):
        obj = self.load(t.homes[0]) if t.homes else None
        return obj.held(t.name, t.size) if obj is not None and obj.place(t.name) else (bytes(t.size), {})

    def constant(self, t):
        obj = self.load(t.homes[0]) if t.homes else None
        return obj is not None and obj.constant(t.name)

    def rule(self, t, r, off):
        """Return a verdict and its reason before applying the reviewed list.
        A read-only variable makes the pair constant. Otherwise keep the
        pair apart if any variable starts inside the record and ends beyond it.
        Join if the code reaches past the inner variable's starting offset
        or the record's initial value extends past that offset.
        Reaching the offset exactly also counts for a record that is not
        an array. Keep the pair apart if none of these tests supports a join.
        """
        if self.constant(r) or self.constant(t):
            return CONSTANT, self.constant_words(t, r, off)
        if self.astride[r]:
            s = self.astride[r][0]
            return APART, "declared too long: %s begins inside it and ends %d bytes past its end" % (
                s.ident, s.address + s.size - r.address - r.size)
        reached, start = self.reached.get(r.name, 0), last_held(self.held(r))
        if reached > off or reached == off and not self.is_array(r.ident):
            return JOINED, "the game's code names the record's byte 0x%x" % reached
        if start > off:
            return JOINED, "the record's own start value fills it to byte 0x%x" % start
        return APART, "not used as one record: the game's code names no place in it past byte 0x%x%s" % (
            reached, ", its start value ends at byte 0x%x" % start if start else "")

    def constant_words(self, t, r, off):
        which = "the object" if self.constant(r) else "the name"
        if self.astride[r]:
            return "%s is read only; declared longer than it is" % which
        carry, _, faults = compare_starts(self.held(t), self.held(r), off, t.size)
        if carry or faults:
            return "%s is read only, and the START VALUES DIFFER: %s" % (which, "; ".join(
                faults or ["the object's is zero at +0x%x" % carry[0][0]]))
        return "%s is read only, the start values the same" % which

    def judge(self, t, r):
        """(verdict, why, state) of a pair. A matching listed verdict takes
        precedence except for constants. State says what is new or differs."""
        off = t.address - r.address
        verdict, why = self.rule(t, r, off)
        if self.known is None or verdict == CONSTANT:
            return verdict, why, ""
        listed = self.known.get((r.ident, t.ident)) or self.known.get((r.ident, "*"))
        if listed is None or listed[1] != r.size or listed[2] not in (None, off):
            return verdict, why, "new"
        if listed[0] != verdict:
            return listed[0], "listed in %s: %s" % (KNOWN_FILE, listed[3]), "listed as %s, the rule says %s" % (listed[0], verdict)
        return verdict, why, ""

    def join(self, t, record, off, state):
        """What it takes to put a name into a record: (why it cannot be,
        what is worth saying, the start value's bytes to write there, the
        alignment the record's section needs)."""
        obj = self.load(record.homes[0])
        if t.own or record.own:
            return ["%s is a file's own variable" % (t.ident if t.own else record.ident)], [], [], 1
        if len(record.homes) != 1 or obj is None or not obj.one_strong(record.name):
            return ["%s has no one definition to take it (%d)" % (record.ident, len(record.homes))], [], [], 1
        faults, notes, carry, align = [], [], [], 1
        for key in t.homes:
            at = self.load(key)
            if at is None or not at.place(t.name):
                faults.append("its definition in %s cannot be read" % key)
                continue
            more, said, wrong = compare_starts(at.held(t.name, t.size), obj.held(record.name, record.size), off, t.size)
            carry += [x for x in more if x not in carry]
            notes += said
            faults += wrong
            align = max(align, at.alignment(t.name))
        # a file may use a table of its own with instructions that need 16
        # bytes of alignment (a compiler gives more, but no instruction the
        # port is built with needs more); none of them fits in less than 16
        # bytes
        align = min(align, 16) if t.size >= 16 else 1
        if align == 16 and off % align:
            uses = self.alignment_uses(t, state)
            faults += ["%s, which byte 0x%x of %s has not" % (use, off, record.ident) for use in uses]
            if not uses:
                notes.append("its file's code has no instruction that needs its alignment")
            align = 1
        elif align == 16 and obj.place(record.name)[1] % align:
            faults.append("%s lies in its object where its alignment (%d) cannot be given" % (record.ident, align))
        return faults, notes, carry, align

    def alignment_uses(self, t, state):
        """Return reasons to keep the variable's 16-byte alignment.
        For a new pair, or without the reviewed list or the instruction
        check, assume the code may need that alignment. Otherwise check
        each defining file. An empty list means the check finds no use
        that requires the alignment."""
        if self.aligned is None or self.known is None or state == "new":
            return ["its file may count on its alignment (16)"]
        return [use for use in (self.aligned(key, t.name) for key in t.homes) if use]

    def row(self, t, r, verdict, why, state, taken):
        """Build the Row for a pair and assign each join to one record.
        Follow nested joins to the outermost record that takes the name.
        A pair can count as joined even if judged apart when the name
        reaches that record through another join. A joined row has no
        record_home if another join already makes the change. Only joined
        rows with a record_home require an edit to an object.
        """
        home, carry, align = r.homes[0] if r.homes else None, [], 1
        if t in taken and taken[t] is not r and (verdict == JOINED or r in holders(t, taken)):
            words = "with %s, which holds both" if verdict == JOINED else "through %s, which is joined to it"
            verdict, why, home = JOINED, words % taken[t].ident, None
        elif verdict == JOINED:
            *_, r = holders(t, taken)
            home = r.homes[0]
            faults, notes, carry, align = self.join(t, r, t.address - r.address, state)
            verdict, why = (CANNOT, "; ".join(faults)) if faults else (JOINED, "; ".join(
                [why] + notes + (["its start value written into the record"] if carry else [])))
        return Row(name=t.name, ident=t.ident, size=t.size, record=r.ident, record_name=r.name, at=t.address - r.address,
                   record_size=r.size, verdict=verdict, why=why, homes=tuple(t.homes), record_home=home, carry=tuple(carry),
                   align=align, state=state)


def plan(tables, load, offsets, is_array, known=None, bases=None, aligned=None):
    """Return one Row for each pair of a name and an object it starts inside.

    tables maps each object to a list of (name, nm letter, size).
    load(object) returns its Elf or None.
    offsets(objects, names) gives the largest constant offset used for each name.
    is_array(plain_name) checks the source declaration.
    known holds reviewed verdicts from read_known. Matching entries keep the
    joins consistent across builds whose code uses different offsets.
    bases supplies the record addresses inferred by bases_of.
    aligned(object, name) describes instructions that may require alignment.
    Without it, assume a misaligned 16-byte requirement cannot be waived.

    The verdict is joined, apart, constant (one variable is read-only),
    or cannot be joined. The row gives the reason.
    """
    pairs, astride = pairs_inside(globals_by_address(tables, load, bases))
    if not pairs:
        return []
    names = set(r.name for _, r in pairs)
    users = [key for key, symbols in tables.items() if any(name in names for name, _, _ in symbols)]
    planner = Planner(load, is_array, known, aligned, offsets(users, sorted(names)), astride)
    judged = [(t, r) + planner.judge(t, r) for t, r in pairs]
    taken = {}
    for t, r, verdict, _, _ in judged:
        if verdict == JOINED:
            taken.setdefault(t, r)
    return [planner.row(*pair, taken) for pair in judged]


def gone(rows, known):
    """The known list's rows, (record, name), that no pair answers any more."""
    have = set((r.record, r.ident) for r in rows) | set((r.record, "*") for r in rows)
    return [k for k in sorted(known) if k not in have]


def to_join(rows):
    return [r for r in rows if r.verdict == JOINED and r.record_home is not None]


def join(rows, copies, read, write, load=Elf, spell=lambda name: name):
    """Apply the planned joins to the object files named in copies.

    copies maps object keys to paths. read(path) returns bytes.
    load parses those bytes as Elf or Coff. spell(name) gives the symbol
    spelling in these objects. write(key, path, bytes) returns the new path.

    Return {object key: new path} for the changed objects. Raise ValueError
    if an object cannot be parsed or a planned join cannot be applied.
    File errors pass through.
    """
    rows = to_join(rows)
    keys = sorted(set(k for r in rows for k in r.homes + (r.record_home,)))
    objs = {}
    for k in keys:
        try:
            objs[k] = load(read(copies[k]))
        except (ValueError, IndexError, struct.error) as e:
            raise ValueError("%s: %s" % (copies[k], e))
    for r in rows:
        for k in r.homes:
            if spell(r.name) in getattr(objs[k], "weak", ()):
                continue        # (COFF) the record's definition takes its place in the link by itself
            if not objs[k].place(spell(r.name)):
                raise ValueError("%s does not define %s" % (copies[k], r.name))
            objs[k].undefine(spell(r.name))
    for r in rows:
        obj, record = objs[r.record_home], spell(r.record_name)
        if not obj.one_strong(record):
            raise ValueError("%s does not define %s once" % (copies[r.record_home], r.record_name))
        if r.align >= 16 and not obj.align(record, r.align):
            raise ValueError("%s: %s cannot be given %d bytes of alignment" % (
                copies[r.record_home], r.record_name, r.align))
        for off, raw in r.carry:
            obj.write(record, off, raw)
        # (a name no file defines has no size: one byte, so that nm lists it)
        obj.define(spell(r.name), record, r.at, r.size or 1)
    return dict((k, write(k, copies[k], objs[k].bytes())) for k in keys)


def joined_tables(rows, tables):
    """Update tables in place to reflect which files define the joined names.
    The original defining files refer to each name and the record's file
    defines it. Keep the original size even when it is zero and join gives
    the ELF symbol one byte so nm lists it.
    """
    letter = {}
    for r in to_join(rows):
        if r.record_home not in letter:
            letter[r.record_home] = dict((n, t) for n, t, s in tables[r.record_home])
        for k in r.homes:
            tables[k] = [(n, "U", None) if n == r.name else (n, t, s) for n, t, s in tables[k]]
        tables[r.record_home] = [x for x in tables[r.record_home] if x[0] != r.name] + [
            (r.name, letter[r.record_home].get(r.record_name, "B"), r.size)]


def misplaced(rows, addresses):
    """The joined names an image does not have at their place in the record:
    [(name, record, offset, where it is)]; addresses: {name: address}."""
    wrong = []
    for r in to_join(rows):
        a, b = addresses.get(r.name), addresses.get(r.record_name)
        if a is None or b is None or a - b != r.at:
            wrong.append((r.ident, r.record, r.at, "not in the image" if a is None or b is None else
                          "at %+d" % (a - b)))
    return wrong
