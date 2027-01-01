"""port/winplay/elf.py: read ELF segments, function names from shared libraries and notes from core files."""

import collections
import struct

# Byte offsets in the ELF identification and header.
ELF_MAGIC = b"\x7fELF"
EI_CLASS, EI_DATA, E_TYPE = 4, 5, 16
ELFCLASS32, ELFCLASS64, ELFDATA2LSB = 1, 2, 1
# The two table positions are adjacent, as are their entry sizes and counts.
# An extended program header count is stored in the first section's sh_info.
Layout = collections.namedtuple("Layout", "header_bytes table_positions table_sizes extended_part_count_at")
ELF32 = Layout(52, 28, 42, 28)
ELF64 = Layout(64, 32, 54, 44)
EXTENDED_COUNT = 0xffff
SECTION_BYTES_MAX = 64
ST_TYPE_MASK = 0xf
STT_FUNC, STT_GNU_IFUNC = 2, 10  # function or indirect function
NOTE_HEADER = struct.Struct("<III")

LOADED, NOTES = 1, 4            # the kinds of a file's parts, which ELF calls segments: mapped memory, and notes
CORE = 4                        # the kind of file that a fault's record is
MAX_READ_BYTES = 64 << 20


class ElfFile:
    """Read a little-endian 32-bit or 64-bit ELF file from the open binary stream F.
    Raise ValueError if the initial header check fails. Each read stops at MAX_READ_BYTES bytes."""

    def __init__(self, f):
        self.f = f
        head = f.read(ELF64.header_bytes)
        self.wide = len(head) > EI_CLASS and head[EI_CLASS] == ELFCLASS64
        self.layout = ELF64 if self.wide else ELF32
        if (len(head) < self.layout.header_bytes or not head.startswith(ELF_MAGIC)
                or head[EI_CLASS] not in (ELFCLASS32, ELFCLASS64) or head[EI_DATA] != ELFDATA2LSB):
            raise ValueError("not a little-endian ELF file")
        self.kind, self.machine = struct.unpack_from("<HH", head, E_TYPE)
        self.word, self.word_bytes = ("<Q", 8) if self.wide else ("<I", 4)
        self.parts_at, self.sections_at = struct.unpack_from(
            "<QQ" if self.wide else "<II", head, self.layout.table_positions)
        self.part_size, self.part_count, self.section_size, self.section_count = struct.unpack_from(
            "<HHHH", head, self.layout.table_sizes)

    def read(self, at, size):
        self.f.seek(at)
        return self.f.read(min(size, MAX_READ_BYTES))

    def parts(self):
        """The file's parts: [(kind, flags, place in the file, address, bytes in the file, bytes in memory)]."""
        count = self.part_count
        if count == EXTENDED_COUNT and self.sections_at:
            first = self.read(self.sections_at, SECTION_BYTES_MAX)
            count = struct.unpack_from("<I", first, self.layout.extended_part_count_at)[0]
        table, got = self.read(self.parts_at, self.part_size * count), []
        for i in range(count):
            if self.wide:
                kind, flags, at, address, _, filed, memory = struct.unpack_from("<IIQQQQQ", table, i * self.part_size)
            else:
                kind, at, address, _, filed, memory, flags = struct.unpack_from("<IIIIIII", table, i * self.part_size)
            got.append((kind, flags, at, address, filed, memory))
        return got

    def notes(self):
        """Yield (name, kind, bytes) for each note. The name and payload each occupy a multiple of four bytes."""
        for kind, _, at, _, filed, _ in self.parts():
            if kind != NOTES:
                continue
            raw = self.read(at, filed)
            p = 0
            while p + NOTE_HEADER.size <= len(raw):
                name_size, size, what = NOTE_HEADER.unpack_from(raw, p)
                p += NOTE_HEADER.size
                name = raw[p:p + name_size].rstrip(b"\0")
                p += (name_size + 3) & ~3
                yield name, what, raw[p:p + size]
                p += (size + 3) & ~3

    def sections(self):
        """Return one tuple per section (type, file offset, size in bytes, link, bytes per entry).
        For a symbol table, link is the index of the section that holds its names."""
        form = "<IIQQQQIIQQ" if self.wide else "<10I"
        table = self.read(self.sections_at, self.section_size * self.section_count)
        rows = [struct.unpack_from(form, table, i * self.section_size) for i in range(self.section_count)]
        return [(kind, at, size, link, each) for _, kind, _, _, at, size, link, _, _, each in rows]

    def functions(self, wanted, max_entries):
        """List named functions with nonzero addresses and section indices from symbol tables of type WANTED.
        Returns distinct (address, size in bytes, name) tuples sorted by address.
        Reads at most max_entries entries from each table."""
        got, sections = set(), self.sections()
        for kind, at, size, link, each in sections:
            if kind != wanted or not each or link >= len(sections):
                continue
            text, table = self.read(sections[link][1], sections[link][2]), self.read(at, min(size, max_entries * each))
            for k in range(0, len(table) - each + 1, each):
                if self.wide:
                    name, info, _, where, address, length = struct.unpack_from("<IBBHQQ", table, k)
                else:
                    name, address, length, info, _, where = struct.unpack_from("<IIIBBH", table, k)
                if (info & ST_TYPE_MASK) in (STT_FUNC, STT_GNU_IFUNC) and where and address:
                    word = text[name:text.find(b"\0", name)]
                    if word:
                        got.add((address, length, word.decode("ascii", "replace")))
        return sorted(got)
