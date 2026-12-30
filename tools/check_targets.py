"""Resolve marked symbols and verify the targets of relocated fields.

Start with resolve() to find marked functions in the linker map. Identity
and Targets check where each address field leads in function_targets().
After check.py checks the selected functions, settle_statuses() decides
their final statuses.

check.py, library_code.py and d3d_call_audit.py share the byte comparison
and fixup helpers here, including compare(), masked_offsets() and
straddling_offsets().
"""
import re
from collections import Counter

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

import reduced
from global_names import global_address, read_globals
from linkmap import FLOAT_LITERAL, SCALAR, SCALAR_SIZES, STRING_LITERAL, decode_number, plain_name
from standins import standin_names

NEAR = 2  # differing instructions, at most, for "near"


# A stand-in in another source that copy-constructs a derived class emits the
# base's implicit copy constructor, with the marked constructor's plain name.
COPY_CONSTRUCTOR = '@@QAE@ABV0@@Z'


# MSVC's codes for the scalar parameter types, by the names the sources use.
SCALAR_CODES = {
    'char': 'D', 'signed char': 'C', 'unsigned char': 'E', 'byte': 'E', 'bool': '_N',
    'short': 'F', 'unsigned short': 'G', 'word': 'G', 'int': 'H', 'unsigned int': 'I', 'unsigned': 'I',
    'long': 'J', 'unsigned long': 'K', 'dword': 'K', 'float': 'M', 'real': 'M', 'double': 'N',
}


def _constructor_parameters(decorated):
    """The parameter codes of a decorated constructor ('??0c@@QAE@JG@Z' -> 'JG'), or None."""
    m = re.match(r'^\?\?0.*?@@Q[A-D]E@(.*)@Z$', decorated)
    return m.group(1) if m else None


def find_marked(linkmap, marked):
    """The image symbols with a marked function's plain name. A marked
    constructor that is not itself a copy constructor never means the class's
    copy constructor, so that one is left out when it makes the name ambiguous.
    Overloaded constructors whose parameters are all scalars are told apart by
    their decorated parameter codes."""
    hits = linkmap.find(marked.name)
    own_class = marked.cls.rpartition('::')[2]
    is_copy = (len(marked.params) == 1 and marked.params[0].endswith('&')
               and re.search(rf'\b{re.escape(own_class)}\b', marked.params[0]))
    if len(hits) > 1 and marked.kind == 'constructor' and not is_copy:
        hits = [h for h in hits if h.name != f'??0{own_class}{COPY_CONSTRUCTOR}'] or hits
    if len(hits) > 1 and marked.kind == 'constructor' and marked.params:
        codes = [SCALAR_CODES.get(' '.join(p.split())) for p in marked.params]
        if all(codes):
            hits = [h for h in hits if _constructor_parameters(h.name) == ''.join(codes)] or hits
    return hits


def resolve(linkmap, marked, standin_calls=None):
    """Return the marked function's map symbol, or None if no candidate
    remains. Exit with the candidate names if the marker is ambiguous."""
    hits = find_overload(linkmap, marked, standin_calls)
    if not hits:
        return None
    if len(hits) > 1:
        raise SystemExit(f'{marked.path}: {marked.name} is ambiguous: ' + ', '.join(h.name for h in hits))
    return hits[0]


class StandinCalls:
    """What each marked function's stand-in (tools/build.py) calls or jumps to
    directly, read from the built image. A stand-in uses the marker's parameter
    types. It calls methods through a non-const pointer, so it can select the
    non-const overload of a const method."""

    def __init__(self, linkmap, image, marked):
        self.linkmap, self.image = linkmap, image
        self.names = standin_names(marked)
        self.md = Cs(CS_ARCH_X86, CS_MODE_32)

    def __call__(self, marked):
        """The direct call and jump targets of marked's stand-in (empty without one)."""
        symbols = self.linkmap.find(self.names.get((marked.path, marked.retail), ''))
        if len(symbols) != 1:
            return set()
        start, end = self.linkmap.extent(symbols[0])
        code = self.image.read(start, end - start)
        return {int(op_str, 16) for _, _, mnemonic, op_str in self.md.disasm_lite(code, start)
                if mnemonic in ('call', 'jmp') and op_str.startswith('0x')}


