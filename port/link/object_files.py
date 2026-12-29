"""Read and change 32-bit objects of the two formats: ELF of Linux (Elf) and COFF of Windows (Coff).

Start with Elf for Linux or Coff for Windows. Both classes edit an object in memory.
They share an interface so the same link step can work with either format.
They can turn a definition into a reference and give a name a place in another variable.
bytes returns the changed object. inside.py uses Elf to examine initial values and
decide which names to join. The Windows link also uses Coff to make functions local
to one object. whole.py has the format constants and the readers that change nothing."""

import struct

import whole

# ELF is the Linux object format. Section fields in order are name, type,
# flags, address, file offset, size, link, info, alignment and entry size.
ELF_EXTENDED_INDICES = 18       # section containing section numbers too large for the symbol entries
ELF_WRITABLE, ELF_GROUP = 1, 0x200
ELF_GLOBAL_OBJECT = (whole.ELF_GLOBAL << 4) | whole.STT_OBJECT
ELF_APPEND_ALIGNMENT = 16      # section bytes and symbols added to the file start at a multiple of this
ELF_STRING_ALIGNMENT = 4


def read_elf_sections(data):
    """Return the section table offset, section name table index and headers of a 32-bit little-endian ELF object."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("not a 32-bit ELF object")
    offset, = struct.unpack_from("<I", data, whole.ELF_SECTION_TABLE_OFFSET)
    width, count, section_names = struct.unpack_from("<HHH", data, whole.ELF_SECTION_STRIDE_OFFSET)
    if width != whole.ELF_SECTION_HEADER.size or not count:
        raise ValueError("no section table this can read")
    return offset, section_names, whole.elf_sections(data)


def append_aligned(data, more, alignment):
    """Pad the object with zeros, append more bytes and return their starting offset."""
    data += bytes(-len(data) % alignment)
    at = len(data)
    data += more
    return at


def write_section_headers(data, start, heads, layout):
    """Write the edited section headers back into the object's original table."""
    for i, header in enumerate(heads):
        layout.pack_into(data, start + i * layout.size, *header)


