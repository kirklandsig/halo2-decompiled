"""Report conflicting definitions, function signatures and global sizes across files.
Start with list_bodies for definitions read from object files.
Start with list_signatures for disagreements that reach.py finds in the compiler's output.
Both compare their findings with port/link/names_known.tsv."""

import collections
import hashlib
import re
import struct
from pathlib import Path

from .code_lists import NAMES_FOUND_FILE, read_known_rows
from .common import ROOT
from .names import demangle_all
from .objects import (
    ELF_REL, ELF_SECTION_HEADER, R_386_GOTPC, R_386_PC32, R_386_PLT32, SHF_EXECINSTR, SHF_WRITE, SHT_NOBITS, SHT_REL,
    SHT_SYMTAB, STB_LOCAL, STRONG_TYPES, STT_FILE, STT_FUNC, STT_OBJECT, STT_SECTION, WEAK_TYPES,
    elf_section_names_index, elf_section_table, elf_sections, elf_symbol_entries
)


MAX_REFERENCE_DEPTH = 4
MAX_STRING_BYTES = 1 << 20
UNNAMED_TABLE_BYTES = 16
CONSTANT_SECTION_PREFIX = ".rodata.cst"  # The following digits give the width of each constant.


class ObjectBodies:
    """Read definitions from a 32-bit little-endian ELF object for comparison across files.
    Compare references by target name, strings and constants by value, and local functions and read-only
    tables by their contents. A writable local variable belongs to one object, identified by own."""

    def __init__(self, data, own):
        self.data, self.own = data, own
        shoff, _, shnum = elf_section_table(data)
        shstrndx = elf_section_names_index(data)
        self.heads = elf_sections(data, shoff, ELF_SECTION_HEADER.size, shnum)
        self.names = [self.text(shstrndx, h.title) for h in self.heads]
        table = next(h for h in self.heads if h.kind == SHT_SYMTAB)
        self.symbols = [(self.text(table.link, name) if name else "", value, size, info >> 4, info & 15, section)
                        for name, value, size, info, _, section in elf_symbol_entries(data, table)]
        self.relocs, self.placed = collections.defaultdict(list), collections.defaultdict(list)
        for h in self.heads:
            if h.kind == SHT_REL:
                # An ELF32 relocation packs the symbol index above the low byte that gives its type.
                self.relocs[h.of] += [(at, info & 0xff, info >> 8) for at, info in ELF_REL.iter_unpack(
                    data[h.start:h.start + h.length])]
        for v in self.relocs.values():
            v.sort()
        for _, value, size, _, kind, shndx in self.symbols:
            if kind in (STT_OBJECT, STT_FUNC) and size and 0 < shndx < shnum:
                self.placed[shndx].append((value, size))

    def text(self, table, off):
        at = self.heads[table].start + off
        return self.data[at:self.data.index(b"\0", at)].decode("utf-8", "replace")

    def bytes_at(self, shndx, at, size):
        h = self.heads[shndx]
        size = max(0, min(size, h.length - at))
        return b"\0" * size if h.kind == SHT_NOBITS else self.data[h.start + at:h.start + at + size]

    def definition(self, name):
        """Return the definition's kind (code or data), size and digest, or None if no definition matches.
        If the symbol gives no size, use the bytes from its start to the end of its section."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and 0 < shndx < len(self.heads) and kind not in (STT_SECTION, STT_FILE):
                size = size or self.heads[shndx].length - value
                held = self.holds(shndx, value, size, ((shndx, value),))
                return ("code" if self.heads[shndx].flags & SHF_EXECINSTR else "data", size,
                        hashlib.sha1(repr(held).encode()).hexdigest())
        return None

    def code(self, name):
        """(a function's bytes, the places in them the linker fills in), or None when the object defines no function of
        that name with a known size."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and kind == STT_FUNC and size and 0 < shndx < len(self.heads):
                return self.bytes_at(shndx, value, size), [
                    at - value for at, how, symbol in self.relocs.get(shndx, ()) if value <= at <= value + size - 4]
        return None

    def holds(self, shndx, at, size, way):
        """Return the bytes at the given section offset with reference fields cleared, and a list of
        (offset, kind, target) entries. way records the local definitions already followed on this path."""
        raw, refs = bytearray(self.bytes_at(shndx, at, size)), []
        for place, kind, symbol in self.relocs.get(shndx, ()):
            i = place - at
            if 0 <= i <= len(raw) - 4:
                addend = struct.unpack_from("<i", raw, i)[0]
                raw[i:i + 4] = b"\0\0\0\0"
                refs.append((i, kind, self.refers(symbol, addend, kind, shndx, at, size, way)))
        if self.heads[shndx].flags & SHF_EXECINSTR:
            # The assembler can resolve a local call without a relocation. Compare the target's contents
            # so that moving the two functions apart does not count as a change.
            starts = {start for start, _ in self.placed[shndx]}
            i = raw.find(b"\xe8")
            while 0 <= i <= len(raw) - 5:
                to = at + i + 5 + struct.unpack_from("<i", raw, i + 1)[0]
                if to in starts and not any(i < r[0] + 4 and r[0] < i + 5 for r in refs):
                    raw[i + 1:i + 5] = b"\0\0\0\0"
                    refs.append((i + 1, "own", self.local(shndx, to, 0, way)))
                i = raw.find(b"\xe8", i + 1)
        return bytes(raw), refs

    def local(self, shndx, start, off, way):
        """Describe the local function or table at start by its contents and the offset off within it.
        Return ("again", off) if this path already visits the definition or contains more than four
        definitions. This stops cycles and limits how far the comparison follows references."""
        if (shndx, start) in way or len(way) > MAX_REFERENCE_DEPTH:
            return "again", off
        length = max(n for at, n in self.placed[shndx] if at == start)
        return off, self.holds(shndx, start, length, way + ((shndx, start),))

    def text_at(self, section, at):
        """The bytes of the string that starts there, without its end. Sections of wide strings have a 2 in their names."""
        text = self.bytes_at(section, at, MAX_STRING_BYTES)
        if self.names[section].startswith(".rodata.str2"):
            end = next((i for i in range(0, len(text), 2) if text[i:i + 2] == b"\0\0"), len(text))
            return text[:end]
        return text.split(b"\0", 1)[0]

    def constant_at(self, section, at):
        """Describe a reference into a section of constants of one width: how far into which constant."""
        width = int(re.match(r"\d+", self.names[section][len(CONSTANT_SECTION_PREFIX):]).group(0))
        return "constant", at % width, self.bytes_at(section, at - at % width, width)

    def refers(self, symbol, addend, how, shndx, at, size, way):
        """Describe a relocation target for comparison. symbol is its symbol index and how is the relocation type.
        shndx, at and size describe the definition containing the reference, so a target inside it can be
        expressed as an offset from its start."""
        name, value, _, bind, kind, target = self.symbols[symbol]
        if how == R_386_GOTPC:  # how far the offset table lies from this very place
            return "the offset table"
        if bind != STB_LOCAL or not 0 < target < len(self.heads):
            return name, addend
        # (a call's distance counts from the end of its four bytes)
        to = value + addend + (4 if how in (R_386_PC32, R_386_PLT32) else 0)
        if target == shndx and at <= to < at + size:
            return "here", to - at
        flags, target_section_name = self.heads[target].flags, self.names[target]
        if flags & SHF_WRITE:
            return "its own variable", self.own, target_section_name, to
        if target_section_name.startswith(".rodata.str"):
            return "text", self.text_at(target, to)
        if target_section_name.startswith(CONSTANT_SECTION_PREFIX):
            return self.constant_at(target, to)
        for start, length in self.placed[target]:
            if start <= to < start + length:
                return self.local(target, start, to - start, way)
        # a table with no name of its own (a switch's): its first words
        prefix = ""
        if len(way) <= MAX_REFERENCE_DEPTH:
            prefix = self.holds(target, to, UNNAMED_TABLE_BYTES, way + ((target, to),))
        return target_section_name.split("?")[0], prefix


def body_rows(objects, tables, port_objects=()):
    """Compare shared definitions using (key, path) pairs in link order and their symbol tables.
    Return the differing definitions and the number of names considered, including those that agree.
    Each row gives the name, kind, forms grouped by contents (size and object keys), and the object kept.

    Skip the comparison with a strong definition if all weak copies are port fallbacks.
    Leave data definitions of different sizes to duplicates.tsv."""
    homes, strong = collections.defaultdict(list), {}
    for key, path in objects:
        for name, t, size in tables[key]:
            if t in WEAK_TYPES:
                homes[name].append(key)
            elif t in STRONG_TYPES:
                strong.setdefault(name, key)
    ask = collections.defaultdict(list)
    shared = 0
    for name, keys in homes.items():
        if name in strong and not set(keys) <= set(port_objects):
            keys = keys + [strong[name]]
        if len(keys) > 1:
            shared += 1
            for key in keys:
                ask[key].append(name)
    forms = collections.defaultdict(lambda: collections.OrderedDict())
    for key, path in objects:
        if key in ask:
            got = ObjectBodies(Path(path).read_bytes(), key)
            for name in ask[key]:
                d = got.definition(name)
                if d is not None:
                    forms[name].setdefault(d, []).append(key)
    rows = []
    for name, by in forms.items():
        kinds = set(d[0] for d in by)
        if len(by) > 1 and not (kinds == {"data"} and len(set(d[1] for d in by)) > 1):
            rows.append((name, "code" if "code" in kinds else "data", [(d[1], keys) for d, keys in by.items()],
                         strong.get(name) or homes[name][0]))
    return sorted(rows), shared


NAMES_KNOWN_FILE = "port/link/names_known.tsv"


def read_names_known(kinds, path=None):
    """NAMES_KNOWN_FILE's rows of these kinds: {(kind, name): (forms, why)}, or None when the tree has no list."""
    cells = read_known_rows(path or NAMES_KNOWN_FILE)
    if cells is None:
        return None
    return dict(((c[0], c[1]), (int(c[2]), c[3])) for c in cells if c[0] in kinds)


def names_against_known(found, known, whole=True):
    """Compare form counts in found with the known list, both keyed by (kind, name).
    Return the text for each row, new keys and missing keys. A key is new if unlisted or above its listed count.
    Report missing keys only when whole is true. Without a known list all three results are empty."""
    if known is None:
        return {}, [], []
    words, new = {}, []
    for key, forms in sorted(found.items()):
        listed = known.get(key)
        if listed is None or forms > listed[0]:
            new.append(key)
            words[key] = "new: not in " + NAMES_KNOWN_FILE if listed is None else \
                "new: %d forms, %d listed (%s)" % (forms, listed[0], listed[1])
        else:
            words[key] = "listed (%s)" % listed[1]
    return words, new, [key for key in sorted(known) if key not in found] if whole else []


def names_known_note(known, new, gone, dem):
    """One line on a list held to the known list."""
    if known is None:
        return "no known list (%s) in this tree" % NAMES_KNOWN_FILE

    def said(keys):
        names = [dem.get(name, name) for _, name in keys[:6]]
        if len(keys) > 6:
            names.append("...")
        return str(len(keys)) + (" (%s)" % "; ".join(names) if names else "")

    return "held to %s (%d): %s new, %s gone" % (NAMES_KNOWN_FILE, len(known), said(new), said(gone))


def list_bodies(link):
    """Write differing definitions to bodies.tsv. Skip the comparison with Linux names or --game-opt.
    The link keeps the first strong definition if present, otherwise the first weak one.
    Return unlisted names and names with more forms than listed."""
    columns = ("symbol", "mangled", "kind", "forms", "each form's size and files", "the link keeps", "in the known list")
    why = "a Linux-named object reaches its own copy of a class table another way than another file's" if not link.microsoft else \
        "an optimised file's copy depends on what else the file holds; the unoptimised link lists them" if link.args.game_opt \
        else ""
    if why:
        link.write_list("bodies.tsv", columns, ())
        link.tell("bodies", "one name, two bodies: not looked for (%s)" % why)
        return []
    objects = [(key, ROOT / key) for key in link.keys() if key in link.tables]
    rows, shared = body_rows(objects, link.tables, link.port_objects)
    known = read_names_known(("body",))
    words, new, gone = names_against_known(dict((("body", r[0]), len(r[2])) for r in rows), known, link.whole_game)
    plain = demangle_all(sorted(set(r[0] for r in rows) | set(n for _, n in gone)))

    def format_form(size, keys):
        """Show the size of one definition and up to four of the files that share it."""
        files = ", ".join(link.file_of(key) for key in keys[:4])
        if len(keys) > 4:
            files += " (+%d)" % (len(keys) - 4)
        return "%d bytes in %d: %s" % (size, len(keys), files)

    link.write_list("bodies.tsv", columns, (
        (plain.get(name, name), name, kind, len(forms), "; ".join(format_form(size, keys) for size, keys in forms),
         link.file_of(keeps), words.get(("body", name), "")) for name, kind, forms, keeps in rows))
    link.tell("bodies", "one name, two bodies: of %d names two or more objects define for the linker to keep one, %d whose "
              "definitions differ (bodies.tsv); %s" % (shared, len(rows), names_known_note(known, new, gone, plain)))
    return [n for _, n in new]


def list_signatures(link):
    """Lists disagreements about function arguments and return values, and globals declared larger than defined.
    Writes reach.py's findings to signatures.tsv and removes names-found.txt.
    Returns unlisted names and names with more forms than listed."""
    listed = link.out / NAMES_FOUND_FILE
    if not listed.exists():
        return []
    count, *lines = listed.read_text().splitlines()
    listed.unlink()
    rows = [line.split("\t") for line in lines]
    found, known = collections.Counter((r[0], r[1]) for r in rows), read_names_known(("signature", "global"))
    # reach.py writes one row per differing form. Add the reference form against which it compares them.
    words, new, gone = names_against_known(dict((key, n + 1) for key, n in found.items()), known, link.whole_game)
    plain = demangle_all(sorted(set(r[1] for r in rows) | set(n for _, n in gone)))
    link.write_list("signatures.tsv", ("kind", "symbol", "mangled", "held to", "it says", "others say", "those files",
                                       "in the known list"),
                    ([r[0], plain.get(r[1], r[1])] + r[1:] + [words.get((r[0], r[1]), "")] for r in rows))
    kinds = collections.Counter(r[0] for r in rows)
    link.tell("loops", "one name, two signatures: %s; %d passed another way by a caller than by the definition, %d globals "
              "declared larger than defined (signatures.tsv); %s" % (
                  count, kinds["signature"], kinds["global"], names_known_note(known, new, gone, plain)))
    return [n for _, n in new]