def find_overload(linkmap, marked, standin_calls=None):
    """Return the candidates from find_marked. If several remain, keep those
    that the marker's stand-in calls or jumps to. Keep the original candidates
    if the stand-in supplies no matching target."""
    hits = find_marked(linkmap, marked)
    if len(hits) > 1 and standin_calls is not None:
        called = standin_calls(marked)
        hits = [h for h in hits if h.va in called] or hits
    return hits


def extract(full, theirs):
    """Trim trailing INT3 padding (0xCC) from our linked extent. If everything
    beyond retail's length is padding, keep that length exactly. A real
    instruction can itself end in 0xCC."""
    if len(full) >= len(theirs) and set(full[len(theirs):]) <= {0xCC}:
        return full[:len(theirs)]
    return full.rstrip(b'\xcc')


def field_starts(va, size, fixups):
    """Offsets of the 4-byte fields lying wholly inside [va, va+size)."""
    return {f - va for f in fixups if va <= f and f + 4 <= va + size}


def masked_offsets(va, size, fixups):
    """Return every byte offset covered by a complete four-byte fixup in [va, va+size)."""
    return {k + i for k in field_starts(va, size, fixups) for i in range(4)}


def straddling_offsets(va, size, fixups):
    """Offsets covered by fields that cross an edge of the function."""
    offsets = set()
    for f in fixups:
        if f < va + size and f + 4 > va and not (va <= f and f + 4 <= va + size):
            offsets.update(k for k in range(f - va, f - va + 4) if 0 <= k < size)
    return offsets


def compare(ours, theirs, masked):
    """Return the first differing byte offset outside masked, or None for a match.
    If the common prefix matches but the lengths differ, return the shorter length."""
    for k in range(min(len(ours), len(theirs))):
        if k not in masked and ours[k] != theirs[k]:
            return k
    return None if len(ours) == len(theirs) else min(len(ours), len(theirs))


def dword(data, k, signed=False):
    return int.from_bytes(data[k:k + 4], 'little', signed=signed)


def relative_targets(ours, start, theirs, theirs_va, k):
    """Return (our target, retail's target) for the relative field at offset k.
    The signed displacement is relative to the end of the four-byte field.
    Both addresses wrap at 32 bits."""
    return ((start + k + 4 + dword(ours, k, signed=True)) & 0xFFFFFFFF,
            (theirs_va + k + 4 + dword(theirs, k, signed=True)) & 0xFFFFFFFF)


def leaving_targets(ours, start, theirs, theirs_va, relative):
    """Yield (offset, our target, retail's target) of each complete relative field whose target lies outside our
    function. ours holds the function's code without trailing padding."""
    for k in sorted(field_starts(start, min(len(ours), len(theirs)), relative)):
        mine, target = relative_targets(ours, start, theirs, theirs_va, k)
        if not start <= mine < start + len(ours):
            yield k, mine, target


def points_inside(ours, start, theirs, theirs_va, k, both=False):
    """Whether the absolute field at offset k points inside its own function
    on either side (on both, given both)."""
    mine, value = dword(ours, k), dword(theirs, k)
    inside = start <= mine < start + len(ours), theirs_va <= value < theirs_va + len(theirs)
    return all(inside) if both else any(inside)


# Library routines exported under two names; the linker resolves both to one function
ALIASES = {'chkstk': 'alloca_probe', 'memmove': 'memcpy'}

# MSVC's special names for the helpers the compiler generates itself, and the
# plain name a source in src/ gives the helper when it recreates retail's copy.
COMPILER_HELPERS = {'??_H': 'vector_constructor_iterator', '??_I': 'vector_destructor_iterator',
                    '??_L': 'eh_vector_constructor_iterator', '??_M': 'eh_vector_destructor_iterator'}


