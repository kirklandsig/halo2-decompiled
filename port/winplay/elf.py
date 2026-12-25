"""port/winplay/elf.py: the tables of the host's own files: a shared library's parts and names, and a core file's notes."""

import struct

LOADED, NOTES = 1, 4            # the kinds of a file's parts: mapped memory, and notes
CORE = 4                        # the kind of file that a fault's record is
MOST = 64 << 20                 # bytes read of one table at most


class ElfFile:
    """An open file F of the host's format, for either size of address. ValueError when it is none."""

    def __init__(self, f):
        self.f = f
        head = f.read(64)
        if len(head) < 52 or head[:4] != b"\x7fELF" or head[5] != 1:
            raise ValueError("no such file")
        self.wide = head[4] == 2
        self.kind, self.machine = struct.unpack_from("<HH", head, 16)
        self.word, self.step = ("<Q", 8) if self.wide else ("<I", 4)
        self.parts_at, self.sections_at = struct.unpack_from("<QQ" if self.wide else "<II", head, 32 if self.wide else 28)
        self.part_size, self.part_count, self.section_size, self.section_count = struct.unpack_from(
            "<HHHH", head, 54 if self.wide else 42)

    def read(self, at, size):
        self.f.seek(at)
        return self.f.read(min(size, MOST))

    def parts(self):
        """The file's parts: [(kind, flags, place in the file, address, bytes in the file, bytes in memory)]."""
        count = self.part_count
        if count == 0xffff and self.sections_at:
            # (more than the head can say: the first section's own record has the count)
            count = struct.unpack_from("<I", self.read(self.sections_at, 64), 44 if self.wide else 28)[0]
        table, got = self.read(self.parts_at, self.part_size * count), []
        for i in range(count):
            if self.wide:
                kind, flags, at, address, _, filed, memory = struct.unpack_from("<IIQQQQQ", table, i * self.part_size)
            else:
                kind, at, address, _, filed, memory, flags = struct.unpack_from("<IIIIIII", table, i * self.part_size)
            got.append((kind, flags, at, address, filed, memory))
        return got

    def notes(self):
        """The file's notes: [(name, kind, bytes)]."""
        for kind, _, at, _, filed, _ in self.parts():
            raw, p = self.read(at, filed) if kind == NOTES else b"", 0
            while p + 12 <= len(raw):
                name_size, size, what = struct.unpack_from("<III", raw, p)
                name = raw[p + 12:p + 12 + name_size].rstrip(b"\0")
                p += 12 + (name_size + 3 & ~3)
                yield name, what, raw[p:p + size]
                p += size + 3 & ~3

    def sections(self):
        """The file's sections: [(kind, place in the file, bytes, the section it goes with, bytes an entry)]."""
        form = "<IIQQQQIIQQ" if self.wide else "<10I"
        table = self.read(self.sections_at, self.section_size * self.section_count)
        rows = [struct.unpack_from(form, table, i * self.section_size) for i in range(self.section_count)]
        return [(kind, at, size, link, each) for _, kind, _, _, at, size, link, _, _, each in rows]

    def functions(self, wanted, most):
        """The functions that the file defines, by its tables of names of the kind WANTED: [(address, bytes, name)]."""
        got, sections = set(), self.sections()
        for kind, at, size, link, each in sections:
            if kind != wanted or not each or link >= len(sections):
                continue
            text, table = self.read(sections[link][1], sections[link][2]), self.read(at, min(size, most * each))
            for k in range(0, len(table) - each + 1, each):
                if self.wide:
                    name, info, _, where, address, length = struct.unpack_from("<IBBHQQ", table, k)
                else:
                    name, address, length, info, _, where = struct.unpack_from("<IIIBBH", table, k)
                if info & 0xf in (2, 10) and where and address:
                    word = text[name:text.find(b"\0", name)]
                    if word:
                        got.add((address, length, word.decode("ascii", "replace")))
        return sorted(got)
