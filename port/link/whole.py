"""port/link/whole.py: whether a program is whole, and which of two definitions it takes.

port/link.py asks two questions about both Linux (ELF) and Windows (COFF) objects.

- Which missing functions and variables can the program reach? Program.walk follows calls, jumps and
  references from the entry points and the root sections. lacking checks the missing names
  against missing_known.tsv.

- Which definition wins when the game and the port both define a name? choose normally prefers the game's
  definition. It keeps the port's if switching would expose another missing name or doubled_known.tsv
  explicitly gives the name to the port. set_aside turns the unwanted definition into a reference in a
  copy of the object.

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
NEAR_RE = re.compile(rb"[\xe8\xe9]|\x0f[\x80-\x8f]")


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
        """Possible calls and jumps to a piece's start in the same section, whose distance the compiler has filled in."""
        starts = self.starts.get(section, ())
        for m in NEAR_RE.finditer(raw):
            at = m.end()
            if at + 4 <= len(raw) and at not in covered:
                to = at + 4 + struct.unpack_from("<i", raw, at)[0]
                if to in starts:
                    self.refs.append((section, at, None, section, to, True))
        for m in re.finditer(rb"[\xeb\x70-\x7f]", raw):
            if m.end() < len(raw):
                to = m.end() + 1 + struct.unpack_from("b", raw, m.end())[0]
                if to in starts and to:
                    self.refs.append((section, m.start(), None, section, to, True))


# the headers of a section and of a symbol, in each format's own order
ElfSection = collections.namedtuple("ElfSection", "title kind flags address start length link of alignment entry")
ElfSymbol = collections.namedtuple("ElfSymbol", "title value size info other section")
CoffSection = collections.namedtuple("CoffSection", "title size address length start references lines reference_count line_count flags")
CoffSymbol = collections.namedtuple("CoffSymbol", "name value section kind of_a_section fallback")

ELF_SYMBOLS, ELF_WITH_ADDED, ELF_NO_BYTES, ELF_REFERENCES = 2, 4, 8, 9      # kinds of sections
ELF_IN_PROGRAM, ELF_CODE = 2, 4                                             # flags of a section
ELF_WEAK, ELF_SECTION, ELF_FILE = 2, 3, 4                                   # how a symbol is seen, and two kinds
ELF_DISTANCES = (2, 4)                                                      # kinds of references
COFF_GROUP, COFF_CODE = 0x1000, 0x20                                        # flags of a section
COFF_EXTERNAL, COFF_STATIC, COFF_WEAK = 2, 3, 105                           # kinds of symbols