def compiler_helper(decorated):
    """The plain name src/ uses for the compiler helper a symbol is ('??_H@...'), else None."""
    return COMPILER_HELPERS.get(decorated[:4])


class Identity:
    """Whether a call or jump to another function reaches the same function in
    our image and in retail. Our target is a map symbol, retail's a row of
    config/functions.csv; markers (@retail and @stub) tie the two together.
    A retail row's name, where known, comes from a library signature."""

    def __init__(self, linkmap, rows, markers, standin_calls=None):
        self.linkmap, self.rows = linkmap, rows
        self.address_of = {}  # our symbol's name -> the retail address its marker gives
        self.claimed = {m.retail: m.name for m in markers}  # retail address -> its marker's plain name
        for m in markers:
            hits = find_overload(linkmap, m, standin_calls)
            if len(hits) == 1:
                self.address_of[hits[0].name] = m.retail

    def ok(self, ours, theirs):
        return self.verdict(ours, theirs) != 'differs'

    def verdict(self, ours, theirs):
        """Compare our linked target address with the retail target address.
        Return 'verified' if markers or names establish a match, 'differs'
        if they establish a mismatch, or 'unverified' if the evidence is
        insufficient. ok accepts both 'verified' and 'unverified'."""
        # several names when the linker folded identical functions into one
        symbols = self.linkmap.symbols_at(ours)
        unmarked = [s for s in symbols if s.name not in self.address_of]
        if any(self.address_of[s.name] == theirs for s in symbols if s.name in self.address_of):
            return 'verified'
        if symbols and not unmarked:
            return 'differs'
        if theirs in self.claimed:
            # the compiler's own copy of a helper (??_H, ...) that src/ marks under its plain name
            # matches; otherwise src/ says another function is retail's target
            return 'verified' if any(compiler_helper(s.name) == self.claimed[theirs] for s in unmarked) else 'differs'
        name = self.rows.get(theirs, {}).get('name')
        if unmarked and name:
            theirs_name = plain_name(name)
            theirs_name = ALIASES.get(theirs_name, theirs_name)
            same = any(ALIASES.get(n, n) == theirs_name for n in (plain_name(s.name) for s in unmarked))
            return 'verified' if same else 'differs'
        return 'unverified'


NEARBY = 8  # symbols on each side whose retail addresses may account for a field outside its own symbol
FIRST_INDEX = 64  # the first index, at most, of an array read as array[index - first]


def literal_size(decorated):
    """The size in bytes of the literal-pool constant with this decorated name, else None."""
    if m := STRING_LITERAL.match(decorated):
        return decode_number(m.group(1))
    if m := FLOAT_LITERAL.fullmatch(decorated):
        return len(m.group(1)) // 2
    return None


def _label(symbol, offset):
    """A symbol and an offset into it, as a report lists them: a literal-pool constant by its decorated name."""
    name = symbol.name if literal_size(symbol.name) is not None else plain_name(symbol.name)
    return name + (f'{offset:+#x}' if offset else '')


def target_category(symbol):
    """What an unverified absolute field points at in our image, by its map symbol."""
    if symbol.name.startswith('??_7'):
        return 'vtable'
    if symbol.name.startswith('__imp_'):
        return 'import'
    if reduced.library_object(symbol.object):
        return 'library code' if symbol.function else 'library data'
    return 'unmarked function' if symbol.function else 'named global'


