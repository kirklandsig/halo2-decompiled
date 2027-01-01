"""port/link/whole.py: whether a program is whole, and which of two definitions it takes.

port/link.py asks two questions about both Linux (ELF) and Windows (COFF) objects.

- Which missing functions and variables can the program reach? Program.walk follows calls, jumps and
  references from the entry points and the root sections. lacking checks the missing names
  against missing_known.tsv.

- Which definition wins when the game and the port both define a name? choose always takes the game's
  definition over a port placeholder. For other names it honors choices supplied by another link first.
  Otherwise it takes the game's definition unless that exposes another missing name or doubled_known.tsv
  explicitly gives the name to the port. set_aside turns the unwanted definition into a reference in a
  copy of the object. The linker resolves port placeholders itself.

The file also holds the readers of both object formats: the constants and records, elf_sections,
read_elf_symbols, Elf and Coff. object_files.py, past.py, saved_state.py, player_folder.py, port/linker/objects.py
and several tests use them too, so some constants have no use here.

Begin with Program and choose for the two questions, and with elf_pieces and coff_pieces for the formats.

The search is conservative. It can count an entire table when only one entry is used, or follow a call
that a condition always prevents. A reachable missing name therefore needs review.
"""

import bisect
import collections
import re
import struct

DOUBLED_FILE = "port/link/doubled_known.tsv"
MISSING_FILE = "port/link/missing_known.tsv"

GAME, PORT = "game", "port"
# doubled_known.tsv records whether the rule chooses the game or the port (RULED_PORT).
# ALWAYS_PORT tells the rule to keep the port's definition even when the game's is whole.
RULED_PORT, ALWAYS_PORT = "port until the game's is whole", "port"
SIDES = (GAME, RULED_PORT, ALWAYS_PORT)
REACHED, NOT_REACHED = "reached", "not reached"

# the sections for startup, shutdown and thread-local data
ROOT_SECTIONS = (".init_array", ".preinit_array", ".fini_array", ".ctors", ".dtors", ".init", ".fini", ".CRT$", ".tls")
# x86 relative calls and jumps. The signed displacement follows the opcode.
BRANCH_REL32 = re.compile(rb"[\xe8\xe9]|\x0f[\x80-\x8f]")
BRANCH_REL8 = re.compile(rb"[\xeb\x70-\x7f]")
DISPLACEMENT32 = struct.Struct("<i")
DISPLACEMENT8 = struct.Struct("b")


class Pieces:
    """Split one object into pieces at symbol boundaries.
    starts holds a set of offsets per section. names maps (section, offset) to a symbol name.
    defines lists (name, strong, section, offset). default maps weak names to fallback names.
    Each reference records (source section, offset, target name, target section, target offset, exact).
    A named target is resolved at link time. For a local target, exact marks a known start.
    roots holds the sections for startup, shutdown and thread-local data."""

    def __init__(self):
        self.starts, self.names, self.defines, self.refs, self.roots = {}, {}, [], [], set()
        self.code, self.default = set(), {}

    def add_section(self, section, title, holds_code):
        self.starts[section] = {0}
        if holds_code:
            self.code.add(section)
        if title.startswith(ROOT_SECTIONS):
            self.roots.add(section)

    def cut(self, section, at, name=None):
        self.starts.setdefault(section, {0}).add(at)
        if name:
            self.names.setdefault((section, at), name)

    def near_calls(self, section, raw, covered):
        """Add the possible calls and jumps to a piece's start in the same section, whose distance the compiler has filled in.
        raw is the section's bytes. covered holds the offsets of the object's references. A four-byte distance at
        one of them is skipped. A short jump to the section's first byte is skipped too."""
        starts = self.starts.get(section, ())
        for m in BRANCH_REL32.finditer(raw):
            at = m.end()
            if at + DISPLACEMENT32.size <= len(raw) and at not in covered:
                to = at + DISPLACEMENT32.size + DISPLACEMENT32.unpack_from(raw, at)[0]
                if to in starts:
                    self.refs.append((section, at, None, section, to, True))
        for m in BRANCH_REL8.finditer(raw):
            at = m.end()
            if at + DISPLACEMENT8.size <= len(raw):
                to = at + DISPLACEMENT8.size + DISPLACEMENT8.unpack_from(raw, at)[0]
                if to in starts and to:
                    self.refs.append((section, m.start(), None, section, to, True))


