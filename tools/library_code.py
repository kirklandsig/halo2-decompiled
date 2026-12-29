"""Check library functions, imports and variable addresses against the disc.

check.py masks the address fields of calls, and the inventory names few
library functions. LibraryCode compares the code at the two targets of a call
instead.

Start with LibraryCode.learn. It follows the calls of the selected functions
into the libraries and finds where the libraries keep their variables on the
disc. check_targets.py uses those addresses and asks LibraryCode.verdict about
unmarked library functions and imports. It skips calls whose names already disagree.

config/library_versions.csv lists known differences in library code and call
targets, including differences between library versions. A row with a
name stands for a function that the game calls. A row without one stands for a
function inside a library. It counts only where a library function calls it,
or where the optimizer built the library together with the game.

A row can also name a variable of the game that stands in for one of a
library, because not every version of the library has it.
"""
import csv
import os
import re
from collections import Counter

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

from check_targets import (COMPILER_HELPERS, compare, dword, field_starts, literal_size, masked_offsets,
                           relative_targets, straddling_offsets)
from inventory import SECTION_OWNERS
from linkmap import plain_name
from reduced import LIBRARY_MEMBERS, fields_within, library_object
from xbe import ROOT

VERSIONS_CSV = os.path.join(ROOT, 'config', 'library_versions.csv')
LIBRARY_OWNER = re.compile(r'xdk:|third:bink')  # owners in config/functions.csv whose code comes from a library
# what src/ and config/ call the functions that only a decorated name stands for
SPECIAL_NAMES = {**COMPILER_HELPERS, '??2@': 'operator new', '??3@': 'operator delete'}
KERNEL = 'xboxkrnl:'  # begins the map's object of what the console's kernel supplies
MIN_FIXED_BYTES = 6  # minimum evidence for verifying a function when the comparison finds no difference


def read_versions(path=VERSIONS_CSV):
    """{address on the disc: plain name} of the table's rows. A row stands for a library function whose code
    differs on the disc, or for a variable of the game that stands in for a library's. The name is empty for a
    function inside a library. The game can call it directly when the optimizer builds the library with the game."""
    with open(path, newline='', encoding='utf-8') as f:
        return {int(row['address'], 16): row['name'] for row in csv.DictReader(f)}


def library_name(symbol):
    """The plain name of a library function."""
    return SPECIAL_NAMES.get(symbol.name[:4]) or plain_name(symbol.name)


def is_import(symbol):
    """Whether a symbol is an entry of the import table, which holds the number of a kernel function or variable.
    The map gives each entry two names."""
    return symbol.object.startswith(KERNEL) and not symbol.function