class Targets:
    """Check whether address fields that leave a function reach the same
    targets in our image and in retail. Identity.verdict handles calls and
    jumps. For an absolute address, look up the symbol that contains it.

    For a marked function or a global with a known retail address, compare
    the offsets from the symbol's base in the two images. For a literal,
    subtract the offset from retail's address and compare the literal's bytes.
    library (library_code.LibraryCode) settles the functions, variables and
    imports of the libraries. A game variable also differs if retail has a
    library variable at the target address. Other symbols leave the field
    unverified.

    A loop's end pointer can fall inside the next symbol. An indexed read
    of array[index - first] can put the address field before the array.
    Before reporting a difference, check whether a nearby symbol explains
    the same offset in both images.

    The map gives symbol starts but no sizes. An extent can include unnamed
    data. A mismatch beyond a known size is unverified. For a global of
    unknown size, settle_targets uses verified offsets from the whole run
    to decide which mismatches count.

    settle_statuses demotes a byte match if any target differs. Unverified
    targets leave the match intact."""

    def __init__(self, identity, image, retail, globals_table=None, library=None):
        self.identity, self.image, self.retail, self.library = identity, image, retail, library
        self.globals = read_globals() if globals_table is None else globals_table

    def retail_address(self, symbol):
        """Where its marker, config/globals.csv, its name (g_<hex>) or the library's own code puts a symbol
        in retail, else None."""
        if symbol.name in self.identity.address_of:
            return self.identity.address_of[symbol.name]
        if self.library is not None and symbol.name in self.library.variables:
            return self.library.variables[symbol.name]
        return global_address(plain_name(symbol.name).rpartition('::')[2], self.globals)

    def size(self, symbol):
        """A symbol's size where its marker's row, its name or its type gives it, else None."""
        if symbol.name in self.identity.address_of:
            row = self.identity.rows.get(self.identity.address_of[symbol.name])
            return int(row['size']) if row else None
        if (size := literal_size(symbol.name)) is not None:
            return size
        m = SCALAR.search(symbol.name)
        return SCALAR_SIZES[m.group(1)] if m else None

    def same_bytes(self, literal, offset, value):
        """Whether retail holds a literal-pool constant's bytes where value points, less offset."""
        size = literal_size(literal.name)
        try:
            return self.retail.read(value - offset, size) == self.image.read(literal.va, size)
        except ValueError:  # the read starts outside the sections of either image
            return False

    def absolute(self, mine, value, scale=0):
        """Compare the absolute addresses mine (linked) and value (retail).
        scale is the element stride from index_scale, or zero.

        Return (verdict, category, linked target label, expected retail
        address, reach). Only unverified fields have a category. The expected
        address is None when unknown. For settle_targets, reach records
        (decorated symbol name, offset) for a nonzero offset into a symbol
        of unknown size, or None when no such evidence is available."""
        symbols = self.identity.linkmap.symbols_at(mine)
        if not symbols:
            return 'unverified', 'no symbol', f'{mine:#x}', None, None
        offset = mine - symbols[0].va
        bases = {s.name: self.retail_address(s) for s in symbols}
        # identical functions the linker folded into one share an address: any of their markers may be retail's
        s = next((s for s in symbols if bases[s.name] is not None and bases[s.name] + offset == value), None)
        if s is not None:
            if conflict := self.library_variable(s, offset, value):
                return conflict
            reach = (s.name, offset) if offset and self.size(s) is None else None
            return 'verified', None, _label(s, offset), value, reach
        s = next((s for s in symbols if bases[s.name] is None), symbols[0])
        name, base, size = _label(s, offset), bases[s.name], self.size(s)
        literal = literal_size(s.name) is not None
        if base is None and not literal:
            if self.library is not None and not offset and self.library.settles(s, value):
                return self.library_target(symbols, value)
            return self.library_variable(s, offset, value) or ('unverified', target_category(s), name, None, None)
        if literal and offset < size and self.same_bytes(s, offset, value):
            return 'verified', None, name, None, None
        for other in self.identity.linkmap.around(s, NEARBY):
            other_base = self.retail_address(other)
            start, end = self.identity.linkmap.extent(other)
            # Allow one symbol extent on either side of [start, end).
            # This covers a member of the array element just before or after
            # the array, even when we know only an upper bound on element size.
            near = 2 * start - end <= mine < 2 * end - start
            if other_base is not None and near and other_base + mine - other.va == value:
                return 'verified', None, _label(other, mine - other.va), value, None
        if scale:  # array[index - first]: the field is the array's address less first elements
            for other in self.identity.linkmap.around(s, FIRST_INDEX * scale):
                other_base, ahead = self.retail_address(other), other.va - mine
                if (other_base is not None and 0 < ahead <= FIRST_INDEX * scale and ahead % scale == 0
                        and other_base - ahead == value):
                    return 'verified', None, _label(other, -ahead), value, None
        if size is not None and offset >= size:
            return 'unverified', "past a symbol's end", name, None, None
        if self.library is not None and offset > self.library.reached.get(s.name, offset):
            return 'unverified', 'library data', name, None, None  # may refer to data after the variable
        if literal:
            return 'differs', None, name, None, None
        return 'differs', None, name, base + offset, (s.name, offset) if offset and size is None else None

    def library_variable(self, symbol, offset, value):
        """absolute's tuple for a variable of the game if retail has a variable of a library at value, else None."""
        holder = self.library and self.library.other_variable(symbol, value)
        if not holder:
            return None
        return 'differs', None, f"{_label(symbol, offset)}, not the library's {holder}", None, None

    def library_target(self, symbols, target):
        """absolute's tuple for a function or an import of a library, which can have several names in our image.
        The first name that does not differ from retail counts, or the first of all if every name differs."""
        answers = [(s, *self.library.verdict(s, target)) for s in symbols]
        s, verdict, category, other = next((a for a in answers if a[1] != 'differs'), answers[0])
        name = plain_name(s.name)
        return verdict, category, name if other is None else f'{name}, which has other code ({other})', None, None

    def call(self, mine, target):
        """absolute's tuple for a call or jump to mine in our image and to target in retail."""
        verdict = self.identity.verdict(mine, target)
        symbols = self.identity.linkmap.symbols_at(mine)
        if (verdict != 'differs' and self.library is not None and symbols and mine == symbols[0].va
                and self.library.settles(symbols[0], target)):
            return self.library_target(symbols, target)
        expected = next((self.identity.address_of[s.name] for s in symbols if s.name in self.identity.address_of), None)
        name = plain_name(symbols[0].name) if symbols else f'{mine:#x}'
        return verdict, 'call' if verdict == 'unverified' else None, name, expected, None