class Elf:
    """A 32-bit little-endian ELF object that can be changed: a definition
    made a reference (undefine), a name added at a place (define), a
    section's bytes written (write) or its alignment raised (align).
    In these calls record is the name of a variable that this object defines,
    and off is a byte offset from its start. define gives name that place.
    align returns False and changes nothing where the record's offset in its
    section is not a multiple of the alignment.
    named maps names in the original symbol table to their indices.
    It skips section and file symbols and excludes symbols appended by define."""

    def __init__(self, data):
        self.section_table, self.section_names, heads = read_elf_sections(data)
        self.data = bytearray(data)
        tables = [i for i, h in enumerate(heads) if h.kind == whole.ELF_SYMBOLS]
        if len(tables) != 1 or any(h.kind == ELF_EXTENDED_INDICES for h in heads):
            raise ValueError("no symbol table this can read")
        self.heads = heads
        self.table = tables[0]
        h = heads[self.table]
        self.string_section = h.link  # symbol names can share the string table for section names or have their own
        self.symbols, self.named = [], {}
        for i, symbol in enumerate(whole.read_elf_symbols(data, h)):
            self.symbols.append(symbol)
            if symbol.title and symbol.type not in (whole.ELF_SECTION, whole.ELF_FILE):
                name = self.text(self.string_section, symbol.title)
                # a global name before a file's own of the same spelling
                if name not in self.named or symbol.binding:
                    self.named[name] = i
        self.added = []                     # the symbols to write at the table's end
        self.new_text = {}                  # {a string table's section: its new bytes}

    def text(self, table, off):
        section = self.heads[table]
        return whole.elf_string(self.data, section, off).decode("utf-8", "replace")

    def place(self, name):
        """Return the section and offset of a definition in the original symbol
        table, or None if none is found. This lookup skips new entries that
        define adds to the end of the table."""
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
        return not section.flags & ELF_WRITABLE or self.text(self.section_names, section.title).startswith(".data.rel.ro")

    def alignment(self, name):
        """Return the guaranteed alignment of a definition in bytes.
        At offset zero it has the section's alignment, at least one byte.
        Otherwise take the smaller of the section's alignment and the largest
        power of two that divides the offset (value & -value)."""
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
        bytes. The addend is the constant part of a reference, stored
        in the field itself or in the record describing the reference.
        A symbol that other files see is given by its name. A local one
        is given as "the file's own " and its section's name, or as "?" if the
        object has no such section, and its offset is added to the addend.
        field_places in inside.py looks for these words."""
        got = {}
        for h in self.heads:
            if h.kind not in (whole.ELF_WITH_ADDED, whole.ELF_REFERENCES) or h.of != sec:
                continue
            layout = whole.ELF_RELA if h.kind == whole.ELF_WITH_ADDED else whole.ELF_REL
            for k in range(h.length // layout.size):
                # Both records start with offset and info. Only read the addend for bytes in range.
                position = h.start + layout.size * k
                off, info = whole.ELF_REL.unpack_from(self.data, position)
                if not at <= off < at + size:
                    continue
                if layout is whole.ELF_RELA:
                    add = layout.unpack_from(self.data, position)[2]
                else:
                    add, = struct.unpack("<i", self.bytes_at(sec, off, 4))
                symbol = self.symbols[info >> 8]
                if symbol.binding:
                    got[off - at] = (self.text(self.string_section, symbol.title), add)
                else:
                    # A local reference names its section and includes the symbol's offset.
                    name = "?"
                    if symbol.section < len(self.heads):
                        name = "the file's own %s" % self.text(self.section_names, self.heads[symbol.section].title)
                    got[off - at] = (name, symbol.value + add)
        return got

    def holder(self, section, at):
        """(the global that holds byte at of a section, how far into it), or
        None (a file's own variable). section is the section's name, not its
        number as in bytes_at and references."""
        for name, i in self.named.items():
            symbol = self.symbols[i]
            if not symbol.binding or not 0 < symbol.section < len(self.heads):
                continue
            if symbol.value <= at < symbol.value + symbol.size and self.text(
                    self.section_names, self.heads[symbol.section].title) == section:
                return name, at - symbol.value
        return None

    def held(self, name, size):
        """A definition's start value: (its bytes, references)."""
        sec, value = self.place(name)
        return self.bytes_at(sec, value, size), self.references(sec, value, size)

    def _append_text(self, table, text):
        """Append a name to the string table and return its byte offset in that table."""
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
            title = self._append_text(self.string_section, name)
            self.added.append(whole.ElfSymbol(title, value + off, size, ELF_GLOBAL_OBJECT, 0, sec))

    def write(self, record, off, raw):
        sec, value = self.place(record)
        h = self.heads[sec]
        if h.kind == whole.ELF_NO_BYTES:  # a section with no bytes yet (.bss)
            start = append_aligned(self.data, bytes(h.length), ELF_APPEND_ALIGNMENT)
            title = self._append_text(self.section_names, ".data")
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
            start = append_aligned(self.data, text, ELF_STRING_ALIGNMENT)
            self.heads[table] = self.heads[table]._replace(start=start, length=len(text))
        self.new_text = {}
        raw = b"".join(whole.ELF_SYMBOL.pack(*e) for e in self.symbols + self.added)
        start = append_aligned(self.data, raw, ELF_APPEND_ALIGNMENT)
        self.heads[self.table] = self.heads[self.table]._replace(start=start, length=len(raw))
        write_section_headers(self.data, self.section_table, self.heads, whole.ELF_SECTION_HEADER)
        return bytes(self.data)


# COFF is the Windows object format. Each symbol can be followed by
# auxiliary entries of the same size, which have no name of their own.
COFF_SYMBOL_TABLE_OFFSET = 8  # the header's pointer to the symbol table, followed by the symbol count
COFF_NAME_SIZE = 8  # the value and section follow the symbol's name
COFF_STORAGE_CLASS, COFF_AUX_COUNT = 16, 17  # offsets of these two bytes in a symbol's entry
COFF_DATA, COFF_UNINITIALIZED_DATA = 0x40, 0x80  # flags of a section
COFF_APPEND_ALIGNMENT = 4  # bytes added to the file start at a multiple of this
# A section's own alignment is a field of its flags (Coff.align).
COFF_ALIGNMENT_SHIFT = 20
COFF_ALIGNMENT_MASK = 0xf << COFF_ALIGNMENT_SHIFT


class Coff:
    """A 32-bit COFF object with the same changes as Elf. Its names carry no
    size, so what is joined is decided from the ELF objects, and define does
    not use its size. COFF counts sections from 1: the header of section n,
    as place returns it, is heads[n - 1]."""

    def __init__(self, data):
        machine, count, _, table, symbols, optional, _ = whole.COFF_HEADER.unpack_from(data)
        if machine != whole.COFF_I386 or not table:
            raise ValueError("not a 32-bit COFF object")
        self.data = bytearray(data)
        self.section_table = whole.COFF_HEADER.size + optional
        header = whole.COFF_SECTION_HEADER
        self.heads = [whole.CoffSection(*header.unpack_from(data, self.section_table + header.size * i))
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
        """Make a definition the object's own, as a C file's static is.
        No other object sees it any longer. port/linker/own_copies.py
        calls this and is_function."""
        self._leave_section(name)
        self.entries[self.named[name]][COFF_STORAGE_CLASS] = whole.COFF_STATIC

    def _leave_section(self, name):
        """Clear the flag that tells the linker to keep one copy of the section.
        The definition names the section for that choice. When it stops being
        an external definition, the linker must treat the section as ordinary."""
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
            start = append_aligned(self.data, bytes(h.length), COFF_APPEND_ALIGNMENT)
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
        at = append_aligned(self.data, raw, COFF_APPEND_ALIGNMENT)
        struct.pack_into("<II", self.data, COFF_SYMBOL_TABLE_OFFSET, at, len(self.entries))
        write_section_headers(self.data, self.section_table, self.heads, whole.COFF_SECTION_HEADER)
        return bytes(self.data)
