#!/usr/bin/env python3
"""Help port/link.py make globals that name fields of a record share its storage.

Suppose one file defines a record at the original game's address 0x4e6950
and another defines g_4e6978. In the game, a write 0x28 bytes into the
record changes g_4e6978. Linking the two definitions separately gives
them separate storage.

plan finds overlaps from the original addresses and the sizes in the Linux
objects (ELF). Planner.judge decides which names belong to the same record.
It takes reviewed decisions from port/link/inside_known.tsv when present.

join edits copies of 32-bit ELF or Windows (COFF) objects, which
object_files.py reads and changes. It turns separate definitions into
references except for weak COFF names, which give way on their own.
It defines the name at the corresponding offset in the record.
compare_starts checks the initial values.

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

import object_files

# A g_ global as an object spells it. The name need not contain an address.
# g_name is a C name, or a C++ one in a Linux-named object.
# _ZL<length>g_name is a C++ name that such an object keeps to itself.
# ?g_name@@3<type> is a C++ name in a Microsoft-named object.
# An address can appear alone in g_<address> or after a word in g_<word>_<address>.
# In the second form the number may mean something else (named_address).
IDENT_RE = re.compile(r"^(?:\?(g_\w+)@@3|(?:_ZL\d+)?(g_\w+)$)")
# A g_ macro, mostly a field of a record. field_names checks for an address.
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

# What plan decides about one name that starts inside a record.
# name and record_name are the objects' spellings, ident and record the
# source's. at is the name's offset in the record. homes are the objects that
# define the name. record_home is the record's first defining object, or None
# where another join already puts the name in its place. carry lists the
# (offset in the record, bytes) to write there. align is the alignment that
# the record's section needs. state is "", or says what is new or differs
# from the known list.
Row = collections.namedtuple("Row", "name ident size record record_name at record_size verdict why homes record_home "
                                    "carry align state")


# ------------------------------------------- code that needs an alignment

# Instructions whose memory operand may need 16-byte alignment.
ALIGNED_RE = re.compile(
    r"v?movap[sd]|v?movdqa|v?movnt(?:p[sd]|dqa?)|(?:add|sub|mul|div|min|max|sqrt|rcp|rsqrt|and|andn|or|xor|shuf|unpck[lh]|"
    r"cmp\w*|hadd|hsub|addsub|blendv?|dp|round)p[sd]|cvt(?:t?p[sd]2dq|dq2ps|pd2ps)|movs[lh]dup|"
    r"p(?!ush|op|ause|refetch|insr|extr|mov)\w+")
OPERAND_RE = re.compile(r"\((%\w+)?(?:,(%\w+)(?:,\d)?)?\)")


def aligned_use(listing, name):
    """Say in words which instruction may need the alignment of the global
    called name. Return "" when there is none.
    listing is a disassembly in AT&T form. An instruction's relocation
    stands on the line after it. An instruction of ALIGNED_RE that names the
    global settles it. Otherwise the first one that goes through a register
    without a relocation counts, since the register may hold the global's
    address. Skip operands whose base register is %esp or %ebp."""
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
    field_text (an object_files.Elf). A name whose place the compiler could not work out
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
            own = None                                  # the number after the word has another meaning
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


# ------------------------------- names, addresses and the known list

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
    """Return ("", address) for names in config/globals.csv, else
    (text between g_ and the hex digits, address) or None."""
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


# ------------------------------------------------------- start values

def words(size):
    """The pieces a start value is compared by: (offset, bytes)."""
    return [(i, min(4, size - i)) for i in range(0, size, 4)]


def compare_starts(inner, record, off, size):
    """Compare size bytes of inner's initial value with the record at offset off.
    Both values are (bytes, references). Compare up to four bytes at a time.
    Keep the record's value where inner has only zeros and no references.
    List the nonzero data to write into empty words of the record.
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


# ------------------------------------- which name joins which record

class Global:
    """One global of the objects: every definition of one name, or one
    file's own variable.
    name is the objects' spelling and ident the source's. own is the object
    that keeps the variable to itself, or None. homes are the objects that
    define it. size is the largest size they give it."""

    def __init__(self, name, ident, own):
        self.name, self.ident, self.own = name, ident, own
        self.address, self.size, self.homes = None, 0, []


def globals_by_address(tables, load, bases=None):
    """Return globals in address order, including those only referenced.
    Use config/globals.csv, the name or the record address inferred by bases_of."""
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
    load, is_array, known and aligned are those of plan. reached maps a record's name to the
    largest constant offset that offsets reports. astride maps a record to the variables
    that start inside it and end past its end.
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
        # Ask for no alignment above 16, and for none where the variable has
        # less than 16 bytes. A file may use a table of its own with
        # instructions that need 16 bytes of alignment. A compiler may give
        # the table more, but no instruction the port is built with needs
        # more. A memory operand needing 16-byte alignment here takes
        # 16 bytes, so it cannot fit a smaller variable.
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
    load(object) returns its object_files.Elf or None.
    offsets(objects, names) gives the largest qualifying constant offset for each name.
    The link counts only R_386_32 and R_386_GOTOFF offsets from zero up to but excluding 16 MiB.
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


# ------------------------------------------ the joins in the objects

def to_join(rows):
    return [r for r in rows if r.verdict == JOINED and r.record_home is not None]


def join(rows, copies, read, write, load=object_files.Elf, spell=lambda name: name):
    """Apply the planned joins to the object files named in copies.

    copies maps object keys to paths. read(path) returns bytes.
    load parses those bytes as object_files.Elf or object_files.Coff. spell(name) gives the symbol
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
        # Give an ELF symbol of unknown size one byte so nm -S shows a size.
        obj.define(spell(r.name), record, r.at, r.size or 1)
    return dict((k, write(k, copies[k], objs[k].bytes())) for k in keys)


def joined_tables(rows, tables):
    """Update tables in place to reflect which files define the joined names.
    The record's file defines each name. Other original defining files
    refer to it. Keep the original size even when it is zero and join
    gives the ELF symbol one byte so nm -S shows a size.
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
