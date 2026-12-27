"""Report conflicting definitions, function signatures and global sizes across files.
Start with list_bodies for definitions read from object files.
Start with list_signatures for disagreements that reach.py finds in the compiler's output.
Both compare their findings with port/link/names_known.tsv."""

import collections
import hashlib
import re
import struct
from pathlib import Path

from .code_lists import NAMES_FOUND_FILE
from .common import ROOT
from .names import demangle_all
from .objects import STRONG_TYPES, WEAK_TYPES


class ObjectBodies:
    """Read definitions from a 32-bit little-endian ELF object for comparison across files.
    Compare references by target name, strings and constants by value, and local functions and read-only
    tables by their contents. A writable local variable belongs to one object, identified by own."""

    def __init__(self, data, own):
        self.data, self.own = data, own
        shoff, = struct.unpack_from("<I", data, 32)
        shnum, shstrndx = struct.unpack_from("<HH", data, 48)
        self.heads = [struct.unpack_from("<10I", data, shoff + 40 * i) for i in range(shnum)]
        self.names = [self.text(shstrndx, h[0]) for h in self.heads]
        table = next(h for h in self.heads if h[1] == 2)
        self.symbols = [(self.text(table[6], e[0]) if e[0] else "", e[1], e[2], e[3] >> 4, e[3] & 15, e[5])
                        for e in struct.iter_unpack("<IIIBBH", data[table[4]:table[4] + table[5]])]
        self.relocs, self.placed = collections.defaultdict(list), collections.defaultdict(list)
        for h in self.heads:
            if h[1] == 9:                                            # SHT_REL
                self.relocs[h[7]] += [(at, info & 255, info >> 8) for at, info in struct.iter_unpack(
                    "<II", data[h[4]:h[4] + h[5]])]
        for v in self.relocs.values():
            v.sort()
        for name, value, size, bind, kind, shndx in self.symbols:
            if kind in (1, 2) and size and 0 < shndx < shnum:
                self.placed[shndx].append((value, size, name))

    def text(self, table, off):
        at = self.heads[table][4] + off
        return self.data[at:self.data.index(b"\0", at)].decode("utf-8", "replace")

    def bytes_at(self, shndx, at, size):
        h = self.heads[shndx]
        size = max(0, min(size, h[5] - at))
        return b"\0" * size if h[1] == 8 else self.data[h[4] + at:h[4] + at + size]

    def definition(self, name):
        """(code or data, its size, a digest of what it holds)."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and 0 < shndx < len(self.heads) and kind not in (3, 4):
                size = size or self.heads[shndx][5] - value
                held = self.holds(shndx, value, size, ((shndx, value),))
                return ("code" if self.heads[shndx][2] & 4 else "data", size,
                        hashlib.sha1(repr(held).encode()).hexdigest())
        return None

    def code(self, name):
        """(a function's bytes, the places in them the linker fills in), or None when the object defines no function of
        that name with a known size."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and kind == 2 and size and 0 < shndx < len(self.heads):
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
        if self.heads[shndx][2] & 4:
            # The assembler can resolve a local call without a relocation. Compare the target's contents
            # so that moving the two functions apart does not count as a change.
            starts = dict((start, length) for start, length, _ in self.placed[shndx])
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
        if (shndx, start) in way or len(way) > 4:
            return "again", off
        length = max(n for at, n, _ in self.placed[shndx] if at == start)
        return off, self.holds(shndx, start, length, way + ((shndx, start),))

    def refers(self, symbol, addend, how, shndx, at, size, way):
        """Describe a relocation target for comparison. symbol is its symbol index and how is the relocation type.
        shndx, at and size describe the definition containing the reference, so a target inside it can be
        expressed as an offset from its start."""
        name, value, _, bind, kind, target = self.symbols[symbol]
        if how == 10:                       # R_386_GOTPC: how far the offset table lies from this very place
            return "the offset table"
        if bind != 0 or not 0 < target < len(self.heads):
            return name, addend
        # (a call's distance counts from the end of its four bytes)
        to = value + addend + (4 if how in (2, 4) else 0)
        if target == shndx and at <= to < at + size:
            return "here", to - at
        flags, called = self.heads[target][2], self.names[target]
        if flags & 1:
            return "its own variable", self.own, called, to
        if called.startswith(".rodata.str"):
            text = self.bytes_at(target, to, 1 << 20)
            if called.startswith(".rodata.str2"):
                end = next((i for i in range(0, len(text), 2) if text[i:i + 2] == b"\0\0"), len(text))
                return "text", text[:end]
            return "text", text.split(b"\0", 1)[0]
        if called.startswith(".rodata.cst"):
            width = int(re.match(r"\d+", called[11:]).group(0))
            return "constant", to % width, self.bytes_at(target, to - to % width, width)
        for start, length, _ in self.placed[target]:
            if start <= to < start + length:
                return self.local(target, start, to - start, way)
        # a table with no name of its own (a switch's): its first words
        return called.split("?")[0], self.holds(target, to, 16, way + ((target, to),)) if len(way) <= 4 else ""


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
    p = ROOT / (path or NAMES_KNOWN_FILE)
    if not p.exists():
        return None
    lines = [l for l in p.read_text().splitlines() if l.strip() and not l.startswith("#")]
    cells = [l.split("\t") for l in lines[1:]]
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
        return "%d%s" % (len(keys), " (%s%s)" % ("; ".join(dem.get(n, n) for _, n in keys[:6]),
                                                "; ..." if len(keys) > 6 else "") if keys else "")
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
        link.list("bodies.tsv", columns, ())
        link.tell("bodies", "one name, two bodies: not looked for (%s)" % why)
        return []
    objects = [(key, ROOT / key) for key in link.keys() if key in link.tables]
    rows, shared = body_rows(objects, link.tables, link.port_objects)
    known = read_names_known(("body",))
    words, new, gone = names_against_known(dict((("body", r[0]), len(r[2])) for r in rows), known, link.whole_game)
    plain = demangle_all(sorted(set(r[0] for r in rows) | set(n for _, n in gone)))
    link.list("bodies.tsv", columns, ((plain.get(name, name), name, kind, len(forms), "; ".join(
        "%d bytes in %d: %s" % (size, len(keys), ", ".join(link.file_of(k) for k in keys[:4]) +
                                (" (+%d)" % (len(keys) - 4) if len(keys) > 4 else "")) for size, keys in forms),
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
    link.list("signatures.tsv", ("kind", "symbol", "mangled", "held to", "it says", "others say", "those files",
                                 "in the known list"),
              ([r[0], plain.get(r[1], r[1])] + r[1:] + [words.get((r[0], r[1]), "")] for r in rows))
    kinds = collections.Counter(r[0] for r in rows)
    link.tell("loops", "one name, two signatures: %s; %d passed another way by a caller than by the definition, %d globals "
              "declared larger than defined (signatures.tsv); %s" % (
                  count, kinds["signature"], kinds["global"], names_known_note(known, new, gone, plain)))
    return [n for _, n in new]