def index_scale(code, k):
    """Recognize [index*scale + field] from the bytes before offset k.
    Return 2, 4 or 8 for a scaled index, otherwise 0."""
    # Leave room for an opcode, a ModR/M byte and a scale-index-base (SIB) byte.
    # ModR/M must select a SIB with mod=00. In that SIB, base=5 means no
    # base register, index=4 means no index, and the top two bits encode scale.
    if (k < 3 or code[k - 2] & 0xC7 != 0x04
            or code[k - 1] & 7 != 5 or code[k - 1] >> 3 & 7 == 4):
        return 0
    return (0, 2, 4, 8)[code[k - 1] >> 6]


def function_targets(full, start, theirs, theirs_va, absolute, relative, targets):
    """Return the targets of fields that leave the function, sorted by offset.

    The first six arguments match check_function(). targets is a Targets
    instance. Skip absolute fields pointing inside either function and
    relative calls or jumps inside ours. Each tuple gives the offset,
    retail value or target, verdict, category, our symbol, expected retail
    address and reach. settle_targets() totals the results.
    """
    ours = extract(full, theirs)
    size = min(len(ours), len(theirs))
    found = []
    for k in sorted(field_starts(start, size, absolute)):
        if not points_inside(ours, start, theirs, theirs_va, k):
            found.append((k, dword(theirs, k),
                          *targets.absolute(dword(ours, k), dword(theirs, k), index_scale(ours, k))))
    for k, mine, target in leaving_targets(ours, start, theirs, theirs_va, relative):
        found.append((k, target, *targets.call(mine, target)))
    return sorted(found)


DIFFERING_LISTED = 8  # differing fields a report entry lists