class Elf:
    """A 32-bit ELF object's headers, with the names read."""

    def __init__(self, data):
        self.data = data
        at, = struct.unpack_from("<I", data, 32)
        self.count, titles = struct.unpack_from("<HH", data, 48)
        self.sections = [ElfSection(*struct.unpack_from("<10I", data, at + 40 * i)) for i in range(self.count)]
        self.titles = [self.text(titles, section.title) for section in self.sections]
        table = next((section for section in self.sections if section.kind == ELF_SYMBOLS), None)
        self.symbols = [ElfSymbol(*fields) for fields in struct.iter_unpack(
            "<IIIBBH", data[table.start:table.start + table.length])] if table else []
        self.names = [self.text(table.link, symbol.title) if symbol.title else "" for symbol in self.symbols]

    def text(self, table, offset):
        at = self.sections[table].start + offset
        return self.data[at:self.data.index(b"\0", at)].decode("utf-8", "replace")

    def has(self, number):
        """Whether the number is that of a section which a program holds."""
        return number < self.count and bool(self.sections[number].flags & ELF_IN_PROGRAM)

    def references(self, table):
        """Yield (offset, symbol index, relocation type, addend) for each reference.
        Read the addend from the table if present, otherwise from the referenced field."""
        with_added, body = table.kind == ELF_WITH_ADDED, self.sections[table.of]
        step = 12 if with_added else 8
        for at in range(table.start, table.start + table.length // step * step, step):
            place, info = struct.unpack_from("<II", self.data, at)
            there = at + 8 if with_added else body.start + place if body.kind != ELF_NO_BYTES else None
            yield place, info >> 8, info & 255, 0 if there is None else struct.unpack_from("<i", self.data, there)[0]


def elf_pieces(data):
    """Pieces of a 32-bit ELF object."""
    got, elf = Pieces(), Elf(data)
    if not elf.symbols:
        return got
    for number, section in enumerate(elf.sections):
        if elf.has(number):
            got.add_section(number, elf.titles[number], section.flags & ELF_CODE)
    for name, symbol in zip(elf.names, elf.symbols):
        # Section zero means this object does not define the symbol.
        if symbol.info & 15 in (ELF_SECTION, ELF_FILE) or not name or not symbol.section:
            continue
        if elf.has(symbol.section):
            got.cut(symbol.section, symbol.value, name)
        if symbol.info >> 4:
            got.defines.append((name, symbol.info >> 4 != ELF_WEAK, symbol.section if symbol.section < elf.count else None,
                                symbol.value))
    covered = elf_references(got, elf)
    for number in got.code:
        section = elf.sections[number]
        if section.kind != ELF_NO_BYTES:
            got.near_calls(number, bytes(data[section.start:section.start + section.length]), covered[number])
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
            if symbol.info >> 4:                                 # a name other files see
                got.refs.append((table.of, at, elf.names[number], None, 0, True))
            elif symbol.section and elf.has(symbol.section):
                if kind in ELF_DISTANCES:                        # from the end of its four bytes
                    added += 4
                exact = symbol.info & 15 != ELF_SECTION
                got.refs.append((table.of, at, None, symbol.section, symbol.value + (0 if exact else added), exact))
    return covered


class Coff:
    """A 32-bit COFF object's headers, with the names read. Its sections are counted from 1."""

    def __init__(self, data):
        self.data = data
        _, count, _, self.table, self.symbol_count, optional, _ = struct.unpack_from("<HHIIIHH", data, 0)
        self.strings = data[self.table + 18 * self.symbol_count:]
        self.sections = dict((i + 1, CoffSection(*struct.unpack_from("<8sIIIIIIHHI", data, 20 + optional + 40 * i)))
                             for i in range(count))
        self.symbols = dict(self.read_symbols())

    def string(self, at):
        return self.strings[at:self.strings.index(b"\0", at)]

    def title(self, section):
        name = section.title.rstrip(b"\0")
        return (self.string(int(name[1:])) if name.startswith(b"/") else name).decode("latin-1")

    def read_symbols(self):
        """(its number, a CoffSymbol) of each symbol: of_a_section, whether the name is a section's own; fallback, the number of
        the symbol that a weak one stands for."""
        i = 0
        while i < self.symbol_count:
            at = self.table + 18 * i
            raw, value, section, _, kind, more = struct.unpack_from("<8sIhHBB", self.data, at)
            name = self.string(struct.unpack_from("<I", raw, 4)[0]) if raw[:4] == b"\0\0\0\0" else raw.rstrip(b"\0")
            yield i, CoffSymbol(name.decode("utf-8", "replace"), value, section, kind, kind == COFF_STATIC and more and not value,
                                struct.unpack_from("<I", self.data, at + 18)[0] if kind == COFF_WEAK else None)
            i += 1 + more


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
    for i in range(section.reference_count):
        at, index, _ = struct.unpack_from("<IIH", coff.data, section.references + 10 * i)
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
        self.keys, self.first, self.where, self.name = [], [], [], []
        self.leads, self.asks = collections.defaultdict(set), collections.defaultdict(set)
        self.strong, self.weak = collections.defaultdict(list), collections.defaultdict(list)     # name -> [(key, piece)]
        self.default, self.roots, self.named = {}, set(), set()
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
        for section in got.roots:
            self.roots.update(range(first[section], first[section] + len(starts[section])))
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
            elif target in got.code or sure or offset in got.starts[target]:
                self.leads[here].add(piece(target, offset))
                if not sure and target not in got.code:
                    self._whole(here, first[target], starts[target])
            else:
                # a place inside a table, or before one the code counts up from: every piece of that section
                self._whole(here, first[target], starts[target])

    def _whole(self, here, first, starts):
        self.leads[here].update(range(first, first + len(starts)))

    def definition(self, name, taken=()):
        """Return the piece index for name. Prefer the object key in taken if it defines the name.
        Otherwise use the first strong definition, then the first weak one.
        None means undefined. () means defined with no piece to follow."""
        found = self.strong.get(name, []) + self.weak.get(name, [])
        if taken and name in taken:
            found = [f for f in found if f[0] == taken[name]] or found
        return None if not found else () if found[0][1] is None else found[0][1]

    def make_own(self, key, name):
        """An object's weak definition becomes its own: what asks for the name there comes to it, and nothing else does."""
        index, piece = self.keys.index(key), next(at for k, at in self.weak[name] if k == key)
        self.weak[name] = [(k, at) for k, at in self.weak[name] if k != key]
        for here, asked in self.asks.items():
            if name in asked and self.where[here] == index:
                asked.discard(name)
                self.leads[here].add(piece)

    def doubles(self, game, port):
        """{name: (the game object's key, the port object's, whether the port's is a placeholder)} for the names an object
        of game and one of port both define (sets of keys): what choose asks for."""
        got = {}
        for name in set(self.strong) | set(self.weak):
            found = self.strong.get(name, []) + self.weak.get(name, [])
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
        for piece in sorted(self.roots):
            go(piece, None)
        for name in starts:
            at = self.definition(name, taken)
            if at is None:
                open_.setdefault(name, None)
            elif at != ():
                go(at, None)
        while reach:
            here = reach.popleft()
            for to in sorted(self.leads.get(here, ())):
                go(to, here)
            for name in sorted(self.asks.get(here, ())):
                at = self.definition(name, taken)
                if at is None:
                    open_.setdefault(name, here)
                elif at != ():
                    go(at, here)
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
    In name order, honour settled choices first, then explicit "port" rows. Otherwise try the game
    and keep it if no additional name in missing becomes reachable from starts or the root sections.

    An empty state means the choice agrees with the list. Other states identify new or changed choices."""
    taken = {name: port for name, (game, port, placeholder) in doubles.items() if not placeholder}
    for name, (game, port, placeholder) in doubles.items():
        if placeholder:
            taken[name] = game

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
        state = "new" if side is None else "" if (side == GAME) == (kept == GAME) else \
            "%s says \"%s\"" % (DOUBLED_FILE.rsplit("/", 1)[-1], side)
        rows.append(Double(name, doubles[name][0], doubles[name][1], kept, why, state))
    return rows


def set_aside(rows, copies, read, write, load, spell=lambda name: name):
    """The definition each row does not keep becomes a reference to the other one, in a copy of its object. copies:
    {key: the object the link would take}; read(path) gives its bytes and write(key, path, bytes) the new path; load
    is inside.py's Elf or Coff. Returns {key: the new path}."""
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