# the headers of a section and of a symbol, in each format's own order
ElfSection = collections.namedtuple("ElfSection", "title kind flags address start length link of alignment entry")
CoffSection = collections.namedtuple("CoffSection", "title size address length start references lines reference_count line_count flags")
CoffSymbol = collections.namedtuple("CoffSymbol", "name value section type kind of_a_section fallback")

# ELF headers give both the start of the section table and the stride between its entries.
ELF_HEADER_SIZE = 52
ELF_MACHINE_OFFSET = 18
ELF_I386 = 3
ELF_SECTION_TABLE_OFFSET = 32
ELF_SECTION_STRIDE_OFFSET = 46
ELF_TITLE_TABLE_OFFSET = 50
ELF_SECTION_HEADER = struct.Struct("<10I")
ELF_SYMBOL = struct.Struct("<IIIBBH")
ELF_REL = struct.Struct("<II")
ELF_RELA = struct.Struct("<IIi")

# Kinds of a section. ELF_REFERENCES is a table of references whose addends lie in the referenced fields.
# ELF_WITH_ADDED is one that holds the addends itself.
ELF_PROGBITS, ELF_STRING_TABLE = 1, 3
ELF_SYMBOLS, ELF_WITH_ADDED, ELF_DYNAMIC, ELF_NO_BYTES, ELF_REFERENCES = 2, 4, 6, 8, 9
ELF_IN_PROGRAM, ELF_CODE, ELF_MERGE, ELF_STRINGS = 2, 4, 0x10, 0x20   # flags of a section
ELF_GLOBAL, ELF_WEAK = 1, 2                                             # symbol binding
# Types of a symbol. ELF_SECTION and ELF_FILE mark the symbols that stand for a section and for the source file.
STT_NOTYPE, STT_OBJECT, STT_FUNC, ELF_SECTION, ELF_FILE = 0, 1, 2, 3, 4
ELF_DISTANCES = (2, 4)                                               # R_386_PC32 and R_386_PLT32

# A Windows executable has a PE signature followed by the COFF file header.
PE_HEADER_OFFSET = 0x3c
PE_HEADER_POINTER = struct.Struct("<I")
PE_SIGNATURE = b"PE\0\0"
COFF_I386 = 0x14c
COFF_HEADER = struct.Struct("<HHIIIHH")
COFF_SECTION_HEADER = struct.Struct("<8sIIIIIIHHI")
COFF_SYMBOL = struct.Struct("<8sIhHBB")
COFF_REFERENCE = struct.Struct("<IIH")
COFF_GROUP, COFF_CODE = 0x1000, 0x20                                  # flags of a section
COFF_MANY_REFERENCES = 0x1000000        # another one: it has more references than its header can count
COFF_EXTERNAL, COFF_STATIC, COFF_WEAK = 2, 3, 105                     # storage classes
COFF_FUNCTION = 0x20                                                 # symbol type


class ElfSymbol(collections.namedtuple("ElfSymbol", "title value size info other section")):
    """The info byte holds the symbol's type in its low four bits and its binding in the high four."""

    __slots__ = ()

    @property
    def type(self):
        return self.info & 0xf

    @property
    def binding(self):
        return self.info >> 4


def elf_sections(data):
    """Read the section headers of a 32-bit ELF object or program in file order."""
    start, = struct.unpack_from("<I", data, ELF_SECTION_TABLE_OFFSET)
    stride, count = struct.unpack_from("<HH", data, ELF_SECTION_STRIDE_OFFSET)
    return [ElfSection(*ELF_SECTION_HEADER.unpack_from(data, start + i * stride)) for i in range(count)]


def elf_string(data, table, offset):
    """Return the bytes of a string in an ELF string table, without the terminating zero."""
    start = table.start + offset
    return data[start:data.index(b"\0", start)]


def elf_titles(data, sections):
    """Yield each section's name from the string table named in the ELF header."""
    table, = struct.unpack_from("<H", data, ELF_TITLE_TABLE_OFFSET)
    for section in sections:
        yield elf_string(data, sections[table], section.title).decode("utf-8", "replace")


def read_elf_symbols(data, table):
    """Yield the symbols in one ELF symbol table, including the unnamed first entry."""
    for fields in ELF_SYMBOL.iter_unpack(data[table.start:table.start + table.length]):
        yield ElfSymbol(*fields)