class LibraryCode:
    """Compares library functions of our image (a reduced.Image) with the code
    on the disc. identity (check_targets.Identity) knows the marked functions
    that a library calls. versions is read_versions' table."""

    def __init__(self, ours, retail, identity, versions=None):
        self.ours, self.retail, self.identity = ours, retail, identity
        self.versions = read_versions() if versions is None else versions
        self.decoder = Cs(CS_ARCH_X86, CS_MODE_32)
        self.bodies = {}  # our address of a function -> body's answer
        self.found = {}  # (our address, the disc's address) -> difference's answer
        self.places = {}  # our address of a library function -> its address on the disc
        self.inside = set()  # (our address, the disc's address) of the functions that rows without a name stand for
        self.variables = {}  # a library variable's decorated name -> its address on the disc
        self.reached = {}  # the same name -> the last offset into the variable that the library's code confirms

    def settles(self, symbol, va):
        """Whether verdict can judge a target: a function or an import of a library, in our image or on the disc,
        that no marker in src/ stands for."""
        if symbol.name in self.identity.address_of or va in self.identity.claimed:
            return False
        if library_object(symbol.object):
            return symbol.function or is_import(symbol)
        return symbol.function and self.library_address(va)

    def library_address(self, va):
        """Whether the disc has library code at va, by the inventory or, without a row there, by the section."""
        if va in self.identity.rows:
            return bool(LIBRARY_OWNER.match(self.identity.rows[va].get('owner', '')))
        return any(s.va <= va < s.va + s.vsize and s.name in SECTION_OWNERS for s in self.retail.sections)

    # What a function of ours consists of, and the disc's code beside it

    def body(self, symbol):
        """(start, code without trailing padding, its absolute fields, its relative fields)."""
        if symbol.va not in self.bodies:
            start, limit = self.ours.linkmap.extent(symbol)
            end = self.end_of_code(start, limit, symbol.object)
            code = self.ours.image.read(start, end - start).rstrip(b'\xcc')
            self.bodies[symbol.va] = (start, code, fields_within(self.ours.absolute, start - 3, end),
                                      fields_within(self.ours.relative, start - 3, end))
        return self.bodies[symbol.va]

    def end_of_code(self, start, limit, source):
        """Look for the end of the function at start, just after a return or jump that no earlier branch jumps past.
        Since we do not read jump table targets, also require padding after that instruction if we saw a jump table.

        limit is the next name in the map. It can come too late if the map omits a static function. It can also come
        too early: a function in assembly holds labels that the map names like functions of their own. It falls
        through to them, or it jumps to them or calls them without an address field, because the assembler knew
        the distance."""
        while True:
            fields = set(fields_within(self.ours.relative, start, limit))
            furthest, falls_through, has_table, last = start, False, False, ''
            for at, size, mnemonic, operand in self.decoder.disasm_lite(
                    self.ours.image.read(start, limit - start), start):
                if last in ('ret', 'jmp') and at > furthest and (mnemonic == 'int3' or not has_table):
                    return at
                if mnemonic[0] in 'jc' and operand.startswith('0x') and at + size - 4 not in fields:
                    furthest = max(furthest, int(operand, 16))
                has_table |= mnemonic == 'jmp' and '*4' in operand
                falls_through = at + size == limit and mnemonic not in ('ret', 'jmp', 'call', 'nop', 'int3')
                last = mnemonic
            if furthest < limit and not falls_through:
                return limit
            label = self.ours.linkmap.symbol_at(max(furthest, limit))
            if label is None or label.object != source or label.va < limit:
                return limit
            limit = self.ours.linkmap.extent(label)[1]

    def theirs(self, va, size):
        """size bytes of the disc's image at va, or none where it holds no section."""
        try:
            return self.retail.read(va, size)
        except ValueError:
            return b''

    def fixed_bytes(self, symbol):
        """How many bytes of the function the linker leaves alone: what a comparison rests on."""
        start, code, absolute, relative = self.body(symbol)
        return len(code) - len(masked_offsets(start, len(code), absolute + relative))

    def beside(self, symbol, va):
        """Return (our start, our code, all address fields, the disc's code at va, target pairs).
        Each pair gives our target and the disc's target of the same field.
        There are no pairs if the disc has fewer bytes there."""
        start, code, absolute, relative = self.body(symbol)
        theirs = self.theirs(va, len(code))
        pairs = []
        if len(theirs) == len(code):
            pairs += [relative_targets(code, start, theirs, va, k) for k in field_starts(start, len(code), relative)]
            pairs += [(dword(code, k), dword(theirs, k)) for k in field_starts(start, len(code), absolute)]
        return start, code, absolute + relative, theirs, pairs

    def own_code_differs(self, symbol, va):
        """Whether the function's own instructions differ from the disc's at va, apart from address fields.
        An address inside the function, as in a jump table, must lead to the same place in it."""
        start, code, fields, theirs, pairs = self.beside(symbol, va)
        if len(theirs) != len(code):
            return True
        if any(start <= mine < start + len(code) and mine - start != target - va for mine, target in pairs):
            return True
        masked = masked_offsets(start, len(code), fields) | straddling_offsets(start, len(code), fields)
        return compare(code, theirs, masked) is not None

    def references(self, symbol, va):
        """What the function calls and reads: (symbol of ours, offset into it, address on the disc) for each
        address field that leaves it. Its own code must agree with the disc's."""
        start, code, _, _, pairs = self.beside(symbol, va)
        for mine, target in sorted(pairs):
            reached = self.ours.linkmap.symbol_at(mine)
            if reached is not None and not start <= mine < start + len(code):
                yield reached, mine - reached.va, target

    # Is it the same function?

    def difference(self, symbol, va):
        """Return the chain of names from symbol down to the first difference
        from the disc at va, or None if no difference is found.

        Compare the function's own code, then follow what it calls and reads.
        Many library functions differ only in what they call or which variable
        they set. A listed version counts as the same function. None does not
        prove that the functions are the same: a variable whose place is
        unknown gives no difference, and the code can be very short. verdict
        asks whether there is enough to compare."""
        key = symbol.va, va
        name = library_name(symbol)
        if key in self.found or self.versions.get(va) == name:
            return self.found.get(key)
        if self.own_code_differs(symbol, va):
            return f'{name} at {va:#x}'
        self.found[key] = None  # a function that calls itself is judged by the rest of its code
        for reached, offset, target in self.references(symbol, va):
            if reached.function and not offset:
                below = self.function_difference(reached, target)
            else:
                below = self.constant_difference(reached, offset, target) or self.variable_difference(
                    reached, offset, target)
            if below:
                self.found[key] = f'{name} > {below}'
                break
        return self.found[key]

    def function_difference(self, symbol, target):
        """difference's answer for a function that a library function calls, which can be one of the game's."""
        if symbol.name in self.identity.address_of or not library_object(symbol.object):
            return None if self.identity.ok(symbol.va, target) else f'{library_name(symbol)} at {target:#x}'
        return None if self.is_inside_version(symbol, target) else self.difference(symbol, target)

    def is_inside_version(self, symbol, va):
        """Whether symbol can be the function that a row without a name stands for at va.

        The row does not say which function it means, so a wrong one has to show in another way. learn must have
        seen the two together more often than each with anything else, and the disc must not hold symbol's own
        code at another address."""
        return (symbol.va, va) in self.inside and not self.stands_elsewhere(symbol, va)

    def stands_elsewhere(self, symbol, va):
        """Whether the disc holds the function's own code at another address than va."""
        start, code, absolute, relative = self.body(symbol)
        masked = masked_offsets(start, len(code), absolute + relative)
        fixed = bytes(k not in masked for k in range(len(code)))
        longest = max(re.finditer(b'\x01+', fixed), key=lambda run: run.end() - run.start())
        stretch = code[longest.start():longest.end()]
        for section in self.retail.sections:
            data = self.theirs(section.va, section.vsize)
            at = data.find(stretch)
            while at >= 0:
                other = section.va + at - longest.start()
                if other != va and not self.own_code_differs(symbol, other):
                    return True
                at = data.find(stretch, at + 1)
        return False

    def constant_size(self, symbol):
        """The size of a constant whose bytes tell it apart: a literal or an import, which holds the kernel
        function's number. None for a variable."""
        return 4 if is_import(symbol) else literal_size(symbol.name)

    def constant_difference(self, symbol, offset, target):
        """The name of a constant that differs on the disc, else None."""
        size = self.constant_size(symbol)
        if size is None or offset >= size or self.theirs(target - offset, size) == self.ours.image.read(symbol.va, size):
            return None
        return symbol.name

    def variable_difference(self, symbol, offset, target):
        """The name of a library variable if the disc has another one there, or another part of it, else None.
        Beyond the last offset that is known to lie in the variable there can be data that the map leaves out."""
        if offset > self.reached.get(symbol.name, -1) or self.variables[symbol.name] + offset == target:
            return None
        return library_name(symbol)

    # What the calls of the selected functions tell

    def learn(self, calls):
        """Go through the functions that calls reach, given as (target in our image, target on the disc), and all
        that they call in turn. Note which of our functions meets which row without a name, and find the library
        variables."""
        fields, inside, seen = {}, [], set()  # fields: a variable's name -> (its place, offset) of each field for it
        waiting = [(self.ours.linkmap.symbol_at(mine), target) for mine, target in calls]
        waiting = [(s, target) for s, target in waiting if s is not None and s.function]
        while waiting:
            symbol, va = waiting.pop()
            if self.versions.get(va) == '':
                inside.append((symbol.va, va))
            if (symbol.va, va) in seen or not self.settles(symbol, va) or self.own_code_differs(symbol, va):
                continue
            seen.add((symbol.va, va))
            for reached, offset, target in self.references(symbol, va):
                if reached.function and not offset:
                    waiting.append((reached, target))
                elif self.constant_size(reached) is None and library_object(reached.object):
                    fields.setdefault(reached.name, []).append((target - offset, offset))
        self.place_variables(fields)
        self.pair_inside(inside)

    def place_variables(self, fields):
        """Decide where each library variable is. Use only fields that point to the start of a variable.
        A field with an offset may point past the variable to data omitted from the map. Where such fields disagree, as
        after a wrong call, more than half of them decide."""
        for name, found in fields.items():
            starts = Counter(place for place, offset in found if not offset)
            place = max(starts, key=starts.get, default=None)
            if starts[place] * 2 > starts.total():
                self.variables[name] = place
                self.reached[name] = max(offset for p, offset in found if p == place)

    def pair_inside(self, met):
        """Decide which of our functions each row without a name stands for. met lists (our address, the disc's
        address) for every call to such a row. More than half of the calls to either of the two must agree."""
        ours, theirs = Counter(mine for mine, _ in met), Counter(va for _, va in met)
        self.inside = {(mine, va) for (mine, va), count in Counter(met).items()
                       if count * 2 > max(ours[mine], theirs[va])}

    def other_variable(self, symbol, va):
        """The plain name of the library variable at va on the disc, where our image has symbol instead.
        None if symbol belongs to a library itself, if the table lists it as the stand-in at va, or if no
        library variable is known there."""
        if library_object(symbol.object) or self.versions.get(va) == plain_name(symbol.name):
            return None
        return next((plain_name(name) for name, address in self.variables.items() if address == va), None)

    def evidence(self, symbol, va):
        """Count the fixed code bytes of the function and its callees and the bytes of the constants they read.
        A named version counts even when difference skips its code. A row without a name adds nothing.
        The count stops once it reaches MIN_FIXED_BYTES."""
        count, waiting, seen = 0, [(symbol, va)], set()
        while waiting and count < MIN_FIXED_BYTES:
            s, at = waiting.pop()
            if s.va in seen or self.versions.get(at) == '':
                continue
            seen.add(s.va)
            constant = self.constant_size(s)
            count += constant or self.fixed_bytes(s)
            if not constant:
                waiting += [(reached, target) for reached, offset, target in self.references(s, at)
                            if reached.function and not offset or self.constant_size(reached)]
        return count

    def is_listed(self, symbol, va):
        """Whether the table lists the library function symbol for a call of the game to va. The optimizer can put
        the code of a library that it builds together with the game into the game's functions, which then call the
        inside of that library themselves. No other call of the game leads to a row without a name."""
        return self.versions.get(va) == library_name(symbol) or (
            symbol.object in LIBRARY_MEMBERS and self.is_inside_version(symbol, va))

    def verdict(self, symbol, va):
        """(verdict, category, where the code differs) for a target that is symbol in our image and va on the disc.
        Only an unverified target has a category."""
        if is_import(symbol):
            other = self.constant_difference(symbol, 0, va)
            return ('differs', None, other) if other else ('verified', None, None)
        if self.is_listed(symbol, va):
            return 'unverified', 'another library version', None
        if other := self.difference(symbol, va):
            return 'differs', None, other
        if self.evidence(symbol, va) < MIN_FIXED_BYTES:
            return 'unverified', 'too little library code', None
        place = self.places.setdefault(symbol.va, va)
        if place != va and len(self.ours.linkmap.symbols_at(symbol.va)) == 1:
            return 'differs', None, f'the same code as {library_name(symbol)} at {place:#x}'
        return 'verified', None, None
