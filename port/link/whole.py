"""port/link/whole.py: whether a program is whole, and which of two definitions it takes.

Two questions port/link.py asks of the objects it links, for Linux (ELF) and for Windows (COFF) alike:

- Can the program come to a function nobody has written? A link says which names no object defines, not whether the
  game ever gets there. So the objects are cut into pieces, one for each function or variable, and what each piece
  names is followed from the program's start: a call, a jump, an address taken, a table of functions. What is
  reached that way and defined nowhere would end the program, or read as zero. (Program, reached)
- Where a port file and a game file both define a name, whose definition is it? One rule for both systems (choose):
  the game's own, but where the program would come through it to a function nobody has written, and does not with the
  port's; and but for the names doubled_known.tsv gives to the port on purpose. The definition that is not taken
  becomes a reference to the other one in the link's copy of its object (set_aside), so no linker has a choice left.

What is reached is never too little and may be too much: a table counts whole as soon as one of its entries may be
used, and a call that a test in front of it never lets through counts too. A name the program cannot reach is
therefore certain, and one it can is worth a look: missing_known.tsv holds those a person has looked at.
"""

import bisect
import collections
import re
import struct

DOUBLED_FILE = "port/link/doubled_known.tsv"
MISSING_FILE = "port/link/missing_known.tsv"

GAME, PORT = "game", "port"
# what doubled_known.tsv may say of a name: the rule's two answers, and the port's whatever the game's calls
RULED_PORT, ALWAYS_PORT = "port until the game's is whole", "port"
SIDES = (GAME, RULED_PORT, ALWAYS_PORT)
REACHED, NOT_REACHED = "reached", "not reached"

# the sections whose words the start-up and the end of a program call
CALLED_SECTIONS = (".init_array", ".preinit_array", ".fini_array", ".ctors", ".dtors", ".init", ".fini", ".CRT$", ".tls")
NEAR_RE = re.compile(rb"[\xe8\xe9]|\x0f[\x80-\x8f]")


class Pieces:
    """One object cut at the names in it: starts, {section: where a piece begins}, sorted; names, {(section, start): a
    name}; defines, [(name, strong, section, start)] and default, {a weak name: its fallback's}; refs, [(section,
    offset, a name or None, section, offset meant, whether that is the thing's own start for sure)]; roots, the
    sections the start-up calls."""

    def __init__(self):
        self.starts, self.names, self.defines, self.refs, self.roots = {}, {}, [], [], set()
        self.code, self.default = set(), {}

    def add_section(self, section, title, holds_code):
        self.starts[section] = {0}
        if holds_code:
            self.code.add(section)
        if title.startswith(CALLED_SECTIONS):
            self.roots.add(section)

    def cut(self, section, at, name=None):
        self.starts.setdefault(section, {0}).add(at)
        if name:
            self.names.setdefault((section, at), name)

    def near_calls(self, section, raw, covered):
        """The calls and jumps to another function of the same section, whose distance the compiler has filled in: no
        reference in the object names them."""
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
        """(the place, the symbol's number, the kind, what is added) of each reference in a table of them; what is added stands
        in the table or at the place itself."""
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
        if symbol.info & 15 in (ELF_SECTION, ELF_FILE) or not name or not symbol.section:   # (0: defined in another object)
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
    """The objects of one link and what leads where in them. objects: [(its key, its bytes)], in the link's order.
    spell turns a name of the objects into the one that is asked for (the link's copies have other ones)."""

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
        """The piece a link takes for a name: the first strong one, else the first weak one; taken, {name: the key of
        the object whose definition it is}, comes before either. None where nothing defines it, () where something
        does that leads nowhere."""
        found = self.strong.get(name, []) + self.weak.get(name, [])
        if taken and name in taken:
            found = [f for f in found if f[0] == taken[name]] or found
        return None if not found else () if found[0][1] is None else found[0][1]

    def make_own(self, key, name):
        """An object's definition of a name becomes its own: what asks for the name there comes to it, and nothing else does."""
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
        """({name: the piece that asks for it} of the names nothing defines, {piece: the one it was reached from}) from
        the start-up's sections and the names in starts. A name a program begins at and lacks is among the first."""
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
    """One Lack for each of the names in missing: whether the program can reach it, the object that asks for it on the
    way there, the functions it is reached by (the nearest first), and what missing_known.tsv says of it: accepted, or
    None. A row that says a name is not reached accepts it only as long as that is so."""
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
    """Which definition each doubled name keeps, by the one rule for both systems. doubles: {name: (the game object's
    key, the port object's, whether the port's is a placeholder that gives way to any other)}; missing, the names no
    object defines; known, doubled_known.tsv's {name: (side, why)}; settled, {name: the Double of another link} whose
    answers stand (the Windows programs take what the Linux one has). Returns [Double], by name; state is "" when the
    file says the same, else what it does not say yet.

    The names begin with the port's (what the file gives to the port on purpose stays so). Then, one after another,
    each takes the game's, unless the program then comes to a missing function it did not come to before."""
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