class Elf:
    """A 32-bit ELF object's headers, with the names read."""

    def __init__(self, data, encoding="utf-8"):
        self.data = data
        self.sections = elf_sections(data)
        self.count = len(self.sections)
        self.titles = list(elf_titles(data, self.sections))
        self.table = next((section for section in self.sections if section.kind == ELF_SYMBOLS), None)
        self.symbols = list(read_elf_symbols(data, self.table)) if self.table else []
        self.names = [elf_string(data, self.sections[self.table.link], symbol.title).decode(encoding, "replace")
                      if symbol.title else "" for symbol in self.symbols]

    def named_symbols(self):
        """Pair names with symbols in table order. Raise StopIteration if the object has no symbol table,
        because object comparisons require one."""
        if self.table is None:
            raise StopIteration
        return zip(self.names, self.symbols)

    def body(self, section):
        """Return the section's bytes, empty for storage allocated only when the program loads."""
        return b"" if section.kind == ELF_NO_BYTES else self.data[section.start:section.start + section.length]

    def has(self, number):
        """Whether the number is that of a section which a program holds."""
        return number < self.count and bool(self.sections[number].flags & ELF_IN_PROGRAM)

    def references(self, table):
        """Yield (offset, symbol index, relocation type, addend) for each reference.
        Use the table's addend if present, else the field's value or zero for ELF_NO_BYTES."""
        body = self.sections[table.of]
        record = ELF_RELA if table.kind == ELF_WITH_ADDED else ELF_REL
        for i in range(table.length // record.size):
            fields = record.unpack_from(self.data, table.start + i * record.size)
            place, info = fields[:2]
            if record is ELF_RELA:
                added = fields[2]
            elif body.kind == ELF_NO_BYTES:
                added = 0
            else:
                added, = struct.unpack_from("<i", self.data, body.start + place)
            yield place, info >> 8, info & 255, added


def elf_pieces(data):
    """Pieces of a 32-bit ELF object."""
    got, elf = Pieces(), Elf(data)
    if not elf.symbols:
        return got
    for number, section in enumerate(elf.sections):
        if elf.has(number):
            got.add_section(number, elf.titles[number], section.flags & ELF_CODE)
    for name, symbol in elf.named_symbols():
        # Section zero means this object does not define the symbol.
        if symbol.type in (ELF_SECTION, ELF_FILE) or not name or not symbol.section:
            continue
        if elf.has(symbol.section):
            got.cut(symbol.section, symbol.value, name)
        if symbol.binding:
            got.defines.append((name, symbol.binding != ELF_WEAK, symbol.section if symbol.section < elf.count else None,
                                symbol.value))
    covered = elf_references(got, elf)
    for number in got.code:
        section = elf.sections[number]
        got.near_calls(number, bytes(elf.body(section)), covered[number])
    return got


def elf_references(got, elf):
    """Adds what an ELF object's references name; returns {section: the places of its references}."""
    covered = collections.defaultdict(set)
    for table in elf.sections:
        if table.kind not in (ELF_WITH_ADDED, ELF_REFERENCES) or not elf.has(table.of):
            continue
        for at, number, kind, added in elf.references(table):
            covered[table.of].add(at)
            symbol = elf.symbols[number]
            if symbol.binding:                                 # a name other files see
                got.refs.append((table.of, at, elf.names[number], None, 0, True))
            elif symbol.section and elf.has(symbol.section):
                if kind in ELF_DISTANCES:                        # from the end of its four bytes
                    added += 4
                exact = symbol.type != ELF_SECTION
                got.refs.append((table.of, at, None, symbol.section, symbol.value + (0 if exact else added), exact))
    return covered


class Coff:
    """A 32-bit COFF object's headers, with the names read. Its sections are counted from 1."""

    def __init__(self, data, encoding="utf-8"):
        self.data = data
        _, count, _, self.table, self.symbol_count, optional, _ = COFF_HEADER.unpack_from(data)
        self.strings = data[self.table + COFF_SYMBOL.size * self.symbol_count:]
        start = COFF_HEADER.size + optional
        self.sections = {i + 1: CoffSection(*COFF_SECTION_HEADER.unpack_from(data, start + COFF_SECTION_HEADER.size * i))
                         for i in range(count)}
        self.symbols = dict(self.read_symbols(encoding))

    def string(self, at):
        return self.strings[at:self.strings.index(b"\0", at)]

    def title(self, section):
        name = section.title.rstrip(b"\0")
        return (self.string(int(name[1:])) if name.startswith(b"/") else name).decode("latin-1")

    def read_symbols(self, encoding):
        """Yield (index, symbol) pairs. Count auxiliary records in the index without yielding them.
        A weak symbol's first auxiliary record names its fallback by index."""
        i = 0
        while i < self.symbol_count:
            at = self.table + COFF_SYMBOL.size * i
            raw, value, section, symbol_type, kind, more = COFF_SYMBOL.unpack_from(self.data, at)
            name = self.string(struct.unpack_from("<I", raw, 4)[0]) if raw[:4] == bytes(4) else raw.rstrip(b"\0")
            of_a_section = kind == COFF_STATIC and more and not value
            fallback = struct.unpack_from("<I", self.data, at + COFF_SYMBOL.size)[0] if kind == COFF_WEAK else None
            yield i, CoffSymbol(name.decode(encoding, "replace"), value, section, symbol_type, kind, of_a_section, fallback)
            i += 1 + more

    def references(self, section):
        """Yield (offset, symbol index, relocation type) for each reference in a COFF section.
        If the count is too large for the section header, the first record holds the count.
        The count includes that record. Skip it when yielding references."""
        first, end = 0, section.reference_count
        if section.flags & COFF_MANY_REFERENCES:
            first = 1
            end, _, _ = COFF_REFERENCE.unpack_from(self.data, section.references)
        for i in range(first, end):
            yield COFF_REFERENCE.unpack_from(self.data, section.references + COFF_REFERENCE.size * i)


def coff_pieces(data):
    """Pieces of a 32-bit COFF object. Its C names have the underscore such objects put in front of them."""
    got, coff = Pieces(), Coff(data)
    for number, section in coff.sections.items():
        title = coff.title(section)
        if not title.startswith((".debug", ".drectve", ".llvm")):
            got.add_section(number, title, section.flags & COFF_CODE)
    for symbol in coff.symbols.values():
        here = symbol.section in got.starts
        if here and not symbol.of_a_section and symbol.kind in (COFF_EXTERNAL, COFF_STATIC):
            got.cut(symbol.section, symbol.value, symbol.name)
        if symbol.kind == COFF_EXTERNAL and (symbol.section or symbol.value):       # (a value alone: memory without a section)
            strong = symbol.section <= 0 or not coff.sections[symbol.section].flags & COFF_GROUP
            got.defines.append((symbol.name, strong, symbol.section if here else None, symbol.value))
        elif symbol.fallback in coff.symbols:
            got.default[symbol.name] = coff.symbols[symbol.fallback].name
    covered = dict((number, coff_references(got, coff, number)) for number in got.starts)
    for number in got.code:
        section = coff.sections[number]
        if section.start:
            got.near_calls(number, bytes(data[section.start:section.start + section.length]), covered[number])
    return got


def coff_references(got, coff, number):
    """Adds what the references of one section of a COFF object name; returns their places."""
    covered, section = set(), coff.sections[number]
    for at, index, _ in coff.references(section):
        covered.add(at)
        symbol = coff.symbols.get(index)
        if symbol is None:
            continue
        if symbol.kind in (COFF_EXTERNAL, COFF_WEAK):            # a name other files see
            got.refs.append((number, at, symbol.name, None, 0, True))
        elif symbol.section in got.starts:
            added = struct.unpack_from("<i", coff.data, section.start + at)[0] if section.start and symbol.of_a_section else 0
            got.refs.append((number, at, None, symbol.section, symbol.value + added, not symbol.of_a_section))
    return covered


def pieces(data):
    return elf_pieces(data) if data[:4] == b"\x7fELF" else coff_pieces(data)


class Program:
    """Build a graph of references from (object key, bytes) pairs in link order.
    Each piece gets an integer index. leads connects pieces directly. asks records names to resolve later.
    spell translates names in the linker's object copies to the names used for lookup."""

    def __init__(self, objects, spell=lambda name: name):
        self.keys, self.where, self.name = [], [], []
        self.leads, self.asks = collections.defaultdict(set), collections.defaultdict(set)
        self.strong, self.weak = collections.defaultdict(list), collections.defaultdict(list)     # name -> [(key, piece)]
        self.roots, self.named = set(), set()
        for key, data in objects:
            self._add(key, pieces(data), spell)

    def _add(self, key, got, spell):
        index = len(self.keys)
        self.keys.append(key)
        starts = {s: sorted(v) for s, v in got.starts.items()}
        first = {}
        for section, at in starts.items():
            first[section] = len(self.where)
            self.where += [index] * len(at)
            self.name += [got.names.get((section, a)) for a in at]

        def piece(section, at):
            return first[section] + max(0, bisect.bisect_right(starts[section], at) - 1)

        def section_pieces(section):
            """Return the indices of all pieces in this section."""
            return range(first[section], first[section] + len(starts[section]))

        for section in got.roots:
            self.roots.update(section_pieces(section))
        for name, strong, section, value in got.defines:
            (self.strong if strong else self.weak)[spell(name)].append(
                (key, piece(section, value) if section in starts else None))
        for name, fallback in got.default.items():
            at = next((piece(s, v) for (s, v), n in got.names.items() if n == fallback), None)
            self.weak[spell(name)].append((key, at))

        # Resolve local references here. Leave named references for walk, which can try different definitions.
        for section, at, name, target, offset, sure in got.refs:
            here = piece(section, at)
            if name is not None:
                self.asks[here].add(spell(name))
                self.named.add(spell(name))
            elif target in got.code or sure:
                self.leads[here].add(piece(target, offset))
            else:
                # An offset into a table can lead to any entry, even when it lands on a symbol.
                self.leads[here].update(section_pieces(target))

    def find_definitions(self, name):
        """List definitions in link order, strong ones before weak ones."""
        return self.strong.get(name, []) + self.weak.get(name, [])

    def definition(self, name, taken=()):
        """Return the piece index for name. Prefer the object key in taken if it defines the name.
        Otherwise use the first strong definition, then the first weak one.
        None means undefined. () means defined with no piece to follow."""
        found = self.find_definitions(name)
        if not found:
            return None
        if taken and name in taken:
            found = [f for f in found if f[0] == taken[name]] or found
        _, piece = found[0]
        return () if piece is None else piece

    def make_own(self, key, name):
        """An object's weak definition becomes its own: what asks for the name there comes to it, and nothing else does."""
        index, piece = self.keys.index(key), next(at for k, at in self.weak[name] if k == key)
        self.weak[name] = [(k, at) for k, at in self.weak[name] if k != key]
        for here, asked in self.asks.items():
            if name in asked and self.where[here] == index:
                asked.discard(name)
                self.leads[here].add(piece)

    def doubles(self, game, port):
        """Return the names that both the game and the port define for choose.
        game and port are sets of object keys. Each name maps to the game
        object's key, the port object's key and a flag. The flag is true
        when the selected port object has no strong definition of the name.
        In that case choose treats its definition as a placeholder."""
        got = {}
        for name in set(self.strong) | set(self.weak):
            found = self.find_definitions(name)
            if len(found) > 1:
                ours, theirs = (next((k for k, _ in found if k in side), None) for side in (port, game))
                if ours is not None and theirs is not None:
                    got[name] = theirs, ours, not any(k == ours for k, _ in self.strong.get(name, ()))
        return got

    def walk(self, starts, taken=()):
        """Follow references from the root sections and the names in starts, using the choices in taken.
        Return two maps. open_ maps each undefined name to the first piece that refers to it, or None
        for a missing entry point. came maps each visited piece to its predecessor, or None at a root."""
        open_, came, reach = {}, {}, collections.deque()

        def go(to, here):
            if to not in came:
                came[to] = here
                reach.append(to)

        def follow_name(name, here):
            """Visit the definition or remember the first reference to an undefined name."""
            at = self.definition(name, taken)
            if at is None:
                open_.setdefault(name, here)
            elif at != ():
                go(at, here)

        for piece in sorted(self.roots):
            go(piece, None)
        for name in starts:
            follow_name(name, None)
        while reach:
            here = reach.popleft()
            for to in sorted(self.leads.get(here, ())):
                go(to, here)
            for name in sorted(self.asks.get(here, ())):
                follow_name(name, here)
        return open_, came

    def way(self, came, piece, most=4):
        """The names a piece was reached by, the nearest first."""
        got = []
        while piece is not None and len(got) < most:
            if self.name[piece] and (not got or got[-1] != self.name[piece]):
                got.append(self.name[piece])
            piece = came.get(piece)
        return got


Lack = collections.namedtuple("Lack", "name reached asked_by way known why")


def lacking(program, starts, missing, known, taken=(), spell=lambda name: name):
    """Return a Lack for each missing name, with its reachability, referring object and path, nearest name first.
    Lack.known is true if missing_known.tsv accepts the result. A row marked "not reached" stops accepting
    the name if the program can reach it. An unlisted name has known=False and an empty reason."""
    open_, came = program.walk(starts, taken)
    got = []
    for name in sorted(missing):
        piece = open_.get(name)
        reached = name in open_
        said, why = known.get(name, (None, ""))
        accepted = said is not None and (said == REACHED or not reached)
        got.append(Lack(name, reached, program.keys[program.where[piece]] if piece is not None else "",
                        tuple(spell(n) for n in program.way(came, piece)) if piece is not None else (), accepted, why))
    return got


Double = collections.namedtuple("Double", "name game port kept why state")


def choose(program, starts, doubles, missing, known, settled=None):
    """Choose between the game and port definitions. Return Double records sorted by name.
    doubles maps each name to (game object key, port object key, port is a placeholder).
    known gives the side and reason from doubled_known.tsv. settled supplies choices from another link.

    A port placeholder always gives way to the game. Start with the port for the other names.
    In name order, honor settled choices first, then explicit "port" rows. Otherwise try the game
    and keep it if no additional name in missing becomes reachable from starts or the root sections.

    An empty state means the choice agrees with the list. Other states identify new or changed choices."""
    taken = {name: game if placeholder else port for name, (game, port, placeholder) in doubles.items()}

    def lacks():
        return set(program.walk(starts, taken)[0]) & set(missing)
    before, found = lacks(), {}
    for name in sorted(doubles):
        game, port, placeholder = doubles[name]
        side = known.get(name, ("", ""))[0]
        if settled and name in settled and not placeholder:
            found[name] = settled[name].kept, settled[name].why
            taken[name] = game if settled[name].kept == GAME else port
            before = lacks()
            continue
        if placeholder:
            found[name] = GAME, "the port's is a placeholder for a program without the game"
            continue
        if side == ALWAYS_PORT:
            found[name] = PORT, "on purpose: %s" % known[name][1]
            continue
        taken[name] = game
        after = lacks()
        more = sorted(after - before)
        if more:
            taken[name] = port
            found[name] = PORT, "through the game's the program comes to what nobody has written: %s" % ", ".join(more)
        else:
            before = after
            found[name] = GAME, "the game's own"
    rows = []
    for name, (kept, why) in sorted(found.items()):
        side = known.get(name, (None, ""))[0]
        if side is None:
            state = "new"
        else:
            expected = GAME if side == GAME else PORT
            if kept == expected:
                state = ""
            else:
                state = '%s says "%s"' % (DOUBLED_FILE.rsplit("/", 1)[-1], side)
        rows.append(Double(name, doubles[name][0], doubles[name][1], kept, why, state))
    return rows


def set_aside(rows, copies, read, write, load, spell=lambda name: name):
    """In each available object copy, turn discarded definitions that load can locate into references.
    copies maps keys to paths. read(path) gives the bytes and write(key, path, bytes) the new path.
    load is object_files.py's Elf or Coff. Return {key: new path} for the changed objects."""
    changes = collections.defaultdict(list)
    for r in rows:
        loser = r.port if r.kept == GAME else r.game
        if loser in copies:
            changes[loser].append(spell(r.name))
    new = {}
    for key, names in sorted(changes.items()):
        obj = load(read(copies[key]))
        done = [name for name in names if obj.place(name) is not None]
        for name in done:
            obj.undefine(name)
        if done:
            new[key] = write(key, copies[key], obj.bytes())
    return new


def read_known(text, sides):
    """{name: (what the row says, why)} of doubled_known.tsv or missing_known.tsv; a row that says something else than
    one of sides is an error."""
    got = {}
    for line in text.splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) != 3 or parts[1] not in sides or not parts[2].strip():
            raise ValueError("a row is a name, one of %s, and why, with tabs between: %s" % (
                ", ".join('"%s"' % s for s in sides), line[:120]))
        got[parts[0]] = (parts[1], parts[2])
    return got