def settle_targets(entries):
    """Replaces the field list (function_targets) of each report entry that
    has one with its targets: how many fields are verified, differ or are
    unverified, the unverified ones by category, and the first differing
    fields. A differing nonzero offset into a global of unknown size stays a
    difference if it conflicts with a library variable or a verified field
    among the entries reaches at least as far into that global. Otherwise
    it may lie past the global's end, in data the map does not name, and is
    unverified ('aggregate offset')."""
    reached = {}
    for e in entries:
        for *_, verdict, _, _, _, reach in e.get('targets', ()):
            if verdict == 'verified' and reach:
                reached[reach[0]] = max(reached.get(reach[0], 0), reach[1])
    for e in entries:
        if 'targets' not in e:
            continue
        fields = []
        for k, value, verdict, category, name, expected, reach in e['targets']:
            if verdict == 'differs' and reach and reach[1] > reached.get(reach[0], 0):
                verdict, category = 'unverified', 'aggregate offset'
            fields.append((k, value, verdict, category, name, expected))
        counts = Counter(verdict for _, _, verdict, *_ in fields)
        differing = [dict(offset=k, ours=name, expected=None if expected is None else f'{expected:#x}',
                          retail=f'{value:#x}') for k, value, verdict, _, name, expected in fields if verdict == 'differs']
        e['targets'] = dict(verified=counts['verified'], differs=counts['differs'], unverified=counts['unverified'],
                            categories=dict(Counter(category for _, _, _, category, *_ in fields if category)),
                            differing=differing[:DIFFERING_LISTED])


def awaits_targets(entry):
    """Whether a report entry's status waits for settle_statuses: its bytes
    match, but a field (function_targets) differs before settling."""
    return entry['status'] == 'matched' and any(verdict == 'differs' for _, _, verdict, *_ in entry['targets'])


def settle_statuses(report):
    """Settles the targets of the report's entries (settle_targets), then
    their statuses: a function whose bytes match but one of whose fields
    differs does not match. Each differing field counts as one differing
    instruction, so the function is near when at most NEAR differ and todo
    otherwise, and its first difference is its first differing field.
    Prints MATCH, or DIFF with a line for each differing field listed, for
    the entries awaits_targets held back. Returns the entries it demoted."""
    waiting = [key for key, e in report.items() if awaits_targets(e)]
    settle_targets(report.values())
    demoted = []
    for key in waiting:
        e = report[key]
        t = e['targets']
        if not t['differs']:
            print(f'MATCH  {key} {e["name"]}')
            continue
        e['status'] = 'near' if t['differs'] <= NEAR else 'todo'
        e['first_difference'] = t['differing'][0]['offset']
        e['score'] = t['differs']  # each differing field counts as one differing instruction
        print(f'DIFF   {key} {e["name"]} at +{e["first_difference"]:#x} ({e["ours"]} bytes, retail {e["size"]}), '
              f'score {e["score"]}')
        for d in t['differing']:
            expected = '' if d['expected'] is None else f' ({d["expected"]} in retail)'
            print(f'  !! address field at +{d["offset"]:#x}: ours leads to {d["ours"]}{expected}, '
                  f'retail\'s to {d["retail"]}')
        demoted.append(e)
    return demoted


def targets_summary(entries, demoted):
    """One line totalling the targets of the functions among report entries
    whose bytes match: those that match, and those settle_statuses demoted."""
    found = [e['targets'] for e in entries if e['status'] == 'matched' and 'targets' in e] + [
        e['targets'] for e in demoted]
    total = {key: sum(t[key] for t in found) for key in ('verified', 'differs', 'unverified')}
    categories = sum((Counter(t['categories']) for t in found), Counter())
    return (f'address targets in {len(found)} function{"" if len(found) == 1 else "s"} whose bytes match: '
            f'{total["verified"]} verified, {total["differs"]} differ, '
            f'{total["unverified"]} unverified (' + ', '.join(f'{n} {c}' for c, n in categories.most_common())
            + f'); {len(demoted)} demoted from matched for a differing field')
